#!/usr/bin/env python3
"""定位响应门禁（T-124 / 4.9.0-beta34）。

背景：4K 长 GOP 片源上，单击进度条曾在「松手→精确 seek」里干等 0.8–1.9s
（T-124 基线读数：1080p 时代看不出来；4K HEVC 10s GOP 精确段 800–1900ms）。
mpv 的 absolute+exact 必须从目标前方关键帧一帧帧解码到落点，这段耗时是解码量决定的，
不是靠调小定时器能省掉的。口径改成两段式：
  第一段 absolute+keyframes：约 70ms 把画面带到最近的关键帧，先给反馈；
  第二段 absolute+exact：紧随其后收束到落点帧，并在这段时间按住内核，精确帧到位才恢复播放。
进度条按下即发第一段（不用等松手），拖动预览也只走第一段，松手才进精确段。
本门禁锁住这条链路，防止后续又退回单段精确或丢掉按下预览。

S1 MpvClient::seek 第一段必须是 absolute+keyframes，且保留 previewLanded 直接精确分支；
S2 内核回 PLAYBACK_RESTART 后的 onFinalSeekRestart 必须切到 absolute+exact；
S3 拖动预览 issueScrubSeek 只发 absolute+keyframes（拖时不逐点精确解码）；
S4 松手 seekTo 一律调用 m_player->seek(target)，不得按 scrubLandedTarget 跳过精确段；
S5 SeekBar 按下即 scrubStarted + scrubMoved（章节刻度除外），松手仍走 seekRequested；
S6 两段式有看门狗与精确帧到位才恢复播放的收尾（finishFinalSeek / !m_paused）；
S7 机侧探针保留 --seek-latency-probe 且出口判据含首帧 ≤250ms（maxFirstFrameMs）。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MPV = ROOT / "src" / "mpv" / "MpvClient.cpp"
WINDOW = ROOT / "src" / "window" / "WindowController.cpp"
SEEK = ROOT / "qml" / "components" / "SeekBar.qml"
MAIN = ROOT / "src" / "app" / "main.cpp"
APP = ROOT / "src" / "app" / "AppController.cpp"

failures: list[str] = []


def read(path: Path) -> str:
    if not path.exists():
        failures.append(f"S0 缺文件：{path.relative_to(ROOT)}")
        return ""
    return path.read_text(encoding="utf-8")


def block(text: str, signature: str) -> str:
    start = text.find(signature)
    if start < 0:
        failures.append(f"S0 找不到函数：{signature}")
        return ""
    brace = text.find("{", start)
    if brace < 0:
        failures.append(f"S0 函数没有函数体：{signature}")
        return ""
    depth = 0
    for i in range(brace, len(text)):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[start:i + 1]
    failures.append(f"S0 函数大括号不配对：{signature}")
    return ""


def main() -> int:
    mpv = read(MPV)
    window = read(WINDOW)
    seek = read(SEEK)
    main_cpp = read(MAIN)
    app = read(APP)

    # S1 seek() 第一段关键帧 + 预览已落点时直接进精确段
    seek_fn = block(mpv, "void MpvClient::seek(double seconds)")
    if seek_fn:
        if '"absolute+keyframes"' not in seek_fn:
            failures.append("S1 MpvClient::seek 没有 absolute+keyframes 第一段：4K 单击又会干等精确解码")
        if '"absolute+exact"' not in seek_fn:
            failures.append("S1 MpvClient::seek 缺 previewLanded 的直接精确分支")
        if seek_fn.count("absolute+exact") > 1:
            failures.append("S1 MpvClient::seek 里精确分支重复或过量：确认只有 previewLanded 一处")

    # S2 PLAYBACK_RESTART 后切精确段
    restart_fn = block(mpv, "void MpvClient::onFinalSeekRestart()")
    if restart_fn:
        if '"absolute+exact"' not in restart_fn:
            failures.append("S2 onFinalSeekRestart 没有发 absolute+exact：画面会停在关键帧上")
        if "m_seekExactPhase" not in restart_fn:
            failures.append("S2 onFinalSeekRestart 不识别关键帧/精确两段：会重复推进或提前收尾")

    # S3 拖动预览只走关键帧
    scrub_fn = block(mpv, "void MpvClient::issueScrubSeek()")
    if scrub_fn:
        if '"absolute+keyframes"' not in scrub_fn:
            failures.append("S3 拖动预览 issueScrubSeek 不是 absolute+keyframes：4K 拖动会逐点精确解码")
        if '"absolute+exact"' in scrub_fn:
            failures.append("S3 拖动预览 issueScrubSeek 出现 absolute+exact：预览会重新变慢")

    # S4 松手必须精确收束
    seek_to = block(window, 'name == QLatin1String("seekTo")')
    if seek_to:
        if "m_player->seek(target);" not in seek_to:
            failures.append("S4 seekTo 没有无条件调用 m_player->seek(target)")
    if "scrubLandedTarget" in window:
        failures.append("S4 WindowController 仍按 scrubLandedTarget 跳过松手 seek：关键帧预览会被当成精确落点")

    # S5 SeekBar 按下即预览
    pressed = re.search(r"onPressed\s*:\s*function\s*\(mouse\)\s*\{(.*?)\n\s*\}", seek, re.S)
    if pressed is None:
        failures.append("S5 找不到 SeekBar trackMouse.onPressed")
    else:
        body = pressed.group(1)
        if "scrubStarted()" not in body or "scrubMoved(" not in body:
            failures.append("S5 SeekBar 按下没有发 scrubStarted + scrubMoved：单击要等松手才有画面反馈")
        if "pressChapter" not in body:
            failures.append("S5 SeekBar 按下不再排除章节刻度：点章节会先弹一帧预览")

    # S6 看门狗与收尾恢复
    finish_fn = block(mpv, "void MpvClient::finishFinalSeek()")
    if finish_fn:
        if "!m_paused" not in finish_fn or "MPV_FORMAT_FLAG" not in finish_fn:
            failures.append("S6 finishFinalSeek 没有在精确帧到位后按用户意图恢复播放")
        if "m_seekCompletedCount" not in finish_fn:
            failures.append("S6 finishFinalSeek 不记完成次数：探针无法判断精确段收束")
    if "m_seekWatchdog->timeout" not in mpv and "m_seekWatchdog, &QTimer::timeout" not in mpv:
        failures.append("S6 缺两段式定位看门狗：PLAYBACK_RESTART 丢失时会把内核永久按住")

    # S7 探针与出口判据
    if "--seek-latency-probe" not in main_cpp:
        failures.append("S7 main.cpp 缺 --seek-latency-probe 参数：机侧定位耗时无从复测")
    probe_fn = block(app, "void AppController::runSeekLatencyProbe()")
    if probe_fn:
        if "maxFirstFrameMs" not in probe_fn or "250.0" not in probe_fn:
            failures.append("S7 定位探针缺少首帧 ≤250ms 的出口判据")
        if "clickSummary" not in probe_fn or "pausedSummary" not in probe_fn:
            failures.append("S7 定位探针未覆盖点击/暂停路径")
    else:
        failures.append("S7 找不到 runSeekLatencyProbe 实现")

    if failures:
        for item in failures:
            print(f"[FAIL] {item}")
        return 1
    print("[PASS] 定位响应门禁：关键帧预览→精确收束链路完整（S1–S7）")
    return 0


if __name__ == "__main__":
    sys.exit(main())
