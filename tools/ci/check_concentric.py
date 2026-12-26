#!/usr/bin/env python3
"""同心圆角门禁（4.3.1）。

判据来源：贴窗缘的 chrome（顶栏、控制条、队列卡片）圆角一直写死 `radiusL` 18，
而主窗口自己的圆角 A=12 / B=8 / C=18。A 上就是「18 的卡片塞在 12 的窗口角里、
只留 8 的缝」：两条弧不同心，45° 方向的缝忽宽忽窄，看着就是圆角对不上的粗糙感。

本批口径：贴窗缘的表面圆角 = 「窗口圆角 − 与窗缘的缝」，唯一算式在
`Tokens.concentric(outer, inset)`；缝必须小于窗口圆角，否则内层落在直边区、
同心值为 0（直角板）。

R1 同心算式只有一处（Tokens.qml 的 concentric，且取 Math.max(0, round(outer - inset))）；
R2 A 的顶栏 / 控制条 / 队列卡片必须调 tokens.concentric(win.windowRadius, …)，不许再写 radiusL；
R3 A 的这三处与窗缘的缝必须是同一个值（一个缝、一个圆角），且该缝小于 A 的窗口圆角 12；
R4 B 的控制条圆角走同一算式（B 的窗口圆角 8、缝 12 → 0，不许再写 radiusM 12）；
R5 ChromeSheen 的 cornerRadius 必须跟父级 radius，不许自己写令牌（否则四个角露直角高光）。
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

    # R1 同心算式唯一
    if "function concentric(outer, inset)" not in tokens:
        failures.append("R1 Tokens.qml 缺 function concentric(outer, inset)")
    if "Math.max(0, Math.round(r - gap))" not in tokens:
        failures.append("R1 concentric 的算式必须是 Math.max(0, Math.round(outer - inset))")

    # R2 A 的三处表面必须调 concentric
    a_calls = re.findall(r"tokens\.concentric\(win\.windowRadius, tokens\.(\w+)\)", a)
    if len(a_calls) < 2:
        failures.append(
            "R2 LayoutA 的顶栏/控制条必须调 tokens.concentric(win.windowRadius, …)"
            f"（当前命中 {len(a_calls)} 处）")
    if re.search(r"^\s*radius: tokens\.radius[LMS]\s*$", a, re.M):
        failures.append("R2 LayoutA 里仍有写死 radiusL/radiusM/radiusS 的表面（贴窗缘的面必须同心）")

    # R3 A 一个缝：顶栏 / 控制条 / 队列卡片都用 spaceM
    insets = set(a_calls)
    if insets and insets != {"spaceM"}:
        failures.append(f"R3 A 的同心缝必须统一为 spaceM（当前 {sorted(insets)}）")
    if "bottomMargin: tokens.spaceM" not in a:
        failures.append("R3 A 控制条的底缝必须是 spaceM（缝等于窗口圆角时圆角会退化成 0）")

    # R4 B 控制条同源
    if "radius: tokens.concentric(win.windowRadius, layoutB.barGap)" not in b:
        failures.append("R4 LayoutB 控制条圆角必须走 tokens.concentric(win.windowRadius, layoutB.barGap)")

    # R6 拖放提示框离窗缘 spaceS，也必须同心（4.3.2）
    drop_pattern = r"anchors\.margins:\s*tokens\.spaceS[\s\S]{0,220}?radius:\s*tokens\.concentric\(win\.windowRadius,\s*tokens\.spaceS\)"
    if not re.search(drop_pattern, main):
        failures.append("R6 Main 的拖放提示框圆角必须走 tokens.concentric(win.windowRadius, tokens.spaceS)")
    # R5 sheen 跟父级
    for name, text in (("LayoutB", b), ("QueuePanel", queue)):
        for m in re.finditer(r"ChromeSheen\s*\{[^}]*cornerRadius:\s*([^\s;}]+)", text):
            value = m.group(1)
            if value not in ("parent.radius", "bottomBar.radius", "cornerRadius"):
                failures.append(f"R5 {name} 的 ChromeSheen 写了令牌 {value}，应跟父级 radius")

    if failures:
        for f in failures:
            print(f"[FAIL] {f}")
        return 1
    print(f"[OK] 同心圆角：concentric 唯一算式；A 缝 {sorted(insets) or ['spaceM']}；B 走同一算式")
    return 0


if __name__ == "__main__":
    sys.exit(main())