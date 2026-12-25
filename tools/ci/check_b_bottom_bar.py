#!/usr/bin/env python3
"""B 布局底条：横向铺满「视频区」，只在右列处让位，条与列之间不留空白。

两个版本的教训叠在一起：

* 4.1.3 之前底条铺到窗口右缘。同一根条横跨两种底（左段压黑场、右段压不透明的右列），
  alpha 叠出两截色，在列边界硬接。
* 4.1.4 把条压成固定 720 宽的短条来躲这个坑，宽窗下条右边空出一大片。
  用户的意图是「给右侧面板让位」，不是「做一根短条」。

现在的正确形态：左让 `barGap`、右让 `columnReserve + barGap`，宽度跟视频区走。
整条仍只落在黑场上（不会两截色），也不会留下空白。

判据（结构层）：
  D1 controlBar 若锚 right，则必须有 rightMargin 且其中含 columnReserve（让位给右列）
  D2 controlBar 不许写死像素宽度上限（barMaxWidth 这类）——那会退回 4.1.4 的短条
  D3 techBar 的 width 必须绑 controlBar.width（同宽）
  D4 两者都必须锚左并带 leftMargin
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TARGET = ROOT / "qml" / "layouts" / "LayoutB" / "LayoutB.qml"


def block(text: str, ident: str) -> str:
    """取 `id: ident` 所在对象的声明块。

    QML 里 `{` 在 `id:` **之前**，所以从 id 位置向**前**找最近的 `{`，再向后配平。
    """
    m = re.search(rf"\bid:\s*{re.escape(ident)}\s*$", text, re.M)
    if not m:
        raise SystemExit(f"找不到 id: {ident}")
    start = text.rfind("{", 0, m.start())
    if start < 0:
        raise SystemExit(f"id: {ident} 前没有 {{")
    depth = 0
    for i in range(start, len(text)):
        ch = text[i]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return text[start + 1:i]
    raise SystemExit(f"id: {ident} 的块没有闭合")


def code_only(body: str) -> str:
    return "\n".join(line.split("//")[0] for line in body.splitlines())


def main() -> int:
    if not TARGET.is_file():
        print(f"FAIL 缺文件 {TARGET}")
        return 1
    text = TARGET.read_text(encoding="utf-8")
    problems: list[str] = []

    try:
        ctrl = code_only(block(text, "controlBar"))
        tech = code_only(block(text, "techBar"))
    except SystemExit as exc:
        print(f"FAIL {exc}")
        return 1

    # D1：铺满可以，但右缘必须让位给列
    if re.search(r"\bright\s*:\s*parent\.right\b", ctrl):
        if not re.search(r"\brightMargin\s*:[^\n]*columnReserve", ctrl):
            problems.append("D1 controlBar 锚了 right 却没按 columnReserve 让位（压到右列上，两截色回来）")

    # D2：不许又退回固定像素宽度的短条
    if re.search(r"barMaxWidth|\bwidth\s*:\s*\d{3,}\b", ctrl):
        problems.append("D1 controlBar 写死了像素宽度上限（宽窗下会在条与列之间留一大片空白）")

    # D3
    if not re.search(r"\bwidth\s*:\s*controlBar\.width\b", tech):
        problems.append("D1 techBar 的 width 没绑 controlBar.width（两套宽度错位）")

    # D4
    for name, body in (("controlBar", ctrl), ("techBar", tech)):
        if not re.search(r"\bleft\s*:\s*parent\.left\b", body):
            problems.append(f"D1 {name} 没锚左")
        if not re.search(r"\bleftMargin\s*:", body):
            problems.append(f"D1 {name} 没有 leftMargin（贴边）")

    if problems:
        print("FAIL")
        for p in problems:
            print("  " + p)
        return 1

    print("  通过：B 底条 4 条结构判据全绿（铺满视频区、右列让位、不留空白）")
    return 0


if __name__ == "__main__":
    sys.exit(main())