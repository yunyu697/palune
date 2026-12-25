#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""设置项「?」定位检查：说明问号必须紧贴标签，不许交给布局引擎分配余量。

为什么需要它：4.1.2 之前 labelGroup 是「钉宽 260 的 RowLayout」，注释写的是
「钉住之后问号落在同一条竖线上」，实际 QML 的 RowLayout 在没有 fillWidth 子项时
会把多余空间摊给各格——容器 260、标签 26、问号 16 时问号落在 x=164 而不是 34。
机侧实测（1500×950 机侧图）：标签右缘到问号左缘 134px（音量）、150px（输出设备）、
147px（下混归一化），既没贴住标签，也没排成一条线。QML 门禁与截图门禁都只看
「控件列对不对齐」，没人管问号落点，于是这个偏差一路活到 4.1.1。

判定（全部结构判据，改回任一形态即红）：
  D1  labelGroup 是 Item，不是 RowLayout/Row
  D2  labelGroup 内有一层 Row（id: labelInner）承载「标签 + 问号」
  D3  该 Row 用 anchors.left: parent.left 贴左（不靠 Layout 分配）
  D4  该 Row 的 spacing 是 tokens.spaceS（问号与标签同一个缝，全站一致）
  D5  labelGroup 内没有 Layout.fillWidth（有它就会把余量再摊回来）
  D6  hintBadge 不写 Layout.alignment（普通 Row 不认附加属性，写了说明它又被
      当成 Layout 子项用了）
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ROW_QML = ROOT / "qml" / "components" / "SettingRow.qml"
TOKENS_QML = ROOT / "qml" / "tokens" / "Tokens.qml"


def parse_int_prop(text: str, name: str) -> int | None:
    m = re.search(r"readonly\s+property\s+int\s+%s\s*:\s*(\d+)" % re.escape(name), text)
    return int(m.group(1)) if m else None


def block(text: str, start_pattern: str) -> str:
    """从 start_pattern 命中的那一行起，按花括号配平取出整块"""
    m = re.search(start_pattern, text)
    if not m:
        return ""
    i = text.find("{", m.start())
    if i < 0:
        return ""
    depth = 0
    for j in range(i, len(text)):
        c = text[j]
        if c == "{":
            depth += 1
        elif c == "}":
            depth -= 1
            if depth == 0:
                return text[m.start():j + 1]
    return ""


def main() -> int:
    if not ROW_QML.exists():
        print(f"找不到 {ROW_QML}", file=sys.stderr)
        return 2
    text = ROW_QML.read_text(encoding="utf-8", errors="replace")
    tokens = TOKENS_QML.read_text(encoding="utf-8", errors="replace") if TOKENS_QML.exists() else ""
    gap = parse_int_prop(tokens, "spaceS")

    problems: list[str] = []

    label_group = block(text, r"id:\s*labelGroup")
    if not label_group:
        problems.append("D1 labelGroup 未找到（SettingRow 结构被改过？）")
    else:
        if re.search(r"RowLayout\s*\{\s*\n\s*id:\s*labelGroup", text):
            problems.append("D1 labelGroup 又变回 RowLayout（余量会被摊给各格，问号被推走）")
        elif not re.search(r"Item\s*\{\s*\n\s*id:\s*labelGroup", text):
            problems.append("D1 labelGroup 不是 Item")

        if not re.search(r"Row\s*\{\s*\n\s*id:\s*labelInner", text):
            problems.append("D2 labelGroup 里没有 id: labelInner 的 Row")

        if "Layout.fillWidth" in label_group:
            problems.append("D5 labelGroup 里出现 Layout.fillWidth（余量会再被摊回来）")

    inner = block(text, r"id:\s*labelInner")
    if not inner:
        problems.append("D2 labelInner 未找到")
    else:
        if not re.search(r"Row\s*\{\s*\n\s*id:\s*labelInner", text):
            problems.append("D2 labelInner 不是 Row（普通行排，不参与布局分配）")
        if not re.search(r"anchors\.left\s*:\s*parent\.left", inner):
            problems.append("D3 labelInner 没有 anchors.left: parent.left（会被布局重新分配）")
        sp = re.search(r"spacing\s*:\s*([\w.]+)", inner)
        if not sp:
            problems.append("D4 labelInner 没有 spacing")
        elif sp.group(1) != "tokens.spaceS":
            problems.append(f"D4 labelInner 的 spacing 是 {sp.group(1)}，应为 tokens.spaceS")

    badge = block(text, r"id:\s*hintBadge")
    if not badge:
        problems.append("hintBadge 未找到")
    elif "Layout.alignment" in badge:
        problems.append("D6 hintBadge 又写了 Layout.alignment（说明它被当 Layout 子项用了）")

    kind = "缺失"
    if re.search(r"RowLayout\s*\{\s*\n\s*id:\s*labelGroup", text):
        kind = "RowLayout"
    elif re.search(r"Item\s*\{\s*\n\s*id:\s*labelGroup", text):
        kind = "Item"
    print(f"设置项问号：labelGroup={kind}；"
          f"间隙=spaceS={gap if gap is not None else '?'}px")
    if problems:
        for p in problems:
            print(f"  ✗ {p}")
        return 1
    print("  通过：6 条结构判据全绿（问号紧贴标签，不参与布局余量分配）")
    return 0


if __name__ == "__main__":
    sys.exit(main())