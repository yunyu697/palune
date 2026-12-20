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


def self_test() -> int:
    failed = 0
    for line, want in SELF_TEST:
        got = [rule for rule, _ in line_hits(line)]
        if got != want:
            failed += 1
            print(f"FAIL self-test: {line!r} 期望 {want} 实得 {got}")
    total = len(SELF_TEST)
    if failed:
        print(f"check_design_tokens: self-test {total - failed}/{total} 通过，{failed} 条不符")
        return 1
    print(f"check_design_tokens: self-test {total}/{total} 通过（D11/D12/D13 命中与豁免口径）")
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

    for path in sorted(QML.rglob("*.qml")):
        if path == TOKENS_FILE:
            continue
        checked += 1
        rel = path.relative_to(ROOT)
        text = path.read_text(encoding="utf-8")
        lines = text.splitlines()
        is_component = path.parent.name == "components"
        has_hitpad = "tokens.hitPad" in text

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
