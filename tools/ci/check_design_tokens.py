#!/usr/bin/env python3
"""设计令牌静态检查（docs/DESIGN-SYSTEM.md §8）。

规则：
- D1 间距/字号/字距/行高/圆角/描边/内边距不得裸写数值，只能取 tokens.*
- D2 qml/components 内的控件尺寸（width/height/implicitWidth/implicitHeight）不得裸写数值
- D3 交互状态色不得裸写（#14ffffff / #26ffffff / ...），一律 tokens.state*
- D4 字号必须在阶梯内：font.pixelSize 只能引用 tokens.fontXxx（或组件自身属性/表达式）
- D5 令牌必须存在：用到的 tokens.X 必须在 qml/tokens/Tokens.qml 中声明
- D6 响应式断点不得裸写（900/720/520/360/320），一律 tokens.bp*
- D7 控件高度达标：qml/components 的 implicitHeight 令牌值 >= tokens.minHit，
     或在文件内用 anchors.margins: -tokens.hitPad 扩过命中区（滑杆/开关这类小控件）
- D8 窗口圆角只有一个来源：src/theme/ThemeRegistry.cpp 的 windowRadius 返回值必须在
     Tokens 圆角阶梯内；SettingsWindow 不得再维护第二张圆角表
- D9 同一组件文件内不得并存两档以上圆角（同一控件在不同状态下圆角跳档）
- D10 窗口圆角不得做偏移（windowRadius ± n）：窗口外框已交给系统
- D11 动效时长不得裸写数值：`duration: 150` 一律改 tokens.duration*（表达式如
     player.duration 不受限）
- D12 动效曲线不得裸写：`Easing.OutQuad` 之类只能出现在 Tokens.qml，调用点取 tokens.easing*
- D13 字体族不得裸写字符串：`font.family: "Consolas"` 一律改 tokens.fontMono（族名的
     平台差异只允许出现在 Tokens.qml 一处）
- D14 颜色令牌必须给深/浅两套值（`dark ? 深 : 浅`）；压在画面上、不跟界面明暗的固定色
     只能有一个值且必须在 FIXED_COLORS 白名单里
- D15 令牌之外不得裸写颜色（`color: "#0b0c10"`）：唯一例外是内容数据值
     （`{ label: … , value: "#ffffff" }`）与字幕描边色 OutlinedText.qml
- D20 明暗小样（swatchLight*/swatchDark*）必须与 bg / text / accentDefault 的真实分支
     逐字一致：小样是「切过去长什么样」的唯一证据，分叉了就是在画一套不存在的主题

豁免写法：行尾或上一行写 `// token-exempt: 原因`。
违规即退出码 1，供 CI 直接判红。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"
TOKENS_FILE = QML / "tokens" / "Tokens.qml"

TOKEN_DECL_RE = re.compile(r"readonly\s+property\s+\w+\s+(\w+)\s*:\s*([^/\n]+)")
# 推导型令牌：Tokens.qml 里的 `function xxx(...)` 也算已声明，值是函数（不参与裸值判断）。
TOKEN_FUNC_RE = re.compile(r"^\s*function\s+(\w+)\s*\(", re.MULTILINE)
TOKEN_REF_RE = re.compile(r"\btokens\.(\w+)")

SPACING_PROPS = [
    "spacing", "rowSpacing", "columnSpacing",
    "leftMargin", "rightMargin", "topMargin", "bottomMargin", "margins",
    "padding", "leftPadding", "rightPadding", "topPadding", "bottomPadding",
]
TYPE_PROPS = ["font.pixelSize", "font.letterSpacing", "font.lineHeight"]
SHAPE_PROPS = ["radius", "border.width"]
CONTROL_PROPS = ["width", "height", "implicitWidth", "implicitHeight"]

LITERAL_RE = re.compile(r"^\s*(-?\d+(?:\.\d+)?)\s*$")
STATE_COLORS = {
    "#08ffffff", "#0affffff", "#0dffffff", "#12ffffff", "#14ffffff",
    "#18ffffff", "#1affffff", "#1fffffff", "#22ffffff", "#26ffffff",
    "#33ffffff", "#99000000", "#f20d0e11", "#ff0d0e11", "#f210141a",
}
FONT_TOKENS = {f"font{n}" for n in
               ["Caption", "Small", "Body", "BodyL", "Subtitle", "Title", "Display", "S", "M", "L"]}
RADIUS_TOKENS = {"radiusXS", "radiusS", "radiusM", "radiusL"}
BP_LITERALS = {"900", "720", "520", "360", "320"}
HEIGHT_EXEMPT = {"trackHitH", "switchH", "seekH", "badgeH", "chipH"}

# 固定色（D14）：压在任意画面/封面上的一方，深浅两套主题共用同一组值。
# 它们是「对付白底素材」的深底板与其浅字色，不是界面底色——跟着明暗变就会变成深字压深底。
FIXED_COLORS = {
    "floatPlate", "floatPlateHover", "floatBorder",
    "floatOn", "floatOnMuted", "floatAccentDefault", "badgeBg",
    "dangerHover", "dangerHoverText",
    # 有画面时舞台永远是黑场：视频黑边、字幕、封面白素材都按深底设计，
    # 跟着界面明暗变会把画面框成一块发灰的相框。
    "stageVideo",
    # 强调色候选（2.2 设置页色块）：它们是「种子」候选值，单值是正确的，
    # 真正的对比度不在这里保证——D17 会把 8 个候选逐个算一遍。
    "accentPresetAmber", "accentPresetBlue", "accentPresetGreen", "accentPresetPink",
    "accentPresetViolet", "accentPresetOrange", "accentPresetTeal", "accentPresetSlate",
    # 明暗三档色样（3.10.0）：这是「浅色那套长什么样」和「深色那套长什么样」两组静态色板，
    # 天生各自只有一个值——跟着当前明暗变成一套，小样就没有信息量了。
    # 放行不等于免检：D20 会拿它们与 bg / text / accentDefault 的真实分支逐字比对。
    "swatchLightBg", "swatchLightInk", "swatchLightAccent",
    "swatchDarkBg", "swatchDarkInk", "swatchDarkAccent",
}
HEX_COLOR_RE = re.compile(r'"#[0-9a-fA-F]{3,8}"')

# 派生令牌（D14 白名单）：值由用户可选参数算出来，字面量本来就不存在。
# 放行的代价是 D14 对它们失效，所以它们必须由 D17 接手——对比度真的算一遍，
# 算不过就红。名单是「谁在看守」的登记，不是免检通行证。
DERIVED_COLORS = {
    "accent", "accentHover", "accentSoft", "accentFaint", "accentBorder", "accentOn",
    # 2.2.1 拆档：accent 是「文字级」（4.5:1），accentFill 是「色块级」（3:1），
    # accentFillInk 是压在那块底色上的字——三者都由 D17 接手复算。
    "accentFill", "accentFillInk", "accentSeedColor",
    "floatAccent", "chromePlate", "chromePlateEdge",
    # 开关 / 选中项：2.2 起跟随强调色种子（只改强调色、开关与左栏还留金棕就是改了一半）。
    "switchOnTrack", "switchOnKnob", "chipActiveFill", "chipActiveInk", "chipActiveBorder",
}
# 派生令牌必须引用这些来源之一（用户种子 / 明暗 / 已有令牌），否则说明它是硬写的。
DERIVED_SOURCES = ("accentSeed", "accent", "dark", "tokens.", "Qt.")
COLOR_DECL_RE = re.compile(r"^\s*readonly\s+property\s+color\s+(\w+)\s*:\s*(.*)$")
# 颜色候选表（字幕颜色/背景）是内容数据，不是界面底色：同一行里有 value: 就放行。
RAW_COLOR_ALLOW_RE = re.compile(r"\bvalue\s*:")
RAW_COLOR_ALLOW_FILES = {"OutlinedText.qml"}


def load_tokens() -> dict[str, str]:
    if not TOKENS_FILE.is_file():
        return {}
    table = {}
    source = TOKENS_FILE.read_text(encoding="utf-8")
    for name, value in TOKEN_DECL_RE.findall(source):
        table[name] = value.strip()
    for name in TOKEN_FUNC_RE.findall(source):
        table.setdefault(name, "function")
    return table


def exempted(lines: list[str], idx: int) -> bool:
    if "token-exempt" in lines[idx]:
        return True
    return idx > 0 and "token-exempt" in lines[idx - 1]


def prop_value(line: str, prop: str):
    """返回 (裸字面量, 原始表达式)；非该属性返回 (None, None)。"""
    m = re.search(
        r"(?<![\w.])(?:(?:anchors|Layout)\.)?" + re.escape(prop) + r"\s*:\s*([^;}\n]+)", line
    )
    if not m:
        return None, None
    raw = m.group(1).strip()
    raw = re.sub(r"//.*$", "", raw).strip()
    lit = LITERAL_RE.match(raw)
    return (lit.group(1) if lit else None), raw


def line_hits(line: str) -> list[tuple[str, str]]:
    """单行动效判据（D11/D12）。返回 [(规则, 说明)]，空列表表示干净。

    code 传入已去掉行尾注释的一行。D11 只认数字字面量：`duration: player.duration`
    与 `property real duration: 0` 分别是媒体时长与数据字段，不是动效。
    """
    hits: list[tuple[str, str]] = []
    if not re.search(r"\bproperty\b", line):
        m = re.search(r"\bduration\s*:\s*(\d+(?:\.\d+)?)(?=\s*[;}]|\s*$)", line)
        if m:
            hits.append(("D11", f"动效时长裸写 {m.group(1)}（应为 tokens.duration*）"))
    m = re.search(r"\bEasing\.(\w+)", line)
    if m:
        hits.append(("D12", f"动效曲线裸写 {m.group(0)}（应为 tokens.easing*）"))
    # D13 字体族：只有 Tokens.qml 能写具体族名。裸写在调用点会各平台各写一份，
    # 且多半只写了 Windows 有的那个（Consolas），mac/Linux 静默回落比例字体。
    m = re.search(r"\bfont\.family\s*:\s*[\"']", line)
    if m:
        hits.append(("D13", "字体族裸写字符串（应为 tokens.fontMono 等令牌）"))
    return hits


def bezier_tokens(tokens_source: str) -> set[str]:
    """从 Tokens.qml 里找出「值是 Easing.Bezier」的曲线令牌名。

    判据不能靠名字猜（`easingXxx` 一律当 Bezier 会把 Pulse/Sweep 也算进去），
    必须读令牌源：曲线形态只在 Tokens.qml 一处声明，这里跟着它走。
    """
    found = set()
    for m in re.finditer(r"property\s+\w+\s+(\w+)\s*:\s*([^/\n]+)", tokens_source):
        name, value = m.group(1), m.group(2).strip()
        if value.startswith("Easing.Bezier"):
            found.add(name)
    return found


def bezier_pair_misses(lines: list[str], bezier: set[str]) -> list[tuple[int, str]]:
    """D18：`easing.type` 选到 Bezier 族曲线时，必须同时给 `easing.bezierCurve`。

    QML 的 Easing.Bezier 不给控制点就是一条直线：动画照跑、只是"没过渡感"，
    既不报错也不警告——这种静默失效只能在门禁里查配对。窗口取本行到后两行，
    覆盖单行写法与"type 在上一行、bezierCurve 在下一行"两种排版。
    """
    misses: list[tuple[int, str]] = []
    for i, line in enumerate(lines):
        code = line.split("//")[0]
        m = re.search(r"easing\.type\s*:\s*(?:[\w.]*\.)?(\w+)", code)
        if not m or m.group(1) not in bezier:
            continue
        window = "\n".join(l.split("//")[0] for l in lines[i:i + 3])
        if "easing.bezierCurve" not in window:
            misses.append((i + 1, f"曲线 {m.group(1)} 是 Bezier，但没给 easing.bezierCurve（会退化成直线）"))
    return misses


# D11/D12/D13 自测：判据必须既能抓到单行写法，又不会误伤媒体时长、数据字段与属性引用。
SELF_TEST = [
    ("NumberAnimation { duration: 150; easing.type: Easing.OutQuad }", ["D11", "D12"]),
    ("NumberAnimation { duration: 900 }", ["D11"]),
    ("from: 1; to: 0; duration: 130", ["D11"]),
    ("duration: player.duration", []),
    ("property real duration: 0", []),
    ("duration: tokens.durationPulse", []),
    ("easing.type: tokens.easingPulse", []),
    ("interval: 120", []),
    ('font.family: "Consolas"', ["D13"]),
    ("font.family: root.fontFamily", []),
    ("font.family: tokens.fontMono", []),
]


def color_hits(filename: str, line: str) -> list[tuple[str, str]]:
    """配色判据（D14/D15）。filename 用文件基名，Tokens.qml 走双值口径。

    与 line_hits 同一套用法：扫描与自测共用一个实现，判据不会两处漂移。
    """
    code = line.split("//")[0]
    hexes = HEX_COLOR_RE.findall(code)

    if filename == "Tokens.qml":
        m = COLOR_DECL_RE.match(code)
        if not m:
            return []
        name, value = m.group(1), m.group(2).strip()
        count = len(HEX_COLOR_RE.findall(value))
        if name in DERIVED_COLORS:
            # 派生令牌没有字面量，交给 D17 算对比度。这里只守一件事：
            # 它必须真的从种子/明暗/令牌算出来，不能借着白名单硬写一个色值。
            if count:
                return [("D14", f"派生令牌 {name} 不得直接写颜色字面量（应由 accentSeed 派生）")]
            if not any(src in value for src in DERIVED_SOURCES):
                return [("D14", f"派生令牌 {name} 未引用任何来源（accentSeed/dark/tokens.*）")]
            return []
        if name in FIXED_COLORS:
            if count != 1 or "?" in value:
                return [("D14", f"固定色 {name} 应只有一个值（不随明暗），实得 {count} 个")]
            return []
        if count != 2 or "dark ?" not in value:
            return [("D14", f"{name} 缺少深/浅两套值（`dark ? 深 : 浅`），实得 {count} 个")]
        return []

    if not hexes:
        return []
    if filename in RAW_COLOR_ALLOW_FILES or RAW_COLOR_ALLOW_RE.search(code):
        return []
    return [("D15", f"界面颜色裸写 {hexes[0]}（应为 tokens.*；内容数据值写 value: 才放行）")]


# D14/D15 自测：(文件基名, 行, 期望规则)
COLOR_SELF_TEST = [
    ("Tokens.qml", 'readonly property color bg: dark ? "#0b0c10" : "#f4f4f6"', []),
    ("Tokens.qml", 'readonly property color bg: "#0b0c10"', ["D14"]),
    ("Tokens.qml", 'readonly property color bg: dark ? "#0b0c10" : "#f4f4f6" : "#ffffff"', ["D14"]),
    ("Tokens.qml", 'readonly property color floatOn: "#e8eaee"', []),
    ("Tokens.qml", 'readonly property color floatOn: dark ? "#e8eaee" : "#16181d"', ["D14"]),
    ("Main.qml", 'color: "#0b0c10"', ["D15"]),
    ("Main.qml", "color: tokens.bg", []),
    ("Main.qml", 'color: "transparent"', []),
    ("SettingsPanel.qml", '{ label: qsTr("白色"), value: "#ffffff" }', []),
    ("OutlinedText.qml", 'property color textColor: "#ffffff"', []),
    # 派生令牌：不许硬写色值，也不许绕开来源凭空算。
    ("Tokens.qml", 'readonly property color accent: "#ff0000"', ["D14"]),
    ("Tokens.qml", "readonly property color accent: _whatever(1)", ["D14"]),
    ("Tokens.qml", "readonly property color accent: accentSeedValid ? _accentTone(accentSeedRaw, bg, 4.5) : accentDefault", []),
]


# ---------- D17：强调色与控制条底板的对比度 ----------
# D14 对派生令牌必然失效（值里没有字面量），所以这几条颜色必须由判据真的算一遍。
# 算法与 Tokens.qml 的 _accentTone/_mixHex 同参数同步长，但这里**刻意独立实现**：
# 判据跟实现共享代码时，实现错了判据也跟着错，等于没有判据。
ACCENT_EDGE_SEEDS = [
    "#000000", "#ffffff", "#808080", "#ff0000", "#00ff00", "#0000ff",
    "#ffff00", "#00ffff", "#ff00ff", "#7f00ff", "#f2f2f2", "#0d0d0d",
]


def _channel(v: int) -> float:
    c = v / 255.0
    return c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4


def _luminance(hex_color: str) -> float:
    value = hex_color.lstrip("#")
    if len(value) == 3:
        value = "".join(ch * 2 for ch in value)
    r, g, b = (int(value[i:i + 2], 16) for i in (0, 2, 4))
    return 0.2126 * _channel(r) + 0.7152 * _channel(g) + 0.0722 * _channel(b)


def contrast_ratio(a: str, b: str) -> float:
    la, lb = _luminance(a), _luminance(b)
    hi, lo = max(la, lb), min(la, lb)
    return (hi + 0.05) / (lo + 0.05)


def mix_hex(a: str, b: str, t: float) -> str:
    va, vb = a.lstrip("#"), b.lstrip("#")
    out = []
    for i in (0, 2, 4):
        ca, cb = int(va[i:i + 2], 16), int(vb[i:i + 2], 16)
        out.append(round(ca * (1 - t) + cb * t))
    return "#%02x%02x%02x" % tuple(out)


def tone_for(seed: str, surface: str, min_ratio: float) -> str:
    """把种子色朝白/朝黑推到达标：深底往白推、浅底往黑推（与 QML 的 accentTone 同口径）。"""
    target = "#ffffff" if _luminance(surface) < 0.2 else "#000000"
    current = seed
    for _ in range(60):
        if contrast_ratio(current, surface) >= min_ratio:
            return current
        current = mix_hex(current, target, 0.05)
    return target


def _parse_literal_pair(source: str, prop: str) -> tuple[str, str] | None:
    m = re.search(rf"{prop}\s*:\s*dark\s*\?\s*\"(#[0-9a-fA-F]{{3,8}})\"\s*:\s*\"(#[0-9a-fA-F]{{3,8}})\"", source)
    return (m.group(1), m.group(2)) if m else None


def d20_failures(source: str) -> list[str]:
    """D20：明暗三档色样必须与真实令牌逐字相同（3.10.0）。

    小样是「浅色 / 深色长什么样」的唯一可视化证据。它一旦和 bg / text / accentDefault
    分叉，用户看到的就是一套并不存在的主题——而这比原来只有文字更糟：纯文字不会说谎。
    所以判据直接读 Tokens.qml 的真实令牌，逐字比对两个分支。
    """
    failures: list[str] = []
    # (小样令牌, 真实令牌, 0=深色分支 / 1=浅色分支)
    pairs = [
        ("swatchLightBg", "bg", 1),
        ("swatchDarkBg", "bg", 0),
        ("swatchLightInk", "text", 1),
        ("swatchDarkInk", "text", 0),
        ("swatchLightAccent", "accentDefault", 1),
        ("swatchDarkAccent", "accentDefault", 0),
    ]
    for name, token, branch in pairs:
        m = re.search(r"readonly\s+property\s+color\s+%s\s*:\s*([^/\n]+)" % name, source)
        if not m:
            failures.append(f"D20 缺少明暗小样令牌 {name}（三档色样必须有可核对的静态值）")
            continue
        got = m.group(1).strip().strip('"').lower()
        pair = _parse_literal_pair(source, token)
        if pair is None:
            failures.append(f"D20 读不到 {token} 的深/浅两值，无法校验 {name}")
            continue
        want = pair[branch].lower()
        if got != want:
            side = "浅色" if branch else "深色"
            failures.append(f"D20 {name}={got} 与 {token} 的{side}分支 {want} 不一致")
    return failures


def d21_failures(root: Path) -> list[str]:
    """D21：3.10.0 的图形化不得回退成一行文字。

    存储页的六项占用曾经挤在一句「缩略图 X · 播放封面 Y · 索引 Z · 日志 W · 配置 V · 合计 U」
    里，读数都在、形态却毫无信息量。这类「数据没丢、看图能力丢了」的改动，代码评审和
    人工走查都极容易放过——只能靠结构断言守：条还在不在、兜底还在不在、轨是不是又变成可拖。
    """
    failures: list[str] = []
    # T-122：存储页从 SettingsPanel.qml 拆到 qml/settings/SettingsPageStorage.qml。
    panel = root / "qml/settings/SettingsPageStorage.qml"
    if not panel.is_file():
        return ["D21 找不到 qml/settings/SettingsPageStorage.qml"]
    text = panel.read_text(encoding="utf-8")
    if "缩略图 %1 · 播放封面 %2" in text:
        failures.append("D21 存储页占用又退回一行六项文字（应保留 StackBar + 图例）")
    if not re.search(r"^\s*StackBar\s*\{", text, re.MULTILINE):
        failures.append("D21 存储页没有使用 StackBar（占比必须画出来，不能只有数字）")
    if "上限余量" not in text:
        failures.append("D21 图例缺少「上限余量」格（用户看不到还剩多少空间）")

    bar = root / "qml/components/StackBar.qml"
    if not bar.is_file():
        failures.append("D21 缺少 qml/components/StackBar.qml")
    else:
        body = bar.read_text(encoding="utf-8")
        if "minSegWidth" not in body or "segMinW" not in body:
            failures.append("D21 StackBar 没有最小段宽兜底（624 B 的配置段会整段消失）")

    rail = root / "qml/components/RangeRail.qml"
    if not rail.is_file():
        failures.append("D21 缺少 qml/components/RangeRail.qml")
    else:
        body = rail.read_text(encoding="utf-8")
        if "defRatio" not in body:
            failures.append("D21 RangeRail 没有默认位竖线（看不出偏离默认多远）")
        # 一个 MouseArea 就能把读数轨变成可拖控件，而拖动会直接改掉落盘参数。
        if "MouseArea" in body:
            failures.append("D21 RangeRail 出现 MouseArea（读数轨必须只读，操作只走步进器）")
    return failures


def d25_failures(source: str) -> list[str]:
    """D25：textFaint 与任何表面的组合都必须 ≥ 4.5:1（4.0.0）。

    这个令牌长期被当「视觉上可以更淡」的自由档用：量程刻字、配置路径、时间码、
    版本副标全是 11px 小字压在上面，实测深 3.91 / 浅 3.57，全部不合格。
    小字不达标不是「有点淡」，是读不出来——凡是拿它当字色，就必须守住 4.5。
    """
    failures: list[str] = []
    faint = _parse_literal_pair(source, "textFaint")
    if faint is None:
        return ["D25 读不到 textFaint 的深/浅两值（判据无法复核）"]
    for idx, side in ((0, "深色"), (1, "浅色")):
        for surface in ("bg", "bgElevated"):
            sp = _parse_literal_pair(source, surface)
            if sp is None:
                failures.append(f"D25 读不到 {surface} 的深/浅两值")
                continue
            ratio = contrast_ratio(faint[idx].lower(), sp[idx].lower())
            if ratio < 4.5 - 1e-9:
                failures.append(
                    f"D25 {side} textFaint={faint[idx]} 压在 {surface}={sp[idx]} 上只有 "
                    f"{ratio:.2f}:1（小字门槛 4.5）")
    return failures


def d26_failures(source: str) -> list[str]:
    """D26：强调色压在混合面上要达标，且选中态不许「底 + 边 + 字」三重着色（4.0.0）。

    两件事同一条判据，因为它们出自同一个毛病：把「位置信息」和「色相信息」叠在一层上。
    三重着色时，浅色的 accent 压在自己 20% 的软底上只有 4.39:1——差 0.11 不达标，
    而这一层叠色本身也不传递任何额外信息。面回中性、只留一处记号，两件事一起解决。
    """
    failures: list[str] = []
    accent = _parse_literal_pair(source, "accentDefault")
    soft = _parse_literal_pair(source, "accentSoftDefault")
    bg = _parse_literal_pair(source, "bg")
    if accent is None or soft is None or bg is None:
        return ["D26 读不到 accentDefault / accentSoftDefault / bg，判据无法复核"]
    for idx, side in ((0, "深色"), (1, "浅色")):
        soft_lit = soft[idx].lower()
        if len(soft_lit) != 9:  # #AARRGGBB
            failures.append(f"D26 accentSoftDefault {side} 必须是 8 位 #AARRGGBB")
            continue
        alpha = int(soft_lit[1:3], 16) / 255.0
        surface = mix_hex(bg[idx].lower(), "#" + soft_lit[3:], alpha)
        ratio = contrast_ratio(accent[idx].lower(), surface)
        if ratio < 4.5 - 1e-9:
            failures.append(
                f"D26 {side} accent={accent[idx]} 压在 accentSoft 混合面 {surface} 上只有 "
                f"{ratio:.2f}:1（门槛 4.5）")

    # 结构断言：选中块的底色不得再读强调色种子（面回中性）。
    m = re.search(r"readonly\s+property\s+color\s+chipActiveFill\s*:\s*(.+?)\n\s*readonly", source, re.S)
    if m is None:
        failures.append("D26 读不到 chipActiveFill 的派生式（面线分离无法校验）")
    elif re.search(r"accent\b", m.group(1)):
        failures.append("D26 chipActiveFill 派生分支又去读 accent（选中面必须回中性）")

    # 结构断言：开关轨道与强调色不得同值（整颗上色就是一块 42×24 的亮面）。
    accent_lit = _parse_literal_pair(source, "accentDefault")
    track_lit = _parse_literal_pair(source, "switchOnTrackDefault")
    if accent_lit and track_lit:
        for idx, side in ((0, "深色"), (1, "浅色")):
            if accent_lit[idx].lower() == track_lit[idx].lower():
                failures.append(
                    f"D26 {side} switchOnTrackDefault 与 accentDefault 同值"
                    f"（{track_lit[idx]}）：开关轨道回到中性，只有滑块带强调色")
    return failures


def d17_failures(source: str) -> list[str]:
    """强调色与控制条底板的对比度：两套主题 × 预设与边界种子全算一遍。"""
    failures: list[str] = []
    m = re.search(r"accentMinContrast\s*:\s*([0-9.]+)", source)
    if not m:
        return ["D17 读不到 accentMinContrast（令牌缺失，判据拒绝静默通过）"]
    min_ratio = float(m.group(1))
    # 2.2.0 的实机 bug：种子以字符串进了 _accentTone，函数里读 .r/.g/.b 得到 undefined，
    # NaN 让收敛循环走满 60 步、落到 toward，于是任何种子都变成浅底纯黑 / 深底纯白。
    # 数值判据（下面这套 Python 复算）永远算不出这种错——只能守「类型」：
    # 颜色推导的第一参必须是 color 类型的令牌，不许直接喂 accentSeedRaw（string）。
    if "readonly property color accentSeedColor" not in source:
        return ["D17 缺少 accentSeedColor（颜色推导的入参必须是 color 令牌，不能直接传字符串种子）"]
    for call in re.finditer(r"(?<!function )_accentTone\(\s*(\w+)", source):
        if call.group(1) != "accentSeedColor":
            return [f"D17 _accentTone 第一参传了 {call.group(1)}（只允许 accentSeedColor，"
                    "字符串种子会让推导静默变成纯黑/纯白）"]
    m = re.search(r"accentFillMinContrast\s*:\s*([0-9.]+)", source)
    if not m:
        return ["D17 读不到 accentFillMinContrast（色块档令牌缺失，判据拒绝静默通过）"]
    fill_ratio = float(m.group(1))
    if not 1.0 < fill_ratio < min_ratio:
        return [f"D17 accentFillMinContrast={fill_ratio} 必须严于 1.0 且宽于文字档 {min_ratio}"
                "（两档写反了，色块会比字更暗）"]
    m = re.search(r"chromeOpacityFloor\s*:\s*dark\s*\?\s*([0-9.]+)\s*:\s*([0-9.]+)", source)
    if not m:
        return ["D17 读不到 chromeOpacityFloor（令牌缺失，判据拒绝静默通过）"]
    floors = {"dark": float(m.group(1)), "light": float(m.group(2))}
    plate = _parse_literal_pair(source, "chromePlateBase")
    text = _parse_literal_pair(source, "text")
    muted = _parse_literal_pair(source, "textMuted")
    surface = _parse_literal_pair(source, "bg")
    if not (plate and text and muted and surface):
        return ["D17 读不到 chromePlateBase/text/textMuted/bg（令牌缺失）"]
    # 候选种子从令牌文件里读：设置页给哪八个色块，判据就在哪八个色块上算，
    # 不在脚本里再抄一份（抄一份的下场是页面上多一个没人验过的候选）。
    presets = [item.group(1).lower() for item in
               re.finditer(r"accentPreset\w+\s*:\s*\"(#[0-9a-fA-F]{6})\"", source)]
    if not presets:
        return ["D17 读不到 accentPreset*（设置页色块没有可验的候选）"]

    for index, theme in enumerate(("dark", "light")):
        surface_color = surface[index]
        for seed in presets + ACCENT_EDGE_SEEDS:
            toned = tone_for(seed, surface_color, min_ratio)
            ratio = contrast_ratio(toned, surface_color)
            if ratio + 1e-6 < min_ratio:
                failures.append(
                    f"D17 强调色种子 {seed} 在{theme}主题下只到 {ratio:.2f}:1（门槛 {min_ratio:.1f}）"
                )
            on = "#ffffff" if contrast_ratio("#ffffff", toned) >= contrast_ratio("#000000", toned) else "#000000"
            on_ratio = max(contrast_ratio("#ffffff", toned), contrast_ratio("#000000", toned))
            if on_ratio + 1e-6 < 4.5:
                failures.append(
                    f"D17 强调色上的字（种子 {seed}/{theme}）对比度 {on_ratio:.2f}:1 < 4.5，{on} 也不够"
                )
            # 色块档：同一个种子按 3:1 只推到「块能看清」为止，比文字档浅一档（浅底）/深一档（深底）。
            fill = tone_for(seed, surface_color, fill_ratio)
            fill_got = contrast_ratio(fill, surface_color)
            if fill_got + 1e-6 < fill_ratio:
                failures.append(
                    f"D17 色块色 {seed} 在{theme}主题下只到 {fill_got:.2f}:1（门槛 {fill_ratio:.1f}）"
                )
            ink = "#ffffff" if contrast_ratio("#ffffff", fill) >= contrast_ratio("#000000", fill) else "#000000"
            ink_got = max(contrast_ratio("#ffffff", fill), contrast_ratio("#000000", fill))
            if ink_got + 1e-6 < min_ratio:
                failures.append(
                    f"D17 色块上的字（种子 {seed}/{theme}）对比度 {ink_got:.2f}:1 < {min_ratio:.1f}"
                    f"（色块放宽了，块上的字没有放宽；{ink} 也不够）"
                )
        # 控制条底板：最坏情况是压在纯白画面上，按各主题的不透明度下限算混合色。
        worst = mix_hex("#ffffff", plate[index], floors[theme])
        body = contrast_ratio(text[index], worst)
        meta = contrast_ratio(muted[index], worst)
        if body + 1e-6 < 4.5:
            failures.append(f"D17 {theme}主题控制条压白画面时正文对比度 {body:.2f}:1 < 4.5")
        if meta + 1e-6 < 3.0:
            failures.append(f"D17 {theme}主题控制条压白画面时次要文字对比度 {meta:.2f}:1 < 3.0")
    return failures


def self_test_d17() -> list[str]:
    fails: list[str] = []
    if abs(contrast_ratio("#000000", "#ffffff") - 21.0) > 0.05:
        fails.append("D17 自测：黑白对比度应为 21:1，实得 %.2f" % contrast_ratio("#000000", "#ffffff"))
    toned = tone_for("#ffffff", "#0b0c10", 4.5)
    if contrast_ratio(toned, "#0b0c10") < 4.5:
        fails.append("D17 自测：白种子在深底上未能达标（tone_for 失效）")
    toned = tone_for("#ffff00", "#eceef2", 4.5)
    if contrast_ratio(toned, "#eceef2") < 4.5:
        fails.append("D17 自测：黄种子在浅底上未能达标（tone_for 失效）")
    if mix_hex("#ffffff", "#000000", 0.5) != "#808080":
        fails.append("D17 自测：mix_hex 中值应为 #808080，实得 " + mix_hex("#ffffff", "#000000", 0.5))
    # 拆档必须真的拆开：蓝种子在浅底上，3:1 那档要比 4.5:1 那档更亮（更接近原色）。
    loose = tone_for("#7cc4e7", "#eceef2", 3.0)
    strict = tone_for("#7cc4e7", "#eceef2", 4.5)
    if contrast_ratio(loose, "#eceef2") < 3.0:
        fails.append("D17 自测：3:1 档未达标（色块档失效）")
    if _luminance(loose) <= _luminance(strict):
        fails.append("D17 自测：3:1 档没有比 4.5:1 档更亮，拆档等于没拆")
    return fails


def icon_image_blocks(text: str) -> list[str]:
    """D16：返回所有 `Image { ... }` 块（按花括号配对切，能容忍块内嵌套子项）。

    单色图标必须走 IconButton / TintedIcon：那两处用 MultiEffect 按 tokens.text 着色。
    裸 Image 直接显示 `#e8eaee` 描边的 SVG，在浅色主题的近白底板上等于隐形。
    """
    blocks: list[str] = []
    for m in re.finditer(r"\bImage\s*\{", text):
        depth = 0
        start = m.end() - 1
        for i in range(start, len(text)):
            if text[i] == "{":
                depth += 1
            elif text[i] == "}":
                depth -= 1
                if depth == 0:
                    blocks.append(text[start:i + 1])
                    break
    return blocks


ICON_IMAGE_SELF_TEST = [
    # (源码, 期望违规块数)
    ('Image { source: base + "folder.svg" }', 0),
    ('Image { source: base + "icons/x.svg" }', 1),
    ('Image { anchors.fill: parent\n  source: "qrc:/resources/icons/play.svg"\n  Rectangle { } }', 1),
]


# D18 自测：(源码, Bezier 令牌集, 期望违规条数)
BEZIER_SELF_TEST = [
    ("easing.type: tokens.easingEnter", {"easingEnter"}, 1),
    ("easing.type: tokens.easingEnter\neasing.bezierCurve: tokens.easingEnterCurve", {"easingEnter"}, 0),
    ("NumberAnimation { easing.type: tokens.easingEnter; easing.bezierCurve: tokens.curve }", {"easingEnter"}, 0),
    ("easing.type: tokens.easingPulse", {"easingEnter"}, 0),
    ("easing.type: tokens.easingExit\n// easing.bezierCurve 只写在注释里不算", {"easingExit"}, 1),
]


def bezier_self_test() -> int:
    failed = 0
    for src, bezier, want in BEZIER_SELF_TEST:
        got = len(bezier_pair_misses(src.splitlines(), bezier))
        if got != want:
            failed += 1
            print(f"FAIL D18 self-test: {src!r} 期望 {want} 实得 {got}")
    return failed


def block_self_test() -> int:
    failed = 0
    for src, want in ICON_IMAGE_SELF_TEST:
        got = sum(1 for b in icon_image_blocks(src) if "icons/" in b)
        if got != want:
            failed += 1
            print(f"FAIL D16 self-test: {src!r} 期望 {want} 实得 {got}")
    return failed


# D20 自测：(Tokens 源码片段, 期望违规条数)。判据必须既能抓到分叉，又不会误伤逐字一致的写法。
D20_SELF_TEST = [
    # 完全一致：0 违规
    ("""
    readonly property color bg: dark ? "#0b0c10" : "#eceef2"
    readonly property color text: dark ? "#e8eaee" : "#1b1f26"
    readonly property color accentDefault: dark ? "#e7b27c" : "#8a4a12"
    readonly property color swatchLightBg: "#eceef2"
    readonly property color swatchDarkBg: "#0b0c10"
    readonly property color swatchLightInk: "#1b1f26"
    readonly property color swatchDarkInk: "#e8eaee"
    readonly property color swatchLightAccent: "#8a4a12"
    readonly property color swatchDarkAccent: "#e7b27c"
    """, 0),
    # 浅色底与真实 bg 分叉 + 深色主色分叉：2 违规
    ("""
    readonly property color bg: dark ? "#0b0c10" : "#eceef2"
    readonly property color text: dark ? "#e8eaee" : "#1b1f26"
    readonly property color accentDefault: dark ? "#e7b27c" : "#8a4a12"
    readonly property color swatchLightBg: "#ffffff"
    readonly property color swatchDarkBg: "#0b0c10"
    readonly property color swatchLightInk: "#1b1f26"
    readonly property color swatchDarkInk: "#e8eaee"
    readonly property color swatchLightAccent: "#8a4a12"
    readonly property color swatchDarkAccent: "#b0701f"
    """, 2),
    # 少一个令牌：判据不得静默通过
    ("""
    readonly property color bg: dark ? "#0b0c10" : "#eceef2"
    """, 6),
]


def d20_self_test() -> int:
    failed = 0
    for src, want in D20_SELF_TEST:
        got = len(d20_failures(src))
        if got != want:
            failed += 1
            print(f"FAIL D20 self-test: 期望 {want} 实得 {got}（{src.strip()[:40]}…）")
    return failed


# D25 自测：(Tokens 源码片段, 期望违规条数)。
D25_SELF_TEST = [
    # 真值：两套主题 × 两个表面全部达标 → 0
    ("""
    readonly property color bg: dark ? "#0b0c10" : "#eceef2"
    readonly property color bgElevated: dark ? "#12141a" : "#ffffff"
    readonly property color textFaint: dark ? "#7d8288" : "#5f6673"
    """, 0),
    # 4.0.0 之前的值：深 3.91 / 3.69、浅 3.57 / 4.15，四个组合全红 → 4
    ("""
    readonly property color bg: dark ? "#0b0c10" : "#eceef2"
    readonly property color bgElevated: dark ? "#12141a" : "#ffffff"
    readonly property color textFaint: dark ? "#6b7076" : "#767d89"
    """, 4),
    # 缺令牌不得静默通过 → 1
    ("""
    readonly property color bg: dark ? "#0b0c10" : "#eceef2"
    """, 1),
]

# D26 自测（同上口径）。
D26_SELF_TEST = [
    # 真值：软底上 5.97 / 5.27，轨道≠强调、选中面不读 accent → 0
    ("""
    readonly property color bg: dark ? "#0b0c10" : "#eceef2"
    readonly property color accentDefault: dark ? "#cfa06a" : "#7a3d0a"
    readonly property color accentSoftDefault: dark ? "#33cfa06a" : "#337a3d0a"
    readonly property color switchOnTrackDefault: dark ? "#414348" : "#a06a3d"
    readonly property color chipActiveFill: accentSeedValid
                                           ? (dark ? "#2b3038" : "#ffffff")
                                           : chipActiveFillDefault
    readonly property color chipActiveInk: "#e8eaee"
    """, 0),
    # 轨道与强调色同值（整颗上色）→ 1
    ("""
    readonly property color bg: dark ? "#0b0c10" : "#eceef2"
    readonly property color accentDefault: dark ? "#cfa06a" : "#7a3d0a"
    readonly property color accentSoftDefault: dark ? "#33cfa06a" : "#337a3d0a"
    readonly property color switchOnTrackDefault: dark ? "#cfa06a" : "#a06a3d"
    readonly property color chipActiveFill: accentSeedValid
                                           ? (dark ? "#2b3038" : "#ffffff")
                                           : chipActiveFillDefault
    readonly property color chipActiveInk: "#e8eaee"
    """, 1),
    # 选中面又去读 accent（面线分离被推翻）→ 1
    ("""
    readonly property color bg: dark ? "#0b0c10" : "#eceef2"
    readonly property color accentDefault: dark ? "#cfa06a" : "#7a3d0a"
    readonly property color accentSoftDefault: dark ? "#33cfa06a" : "#337a3d0a"
    readonly property color switchOnTrackDefault: dark ? "#414348" : "#a06a3d"
    readonly property color chipActiveFill: accentSeedValid
                                           ? (dark ? Qt.rgba(accent.r, accent.g, accent.b, 0.20)
                                                   : accentFill)
                                           : chipActiveFillDefault
    readonly property color chipActiveInk: "#e8eaee"
    """, 1),
]


def d25_self_test() -> int:
    failed = 0
    for src, want in D25_SELF_TEST:
        got = len(d25_failures(src))
        if got != want:
            failed += 1
            print(f"FAIL D25 self-test: 期望 {want} 实得 {got}（{src.strip()[:40]}…）")
    return failed


def d26_self_test() -> int:
    failed = 0
    for src, want in D26_SELF_TEST:
        got = len(d26_failures(src))
        if got != want:
            failed += 1
            print(f"FAIL D26 self-test: 期望 {want} 实得 {got}（{src.strip()[:40]}…）")
    return failed


def self_test() -> int:
    failed = 0
    for line, want in SELF_TEST:
        got = [rule for rule, _ in line_hits(line)]
        if got != want:
            failed += 1
            print(f"FAIL self-test: {line!r} 期望 {want} 实得 {got}")
    for filename, line, want in COLOR_SELF_TEST:
        got = [rule for rule, _ in color_hits(filename, line)]
        if got != want:
            failed += 1
            print(f"FAIL color self-test: ({filename}) {line!r} 期望 {want} 实得 {got}")
    failed += block_self_test()
    failed += bezier_self_test()
    failed += d20_self_test()
    failed += d25_self_test()
    failed += d26_self_test()
    d17_fails = self_test_d17()
    if d17_fails:
        failed += len(d17_fails)
        for msg in d17_fails:
            print(f"FAIL {msg}")
    total = (len(SELF_TEST) + len(COLOR_SELF_TEST) + len(ICON_IMAGE_SELF_TEST)
             + len(BEZIER_SELF_TEST) + len(D20_SELF_TEST)
             + len(D25_SELF_TEST) + len(D26_SELF_TEST) + 4)
    if failed:
        print(f"check_design_tokens: self-test {total - failed}/{total} 通过，{failed} 条不符")
        return 1
    print(f"check_design_tokens: self-test {total}/{total} 通过（D11–D26 命中与豁免口径）")
    return 0


def main() -> int:
    if "--self-test" in sys.argv:
        return self_test()

    # 判据先自证：D11/D12 的命中与豁免口径一旦被改坏，后面扫 30 个文件也判不出错。
    self_test_result = self_test()
    if self_test_result:
        return self_test_result

    tokens = load_tokens()
    bezier = bezier_tokens(TOKENS_FILE.read_text(encoding="utf-8")) if TOKENS_FILE.is_file() else set()
    failures: list[str] = []
    checked = 0

    # 令牌文件本身先查：颜色必须深/浅双值（D14）。这一条要是漏了，
    # 界面上永远只有一套配色，而所有调用点看起来都是「用了令牌」的。
    if TOKENS_FILE.is_file():
        token_source = TOKENS_FILE.read_text(encoding="utf-8")
        token_lines = token_source.splitlines()
        for i, line in enumerate(token_lines):
            if exempted(token_lines, i):
                continue
            for rule, msg in color_hits(TOKENS_FILE.name, line):
                failures.append(f"qml/tokens/Tokens.qml:{i + 1} {rule} {msg}")
        # D17：派生令牌（强调色、控制条底板）D14 管不到，交对比度判据接手。
        for msg in d17_failures(token_source):
            failures.append(f"qml/tokens/Tokens.qml {msg}")

    for path in sorted(QML.rglob("*.qml")):
        if path == TOKENS_FILE:
            continue
        checked += 1
        rel = path.relative_to(ROOT)
        text = path.read_text(encoding="utf-8")
        lines = text.splitlines()
        is_component = path.parent.name == "components"
        has_hitpad = "tokens.hitPad" in text

        # D16：单色图标必须走 IconButton / TintedIcon（MultiEffect 着色）。
        # 裸 Image 显示 #e8eaee 描边 SVG，在浅色主题的近白底板上等于隐形。
        if path.name != "TintedIcon.qml":
            for block in icon_image_blocks(text):
                if "icons/" in block:
                    line_no = text[:text.index(block)].count("\n") + 1
                    failures.append(
                        f"{rel}:{line_no} D16 裸 Image 显示单色图标（改用 IconButton / TintedIcon）"
                    )

        # D18：Bezier 曲线令牌必须配 bezierCurve，否则动画退化成直线且不报错。
        for line_no, msg in bezier_pair_misses(lines, bezier):
            failures.append(f"{rel}:{line_no} D18 {msg}")

        for i, line in enumerate(lines):
            if exempted(lines, i) or line.strip().startswith("//"):
                continue

            for prop in SPACING_PROPS + TYPE_PROPS + SHAPE_PROPS:
                lit, raw = prop_value(line, prop)
                if raw is None:
                    continue
                branch = [v for v in re.findall(r"[?:]\s*(-?\d+(?:\.\d+)?)", raw) if float(v) != 0]
                if branch:
                    failures.append(f"{rel}:{i + 1} D1 {prop} 三元分支裸写数值（{raw}）")
                if lit is None:
                    continue
                if lit in {"0", "0.0"}:
                    continue
                failures.append(f"{rel}:{i + 1} D1 {prop} 裸写 {lit}（应为 tokens.space*/font*/radius*/stroke）")
                if prop == "font.pixelSize" and raw not in FONT_TOKENS:
                    failures.append(f"{rel}:{i + 1} D4 字号 {raw} 不在阶梯内")
                if prop == "radius" and raw.startswith("tokens.") and raw[7:] not in RADIUS_TOKENS:
                    failures.append(f"{rel}:{i + 1} D1 radius 取值 {raw} 不在圆角阶梯内")

            if is_component:
                for prop in CONTROL_PROPS:
                    lit, _ = prop_value(line, prop)
                    if lit is not None and lit not in {"0", "0.0"}:
                        failures.append(f"{rel}:{i + 1} D2 {prop} 裸写 {lit}（组件尺寸须用令牌）")

            for color in STATE_COLORS:
                if '"%s"' % color in line.lower():
                    failures.append(f"{rel}:{i + 1} D3 状态色裸写 {color}（应为 tokens.state*/scrim/layer*）")

            m = re.search(r"(?:width|height)\s*(?:>=|<=|>|<)\s*(\d+)(?![\w.])", line)
            if m and m.group(1) in BP_LITERALS:
                failures.append(f"{rel}:{i + 1} D6 断点裸写 {m.group(1)}（应为 tokens.bp*）")

            if re.search(r"windowRadius\s*[-+]", line):
                failures.append(
                    f"{rel}:{i + 1} D10 窗口圆角不得做偏移（窗口外框已交给系统，"
                    f"QML 不再自绘窗口级描边）"
                )

            # D11/D12 动效时长与曲线只认令牌（判据与自测共用 line_hits，避免两套实现漂移）。
            for rule, msg in line_hits(line.split("//")[0]):
                failures.append(f"{rel}:{i + 1} {rule} {msg}")

            # D15：令牌之外的颜色字面量一律判红，只放行内容数据值。
            for rule, msg in color_hits(path.name, line):
                failures.append(f"{rel}:{i + 1} {rule} {msg}")

            # 形如 `property int panelRadius: 18` 的裸圆角默认值同样算裸值（0 为直角，允许）。
            radius_lit = re.search(
                r"\b\w*[Rr]adius\w*\s*:\s*(-?\d+(?:\.\d+)?)\s*(?://.*)?$",
                line.split("//")[0],
            )
            if radius_lit and radius_lit.group(1) not in {"0", "0.0"}:
                failures.append(
                    f"{rel}:{i + 1} D1 圆角属性裸写 {radius_lit.group(1)}（应为 tokens.radius*）"
                )

            for name in TOKEN_REF_RE.findall(line):
                if name not in tokens:
                    failures.append(f"{rel}:{i + 1} D5 令牌 tokens.{name} 未在 Tokens.qml 声明")

        if is_component:
            used_radii = {n for n in RADIUS_TOKENS if re.search(r"tokens\.%s\b" % n, text)}
            if len(used_radii) > 1 and "token-exempt" not in text:
                failures.append(
                    f"{rel}:1 D9 同一组件内并存 {sorted(used_radii)} 多档圆角"
                    f"（同一控件族只允许一档；确需例外写 // token-exempt: 原因）"
                )

            m = re.search(r"^\s*implicitHeight\s*:\s*tokens\.(\w+)", text, re.MULTILINE)
            if m and not has_hitpad:
                name = m.group(1)
                value = tokens.get(name, "")
                if name in HEIGHT_EXEMPT:
                    pass
                elif re.match(r"^\d+$", value) and int(value) < int(tokens.get("minHit", "26")):
                    failures.append(
                        f"{rel}:1 D7 控件高度 tokens.{name}={value} < minHit，"
                        f"且未用 anchors.margins: -tokens.hitPad 扩大命中区"
                    )

    # D20：明暗小样 ↔ 真实令牌逐字一致（小样是「切过去长什么样」的唯一证据）。
    for msg in d20_failures(token_source):
        failures.append(msg)
    # D21：图形化结构不得回退（存储页堆叠条 / 最小段宽 / 只读轨）。
    for msg in d21_failures(ROOT):
        failures.append(msg)
    # D25：淡字必须 ≥ 4.5（11px 小字压在上面是读不读得出来的问题）。
    for msg in d25_failures(token_source):
        failures.append(msg)
    # D26：强调色压在混合面上 ≥ 4.5，且选中态不许三重着色。
    for msg in d26_failures(token_source):
        failures.append(msg)

    # D8 窗口圆角只有一个来源（QML 令牌阶梯），三套主题只能在这个阶梯里选值。
    ladder = {v.strip() for v in (tokens.get(n, "") for n in RADIUS_TOKENS)}
    ladder = {v for v in ladder if re.match(r"^\d+$", v)}
    tr = ROOT / "src/theme/ThemeRegistry.cpp"
    if tr.is_file():
        body = tr.read_text(encoding="utf-8")
        m = re.search(r"int ThemeRegistry::windowRadius\(.*?\n\}", body, re.S)
        if m:
            body_txt = m.group(0)
            named = re.findall(r"return\s+RadiusTokens::(\w+)\s*;", body_txt)
            numeric = re.findall(r"return\s+(\d+)\s*;", body_txt)
            # D8a 只能写具名常量。字面量能过「值在阶梯内」这条老判据，却判不出
            # 用的是哪一档：把 A 的 12 换成 8 依然绿，但外框圆角与内部卡片就不同心了。
            for v in numeric:
                failures.append(
                    f"src/theme/ThemeRegistry.cpp D8 窗口圆角写死字面量 {v}，"
                    f"应改为 RadiusTokens::<档位>（由 gen_radius_tokens.py 从 Tokens.qml 生成）"
                )
            cpp_to_qml = {"xs": "radiusXS", "chip": "radiusChip", "s": "radiusS",
                          "m": "radiusM", "l": "radiusL"}
            for name in named:
                qml_name = cpp_to_qml.get(name)
                if qml_name is None:
                    failures.append(
                        f"src/theme/ThemeRegistry.cpp D8 引用了未知圆角档位 RadiusTokens::{name}"
                    )
                elif not re.match(r"^\d+$", tokens.get(qml_name, "").strip()):
                    # 判「Tokens.qml 里这一档有没有数字值」，而不是比对 RADIUS_TOKENS 集合：
                    # 后者不含 radiusChip（它是链路节点档），拿它当全集会把合法档位判红。
                    failures.append(
                        f"src/theme/ThemeRegistry.cpp D8 RadiusTokens::{name} 在 Tokens.qml "
                        f"里找不到对应档位 {qml_name} 的数字值"
                    )
            # D8b 外框弧只能取 **DWM 真在画的两档**（T-84）。DWM 只有 ROUND 逻辑 8、
            # ROUNDSMALL 逻辑 4，传 12/18 也是画 8；旧判据「值在阶梯内即可」等于允许写
            # 不生效的值（A 写 12、B 写 8、C 写 18，屏幕上 A/C 和 B 一样是 8）。
            # 现在把令牌与 SystemChrome.h 的常量绑在一起判，写错档直接红。
            sc = ROOT / "src/window/SystemChrome.h"
            tier_names = {"kDwmCornerLogical": "radiusS", "kDwmCornerSmallLogical": "radiusXS"}
            if sc.is_file():
                sc_txt = sc.read_text(encoding="utf-8")
                for key, qml_name in tier_names.items():
                    mnum = re.search(key + r"\s*=\s*(\d+)", sc_txt)
                    if not mnum:
                        failures.append(f"src/window/SystemChrome.h D8 缺 {key} 常量")
                    elif tokens.get(qml_name, "").strip() != mnum.group(1):
                        failures.append(
                            f"D8 {key}={mnum.group(1)} 与 Tokens.qml {qml_name}="
                            f"{tokens.get(qml_name, '')} 不一致：外框弧口径必须同源"
                        )
            else:
                failures.append("D8 找不到 src/window/SystemChrome.h：外框档位常量只有一个来源")
            dwm_tiers = {"xs", "s"}  # 与上面两张表一一对应
            for name in named:
                if name not in dwm_tiers:
                    failures.append(
                        f"src/theme/ThemeRegistry.cpp D8 外框圆角用了 RadiusTokens::{name}，"
                        f"DWM 只画 8（radiusS）/4（radiusXS）两档，写别的档在 Win11 上不生效"
                    )
            # D8c 三套皮肤必须同档（4.9.0-beta12 / T-98 改口径）。旧判据是「不许全占同一档」，
            # 逼着至少一套走 ROUNDSMALL，结果同一个窗口换个布局窗角就小一圈——外框由系统给，
            # 不该承担皮肤识别。现在反过来判：三个 return 分支出现两个不同档位就红，
            # 皮肤区别只能落在内层令牌上。
            if len(named) >= 2 and len(set(named)) > 1:
                failures.append(
                    "src/theme/ThemeRegistry.cpp D8 三套主题外框档位不一致：%s"
                    "（外框统一 ROUND 8，皮肤区别交给内层令牌）" % named
                )
            if not named and not numeric:
                failures.append(
                    "src/theme/ThemeRegistry.cpp D8 windowRadius 没有任何 return 分支"
                )
    sw = ROOT / "src/window/SettingsWindow.cpp"
    if sw.is_file() and "ThemeRegistry::windowRadius" not in sw.read_text(encoding="utf-8"):
        failures.append(
            "src/window/SettingsWindow.cpp D8 设置窗另维护了第二张圆角表"
            "（应与主窗共用 ThemeRegistry::windowRadius）"
        )

    print(f"check_design_tokens: scanned {checked} QML files, {len(tokens)} tokens")
    if failures:
        for f in failures:
            print("FAIL " + f)
        print(f"check_design_tokens: {len(failures)} violation(s)")
        return 1
    print("check_design_tokens: OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
