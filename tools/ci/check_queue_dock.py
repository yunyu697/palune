#!/usr/bin/env python3
"""播放队列形态门禁（4.3.0）。

判据来源：队列面板在 4.3.0 之前有两套写法——「悬浮」时压在控制条上，「挤压」时才成列。
悬浮态在实机上表现为两块不透明底并排（控制条底 + 面板底），接缝处就是两种底色；
卡片四周的外边距又落在覆盖窗的透明像素上，所以「面板边距露出桌面」这个老毛病一直没断。

本批口径：**两档都让位**，档位只决定材料。
Q1 形态判定只有一处（Dock.queueMode / squeezePanel），且两档都返回队列列；
Q2 队列宽度只用 Dock.columnWidth（不许再自己夹窗口比，三处数字必须同源）；
Q3 卡片 = 四周 spaceM + radiusL；通高列 = 0 边距 + 直角（材料分叉只允许在这一处）；
Q4 让位带必须有底色：Main 里 dockInsetRight 驱动 setVideoInsets，且 dockBand 铺 stage 色；
Q5 来源可辨（T-28 起队列自由）：来源条 + 摘标记出口必须都在，且不得再用 locked 门控
   隐藏增删排序；
Q6 偏好层认 auto（默认 auto，写坏回 auto）；
Q7 接缝连续：卡片左两角与视频窗让位态右两角都必须是直角，且 A 的 chrome 右缝 = 左缝。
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
    for layout in ("A", "B", "C"):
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
        (r"anchors\.rightMargin:\s*queuePanel\.cardMode\s*\?\s*tokens\.spaceM\s*:\s*0",
         "卡片没有右侧 spaceM 外边距"),
        # 4.3.1 起卡片圆角必须走同心算式（贴窗缘的面不许写死 radiusL），通高列仍是直角
        (r"radius:\s*queuePanel\.cardMode\s*\?\s*tokens\.concentric\(win\.windowRadius,\s*tokens\.spaceM\)\s*:\s*0",
         "卡片圆角没有走 tokens.concentric / 通高列不是直角"),
        (r"border\.width:\s*queuePanel\.cardMode\s*\?\s*tokens\.stroke\s*:\s*0",
         "描边没有按材料分叉（卡片有、通高列无）"),
    ):
        if not re.search(pattern, queue):
            failures.append(f"Q3 {why}")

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

    # Q7 接缝连续（4.3.5）：画面与队列列是一条连续表面，交界处不许留圆角。
    # 两道账要一起对：卡片自己左两角必须是直角，视频窗让位态右两角必须是直角；
    # 只改一边仍会在接缝上下各露出一个桌面缺口（缺口是窗口外的桌面，不是面板漏色）。
    if not re.search(r"clip:\s*queuePanel\.cardMode", queue):
        failures.append("Q7 卡片没按 cardMode 裁切：左两角的圆弧裁不掉")
    if not re.search(r"x:\s*queuePanel\.cardMode\s*\?\s*-radius\s*:\s*0", queue):
        failures.append("Q7 卡面没有左移一个 radius：左两角仍是圆的")
    if not re.search(r"width:\s*dock\.width\s*\+\s*\(queuePanel\.cardMode\s*\?\s*radius\s*:\s*0\)",
                     queue):
        failures.append("Q7 卡面没有补回左移的宽度：卡片左缘会短一个 radius")
    # T-76：左缘那条线必须两档都画。被 cardMode 门控 = 卡片档描边缺一条边（A 皮肤上最明显）。
    if re.search(r"visible:\s*!queuePanel\.cardMode", queue):
        failures.append("Q7 左缘描边又被 cardMode 门控了：卡片档会只剩上/右/下三条边")
    if "tokens.borderStrong" not in queue:
        failures.append("Q7 左缘描边没跟卡面同色（borderStrong）：四边深浅不一")
    layout_a = read(ROOT / "qml" / "layouts" / "LayoutA" / "LayoutA.qml")
    metrics = read(ROOT / "qml" / "components" / "LayoutMetrics.js")
    # 4.4.0：算式搬进 LayoutMetrics.js，判据跟着搬——右缝仍然是「让位带宽 + spaceM」，
    # 但现在只在一个函数里算，布局只读派生值。
    if not re.search(r"function chromeRightGap\(tokens, reserve, squeezing\)\s*\{\s*"
                     r"return squeezing \? reserve \+ tokens\.spaceM", metrics):
        failures.append("Q7 右缝公式不在 LayoutMetrics.chromeRightGap：让位后控制条会贴死队列列")
    if not re.search(r"property real barRightReserve:\s*Metrics\.chromeRightGap\(", layout_a):
        failures.append("Q7 A 的 chrome 右缝没有走 LayoutMetrics：又会在布局里各算一份")
    if layout_a.count("rightMargin: layoutA.barRightReserve") < 2:
        failures.append("Q7 A 的顶栏与控制条没有共用 barRightReserve：两侧缝不一致")
    wc = read(ROOT / "src" / "window" / "WindowController.cpp")
    shape = read(ROOT / "src" / "window" / "SurfaceShape.h")
    # 4.9.0（T-75）：单窗之后「左圆右直」整体退场，判据反过来——窗角只有一种形状口径：
    # 圆角交给 DWM、Region 不再参与（除非将来又出现双表面）。
    # 为什么必须留这条闸：这条正是"开右面板时窗口右侧被压成直角"的复发点，
    # 只删代码不加闸，下次谁再想"接缝别透底"就会把它加回来。
    if "applySurfaceShape" not in wc:
        failures.append("Q7 主窗没把形状交给 SurfaceShape：窗角口径又散回各个窗口")
    if re.search(r"squareRight|videoSquareRight", wc):
        failures.append("Q7 WindowController 又出现了 squareRight：开右面板时窗口右侧会变直角（T-75 已废）")
    if not re.search(r"SurfaceShape\{\s*logical\s*\}", wc):
        failures.append("Q7 主窗的形状声明不是「四角同值」：窗角会一边圆一边直")
    # 只看**调用**不看注释：头文件里要写明"禁止这些符号"，按裸字符串判会把注释判红。
    if re.search(r"CombineRgn\s*\(|CreateRoundRectRgn\s*\(", shape):
        failures.append("Q7 SurfaceShape 又把「左圆右直」的 Region 拼法加回来了：两套掩码同样会留缝")
    if not re.search(r"SetWindowRgn\(hwnd,\s*nullptr,\s*TRUE\)", shape):
        failures.append("Q7 SurfaceShape 上 DWM 前没先清残留 Region：四角会留 1px 透明缝")
    if not re.search(r"applySystemChrome\(handle,\s*shape\.cornerLogical\)", shape):
        failures.append("Q7 SurfaceShape 没把圆角交给 DWM：抗锯齿与 DPI 跟随都会丢")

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