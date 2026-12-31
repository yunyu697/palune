#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""控制条空白区点击拦截门禁（4.9.0-beta27）。

用户口径：在控制条上只有控制条内部的控件起作用，空白区域不响应鼠标的任何操作
（左键 / 双击 / 右键菜单 / 中键 / 侧键 / 滚轮都不能穿透到视频层）。

判定：A 底条（LayoutA.bottomBar）、C 胶囊（LayoutC.capsule）、迷你底条（Main.miniBar）
三个控制条根项内都必须有一个覆盖整条的鼠标拦截 MouseArea：
  G1 存在 objectName: "chromeBlankClickGuard"
  G2 它 anchors.fill: parent，并声明 acceptedButtons: Qt.AllButtons
  G3 它没有 hoverEnabled: true（否则会抢走条内控件的悬停）
  G4 它声明了 onClicked / onDoubleClicked 处理器，并有 onWheel 且把 wheel.accepted 置真
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"


def block(text: str, start_pattern: str) -> str:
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


def find_named_block(text: str, object_name: str) -> str:
    """在文本里取 `objectName: "<name>"` 所在的那个 QML 块（向前找最近的 `{` 配平）。"""
    m = re.search(r'objectName\s*:\s*"%s"' % re.escape(object_name), text)
    if not m:
        return ""
    # 从 objectName 往前找该 Item / MouseArea 的 `{`：回退到最近的上一层块开始处。
    j = m.start() - 1
    while j >= 0 and text[j] != "{":
        j -= 1
    if j < 0:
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


def main() -> int:
    problems: list[str] = []
    main_qml = (QML / "Main.qml").read_text(encoding="utf-8", errors="replace")
    targets = {
        "A 底条 bottomBar": block((QML / "layouts" / "LayoutA" / "LayoutA.qml").read_text(encoding="utf-8", errors="replace"),
                                r"id:\s*bottomBar\b"),
        "C 胶囊 capsule": block((QML / "layouts" / "LayoutC" / "LayoutC.qml").read_text(encoding="utf-8", errors="replace"),
                             r"id:\s*capsule\b"),
        "迷你底条 miniBar": block(main_qml, r"id:\s*miniBar\b"),
    }
    for label, bar in targets.items():
        if not bar:
            problems.append(f"{label} 找不到控制条根项")
            continue
        guard = find_named_block(bar, "chromeBlankClickGuard")
        if not guard:
            problems.append(f"{label} 缺少 chromeBlankClickGuard（空白区左键会穿透到视频层）")
            continue
        if not re.search(r"anchors\.fill\s*:\s*parent", guard):
            problems.append(f"{label} 的 chromeBlankClickGuard 没有 anchors.fill: parent（盖不满整条）")
        if not re.search(r"acceptedButtons\s*:\s*Qt\.AllButtons\b", guard):
            problems.append(f"{label} 的 chromeBlankClickGuard 必须 acceptedButtons: Qt.AllButtons")
        if re.search(r"hoverEnabled\s*:\s*true", guard):
            problems.append(f"{label} 的 chromeBlankClickGuard 开了 hoverEnabled（会抢条内悬停）")
        if not re.search(r"\bonClicked\s*:", guard) or not re.search(r"\bonDoubleClicked\s*:", guard):
            problems.append(f"{label} 的 chromeBlankClickGuard 必须同时声明 onClicked 与 onDoubleClicked")
        if not re.search(r"\bonWheel\s*:[^\n]*wheel\.accepted\s*=\s*true", guard):
            problems.append(f"{label} 的 chromeBlankClickGuard 必须用 onWheel 拦截滚轮（wheel.accepted = true）")

    if problems:
        print(f"控制条空白区鼠标拦截判据未通过 {len(problems)} 条：")
        for p in problems:
            print("  ✗ " + p)
        return 1
    print("控制条空白区鼠标拦截判据通过：A / C / 迷你三条控制条均有拦截全部按键与滚轮的空白层")
    return 0


if __name__ == "__main__":
    sys.exit(main())
