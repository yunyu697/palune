#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""控制条不透明度检查：这一项只许改底板，不许把控件一起带淡。

为什么需要它：用户在 4.1.2 报「调的是控制条背景透明度，结果控件也跟着变淡」。
代码层实测（0.95 / 0.75 两份配置各拍一张控制条，量 8 个图标的峰值亮度）：
峰值完全相同（515 / 635），均值差 ≤0.3，只有底板中位色从 (16,18,22) 变到 (15,16,20)。
也就是说 `chromeOpacity` 本身只进 `tokens.chromePlate` 的 alpha。但这条约束
现在只靠「令牌层那一个式子」维持：任何人下次为了让控制条更透，直接把
`opacity: tokens.chromeOpacity` 挂到控制条根项上，控件就会真的整条变淡，
而 QML 门禁与截图门禁都不会红。这里把它钉成结构判据。

顺带钉住设置项端点：滑杆必须从对比度下限起步、读用户值。4.1.2 之前
`value: tokens.chromeOpacity`（夹取后的值）+ 值域 0.05–1.00，导致滑杆
70% 的行程落在夹取区里：拖动没反应，松手又弹回 75%，看起来就是「滑杆失灵」。

判定（全部结构判据，改回任一形态即红）：
  D1  Tokens.qml 的 chromePlate 用 chromeOpacity 做 alpha（底板是唯一消费者）
  D2  除 Tokens.qml 外，任何 QML 都不把 chromeOpacity 直接赋给 opacity
  D3  三套布局的控制条根项里没有 tokens.chromeOpacity
  D4  设置项滑杆的 value 读 tokens.chromeOpacityPref（不是夹取后的 chromeOpacity）
  D5  设置项滑杆的 minValue 是 tokens.chromeOpacityFloor（行程从下限起步）
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"
TOKENS_QML = QML / "tokens" / "Tokens.qml"
# T-122：设置页拆到 qml/settings/，通用页的滑杆在 SettingsPageGeneral.qml。
SETTINGS_FILES = [QML / "SettingsPanel.qml"] + sorted((QML / "settings").glob("*.qml"))
BAR_FILES = {
    "A": (QML / "layouts" / "LayoutA" / "LayoutA.qml", "bottomBar"),
    "C": (QML / "layouts" / "LayoutC" / "LayoutC.qml", "capsule"),
}


def block(text: str, start_pattern: str) -> str:
    """取 `id: xxx` 所归属的那个 QML 块。

    声明块的 `{` 在 id 之前（`Rectangle {\\n  id: bottomBar`），所以先向前跳过空白，
    确认遇到的是 `{`，再从那个位置配平；向后找 `{` 会落进第一个子块，判据就失效了。
    """
    m = re.search(start_pattern, text)
    if not m:
        return ""
    j = m.start() - 1
    while j >= 0 and text[j] in " \t\r\n":
        j -= 1
    if j < 0 or text[j] != "{":
        return ""
    depth = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return text[j:k + 1]
    return ""


def property_lines(text: str, name: str) -> str:
    """取一个属性声明连同它的续行（冒号后可以换行、缩进继续）"""
    m = re.search(r"property\s+[\w.]+\s+%s\s*:" % re.escape(name), text)
    if not m:
        return ""
    tail = text[m.start():]
    out: list[str] = []
    for line in tail.splitlines():
        if out and line.strip() and not line.startswith(" ") and not line.startswith("\t"):
            break
        out.append(line)
        if line.rstrip().endswith(")"):
            break
        if len(out) > 6:
            break
    return "\n".join(out)


def main() -> int:
    problems: list[str] = []

    tokens = TOKENS_QML.read_text(encoding="utf-8", errors="replace")
    plate = property_lines(tokens, "chromePlate")
    if not plate:
        problems.append("D1 Tokens.qml 里找不到 chromePlate 定义")
    elif "chromeOpacity" not in plate:
        problems.append("D1 chromePlate 不再用 chromeOpacity 做 alpha（底板不是由这一项驱动的？）")

    # D2：全仓扫一遍，chromeOpacity 只许出现在 Tokens.qml 与 SettingsPanel 的设置行
    offenders: list[str] = []
    for path in QML.rglob("*.qml"):
        if path == TOKENS_QML or path in SETTINGS_FILES:
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for idx, line in enumerate(text.splitlines(), start=1):
            if "chromeOpacity" not in line:
                continue
            offenders.append(f"{path.relative_to(ROOT)}:{idx}: {line.strip()}")
    if offenders:
        problems.append("D2 chromeOpacity 出现在不该出现的地方（只许进底板 alpha）：\n    "
                        + "\n    ".join(offenders))

    # D3：三套布局的控制条根项不许直接吃 chromeOpacity
    for theme, (path, bar_id) in BAR_FILES.items():
        if not path.exists():
            problems.append(f"D3 找不到 {path}")
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        bar = block(text, r"id:\s*%s\b" % re.escape(bar_id))
        if not bar:
            problems.append(f"D3 {path.name} 里找不到控制条根项 id: {bar_id}")
            continue
        if "chromeOpacity" in bar:
            problems.append(f"D3 {theme} 布局控制条（{bar_id}）直接用了 chromeOpacity（控件会整条变淡）")

    # D4 / D5：设置项端点
    settings = "\n".join(p.read_text(encoding="utf-8", errors="replace")
                         for p in SETTINGS_FILES if p.is_file())
    row = block(settings, r'label:\s*qsTr\("控制条背景不透明度"\)')
    if not row:
        problems.append("D4 找不到「控制条背景不透明度」设置行")
    else:
        if not re.search(r"value\s*:\s*tokens\.chromeOpacityPref\b", row):
            problems.append("D4 滑杆的 value 不是 tokens.chromeOpacityPref（读夹取后的值会松手弹回）")
        if not re.search(r"minValue\s*:\s*tokens\.chromeOpacityFloor\b", row):
            problems.append("D5 滑杆没有把 minValue 设成 tokens.chromeOpacityFloor（行程会落进夹取区）")

    print("控制条不透明度：只驱动底板 alpha；滑杆值域 = floor..1.00")
    if problems:
        for p in problems:
            print(f"  ✗ {p}")
        return 1
    print("  通过：5 条结构判据全绿（控件不随底板变淡，滑杆无死区）")
    return 0


if __name__ == "__main__":
    sys.exit(main())