#!/usr/bin/env python3
"""MouseArea 进出信号签名门禁（4.9.0-beta26 / T-116）。

存在理由（2026-12-31 真事）：进度条悬停预览在 `MouseArea.onEntered` 里写了
`function (mouse) { ... mouse.x }`，但 Qt 6.9 的 `MouseArea::entered()` 是**无参信号**
（`qquickmousearea_p.h: void entered();`），进入轨道那一刻 `mouse` 是 undefined，
读 `mouse.x` 抛 TypeError，hoverRatio 没写上——光标停住不再产生 onPositionChanged
时预览根本不出现（QML 运行时异常不写 palune.log，所以一直没人看见）。

判据：`qml/` 下每个 `MouseArea { ... }` 块内，`onEntered` / `onExited` 不得声明形参
（DropArea / DragHandler 的 entered 带参数，不在本判据范围）。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"
BAD = re.compile(r"\bon(?:Entered|Exited)\s*:\s*function\s*\(\s*[A-Za-z_$][\w$]*")


def strip_line(line: str) -> str:
    """去掉行注释与字符串字面量，避免注释里的花括号干扰块计数。"""
    out = []
    i = 0
    in_str = None
    while i < len(line):
        ch = line[i]
        if in_str:
            if ch == "\\" and i + 1 < len(line):
                i += 2
                continue
            if ch == in_str:
                in_str = None
            i += 1
            continue
        if ch in ('"', "'"):
            in_str = ch
            i += 1
            continue
        if ch == "/" and i + 1 < len(line) and line[i + 1] == "/":
            break
        out.append(ch)
        i += 1
    return "".join(out)


def mousearea_blocks(text: str) -> list[tuple[int, str]]:
    """返回 (起始行号, 块文本) 的 MouseArea 块列表（简化花括号匹配）。"""
    lines = text.splitlines()
    blocks: list[tuple[int, str]] = []
    i = 0
    while i < len(lines):
        if re.search(r"\bMouseArea\s*\{", lines[i]):
            start = i
            depth = 0
            buf: list[str] = []
            while i < len(lines):
                clean = strip_line(lines[i])
                depth += clean.count("{") - clean.count("}")
                buf.append(lines[i])
                i += 1
                if depth <= 0:
                    break
            blocks.append((start + 1, "\n".join(buf)))
            continue
        i += 1
    return blocks


def main() -> int:
    failures: list[str] = []
    count = 0
    for path in sorted(QML.rglob("*.qml")):
        text = path.read_text(encoding="utf-8")
        for start, block in mousearea_blocks(text):
            count += 1
            for offset, line in enumerate(block.splitlines()):
                if BAD.search(strip_line(line)):
                    rel = path.relative_to(ROOT).as_posix()
                    failures.append(
                        f"{rel}:{start + offset} MouseArea 的 onEntered/onExited 是无参信号，"
                        f"不能声明形参（改用 mouseX/pressed 等属性）"
                    )
    if failures:
        print(f"MouseArea 进出信号签名判据未通过 {len(failures)} 条：")
        for item in failures:
            print("  " + item)
        return 1
    print(f"MouseArea 进出信号签名判据通过：{count} 个 MouseArea 块均未给无参信号声明形参")
    return 0


if __name__ == "__main__":
    sys.exit(main())
