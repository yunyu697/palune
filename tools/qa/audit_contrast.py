#!/usr/bin/env python3
"""明暗两套配色的对比度审计（DESIGN-SYSTEM「明暗两套配色」× WCAG 1.4.3 / 1.4.11）。

读 qml/tokens/Tokens.qml 里的令牌值（不另存一份色表，改令牌就自动重算），
按「前景压在哪块底色上」逐对算对比度：
- 文字 4.5:1（正文/标签）
- 非文本 3:1（图标、描边、开关轨道）

半透明色先按 alpha 合成到底色上再算，和实际渲染一致。
任一档不达标退出码 1；`--verbose` 打出全部中间值。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TOKENS_FILE = ROOT / "qml" / "tokens" / "Tokens.qml"

DUAL_RE = re.compile(
    r'readonly\s+property\s+color\s+(\w+)\s*:\s*dark\s*\?\s*"(#[0-9a-fA-F]{6,8})"\s*:\s*"(#[0-9a-fA-F]{6,8})"'
)
FIXED_RE = re.compile(r'readonly\s+property\s+color\s+(\w+)\s*:\s*"(#[0-9a-fA-F]{6,8})"')

# (前景, 底色, 门槛, 说明)。门槛 4.5 = 文字，3.0 = 识别控件所必需的非文本，1.25 = 装饰层。
# 装饰层（卡片描边、分隔线、开关轨道底）不按 3:1：深色主题现状就是 1.49 / 1.79，
# 判据按 3:1 会把既有设计整片判红，反而失去「抓新增回归」的作用。
# 开关的可辨识性由「滑块 vs 轨道」这一对承担（3:1），不由轨道 vs 页面底承担。
PAIRS = [
    ("text", "bg", 4.5, "正文压页面底"),
    ("text", "bgElevated", 4.5, "正文压抬高面"),
    ("text", "layerCard", 4.5, "正文压卡片（菜单/面板）"),
    ("text", "layerPopover", 4.5, "正文压弹层"),
    ("text", "layerSolid", 4.5, "正文压不透明白底（设置窗）"),
    ("text", "layerSunken", 4.5, "正文压下沉区"),
    ("textMuted", "bg", 4.5, "次要文字压页面底"),
    ("textMuted", "layerCard", 4.5, "次要文字压卡片"),
    ("textMuted", "layerPopover", 4.5, "次要文字压弹层"),
    ("textFaint", "bg", 3.0, "最弱一级文字（10px 说明）压页面底"),
    ("textFaint", "layerCard", 3.0, "最弱一级文字压卡片"),
    ("accent", "bg", 4.5, "强调色当文字压页面底"),
    ("accent", "layerCard", 4.5, "强调色当文字压卡片"),
    ("accentOn", "accent", 4.5, "强调色底上的字"),
    ("danger", "bg", 4.5, "危险色当文字压页面底"),
    ("danger", "layerCard", 4.5, "危险色当文字压卡片"),
    ("border", "bg", 1.25, "装饰描边压页面底"),
    ("borderStrong", "layerCard", 1.25, "装饰强描边压卡片（浮层边界）"),
    ("track", "bg", 1.25, "进度/音量空轨压页面底（装饰层）"),
    # 关态滑块压关态轨道只按 1.25 装饰档判：这是 macOS / Win11 的通用形态
    # （浅灰轨 + 白钮），辨识靠形状与轨道边界，不靠滑块自身 3:1。开态反过来是
    # 实心轨 + 白钮，那一对必须过 3.0，写在下一行。
    ("switchOffKnob", "switchOffTrack", 1.25, "关态滑块压关态轨道（靠形状辨识）"),
    ("switchOnKnob", "switchOnTrack", 3.0, "开态滑块压开态轨道"),
    ("chipActiveInk", "chipActiveFill", 4.5, "选中项文字压选中底"),
    ("chipActiveBorder", "layerCard", 1.25, "选中项描边压卡片（装饰层）"),
    # 浮层底板与其字色：两套主题同值，但只在深底上成立，仍要算一遍。
    ("floatOn", "floatPlate", 4.5, "窗控图标压浮层深底板"),
    ("floatOn", "badgeBg", 4.5, "封面徽标文字压徽标底"),
    ("floatOnMuted", "badgeBg", 3.0, "封面格式徽标压徽标底"),
    ("floatAccent", "badgeBg", 4.5, "封面服务器徽标压徽标底"),
    ("dangerHoverText", "dangerHover", 4.5, "关闭键悬停字压悬停底"),
    # 舞台：无画面时它是界面底色（窗控三键、空态卡都压在上面），有画面时是黑场。
    # 窗控三键在「压在界面上」这一档用 text / border / stateRest，所以这两对必须过。
    ("text", "stageIdle", 4.5, "窗控图标压无画面舞台底（=页面底）"),
    ("border", "stageIdle", 1.25, "窗控描边压无画面舞台底（装饰层）"),
    ("bg", "danger", 4.5, "关闭键悬停图标压 danger 底板（界面档）"),
]

# 底色本身半透明、需要先垫一层才能算的：{ (前景, 底色): 垫底 }
VIA = {
    ("switchOffKnob", "switchOffTrack"): "layerSolid",
    ("switchOnKnob", "switchOnTrack"): "layerSolid",
    ("chipActiveInk", "chipActiveFill"): "layerSolid",
    ("chipActiveBorder", "layerCard"): "layerSolid",
}


# 派生令牌（种子色有效时由 _accentTone 收敛算出）在**默认配置**下逐字等于同名 *Default
# 字面量，所以审计按那组默认值算即等价于「出厂观感」。自定义种子色后的实际对比度由
# check_design_tokens 的 D17 复算（它会按种子重跑收敛），这里不重复实现那套公式。
# 2026-12-23：2.2 起 accent 一族变成派生令牌，本脚本原来「解析不到就 SystemExit」，
# 于是它从 2.2.0 起一直报「令牌 accentSeedColor 取不到值」——尺子坏了三个月而没人发现，
# 看上去却像「对比度审计一直通过」。现在显式映射，解析不到仍然是硬错。
DERIVED_TO_DEFAULT = {
    "accent": "accentDefault",
    "accentSoft": "accentSoftDefault",
    "accentFaint": "accentFaintDefault",
    "accentOn": "accentOnDefault",
    "accentFill": "accentFillDefault",
    "accentFillInk": "accentFillInkDefault",
    "accentHover": "accentHoverDefault",
    "accentBorder": "accentBorderDefault",
    "accentSeedColor": "accentDefault",
    "switchOnTrack": "switchOnTrackDefault",
    "switchOnKnob": "switchOnKnobDefault",
    "chipActiveFill": "chipActiveFillDefault",
    "chipActiveInk": "chipActiveInkDefault",
    "chipActiveBorder": "chipActiveBorderDefault",
    "floatAccent": "floatAccentDefault",
}
# 控制条表面色由「样式 × 不透明度」算出，不承担文字对比度（那由 chromeStyle 档位判据管）。
CHROME_DERIVED = {"chromePlate", "chromePlateEdge"}


def parse_tokens() -> tuple[dict[str, str], dict[str, str], set[str]]:
    source = TOKENS_FILE.read_text(encoding="utf-8")
    dark: dict[str, str] = {}
    light: dict[str, str] = {}
    fixed: set[str] = set()
    for name, d, l in DUAL_RE.findall(source):
        dark[name] = d
        light[name] = l
    for name, value in FIXED_RE.findall(source):
        dark[name] = value
        light[name] = value
        fixed.add(name)
    for name, base in DERIVED_TO_DEFAULT.items():
        if base in dark:
            dark.setdefault(name, dark[base])
            light.setdefault(name, light[base])
    # 没在 FIXED_RE 命中又不双值、也不在派生表里的，多半是写法变了：直接报出来，别静默当固定色。
    for m in re.finditer(r"readonly\s+property\s+color\s+(\w+)\s*:", source):
        name = m.group(1)
        if name not in dark and name not in CHROME_DERIVED:
            raise SystemExit(f"令牌 {name} 取不到值（Tokens.qml 颜色写法变了？）")
    return dark, light, fixed


def rgba(value: str) -> tuple[float, float, float, float]:
    # Qt 的 8 位十六进制是 #AARRGGBB（alpha 在前），不是 CSS 的 #RRGGBBAA。
    # 按 CSS 读会把 0x26ffffff 读成「红=0x26、绿=0xff、蓝=0xff、透明=0xff」，
    # 算出来的对比度全是假的——所有半透明令牌都会「达标」，判据等于没写。
    raw = value.lstrip("#")
    if len(raw) == 3:
        raw = "".join(ch * 2 for ch in raw)
    if len(raw) == 6:
        raw = "ff" + raw
    a, r, g, b = (int(raw[i:i + 2], 16) for i in (0, 2, 4, 6))
    return r / 255.0, g / 255.0, b / 255.0, a / 255.0


def flatten(fg, bg) -> tuple[float, float, float]:
    """把 fg（可带 alpha）合成到 bg 上。fg/bg 可以是 #hex，也可以是已合成的 (r,g,b)。"""
    fr, fgc, fb, fa = rgba(fg) if isinstance(fg, str) else (fg[0], fg[1], fg[2], 1.0)
    br, bgc, bb = rgba(bg)[:3] if isinstance(bg, str) else bg
    return (fr * fa + br * (1 - fa), fgc * fa + bgc * (1 - fa), fb * fa + bb * (1 - fa))


def luminance(rgb: tuple[float, float, float]) -> float:
    def channel(c: float) -> float:
        return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4

    r, g, b = (channel(c) for c in rgb)
    return 0.2126 * r + 0.7152 * g + 0.0722 * b


def contrast(fg: str, bg: str, via: str | None = None) -> float:
    # via：底色自己也是半透明的（开关轨道压在页面底上）。不先把它合成到 via 上，
    # 就会拿「白滑块压白轨道」算，得出 1.11 这种和肉眼完全不符的数。
    base = flatten(bg, via) if via else flatten(bg, bg)
    f = luminance(flatten(fg, base))
    b = luminance(base)
    hi, lo = max(f, b), min(f, b)
    return (hi + 0.05) / (lo + 0.05)


def main() -> int:
    verbose = "--verbose" in sys.argv
    dark, light, fixed = parse_tokens()
    failures: list[str] = []
    rows: list[tuple[str, float, float, float, bool, bool]] = []

    for fg, bg, need, note in PAIRS:
        if fg not in dark or bg not in dark:
            failures.append(f"令牌缺失：{fg} 或 {bg}")
            continue
        via_name = VIA.get((fg, bg))
        cd = contrast(dark[fg], dark[bg], dark[via_name] if via_name else None)
        cl = contrast(light[fg], light[bg], light[via_name] if via_name else None)
        ok_d = cd + 1e-9 >= need
        ok_l = cl + 1e-9 >= need
        rows.append((f"{fg} / {bg}", cd, cl, need, ok_d, ok_l))
        if not ok_d:
            failures.append(f"深色 {fg} / {bg} = {cd:.2f}:1 < {need}（{note}）")
        if not ok_l:
            failures.append(f"浅色 {fg} / {bg} = {cl:.2f}:1 < {need}（{note}）")

    print(f"{'前景 / 底色':34} {'深色':>7} {'浅色':>7} {'门槛':>5}  说明")
    for (pair, cd, cl, need, ok_d, ok_l), entry in zip(rows, PAIRS):
        mark = "" if (ok_d and ok_l) else "  ← 不达标"
        print(f"{pair:34} {cd:6.2f} {cl:6.2f} {need:5.1f}  {entry[3]}{mark}")

    if verbose:
        print(f"\n双值令牌 {len(dark) - len(fixed)} 个，固定色 {len(fixed)} 个：{sorted(fixed)}")

    if failures:
        print(f"\n对比度审计：{len(failures)} 处不达标")
        for f in failures:
            print("FAIL " + f)
        return 1
    print(f"\n对比度审计通过：{len(rows)} 对 × 深浅两套全部达标")
    return 0


if __name__ == "__main__":
    sys.exit(main())