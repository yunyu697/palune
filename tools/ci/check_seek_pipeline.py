#!/usr/bin/env python3
"""定位响应门禁（T-124 → T-127 / 4.9.0-beta37）。

T-124 的「按下关键帧预览 → 松手精确」两段式在 4K 2s GOP 上会让画面先亮关键帧、
再按住等精确段（精确段 319–511ms），用户感知是「卡在关键帧上等」，不算松手即播。
T-127 改为单段精确 + 立刻放声 + 按住期预定位：
  · 进度条按下（非章节、未拖动）就朝落点发一次 absolute+exact，同时临时按住内核不漏声；
  · 松手落点相同时只交还暂停、不重发 seek；落点不同（拖动/移动）由 seek() 重发一次 exact；
  · 立刻放声，不再等关键帧 PLAYBACK_RESTART 才切精确；是否「真的续播」由播放态 time-pos
    越过目标判定（暂停态仍按 PLAYBACK_RESTART 落点收束）；
  · 拖动预览依然只走 absolute+keyframes；真正拖动才进入预览。
本门禁锁住这条链路，防止回退成两段式「关键帧冻结」。

S1 MpvClient::seek 只发一次 absolute+exact，命令之后立刻放开拖动期暂停，且同落点按住预定位不重发；
S2 onFinalSeekRestart 不再发 seek、仅暂停态按落点收束；播放态在 ObsTimePos 越过目标才算完成；
S3 拖动预览 issueScrubSeek 只发 absolute+keyframes；
S4 松手 seekTo 一律调用 m_player->seek(target)，不得按 scrubLandedTarget 跳过；
S5 SeekBar 按下走 seekPress（不立刻 scrubMoved），只有位移 >2px 才 scrubStarted；
S6 按住预定位 pressSeek 存在且用 absolute+exact，看门狗与完成计数保留；
S7 机侧探针保留 --seek-latency-probe，覆盖 playing/click/drag/paused 且出口含「续播前进 ≥0.05s」，
   松手后真正上屏首帧来自 QQuickWindow::frameSwapped，并量音频恢复断口（T-129）；
S8 Windows 单窗走 Qt Quick Direct3D11 RHI + libmpv D3D11 render API 零拷贝：主程序强制 Direct3D11、
   mpv 设 gpu-api=d3d11 / hwdec=d3d11va、渲染项用 D3D11 render context 直接画进 RHI 纹理、
   窗口在 Windows 下创建 MpvD3D11Item，且不留临时调试环境变量开关。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MPV = ROOT / "src" / "mpv" / "MpvClient.cpp"
MPV_H = ROOT / "src" / "mpv" / "MpvClient.h"
WINDOW = ROOT / "src" / "window" / "WindowController.cpp"
WINDOW_H = ROOT / "src" / "window" / "WindowController.h"
SEEK = ROOT / "qml" / "components" / "SeekBar.qml"
MAIN = ROOT / "src" / "app" / "main.cpp"
APP = ROOT / "src" / "app" / "AppController.cpp"
D3D_ITEM = ROOT / "src" / "window" / "MpvD3D11Item.cpp"
CMAKE = ROOT / "CMakeLists.txt"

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
    mpv_h = read(MPV_H)
    window = read(WINDOW)
    window_h = read(WINDOW_H)
    seek = read(SEEK)
    main_cpp = read(MAIN)
    app = read(APP)
    d3d_item = read(D3D_ITEM)
    cmake = read(CMAKE)

    # S1 seek() 单次精确 + 命令后立刻放声 + 按住预定位复用（T-130 起主路径走影子内核交接，
    # 单内核兜底收进 fallbackSeekOnActive，两处一起验）
    seek_fn = block(mpv, "void MpvClient::seek(double seconds)")
    fallback_fn = block(mpv, "void MpvClient::fallbackSeekOnActive(double target)")
    if seek_fn:
        if '"absolute+exact"' not in seek_fn and "fallbackSeekOnActive(target)" not in seek_fn:
            failures.append("S1 MpvClient::seek 缺 absolute+exact 或单内核兜底：首次精确落点不可用")
        if "m_fastSeekMode" not in seek_fn or '"absolute+keyframes"' not in seek_fn:
            failures.append("S1 seek() 缺按片源自适应的关键帧即时续播分支")
        if "requestShadowPrewarm(" in seek_fn or "switchToShadowAndResume(" in seek_fn \
                or "shadowAvailable(" in seek_fn:
            failures.append("S1 seek() 仍调用影子内核：松手可能再走切核状态机")
        if "m_pressSeekActive" not in seek_fn or "m_pressSeekTarget" not in seek_fn:
            failures.append("S1 seek() 不识别按住预定位同落点：松手会把刚解完的精确 seek 再重发一遍")
    if not fallback_fn:
        failures.append("S1 找不到 fallbackSeekOnActive：单主核定位入口缺失")
    else:
        if '"absolute+exact"' not in fallback_fn:
            failures.append("S1 fallbackSeekOnActive 缺 absolute+exact：首次定位不精确")
        if '"absolute+keyframes"' not in fallback_fn or "m_fastSeekMode" not in fallback_fn:
            failures.append("S1 fallbackSeekOnActive 缺慢片源关键帧即时续播分支")
        cmd_at = fallback_fn.rfind('const char *mode = m_fastSeekMode ? "absolute+keyframes" : "absolute+exact";')
        tail = fallback_fn[cmd_at:] if cmd_at >= 0 else ""
        if cmd_at < 0 or '"pause"' not in tail or "ownedPause" not in tail:
            failures.append("S1 fallbackSeekOnActive 在主 seek 命令之后没有立刻放开暂停：会先起播再定位或根本没放声")

    # S2 重启事件不再续发 seek；播放态以位置越过目标判定
    restart_fn = block(mpv, "void MpvClient::onFinalSeekRestart()")
    if restart_fn:
        if '"absolute+exact"' in restart_fn or '"absolute+keyframes"' in restart_fn:
            failures.append("S2 onFinalSeekRestart 仍在发 seek：两段式链路复活")
        if "!m_paused" not in restart_fn:
            failures.append("S2 onFinalSeekRestart 未把播放态排除：预览关键帧重启会被误判完成")
    obs_tail = mpv[mpv.find("case ObsTimePos"):mpv.find("case ObsDuration")]
    if "m_seekActive" not in obs_tail or "m_seekSawTarget" not in obs_tail \
            or "m_seekTarget + 0.005" not in obs_tail or "finishFinalSeek()" not in obs_tail:
        failures.append("S2 ObsTimePos 缺「真正越过目标才算续播」判据：预览收尾事件会污染完成时机")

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
    if 'name == QLatin1String("seekPress")' not in window or "pressSeek" not in window:
        failures.append("S4 WindowController 缺 seekPress 入口：按住期预定位到不了内核")

    # S5 SeekBar 按下预定位，不立刻发预览；拖动才进预览
    pressed = re.search(r"onPressed\s*:\s*function\s*\(mouse\)\s*\{(.*?)\n\s*\}", seek, re.S)
    if pressed is None:
        failures.append("S5 找不到 SeekBar trackMouse.onPressed")
    else:
        body = pressed.group(1)
        if 'win.action("seekPress"' not in body:
            failures.append("S5 SeekBar 按下没发 seekPress：按住期不预解码，松手仍要多等一段")
        if "scrubStarted()" in body or "scrubMoved(" in body:
            failures.append("S5 SeekBar 按下仍立刻发关键帧预览：单击会先起预览再被 exact 打断")
        if "pressChapter" not in body:
            failures.append("S5 SeekBar 按下不再排除章节刻度：点章节会先预定位一帧")
    moved = re.search(r"onPositionChanged\s*:\s*function\s*\(mouse\)\s*\{(.*?)\n\s*\}", seek, re.S)
    if moved is None or "scrubStarted()" not in moved.group(1):
        failures.append("S5 SeekBar 拖动时不再进预览：拖进度条会没有画面反馈")
    rel_at = seek.find("onReleased")
    rel_tail = seek[rel_at:seek.find("onCanceled", rel_at)] if rel_at >= 0 else ""
    if "seek.seekRequested(value)" not in rel_tail:
        failures.append("S5 SeekBar 松手没有发 seekRequested：落点不会交给 seekTo")

    # S6 按住预定位实现、看门狗与完成计数
    press_fn = block(mpv, "void MpvClient::pressSeek(double seconds)")
    if press_fn:
        if '"absolute+exact"' not in press_fn:
            failures.append("S6 pressSeek 不是精确预定位：松手仍会落在关键帧")
        if '"pause"' not in press_fn or "m_scrubPauseEcho" not in press_fn:
            failures.append("S6 pressSeek 按住期没有临时静音：按下瞬间会漏声")
    else:
        failures.append("S6 找不到 MpvClient::pressSeek 实现")
    if "pressSeek" not in mpv_h:
        failures.append("S6 MpvClient.h 未声明 pressSeek")
    finish_fn = block(mpv, "void MpvClient::finishFinalSeek()")
    if finish_fn and "m_seekCompletedCount" not in finish_fn:
        failures.append("S6 finishFinalSeek 不记完成次数：探针无法判断定位收束")
    if finish_fn and ("m_lastSeekExactMs > 100" not in finish_fn or "m_fastSeekMode = true" not in finish_fn):
        failures.append("S6 finishFinalSeek 缺首次精确 seek >100ms 后切关键帧即时续播的判据")
    if "m_seekWatchdog, &QTimer::timeout" not in mpv:
        failures.append("S6 缺定位看门狗：PLAYBACK_RESTART 丢失时会把内核永久按住")

    # S7 探针与出口判据
    if "--seek-latency-probe" not in main_cpp:
        failures.append("S7 main.cpp 缺 --seek-latency-probe 参数：机侧定位耗时无从复测")
    probe_fn = block(app, "void AppController::runSeekLatencyProbe()")
    if probe_fn:
        if '"clickSummary"' not in probe_fn or '"clickLongSummary"' not in probe_fn \
                or '"hoverSummary"' not in probe_fn \
                or '"dragSummary"' not in probe_fn or '"pausedSummary"' not in probe_fn \
                or '"playingSummary"' not in probe_fn:
            failures.append("S7 定位探针未覆盖 playing/click/clickLong/drag/paused 五路")
        if "single-exact-direct-resume" not in probe_fn:
            failures.append("S7 探针 flags 未标明单段精确直续播")
        if "0.05" not in probe_fn or "800.0" not in probe_fn:
            failures.append("S7 探针缺「续播前进 ≥0.05s」或 800ms 出口阈值")
        if "seekPress" not in probe_fn:
            failures.append("S7 click 探针没有模拟按住期 seekPress：测不到真实单击路径")
        if "长按点击定位" not in probe_fn or "pump(280)" not in probe_fn:
            failures.append("S7 探针缺长按（280ms）单击档：覆盖不到静音预滚超 200ms 上限后的再预定位路径")
        # T-129：松手后必须量「真正上屏的首帧」（QQuickWindow::frameSwapped）与音频恢复断口，
        # 不能拿纹理已渲染或 time-pos 越过目标冒充「用户已经看见/听见」。
        if "presentedFrameCount" not in probe_fn or "firstPresentMs" not in probe_fn:
            failures.append("S7 探针未量松手后真正上屏首帧（QQuickWindow::frameSwapped）：仍拿纹理渲染冒充上屏")
        if "audioResumeMs" not in probe_fn or "lastAudioPtsChangeEpochMs" not in probe_fn:
            failures.append("S7 探针未量松手后音频恢复时间：听感断口不可核对")
        if "firstPresentMs <= 200.0" not in probe_fn or "audioResumeMs <= 500.0" not in probe_fn:
            failures.append("S7 探针出口判据缺首帧上屏 ≤200ms / 音频恢复 ≤500ms 两条阈值")
        if "presentAtRelease" not in probe_fn or "audioCountAtRelease" not in probe_fn:
            failures.append("S7 探针未在松手瞬间取上屏/音频基线：会把松手前的帧算进耗时")
        if "presentObserved" not in probe_fn or "NOT_VERIFIED" not in probe_fn:
            failures.append("S7 锁屏/无可见桌面时没有把首帧上屏落成 NOT_VERIFIED：无样本会冒充通过或误报 FAIL")
    else:
        failures.append("S7 找不到 runSeekLatencyProbe 实现")
    if "QQuickWindow::frameSwapped" not in window:
        failures.append("S7 WindowController 未监听 QQuickWindow::frameSwapped：真正上屏事件没有来源")
    if "m_presentedFrameCount" not in window or "m_lastPresentedEpochMs" not in window:
        failures.append("S7 WindowController 未记录 presentedFrameCount / lastPresentedEpochMs：探针无法取上屏时间")
    if "presentedFrameCount()" not in window_h or "lastPresentedEpochMs()" not in window_h:
        failures.append("S7 WindowController.h 未暴露上屏计数与最近上屏时间")

    # S8 Windows D3D11 零拷贝单窗管线
    win_api = re.search(r"#if defined\(Q_OS_WIN\)(.*?)#else(.*?)#endif", main_cpp, re.S)
    if not win_api or "QSGRendererInterface::Direct3D11" not in win_api.group(1):
        failures.append("S8 main.cpp Windows 分支没有强制 Qt Quick Direct3D11：会退回 OpenGL/copy 路径")
    if "QSGRendererInterface::OpenGL" not in (win_api.group(2) if win_api else ""):
        failures.append("S8 main.cpp 非 Windows 分支没有保留 OpenGL FBO 回退")
    if 'opt("gpu-api", "d3d11")' not in mpv or '"d3d11va"' not in mpv:
        failures.append("S8 MpvClient Windows 渲染没有设 gpu-api=d3d11 / hwdec=d3d11va：零拷贝不成立")
    if "MPV_RENDER_API_TYPE_D3D11" not in mpv or "MPV_RENDER_API_TYPE_OPENGL" in block(mpv, "bool MpvClient::ensureD3D11RenderContext(void *device, QString *error)"):
        failures.append("S8 MpvClient 的 D3D11 渲染上下文没有走 D3D11 render API")
    if "ensureD3D11RenderContext" not in d3d_item or "renderD3D11Frame" not in d3d_item \
            or "createFrom(" not in d3d_item or "createTextureFromRhiTexture" not in d3d_item:
        failures.append("S8 MpvD3D11Item 没有把 D3D11 原生纹理包成 QRhi/QSG 纹理并逐帧渲染")
    if "new MpvD3D11Item()" not in window or "new MpvRenderItem()" not in window:
        failures.append("S8 WindowController 缺 Windows D3D11 项或非 Windows OpenGL 项分支")
    if "src/window/MpvD3D11Item.cpp" not in cmake or "d3d11" not in cmake:
        failures.append("S8 CMakeLists 未编译 MpvD3D11Item 或未链接 d3d11")
    for path_name, source in (("main.cpp", main_cpp), ("MpvClient.cpp", mpv),
                              ("MpvD3D11Item.cpp", d3d_item), ("WindowController.cpp", window),
                              ("AppController.cpp", app)):
        for marker in ("PALUNE_D3D11_TRACE", "PALUNE_PROBE_PUMP", "PALUNE_D3D11_NO_VSYNC", "PALUNE_QSG_PACE_TRACE", "PALUNE_PROBE_GRAB"):
            if marker in source:
                failures.append(f"S8 {path_name} 残留临时调试开关 {marker}")

    # S9 单主核直接命令（T-134）：不再创建第二内核，定位/拖动/悬停都不再触发影子预热或切核
    d3d_ctx = block(mpv, "bool MpvClient::ensureD3D11RenderContext(void *device, QString *error)")
    if "createShadowCoreD3D11" in d3d_ctx or "m_shadowInitScheduled" in d3d_ctx:
        failures.append("S9 D3D11 渲染初始化仍创建影子内核：会恢复双解码器抢资源")
    press_fn = block(mpv, "void MpvClient::pressSeek(double seconds)")
    if press_fn and ("requestShadowPrewarm" in press_fn or "startShadowPreroll" in press_fn
                     or "shadowAvailable" in press_fn):
        failures.append("S9 pressSeek 仍走影子预热/预滚：按住期会再起第二个内核")
    scrub_fn = block(mpv, "void MpvClient::scrubTo(double seconds)")
    if scrub_fn and "requestShadowPrewarm(" in scrub_fn:
        failures.append("S9 scrubTo 仍向影子内核发预热：拖动会双解码")
    prewarm_fn = block(mpv, "void MpvClient::prewarmSeek(double seconds)")
    if prewarm_fn and "requestShadowPrewarm" in prewarm_fn:
        failures.append("S9 悬停预热仍调用影子内核：单主核模式下必须为空操作")
    seek_fn = block(mpv, "void MpvClient::seek(double seconds)")
    if seek_fn and ("requestShadowPrewarm(" in seek_fn or "switchToShadowAndResume(" in seek_fn
                    or "shadowAvailable(" in seek_fn):
        failures.append("S9 seek() 仍含影子切核分支：松手会被影子状态机接管")

    if failures:
        for item in failures:
            print(f"[FAIL] {item}")
        return 1
    print("[PASS] 定位响应门禁：单主核按住预定位→松手立刻放声→越过目标续播 + D3D11 零拷贝管线（S1–S9）")
    return 0


if __name__ == "__main__":
    sys.exit(main())
