#!/usr/bin/env python3
"""设置窗几何判据：窗口尺寸不得随皮肤分叉。

为什么单开一条闸：4.9.0-beta1 实测「切到 C 皮肤时设置窗变小、右侧控件被裁」，
根因是 `SettingsWindow::sizeForTheme()` 里一张按皮肤分叉的尺寸表（A 1020×660 /
B 1080×660 / C 560×452）。那张表来自「C = 右下角弹出卡」的旧形态，而设置页内容
只有一套排版：560 宽塞不下三档分段控件，右侧被窗口边缘裁掉。
换皮肤只该改配色、圆角、材质与内距，**不该改窗口尺寸**。

判据（静态，读源码）：
G1 `sizeForTheme()` 里只允许一个 `return QSize(...)`，且函数体内不得出现按皮肤的分叉。
G2 允许 `theme` 形参存在（调用点很多），但必须显式 `Q_UNUSED`，否则读代码的人会以为它在用。
G3 `maxWidthForTheme()` 同理不得按皮肤分叉——否则「上限随皮肤变」会以另一种形式让窗口跳尺寸。
G4 通用页布局卡容器（`themeRow` 的父 `Item`）必须 `Layout.fillWidth: true`：ColumnLayout 里不带它宽度就是 0，
   `cardW` 会夹到 72、Row 按 0 宽居中，两张卡只剩一张缩在内容区左侧（T-125）。
G5 所有 QML 里位于 ColumnLayout / RowLayout 中的直接 `Item` 子项：只要子项依赖 `parent.width`、右缘锚点或
   水平居中，就必须显式给出 `Layout.fillWidth: true` / `Layout.preferredWidth` / `Layout.minimumWidth`；
   否则布局器给宽度 0，子项不画却仍按 `Layout.preferredHeight` 留出一块空白（T-126 音频页五张图曾全空）。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
SRC = ROOT / "src" / "window" / "SettingsWindow.cpp"
GENERAL = ROOT / "qml" / "settings" / "SettingsPageGeneral.qml"
QML_ROOT = ROOT / "qml"


def strip_qml(src: str) -> str:
    """去掉注释与字符串内容，避免大括号/关键字出现在注释或文案里误判。"""
    out: list[str] = []
    i, n = 0, len(src)
    while i < n:
        c = src[i]
        nxt = src[i + 1] if i + 1 < n else ""
        if c == "/" and nxt == "/":
            j = src.find("\n", i)
            j = n if j < 0 else j
            out.append(" " * (j - i))
            i = j
        elif c == "/" and nxt == "*":
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join("\n" if ch == "\n" else " " for ch in src[i:j]))
            i = j
        elif c in ('"', "'"):
            q = c
            j = i + 1
            while j < n:
                if src[j] == "\\":
                    j += 2
                    continue
                if src[j] == q:
                    j += 1
                    break
                j += 1
            out.append(q + " " * max(0, j - i - 2) + (q if j - i >= 2 else ""))
            i = j
        else:
            out.append(c)
            i += 1
    return "".join(out)


def layout_width_failures() -> list[str]:
    """G5：布局内直接 Item 子项依赖父宽却没有布局宽度声明 → 实宽 0。"""
    failures: list[str] = []
    for path in sorted(QML_ROOT.rglob("*.qml")):
        raw = path.read_text(encoding="utf-8", errors="replace")
        clean = strip_qml(raw)
        stack: list[tuple[str, int]] = []
        for i, c in enumerate(clean):
            if c == "{":
                j = i - 1
                while j >= 0 and clean[j].isspace():
                    j -= 1
                k = j
                while k >= 0 and (clean[k].isalnum() or clean[k] in "._"):
                    k -= 1
                stack.append((clean[k + 1 : j + 1], i))
            elif c == "}" and stack:
                typ, start = stack.pop()
                if typ != "Item" or not stack or stack[-1][0] not in ("ColumnLayout", "RowLayout"):
                    continue
                block = raw[start : i + 1]
                if any(tag in block for tag in (
                    "Layout.fillWidth", "Layout.preferredWidth", "Layout.minimumWidth"
                )):
                    continue
                deps: list[str] = []
                if "parent.width" in block:
                    deps.append("parent.width")
                if "horizontalCenter: parent.horizontalCenter" in block or "anchors.horizontalCenter" in block:
                    deps.append("horizontalCenter")
                if "anchors.right: parent.right" in block:
                    deps.append("right")
                if deps:
                    line = raw[:start].count("\n") + 1
                    failures.append(
                        f"G5 {path.relative_to(ROOT)}:{line} 的 Item 在 {stack[-1][0]} 中依赖 "
                        f"{'/'.join(deps)}，却没有 Layout.fillWidth/preferredWidth/minimumWidth"
                        "（实宽 0，子项不画还会留下空白）"
                    )
    return failures


def function_body(text: str, name: str) -> str:
    """粗略取出 `Return SettingsWindow::name(...)` 的函数体（大括号配平）。"""
    m = re.search(rf"SettingsWindow::{name}\s*\([^)]*\)\s*\{{", text)
    if not m:
        raise SystemExit(f"找不到函数：{name}（判据锚点失效，先修判据）")
    i = m.end() - 1
    depth = 0
    for j in range(i, len(text)):
        if text[j] == "{":
            depth += 1
        elif text[j] == "}":
            depth -= 1
            if depth == 0:
                return text[i : j + 1]
    raise SystemExit(f"函数大括号不配平：{name}")


def main() -> int:
    if not SRC.exists():
        print(f"缺少文件：{SRC}")
        return 1
    text = SRC.read_text(encoding="utf-8", errors="replace")
    failures: list[str] = []

    size_body = function_body(text, "sizeForTheme")
    returns = re.findall(r"return\s+QSize\s*\(", size_body)
    if len(returns) != 1:
        failures.append(
            f"G1 sizeForTheme 有 {len(returns)} 个 return QSize：窗口尺寸又在按皮肤分叉"
            f"（换皮肤会跳尺寸，窄的那档会裁内容）"
        )
    if re.search(r'if\s*\(\s*theme\s*==', size_body):
        failures.append("G1 sizeForTheme 里出现了按 theme 的 if 分支：尺寸必须与皮肤无关")
    if "Q_UNUSED(theme)" not in size_body:
        failures.append("G2 sizeForTheme 的 theme 形参没有 Q_UNUSED：读起来像是在用它")

    max_body = function_body(text, "maxWidthForTheme")
    if re.search(r'if\s*\(\s*theme\s*==', max_body):
        failures.append("G3 maxWidthForTheme 按皮肤分叉：上限随皮肤变会让窗口再次跳尺寸")

    if not GENERAL.exists():
        failures.append(f"G4 缺文件：{GENERAL.relative_to(ROOT)}")
    else:
        general = GENERAL.read_text(encoding="utf-8", errors="replace")
        marker = re.search(r"Layout\.preferredHeight\s*:\s*themeRow\.height", general)
        if marker is None:
            failures.append("G4 找不到布局卡容器（Layout.preferredHeight: themeRow.height），判据锚点失效")
        else:
            head = general[max(0, marker.start() - 900):marker.start()]
            item_at = head.rfind("\n    Item {")
            if item_at < 0:
                failures.append("G4 找不到 themeRow 外层 Item{ 容器")
            elif not re.search(r"Layout\.fillWidth\s*:\s*true", head[item_at:]):
                failures.append(
                    "G4 布局卡容器没有 Layout.fillWidth: true：ColumnLayout 下宽度为 0，"
                    "经典布局卡会被推出内容区左侧、只剩缩小的沉浸卡"
                )

    if not QML_ROOT.exists():
        failures.append(f"G5 缺目录：{QML_ROOT.relative_to(ROOT)}")
    else:
        failures.extend(layout_width_failures())

    if failures:
        print(f"设置窗几何判据未通过 {len(failures)} 条：")
        for item in failures:
            print("  " + item)
        return 1
    print("设置窗几何判据通过：三皮肤同一个窗（尺寸与上限都不随皮肤变）")
    return 0


if __name__ == "__main__":
    sys.exit(main())