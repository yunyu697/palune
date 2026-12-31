#!/usr/bin/env python3
"""播放队列形态门禁（4.3.0）。

判据来源：队列面板在 4.3.0 之前有两套写法——「悬浮」时压在控制条上，「挤压」时才成列。
悬浮态在实机上表现为两块不透明底并排（控制条底 + 面板底），接缝处就是两种底色；
卡片四周的外边距又落在覆盖窗的透明像素上，所以「面板边距露出桌面」这个老毛病一直没断。

本批口径：**两档都让位**，档位只决定材料。
Q1 形态判定只有一处（Dock.queueMode / squeezePanel），且两档都返回队列列；
Q2 队列宽度只用 Dock.columnWidth（不许再自己夹窗口比，三处数字必须同源）；
Q3 卡片 = 四周 spaceXS + 同心圆角（窗口圆角 − 缝）；通高列 = 0 边距 + 窗口圆角（材料分叉只允许在这一处）；
Q3b 卡片缝与卡片圆角、Dock.chromeReserve 必须同一个 token（T-79：缝与半径是一对）；
Q4 让位带必须有底色：Main 里 dockInsetRight 驱动 setVideoInsets，且 dockBand 铺 stage 色；
Q5 来源可辨（T-28 起队列自由）：来源条 + 摘标记出口必须都在，且不得再用 locked 门控
   隐藏增删排序；
Q6 偏好层认 auto（默认 auto，写坏回 auto）；
Q7 接缝连续：卡片左两角与视频窗让位态右两角都必须是直角，且 A 的 chrome 右缝 = 左缝。
Q8 卡片档上下缝同源：dock 的 y 与 usableHeight 的扣减必须是同一个来源（T-101 / T-108）；
Q9 空态不许留缝：缝里铺的是 stageIdle 浅色，与面板白只差 18 级，实机读作「描边外一圈白底」。
Q10 队列开合让位共用唯一进度：queueLoader.reveal 写 uiState.dockReveal，队列面板平移、
    视频内缩、让位带与 A/C chrome 只乘这一个进度；关闭期间 overlayName 清空不得让让位瞬间归零。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
DOCK = ROOT / "qml" / "components" / "Dock.js"
QUEUE = ROOT / "qml" / "QueuePanel.qml"
MAIN = ROOT / "qml" / "Main.qml"
PREFS_H = ROOT / "src" / "settings" / "Preferences.h"
PREFS_CPP = ROOT / "src" / "settings" / "Preferences.cpp"

failures: list[str] = []


def read(path: Path) -> str:
    if not path.exists():
        failures.append(f"Q0 缺文件：{path.relative_to(ROOT)}")
        return ""
    return path.read_text(encoding="utf-8")


def main() -> int:
    dock = read(DOCK)
    queue = read(QUEUE)
    main = read(MAIN)
    prefs_h = read(PREFS_H)
    prefs_cpp = read(PREFS_CPP)

    # Q1 形态判定只有一处，且两档都成列
    if not re.search(r"function queueMode\(pref, themeId\)", dock):
        failures.append("Q1 Dock.js 缺 queueMode(pref, themeId)：档位判定会重新分叉到三处")
    squeeze = re.search(r"function squeezePanel\((?P<args>[^)]*)\)\s*\{(?P<body>.*?)\n\}",
                        dock, re.S)
    if squeeze is None:
        failures.append("Q1 找不到 squeezePanel")
    else:
        if "queueDockOpen" not in squeeze.group("body"):
            failures.append("Q1 squeezePanel 不再看队列开关")
        if "themeId" in squeeze.group("body"):
            failures.append("Q1 squeezePanel 又按主题分叉成列：两档两主题都该成列")
        if "mode" in squeeze.group("body"):
            failures.append("Q1 squeezePanel 又按档位决定「要不要成列」：档位只管材料")
    for layout in ("A", "C"):
        path = ROOT / "qml" / "layouts" / f"Layout{layout}" / f"Layout{layout}.qml"
        text = read(path)
        if 'Dock.queueMode(' not in text:
            failures.append(f"Q1 Layout{layout} 没有走 Dock.queueMode：档位判定分叉了")

    # Q2 宽度同源
    if "Dock.columnWidth(" not in queue:
        failures.append("Q2 QueuePanel 没走 Dock.columnWidth")
    for bad, why in (("floatWidth", "队列仍在用 floatWidth 自己夹宽度"),
                     ("Math.round(width * 0.5)", "队列仍按窗宽一半自己夹宽度")):
        if bad in queue:
            failures.append(f"Q2 QueuePanel 出现 `{bad}`：{why}；三处数字必须同源")

    # Q3 材料分叉只在卡片/通高列
    if "queuePanel.cardMode" not in queue:
        failures.append("Q3 QueuePanel 缺 cardMode：卡片与通高列的材料分不出来")
    for pattern, why in (
        # T-108：缝的唯一来源是 dockInset（rightMargin / y / usableHeight 三处都读它）。
        (r"anchors\.rightMargin:\s*queuePanel\.dockInset",
         "右侧缝没走 dockInset：卡片档的缝又散成多处各算一份"),
        # T-78：外框右两角恒为圆角；T-95 起口径是「窗口圆角本身」，不再做减法。
        # 减法时代的历史：通高列内缩 0 → 8 − 0 = 8 勉强能看；卡片档内缩 spaceXS →
        # 8 − 4 = 4，2x 屏上 8 个设备像素，用户读作「右侧面板变成直角」。
        # 所以两档都取 win.windowRadius：缝只决定面板离窗缘多远，不参与弧的大小。
        (r"radius:\s*win\.windowRadius\s*\n\s*color:\s*tokens\.borderStrong",
         "外框圆角没有取窗口圆角本身（两档都必须是 win.windowRadius，减法会塌成 0/4）"),
        # 描边只允许一种来源：外层填 borderStrong + 内面内缩 stroke。
        # 旧写法是给卡面挂 border、左缘再补一条独立 1px 线（T-76），四条边来源不一致，
        # 用户实测「右侧面板的描边和控制条不一样」。
        (r"id:\s*dockRing[\s\S]{0,700}?color:\s*tokens\.borderStrong",
         "外框层不是 borderStrong：描边跟控制条不是同一个色源"),
        (r"objectName:\s*\"queueDockFace\"[\s\S]{0,400}?"
         r"width:\s*dock\.width\s*-\s*tokens\.stroke\s*\*\s*2",
         "内面没有按容器宽度内缩 stroke：露出来的环宽度不等于 tokens.stroke"),
        (r"radius:\s*Math\.max\(0,\s*dockRing\.radius\s*-\s*tokens\.stroke\)",
         "内面圆角没有跟着外层减 stroke：两个弧不同心，角上会粗细不匀"),
    ):
        if not re.search(pattern, queue):
            failures.append(f"Q3 {why}")

    # Q3b 缝只决定面板离窗缘多远（T-95）：弧的大小由窗口圆角决定，不再与缝配对。
    # 两处各自取值仍会让「画面右缘与面板左缘错开、接缝上重新出现竖槽」，所以缝仍要同源。
    # T-108 起 QueuePanel 的缝收进 dockInset，取值的那一句在 dockInset 定义里。
    seam = re.search(r"property int dockInset:[^\n]*tokens\.(\w+)", queue)
    yield_gap = re.search(r'return col \+ \(String\(mode\) === "squeeze" \? 0 : tokens\.(\w+)\)',
                          dock)
    if seam and yield_gap and seam.group(1) != yield_gap.group(1):
        failures.append(
            f"Q3b Dock.chromeReserve 的卡片缝（{yield_gap.group(1)}）与 QueuePanel 的"
            f"（{seam.group(1)}）不一致：画面右缘会与面板左缘错开，接缝上重新出现竖槽")
    # Q9 空态不许有缝（T-108）。
    # 缝里铺的是让位带底色：有画面 = stageVideo(#0b0c10)，没画面 = stageIdle(#eceef2)。
    # 后者与面板面 layerPopover(#ffffff) 只差 18 级，实机读作「描边外面还有一圈白底」
    # （空态 A 右缘逐像素：白 255 → 描边 177 → 缝 236,238,242×8）。
    # 所以 dockInset 必须由 hasFile 决定：没有画面可浮的时候不浮。
    inset = re.search(r"property int dockInset:[^\n]*", queue)
    if not inset:
        failures.append("Q9 没有 dockInset：卡片缝的来源丢了")
    elif "hasFile" not in inset.group(0):
        failures.append("Q9 dockInset 不看 hasFile：空态仍留缝，描边外会露出一圈浅灰白底（T-108）")

    # Q8 卡片档的上下缝必须同源（T-101 / T-108）。
    # 定位用 `y: spaceXS`、高度扣减却写 `height - spaceM * 2`——T-79 把缝从 8 收到 4 时
    # 只改了定位，扣减没跟上，于是 A 上缝 4、下缝 12，用户看到的是「底部间距明显不一样」。
    # 缝只能有一个来源：谁决定离窗缘多远，就由谁同时决定上下各扣多少。
    top_gap = re.search(r"y:\s*queuePanel\.dockInset", queue)
    bottom_gap = re.search(r"usableHeight:\s*Math\.max\(0,\s*height\s*-\s*"
                           r"queuePanel\.dockInset\s*\*\s*2\)", queue)
    if not top_gap:
        failures.append("Q8 卡片档没有顶部缝（dock.y 不走 dockInset）：卡片会贴死窗顶")
    if not bottom_gap:
        failures.append("Q8 usableHeight 没按 dockInset 扣上下缝：面板会压到窗底")

    # Q4 让位带不透明底
    if "dockInsetRight" not in main:
        failures.append("Q4 Main 缺 dockInsetRight：视频内缩与 chrome 让位不是同一个数")
    if not re.search(r"win\.setVideoInsets\(0, 0, root\.dockInsetRight, 0\)", main):
        failures.append("Q4 setVideoInsets 没用 dockInsetRight：卡片模式会露 8px 桌面")
    if 'objectName: "dockBand"' not in main:
        failures.append("Q4 缺 dockBand：卡片边距/列缝会直接露出桌面")
    else:
        band = main.split('objectName: "dockBand"', 1)[1][:600]
        if "stageVideo" not in band or "stageIdle" not in band:
            failures.append("Q4 dockBand 没铺 stage 色：边距区域仍是透明的")

    # Q5 来源可辨（T-28 起队列自由）：来源只标「这份顺序从哪来」，任何来源都可编辑，
    #    所以 4.3.0 的锁定态已从设计里退场。反过来若有人把 locked 门控加回来，剧集序列下
    #    增删排序会点了没反应——所以这一条查的是「来源可见 + 编辑不被门控」。
    if 'objectName: "queueSourceBar"' not in queue:
        failures.append("Q5 队列缺来源条：用户看不出「这串是从哪来的」")
    if "queue.adoptManual()" not in queue:
        failures.append("Q5 队列缺「摘掉来源标记」出口：来源态没有接管路径")
    if "queuePanel.locked" in queue:
        failures.append("Q5 QueuePanel 又在用 locked 门控：T-28 后队列处处可编辑，锁定态应已退场")
    if "queuePanel.fromLibrary" not in queue:
        failures.append("Q5 QueuePanel 没把来源接到界面：来源条永远不亮")
    if "queue.setSource(" not in main:
        failures.append("Q5 Main 起播时没标记来源：来源条不会亮")

    # Q6 偏好层 auto
    if not re.search(r'QString m_panelDock = QStringLiteral\("auto"\)', prefs_h):
        failures.append('Q6 偏好默认值不是 "auto"')
    if 'QLatin1String("auto")' not in prefs_cpp:
        failures.append('Q6 Preferences.cpp 不认 auto：档位只能在两档间来回')

    # Q7 接缝连续（4.3.5）只在贴窗通高列成立：画面与通高列是一条连续表面，交界处不留圆角。
    # 浮起卡片（T-119，4.9.0-beta28）四周有缝、不与窗缘同弧，四角必须完整圆角：
    # 旧实现把 clip 与左移一刀切到两档，卡片左侧永远被裁成直角（用户实机截图复报）。
    if not re.search(r"clip:\s*true", queue):
        failures.append("Q7 队列列没裁切：通高列左两角的圆弧裁不掉，接缝上会露弧")
    if not re.search(r"x:\s*queuePanel\.cardMode\s*\?\s*0\s*:\s*-radius", queue):
        failures.append("Q7 外框左移没按 cardMode 分档：浮起卡片左两角会被裁成直角")
    if not re.search(r"width:\s*dock\.width\s*\+\s*\(queuePanel\.cardMode\s*\?\s*0\s*:\s*radius\)", queue):
        failures.append("Q7 外框宽度没按 cardMode 分档：浮起卡片左缘会短一个 radius")
    # 浮起卡片外框必须从容器左缘开始、通高列仍保留左半弧裁切。
    if not re.search(r"objectName:\s*\"queueDockRing\"[\s\S]{0,260}?"
                     r"x:\s*queuePanel\.cardMode\s*\?\s*0\s*:\s*-radius", queue):
        failures.append("Q7 queueDockRing 的 x 没按 cardMode 区分浮起卡片与通高列")
    # 独立左线退场：四边必须来自外框那一层，不许再单挂一条 1px 竖线补边。
    if re.search(r"width:\s*tokens\.stroke\r?\n\s*height:\s*parent\.height", queue):
        failures.append("Q7 又出现了独立左缘竖线：四边描边来源不统一（T-78 已改为外框环形）")
    if "tokens.borderStrong" not in queue:
        failures.append("Q7 描边没跟控制条同色（borderStrong）：四边深浅不一")
    layout_a = read(ROOT / "qml" / "layouts" / "LayoutA" / "LayoutA.qml")
    metrics = read(ROOT / "qml" / "components" / "LayoutMetrics.js")
    # 4.4.0：算式搬进 LayoutMetrics.js，判据跟着搬——右缝仍然是「让位带宽 + spaceM」，
    # 但现在只在一个函数里算，布局只读派生值。
    if not re.search(r"function chromeRightGap\(tokens, reserve, squeezing\)\s*\{\s*"
                     r"return squeezing \? reserve \+ tokens\.spaceM", metrics):
        failures.append("Q7 右缝公式不在 LayoutMetrics.chromeRightGap：让位后控制条会贴死队列列")
    if not re.search(r"property real barRightReserve:\s*Metrics\.chromeRightGap\(", layout_a):
        failures.append("Q7 A 的 chrome 右缝没有走 LayoutMetrics：又会在布局里各算一份")
    # 4.9.0-beta20（T-109）反转：控制条是浮在画面上的卡，右端也走 barRightReserve
    # （让位时 = 让位带 + spaceM，与左缝同值）。贴死会让卡片右缘粘在队列列上。
    if layout_a.count("rightMargin: layoutA.barRightReserve") < 2:
        failures.append("Q7 A 的顶栏与控制条都要走 barRightReserve：少一处就会贴死窗缘/队列列")
    if "barRightFlush" in layout_a:
        failures.append("Q7 A 又用回了 barRightFlush（T-109 已退役）")
    # 窗角口径（4.9.0-beta8 / T-84 重写）：**DWM 优先、Region 兜底**。
    #
    # 这条闸在 beta2～beta7 是反着写的——它要求 SurfaceShape 必须自己 CreateRoundRectRgn、
    # 必须关 DWM 圆角，理由当时成立：WS_POPUP 裸窗上 DWM「接受设置但不画弧」。
    # T-84 用同一个窗口做了 A/B：Region 态 46 色、边界 0→9 硬跳；清 Region 交给 DWM 后
    # 227 色、边界 1→3→4→6→8 渐层。前提变了（主窗与设置窗都带 WS_THICKFRAME 并接管
    # WM_NCCALCSIZE），所以闸也跟着改方向：**不许再拿二值 Region 画圆角**，但 T-78 的
    # 「读回说圆、屏上是直角」必须继续防——防在「DWM 返回值必须被当真」和「取证必须报机制」上。
    wc = read(ROOT / "src" / "window" / "WindowController.cpp")
    shape = read(ROOT / "src" / "window" / "SurfaceShape.h")
    if "applySurfaceShape" not in wc:
        failures.append("Q7 主窗没把形状交给 SurfaceShape：窗角口径又散回各个窗口")
    if re.search(r"squareRight|videoSquareRight", wc):
        failures.append("Q7 WindowController 又出现了 squareRight：开右面板时窗口右侧会变直角（T-75 已废）")
    if not re.search(r"SurfaceShape\{\s*logical\s*\}", wc):
        failures.append("Q7 主窗的形状声明不是「四角同值」：窗角会一边圆一边直")
    if re.search(r"CombineRgn\s*\(", shape):
        failures.append("Q7 SurfaceShape 又出现了 CombineRgn 拼法：两套掩码会留 1px 缝")
    if not re.search(r"(?s)if\s*\(\s*applySystemChrome\(handle,\s*shape\.cornerLogical\)\s*\)\s*\{"
                     r"[^}]*SetWindowRgn\(hwnd,\s*nullptr,\s*TRUE\)", shape):
        failures.append("Q7 圆角没走「DWM 接管 + 立刻清残留 Region」："
                        "两套掩码会留 1px 缝，或者又退回没有抗锯齿的 Region 弧")
    if not re.search(r"CreateRoundRectRgn\s*\(", shape):
        failures.append("Q7 兜底 Region 被删了：Win10 与无框样式窗上窗角会静默变直角")
    if not re.search(r"applySystemChrome\(handle,\s*0\)", shape):
        failures.append("Q7 没在兜底前关 DWM 圆角：DWM 与 Region 同时生效会在角内侧留 1px 透明缝")
    if "dwmCornerNote" not in shape:
        failures.append("Q7 形状取证没报 DWM 偏好：又只能靠「Set 成功了」自证圆角（T-78 的坑）")

    # Q10 队列开合让位动画（T-123）
    if not re.search(r"function chromeReserve\(tokens, winWidth, compact, overlayName, mode, reveal\)", dock):
        failures.append("Q10 Dock.chromeReserve 不吃 reveal 进度：让位无法随面板连续开合")
    elif "return queueFullReserve(tokens, winWidth, compact, mode) * progress" not in dock:
        failures.append("Q10 chromeReserve 没按进度缩放满开让位带宽")
    if not re.search(r"function queueSlideOffset\(tokens, winWidth, compact, mode, reveal\)", dock):
        failures.append("Q10 缺 Dock.queueSlideOffset：面板平移与让位各算一份会重叠")
    if "uiState.dockReveal = queueLoader.effectiveReveal" not in main:
        failures.append("Q10 Main 没把 queueLoader.effectiveReveal 写进 uiState.dockReveal：让位与面板不同源")
    if "Dock.queueSlideOffset(tokens, root.width, root.compactUi, root.queueMode" not in main:
        failures.append("Q10 队列面板平移没走 Dock.queueSlideOffset：收起时又会原地淡出压住控制条")
    if "(1 - queueLoader.reveal) * 14" in main:
        failures.append("Q10 队列面板又回到只挪 14px 的淡入：让位与面板跨不过过渡帧")
    if not re.search(r"property real dockInsetRight:\s*Metrics\.videoInsetRight\([^)]*root\.dockReveal",
                     main, re.S):
        failures.append("Q10 视频内缩没跟随 root.dockReveal：画面与面板开合不同步")
    layout_c = read(ROOT / "qml" / "layouts" / "LayoutC" / "LayoutC.qml")
    if "uiState.dockReveal" not in layout_a or "uiState.dockReveal" not in layout_c:
        failures.append("Q10 A/C 布局没有读 uiState.dockReveal：顶栏/控制条/胶囊仍会瞬移")
    if not re.search(r"property real dockReserve:\s*Dock\.chromeReserve\([^)]*layoutA\.dockReveal",
                     layout_a, re.S):
        failures.append("Q10 LayoutA.dockReserve 没吃 dockReveal：控制条与面板不同步")
    if not re.search(r"property real columnReserve:\s*Metrics\.yieldWidth\([^)]*layoutC\.dockReveal",
                     layout_c, re.S):
        failures.append("Q10 LayoutC.columnReserve 没吃 dockReveal：C 胶囊与面板不同步")

    if failures:
        print(f"播放队列形态判据未通过 {len(failures)} 条：")
        for item in failures:
            print("  " + item)
        return 1
    print("播放队列形态判据通过：两档都成列 / 宽度同源 / 材料只在卡片与通高列之间分叉 / "
          "让位带有不透明底 / 来源可辨且不被门控 / 偏好认 auto")
    return 0


if __name__ == "__main__":
    sys.exit(main())