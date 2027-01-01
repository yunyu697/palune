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
S7 机侧探针保留 --seek-latency-probe，覆盖 playing/click/drag/paused 且出口含「续播前进 ≥0.05s」；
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
            failures.append("S1 MpvClient::seek 缺 absolute+exact 或影子/兜底交接：松手不会落到精确帧")
        if '"absolute+keyframes"' in seek_fn:
            failures.append("S1 MpvClient::seek 又出现 absolute+keyframes：回退成两段式，画面会冻在关键帧")
        if "switchToShadowAndResume()" not in seek_fn or "shadowReadyAt(target)" not in seek_fn:
            failures.append("S1 seek() 松手没走影子内核就绪交接：预解码好的帧不会被直接接管")
        if "m_pressSeekActive" not in seek_fn or "m_pressSeekTarget" not in seek_fn:
            failures.append("S1 seek() 不识别按住预定位同落点：松手会把刚解完的精确 seek 再重发一遍")
    if not fallback_fn:
        failures.append("S1 找不到 fallbackSeekOnActive：影子失败时没有单内核精确兜底")
    else:
        if '"absolute+exact"' not in fallback_fn:
            failures.append("S1 fallbackSeekOnActive 缺 absolute+exact：单内核兜底不精确")
        if '"absolute+keyframes"' in fallback_fn:
            failures.append("S1 fallbackSeekOnActive 出现 absolute+keyframes：兜底回退成两段式")
        exact_at = fallback_fn.rfind('const char *args[] = {"seek", value.constData(), "absolute+exact", nullptr};')
        tail = fallback_fn[exact_at:] if exact_at >= 0 else ""
        if exact_at < 0 or '"pause"' not in tail or "ownedPause" not in tail:
            failures.append("S1 fallbackSeekOnActive 在主 exact 命令之后没有立刻放开暂停：会先起播再定位或根本没放声")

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
    else:
        failures.append("S7 找不到 runSeekLatencyProbe 实现")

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

    # S9 影子内核预解码（T-130）：悬停预热、按下预热、松手交接、失败兜底与门禁登记
    for fn in ("bool MpvClient::createShadowCoreD3D11(void *device)",
               "void MpvClient::requestShadowPrewarm(double target, bool forceRetarget, bool autoPlay)",
               "void MpvClient::startShadowPreroll(double target)",
               "void MpvClient::stopShadowPreroll()",
               "void MpvClient::switchToShadowAndResume()"):
        if not block(mpv, fn):
            failures.append(f"S9 缺影子内核实现：{fn}")
    if "prewarmSeek" not in mpv_h or "shadowReadyAt" not in mpv_h:
        failures.append("S9 MpvClient.h 缺影子预热接口声明")
    if 'name == QLatin1String("seekPrewarm")' not in window or "prewarmSeek" not in window:
        failures.append("S9 WindowController 缺 seekPrewarm 入口：进度条悬停预热到不了内核")
    if 'win.action("seekPrewarm"' not in seek:
        failures.append("S9 SeekBar 悬停没有触发 seekPrewarm：影子内核来不及在松手前解好目标帧")
    press_fn = block(mpv, "void MpvClient::pressSeek(double seconds)")
    if press_fn and "requestShadowPrewarm(target, true, !m_paused)" not in press_fn:
        failures.append("S9 pressSeek 没走影子内核静音自动起播预热：按住期间仍只在主内核上回扫或等松手冷启动")
    if press_fn and "startShadowPreroll(target)" not in press_fn:
        failures.append("S9 pressSeek 没在就绪时启动静音预滚：松手切换后还要等音频输出启动")
    issue_fn = block(mpv, "void MpvClient::issueShadowPrewarm()")
    if issue_fn and ("if (autoPlay)" not in issue_fn or "int pause = 0;" not in issue_fn
                     or "m_shadowPrewarmAuto = autoPlay" not in issue_fn):
        failures.append("S9 按下预定位没让影子边精确解边静音起播：松手切换仍需冷启音频/渲染")
    ready_fn = block(mpv, "void MpvClient::onShadowPrewarmReady()")
    if ready_fn and ("m_scrubActive" not in ready_fn
                     or "scrubMatch" not in ready_fn):
        failures.append("S9 onShadowPrewarmReady 没接拖动期预滚：拖动松手仍要等冷启动")
    if 'autoPlayed' not in mpv or 'm_shadowPrewarmAuto = false;' not in mpv:
        failures.append("S9 预热就绪没识别自动起播态：切换点仍按暂停态处理")
    timeout_fn = mpv[mpv.find("m_shadowPrerollTimer, &QTimer::timeout"):] if "m_shadowPrerollTimer, &QTimer::timeout" in mpv else ""
    if 'requestShadowPrewarm(target, true, !m_paused)' not in timeout_fn:
        failures.append("S9 预滚超 200ms 后的再预定位没保持静音自动起播：长按后松手会变慢")
    switch_fn = block(mpv, "void MpvClient::switchToShadowAndResume()")
    if switch_fn and ("m_shadowPrerolling" not in switch_fn
                      or 'getProperty(m_shadowMpv, "time-pos"' not in switch_fn):
        failures.append("S9 switchToShadowAndResume 没处理预滚中的实时位置与静音恢复")
    if 'm_shadowPrerollTimer->setInterval(200)' not in mpv:
        failures.append("S9 缺静音预滚上限：长按进度条后松手位置会提前一截")
    if ('m_shadowFramePending.exchange(false)' not in mpv
            or 'm_shadowDummyTexture' not in mpv
            or 'shadowRenderUpdateThunk' not in mpv):
        failures.append("S9 影子离屏帧没被取走：vo=libmpv 会等 200ms 超时才完成预热")

    if failures:
        for item in failures:
            print(f"[FAIL] {item}")
        return 1
    print("[PASS] 定位响应门禁：按住预定位→松手立刻放声→越过目标续播 + 影子内核预解码 + D3D11 零拷贝管线（S1–S9）")
    return 0


if __name__ == "__main__":
    sys.exit(main())
