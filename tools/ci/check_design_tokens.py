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
    "floatOn", "floatOnMuted", "floatAccent", "badgeBg",
    "dangerHover", "dangerHoverText",
    # 有画面时舞台永远是黑场：视频黑边、字幕、封面白素材都按深底设计，
    # 跟着界面明暗变会把画面框成一块发灰的相框。
    "stageVideo",
}
HEX_COLOR_RE = re.compile(r'"#[0-9a-fA-F]{3,8}"')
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
]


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


def block_self_test() -> int:
    failed = 0
    for src, want in ICON_IMAGE_SELF_TEST:
        got = sum(1 for b in icon_image_blocks(src) if "icons/" in b)
        if got != want:
            failed += 1
            print(f"FAIL D16 self-test: {src!r} 期望 {want} 实得 {got}")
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
    total = len(SELF_TEST) + len(COLOR_SELF_TEST) + len(ICON_IMAGE_SELF_TEST)
    if failed:
        print(f"check_design_tokens: self-test {total - failed}/{total} 通过，{failed} 条不符")
        return 1
    print(f"check_design_tokens: self-test {total}/{total} 通过（D11–D16 命中与豁免口径）")
    return 0


def main() -> int:
    if "--self-test" in sys.argv:
        return self_test()

    # 判据先自证：D11/D12 的命中与豁免口径一旦被改坏，后面扫 30 个文件也判不出错。
    self_test_result = self_test()
    if self_test_result:
        return self_test_result

    tokens = load_tokens()
    failures: list[str] = []
    checked = 0

    # 令牌文件本身先查：颜色必须深/浅双值（D14）。这一条要是漏了，
    # 界面上永远只有一套配色，而所有调用点看起来都是「用了令牌」的。
    if TOKENS_FILE.is_file():
        token_lines = TOKENS_FILE.read_text(encoding="utf-8").splitlines()
        for i, line in enumerate(token_lines):
            if exempted(token_lines, i):
                continue
            for rule, msg in color_hits(TOKENS_FILE.name, line):
                failures.append(f"qml/tokens/Tokens.qml:{i + 1} {rule} {msg}")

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

    # D8 窗口圆角只有一个来源（QML 令牌阶梯），三套主题只能在这个阶梯里选值。
    ladder = {v.strip() for v in (tokens.get(n, "") for n in RADIUS_TOKENS)}
    ladder = {v for v in ladder if re.match(r"^\d+$", v)}
    tr = ROOT / "src/theme/ThemeRegistry.cpp"
    if tr.is_file() and ladder:
        body = tr.read_text(encoding="utf-8")
        m = re.search(r"int ThemeRegistry::windowRadius\(.*?\n\}", body, re.S)
        if m:
            for v in re.findall(r"return\s+(\d+)\s*;", m.group(0)):
                if v not in ladder:
                    failures.append(
                        f"src/theme/ThemeRegistry.cpp D8 窗口圆角 {v} 不在 Token 阶梯 "
                        f"{sorted(ladder, key=int)} 内"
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
