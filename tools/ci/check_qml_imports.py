#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""QML 控件导入检查：用了 QtQuick.Controls 的类型却没 import 就直接失败。

为什么需要它：qmllint 把 `ScrollBar { ... }` 在缺 import 时只当"未知标识符"，
不报结构性错误，CI 是绿的；但运行时 QML 引擎会直接丢掉整个组件
（2026-12-17 实测：QueuePanel 少了 Controls 导入，队列浮窗整块不显示，
截图看起来像"面板没打开"，静态门禁全绿）。

判定：文件里出现控件类型（ScrollBar / ToolTip / Popup / Menu / ComboBox /
TextField / Button / Dialog 等）作为元素或附加属性使用时，必须有一行
`import QtQuick.Controls`（含 .Basic / .Fusion 等子模块）。
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

CONTROL_TYPES = [
    "ApplicationWindow", "Button", "CheckBox", "ComboBox", "Dialog", "Frame",
    "GroupBox", "Label", "Menu", "MenuBar", "MenuItem", "Popup", "ProgressBar",
    "RadioButton", "ScrollBar", "ScrollView", "Slider", "SpinBox", "SplitView",
    "Switch", "TabBar", "TabButton", "TextArea", "TextField", "ToolBar", "ToolButton",
    "ToolTip",
]

# 附加用法：`ScrollBar.vertical: ScrollBar { }` / `ToolTip.visible: ...`
ATTR_RE = re.compile(r"\b(%s)\." % "|".join(CONTROL_TYPES))
# 元素用法：`ScrollBar {` / `Popup {`（行首或紧跟在属性赋值后，排除 Attached 之外的巧合）
ELEMENT_RE = re.compile(r"(?:^|[\s{;])(%s)\s*\{" % "|".join(CONTROL_TYPES))

IMPORT_RE = re.compile(r"^\s*import\s+QtQuick\.Controls(?:\.\w+)?\s*$", re.MULTILINE)


def check_file(path: Path) -> list[str]:
    text = path.read_text(encoding="utf-8", errors="replace")
    used = set(ATTR_RE.findall(text)) | set(ELEMENT_RE.findall(text))
    if not used:
        return []
    if IMPORT_RE.search(text):
        return []
    return [f"{path}: 用到 {', '.join(sorted(used))} 但没有 import QtQuick.Controls"]


def registered_in_resources(root: Path, files: list[Path]) -> list[str]:
    """每个 qml/*.qml 必须登记进 CMakeLists 的 qt_add_resources FILES 清单。

    2026-12-21 实测的坑：新加 qml/components/TintedIcon.qml 后重配 + 重编全部成功，
    但 qrc 里没有这个文件，运行期报 `TintedIcon is not a type`——整个 IconButton
    不可用，走查六张图全部 0B，而 stderr 是空的，脚本只说「未拿到截图」。
    构建成功 ≠ 资源进包，这条只能静态查清单。
    """
    cmake = root.parent / "CMakeLists.txt"
    if not cmake.is_file():
        return []
    text = cmake.read_text(encoding="utf-8")
    problems = []
    for path in files:
        rel = path.relative_to(root.parent).as_posix()
        if rel not in text:
            problems.append(f"{rel}: 未登记进 CMakeLists 的 qt_add_resources FILES（qrc 里不存在）")
    return problems


def main(argv: list[str]) -> int:
    root = Path(argv[1]) if len(argv) > 1 else Path("qml")
    files = sorted(root.rglob("*.qml"))
    problems: list[str] = []
    for path in files:
        problems.extend(check_file(path))
    problems.extend(registered_in_resources(root, files))
    if problems:
        print("QML 控件导入检查失败：")
        for line in problems:
            print("  " + line)
        return 1
    print(f"QML 控件导入检查通过：{len(files)} 个文件（含资源清单登记）")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))