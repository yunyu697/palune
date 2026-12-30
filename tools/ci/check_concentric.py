#!/usr/bin/env python3
"""贴窗缘表面的圆角门禁（4.3.1 起，4.9.0-beta10 T-95 改口径）。

判据来源：贴窗缘的 chrome（顶栏、控制条、右侧面板）圆角曾经写死 radiusL 18，
比窗口自己的圆角还圆，四条弧不同心，看着就是「圆角对不上的粗糙感」。

4.3.1 的口径是「窗口圆角 − 与窗缘的缝」（Tokens.concentric）。它在缝小于圆角时成立，
但 T-84 把外框弧交回 DWM 之后窗口圆角只剩 8/4，而 A 的窗缘缝就是 8、B 的缝是 12：

    8 − 8 = 0（A 顶栏/控制条）  4 − 12 → 夹成 0（B 控制条）

于是控制条与右侧面板在实机上变成直角板。这不是新缺陷，是旧算式在参数一变就塌：
减法只在缝 < 圆角时给出能看见的弧，缝一旦 ≥ 圆角就退化成 0，而 0 在屏幕上读作「没做圆角」。

T-95 口径（现行）：贴窗缘的表面，圆角取**窗口圆角本身**，缝只决定它离窗缘多远。
半径等于窗口圆角不会往外鼓——内层弧始终落在窗口弧内侧，45° 方向只是缝变窄。
只有浮在画面上的卡片/提示框（四周都是缝、不与窗缘同弧）才继续做减法。

R1 同心算式只有一处（Tokens.qml 的 concentric）；
R2 A 的顶栏 / 控制条圆角必须是 win.windowRadius，且不得再调 concentric（减法会塌成 0）；
R3 A 的这三处与窗缘的缝必须是同一个值（一个缝），缝不参与弧的大小；
R4 B 的控制条圆角也是 win.windowRadius，不再走减法；
R5 ChromeSheen 的 cornerRadius 必须跟父级 radius，不许自己写令牌；
R6 Main 的拖放提示框是浮在画面上的卡片（缝 spaceS），继续走 concentric；
R8 媒体库覆盖面板贴窗的三边（上/右/下），只给右上、右下两个角取 win.windowRadius，
   左缘是压在画面上的直缝，两个左角必须是直角（不许整块写 radius: 令牌）。
R9 贴窗通条（A/B 的控制条）缝归零后不许留四周描边，必须有内侧上缘 1px 分界线；
R10 窗顶内距三皮肤同一条线：顶部 chrome 内容的顶边一律取 tokens.chromeTopInset，
   不许再「在条高里居中」算出来（A 84 居中 = 34、B 36 居中 = 2，同一个窗顶两个读数）。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOKENS = ROOT / "qml" / "tokens" / "Tokens.qml"
LAYOUT_A = ROOT / "qml" / "layouts" / "LayoutA" / "LayoutA.qml"
LAYOUT_B = ROOT / "qml" / "layouts" / "LayoutB" / "LayoutB.qml"
QUEUE = ROOT / "qml" / "QueuePanel.qml"
MAIN = ROOT / "qml" / "Main.qml"
LIBRARY = ROOT / "qml" / "LibraryPanel.qml"

failures: list[str] = []


def read(path: Path) -> str:
    if not path.exists():
        failures.append(f"R0 缺文件：{path.relative_to(ROOT)}")
        return ""
    return path.read_text(encoding="utf-8")


def main() -> int:
    tokens = read(TOKENS)
    a = read(LAYOUT_A)
    b = read(LAYOUT_B)
    queue = read(QUEUE)
    main = read(MAIN)

    # R1 同心算式唯一（浮起卡片仍在用）
    if "function concentric(outer, inset)" not in tokens:
        failures.append("R1 Tokens.qml 缺 function concentric(outer, inset)")
    if "Math.max(0, Math.round(r - gap))" not in tokens:
        failures.append("R1 concentric 的算式必须是 Math.max(0, Math.round(outer - inset))")

    # R2 A 的顶栏 / 控制条：圆角 = 窗口圆角本身
    a_surface = len(re.findall(r"^\s*radius:\s*win\.windowRadius\s*$", a, re.M))
    if a_surface < 2:
        failures.append(
            "R2 LayoutA 的顶栏/控制条圆角必须是 win.windowRadius"
            f"（当前命中 {a_surface} 处）")
    if re.search(r"radius:\s*tokens\.concentric\(win\.windowRadius", a):
        failures.append(
            "R2 LayoutA 的贴窗面又用回了 concentric：窗口圆角 8 减窗缘缝 8 = 0，直角板会回来")
    if re.search(r"^\s*radius: tokens\.radius[LMS]\s*$", a, re.M):
        failures.append("R2 LayoutA 里仍有写死 radiusL/radiusM/radiusS 的表面（贴窗缘的面必须跟窗口圆角）")

    # R3 控制条四周留 spaceM 缝（4.9.0-beta20 / T-109 反转）。
    #
    # beta10～beta12 这条要求「底缝 = spaceM」，beta13（T-99）反成「三边贴死」，
    # 理由是「窗口底部一条黑线」。两次都只盯着底边这一条缝。真正的成因是**只有底边有缝**：
    # 缝横贯整窗、两端接到窗角，加上浅色底板截在它上面，就成了给窗口描的一条边。
    # 四周都留缝时，它是卡片四周的一圈底——读法完全不同；而且 T-74 单窗管线之后，
    # 缝里露出的是画面本身（VideoHost 铺满整窗），不是窗口清屏色。
    bottom_a = a.find("id: bottomBar")
    seg = a[bottom_a:bottom_a + 3600] if bottom_a >= 0 else a
    for margin, hint in (("bottomMargin", "底边"), ("leftMargin", "左边")):
        if not re.search(rf"{margin}:\s*tokens\.spaceM\b", seg):
            failures.append(f"R3 A 控制条的{hint}没有留 spaceM 缝：卡片会贴死窗缘")
    if not re.search(r"rightMargin:\s*layoutA\.barRightReserve", seg):
        failures.append("R3 A 控制条的右端没有走 barRightReserve：右缝与左缝不同值")
    if "barRightFlush" in seg:
        failures.append("R3 A 控制条又用回了 barRightFlush（T-109 已退役：贴死会让卡片粘住窗缘）")

    # R4 B 控制条同源
    if not re.search(r"id:\s*controlBar[\s\S]{0,1600}?radius:\s*win\.windowRadius", b):
        failures.append("R4 LayoutB 控制条的圆角必须是 win.windowRadius（不再走减法）")
    if re.search(r"radius:\s*tokens\.concentric\(win\.windowRadius,\s*layoutB\.barGap\)", b):
        failures.append("R4 LayoutB 控制条的同心减法必须删掉：4 − 12 会被夹成 0")
    # 4.9.0-beta20（T-109）：B 也浮起，四周缝 = spaceM，右端 = 列宽 + spaceM。
    cb = b.find("id: controlBar")
    cseg = b[cb:cb + 3600] if cb >= 0 else b
    for margin, hint in (("bottomMargin", "底边"), ("leftMargin", "左边")):
        if not re.search(rf"{margin}:\s*tokens\.spaceM\b", cseg):
            failures.append(f"R4 B 控制条的{hint}没有留 spaceM 缝：卡片会贴死窗缘")
    if not re.search(r"rightMargin:\s*layoutB\.columnW\s*\+\s*tokens\.spaceM", cseg):
        failures.append("R4 B 控制条的右端没有 = 列宽 + spaceM：让位时卡片会粘住队列列")

    # R9 浮卡必须自带 1px 描边（4.9.0-beta20 / T-109 反转）。
    # 贴死窗缘时描边的三边压在外框上，会被读成「给窗口描轮廓」（T-99 因此删掉描边，
    # 改用条内侧上缘那条 hairline 分界）。离开窗缘之后描边是卡片自己的边界，必须有；
    # hairline 反而会与描边叠成双线。
    for label, seg_text, hair in (("A 控制条", seg, "chromeBottomAHairline"),
                                  ("B 控制条", cseg, "chromeBottomBHairline")):
        if not re.search(r"border\.width:\s*tokens\.stroke", seg_text):
            failures.append(f"R9 {label}浮起后没有 1px 描边：卡片边界不成立")
        if hair in seg_text:
            failures.append(f"R9 {label}还留着 {hair}：浮卡靠描边表达边界，hairline 会画出双线")

    # R10 窗顶内距三皮肤同一条线（4.9.0-beta14 / T-100）。
    # 四种情况曾经有四个读数：A 有画面 34（84 高的条里居中）、A 空态 16、B 2（36 高的条里居中）、
    # C 16。切皮肤、开关媒体库，同一枚按钮就上下跳十来个像素。窗口的顶是一条边，只有一个值。
    tokens_qml = read(ROOT / "qml" / "tokens" / "Tokens.qml")
    if not re.search(r"property int chromeTopInset:\s*\d+", tokens_qml):
        failures.append("R10 Tokens 里没有 chromeTopInset：窗顶内距会退回各皮肤自己凑")
    c_layout = read(ROOT / "qml" / "layouts" / "LayoutC" / "LayoutC.qml")
    for label, text, need in (("A（顶栏三键 + 空态三键）", a, 2),
                              ("B（顶栏内容 + 窗控层）", b, 2),
                              ("C（窗控三键）", c_layout, 1)):
        hits = len(re.findall(r"topMargin:\s*tokens\.chromeTopInset", text))
        if hits < need:
            failures.append(f"R10 {label}的顶边没走 chromeTopInset（命中 {hits} 处，需 ≥{need}）")
    if re.search(r"topMargin:\s*Math\.round\(\(layoutB\.topBarHeight", b):
        failures.append("R10 B 的三键又按「顶栏居中」算顶距：顶栏高度一变它就漂")

    # R7 右侧面板：贴窗缘，圆角同样取窗口圆角本身
    if re.search(r"id:\s*dockRing[\s\S]{0,900}?radius:\s*tokens\.concentric", queue):
        failures.append("R7 QueuePanel 的外框圆角又用回了同心减法：卡片档 8 − 4 = 4，屏上读作直角")

    # R6 拖放提示框离窗缘 spaceS，是浮在画面上的卡片，继续同心
    drop_pattern = r"anchors\.margins:\s*tokens\.spaceS[\s\S]{0,220}?radius:\s*tokens\.concentric\(win\.windowRadius,\s*tokens\.spaceS\)"
    if not re.search(drop_pattern, main):
        failures.append("R6 Main 的拖放提示框圆角必须走 tokens.concentric(win.windowRadius, tokens.spaceS)")

    # R5 sheen 跟父级
    for name, text in (("LayoutB", b), ("QueuePanel", queue)):
        for m in re.finditer(r"ChromeSheen\s*\{[^}]*cornerRadius:\s*([^\s;}]+)", text):
            value = m.group(1)
            if value not in ("parent.radius", "bottomBar.radius", "cornerRadius"):
                failures.append(f"R5 {name} 的 ChromeSheen 写了令牌 {value}，应跟父级 radius")

    # R8 媒体库覆盖面板：只给贴窗的两个右角取窗口圆角，左缘保持直角
    lib = read(LIBRARY)
    card = re.search(r"id:\s*card\b[\s\S]{0,1200}?bottomRightRadius:[^\n]*", lib)
    if not card:
        failures.append("R8 LibraryPanel 找不到媒体库面板卡（id: card）的圆角段")
    else:
        block = card.group(0)
        for side in ("topRightRadius", "bottomRightRadius"):
            if not re.search(rf"{side}:\s*win\.windowRadius", block):
                failures.append(f"R8 媒体库面板的 {side} 必须是 win.windowRadius（贴窗角取窗口圆角本身）")
        if re.search(r"^\s*radius:\s*(?!0\s*$)\S", block, re.M):
            failures.append("R8 媒体库面板不许整块写 radius：左缘是压在画面上的直缝，两个左角必须保持直角")
        if re.search(rf"(topLeftRadius|bottomLeftRadius):\s*(?!0\s*$)", block, re.M):
            failures.append("R8 媒体库面板的左角必须是直角（左缘与画面之间是直缝，没有窗缘可对）")

    if failures:
        for f in failures:
            print(f"[FAIL] {f}")
        return 1
    print("[OK] 贴窗面圆角：A 顶栏/控制条与 B 控制条、右侧面板都取窗口圆角本身；浮起卡片仍走 concentric")
    return 0


if __name__ == "__main__":
    sys.exit(main())
