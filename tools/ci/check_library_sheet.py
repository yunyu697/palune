#!/usr/bin/env python3
"""媒体库形态门禁（4.3.0）。

判据来源：4.3.0 把「媒体库 = 右侧列」这个决定推翻——媒体库是「从一大堆里找」，
要的是大面积；播放列表是「已确定的内容」，才用窄列。三皮肤统一成**覆盖式大面板**，
皮肤身份只留在材料与边缘上（A 直角通高、B 圆角浮起、C 抽屉 + 浮岛）。

这张门禁钉「形态」与「让位」，不钉皮肤几何：
D1 媒体库不成列：不许出现 railColumnWidth / 旧令牌 libraryRailW；
D2 宽度 = 9/10 窗宽（coverWidth 用 parent.width * 0.9）；
D3 三皮肤都贴死窗缘、吃满窗高（height == parent.height，不许再有任何外缘间隙）；
D4 面板打开时 chrome 让位：A 与 B 的顶栏/底栏都要排除媒体库；
D5 让位判定只服务队列：squeezePanel 无 library 分支，panelColumn 对 library 返回 0；
D6 海报格比例跟数据类型走：tileHeight 不许写死 2:3，必须走 tileAspect；
D7 C 的控制条胶囊在媒体库打开时隐藏（面板底不留没有内容的空带）；
D8 媒体库不做皮肤差异化（皮肤只在设置里切换，形态几何三皮肤同值）；
D9 滚轮语义只有一个写者（WheelAction.js，画面与媒体库露出区共用）。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LIB = ROOT / "qml" / "LibraryPanel.qml"
LAYOUT_A = ROOT / "qml" / "layouts" / "LayoutA" / "LayoutA.qml"
LAYOUT_B = ROOT / "qml" / "layouts" / "LayoutB" / "LayoutB.qml"
LAYOUT_C = ROOT / "qml" / "layouts" / "LayoutC" / "LayoutC.qml"
MAIN = ROOT / "qml" / "Main.qml"
DOCK = ROOT / "qml" / "components" / "Dock.js"
TOKENS = ROOT / "qml" / "tokens" / "Tokens.qml"

failures: list[str] = []


def read(path: Path) -> str:
    if not path.exists():
        failures.append(f"D0 缺文件：{path.relative_to(ROOT)}")
        return ""
    return path.read_text(encoding="utf-8")


def main() -> int:
    lib = read(LIB)
    layout_a = read(LAYOUT_A)
    layout_b = read(LAYOUT_B)
    dock = read(DOCK)
    tokens = read(TOKENS)

    # D1 媒体库不成列
    for bad, why in (
        ("railColumnWidth", "LibraryPanel 仍按列宽算媒体库宽度"),
        ("libraryRailW", "仍在读已退休的 tokens.libraryRailW"),
    ):
        if bad in lib:
            failures.append(f"D1 LibraryPanel 出现 `{bad}`：{why}")
    if "libraryRailW" in tokens:
        failures.append("D1 Tokens 里仍有 libraryRailW：媒体库已不成列，这个令牌没有消费者")
    if not re.search(r"readonly property int coverWidth:", lib):
        failures.append("D1 LibraryPanel 缺 coverWidth（媒体库是三皮肤统一的覆盖式面板）")

    # D2 9/10 宽
    if not re.search(r"coverWidth:\s*Math\.round\(parent\.width\s*\*\s*0\.9\)", lib):
        failures.append("D2 coverWidth 不是 9/10 窗宽（要求 Math.round(parent.width * 0.9)）")

    # D3 三皮肤贴死窗缘、吃满窗高：外缘间隙一律不许有（B 也不再浮起一道窗缘）
    if "coverMargin" in lib:
        failures.append("D3 LibraryPanel 仍有 coverMargin：媒体库面板必须贴死窗缘，不许留外缘间隙")
    if not re.search(r"height:\s*parent\.height\b", lib):
        failures.append("D3 面板高度不是 parent.height：覆盖式面板必须吃满窗高")
    if re.search(r"y:\s*libraryPanel\.", lib):
        failures.append("D3 面板 y 仍按库内属性偏移：应贴死窗缘（y: 0）")

    # D4 面板打开时 chrome 让位：A 与 B 的顶栏/底栏都要排除媒体库
    for name, text, flag in (("LayoutA", layout_a, "!layoutA.librarySheetOpen"),
                             ("LayoutB", layout_b, "!layoutB.libraryCover")):
        # 已经用 overlayAny 做过整体让位的行（检查器列等）不必再单独带媒体库旗标。
        # 4.9.0 T-106：可见条件从单一 chromeReveal 拆成按带的 chromeTopReveal /
        # chromeBottomReveal，三条都算「chrome 可见行」——只认旧名会让这条判据空转通过。
        rows = [line for line in text.splitlines()
                if re.search(r"visible: .*uiState\.chrome(?:Top|Bottom)?Reveal", line)
                and "overlayAny" not in line]
        if len(rows) < 2:
            failures.append(f"D4 {name} 的 chrome 可见行没找全（应至少 2 条：顶栏与底栏）")
        for line in rows:
            if flag not in line:
                failures.append(f"D4 {name} 有 chrome 可见行没有排除媒体库覆盖面板")

    # D5 让位只服务队列
    squeeze = re.search(r"function squeezePanel\([^)]*\)\s*\{(?P<body>.*?)\n\}", dock, re.S)
    if squeeze is None:
        failures.append("D5 找不到 squeezePanel")
    elif "library" in squeeze.group("body"):
        failures.append("D5 squeezePanel 仍有 library 分支：媒体库不该再成列")
    if not re.search(r'if \(overlayName === "library"\)\s*\n\s*return 0', dock):
        failures.append('D5 panelColumn 对 "library" 没有返回 0：chrome 会为不存在的列让位')

    # D6 海报格比例
    if re.search(r"tileHeight:\s*Math\.round\(tileWidth \* 3 / 2\)", lib):
        failures.append("D6 tileHeight 仍写死 2:3：本地 16:9 缩略图会上下留灰底")
    if not re.search(r"tileAspect:", lib):
        failures.append("D6 缺 tileAspect（封面比例应跟数据类型走）")

    # D7 C 的控制条胶囊在媒体库打开时隐藏，且面板底不再为它收底
    layout_c = read(LAYOUT_C)
    capsule_rows = [line for line in layout_c.splitlines()
                    if re.search(r"visible: layoutC\.hasFile", line)]
    if not capsule_rows:
        failures.append("D7 LayoutC 找不到胶囊可见行")
    for line in capsule_rows:
        if "drawerCovering" not in line:
            failures.append("D7 C 的胶囊没有在媒体库打开时隐藏：面板底会留一条没有内容的空带")
    if "capsuleReserve" in lib:
        failures.append("D7 LibraryPanel 仍在为胶囊收底（capsuleReserve）：胶囊已不再与面板共存")

    # D8 媒体库不做皮肤差异化：皮肤只在设置里切换，为「在媒体库上认皮肤」牺牲面积不划算。
    #    形态几何三皮肤同值（贴死窗缘 + 直角 + 无描边），只允许「压暗层 / 左缘竖线」按皮肤分。
    if re.search(r"radius:\s*libraryPanel\.", lib):
        failures.append("D8 面板半径按皮肤分叉：媒体库不做皮肤差异化（半径恒 0）")
    if re.search(r"border\.width:\s*libraryPanel\.", lib):
        failures.append("D8 面板描边按皮肤分叉：媒体库不做皮肤差异化（无描边）")

    # D9 滚轮语义只有一个写者：画面与媒体库露出区都调 WheelAction.js
    wheel = read(ROOT / "qml" / "components" / "WheelAction.js")
    if "function apply" not in wheel:
        failures.append("D9 WheelAction.js 缺 apply()")
    for name, text in (("Main", read(MAIN)), ("LibraryPanel", lib)):
        if "WheelAction.apply(" not in text:
            failures.append(f"D9 {name} 没有走 WheelAction.apply：滚轮语义会分叉")
    main_text = read(MAIN)
    if "angleDelta" in main_text:
        failures.append("D9 Main.qml 仍在本地算滚轮增量：语义应只留在 WheelAction.js")

    if failures:
        print(f"媒体库形态判据未通过 {len(failures)} 条：")
        for item in failures:
            print("  " + item)
        return 1
    print("媒体库形态判据通过：三皮肤覆盖式 9:10 宽 / 吃满窗高 / A·B 打开时 chrome 让位 / "
          "不成列 / 封面比例跟数据走 / C 胶囊随面板隐藏")
    return 0


if __name__ == "__main__":
    sys.exit(main())