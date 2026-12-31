#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""面板/浮层整面输入拦截门禁（4.9.0 / T-118）。

用户口径：面板内部只有面板自己的控件起作用；空白区、非控件文字、中键、侧键、右键、
双击和滚轮都不能穿透到下层视频层（暂停、右键菜单、调音量）。

判定：
  P1 唯一实现：qml/components/PanelInputShield.qml 是 MouseArea，acceptedButtons = Qt.AllButtons，
     同时吞 pressed/released/clicked/doubleClicked/wheel，不得开 hoverEnabled；
  P2 所有压在视频上的面板表面都必须挂这个组件并铺满自身：
     媒体库卡片（LibraryPanel card）、播放队列（QueuePanel dock）、覆盖层阻挡（Main overlayBlocker）。
  旧代码里裸的 `MouseArea { anchors.fill: parent }` 只吃左键、不接滚轮，正是本轮泄漏的来源。
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"
SHIELD = QML / "components" / "PanelInputShield.qml"


def surface_block(text: str, ident: str) -> str:
    """按 id 或 objectName 找表面根块（overlayBlocker 只有 objectName）。"""
    for pattern in (r"\bid\s*:\s*%s\b" % re.escape(ident),
                    r'\bobjectName\s*:\s*"%s"' % re.escape(ident)):
        m = re.search(pattern, text)
        if not m:
            continue
        j = text.rfind("{", 0, m.start())
        if j < 0:
            continue
        depth = 0
        for k in range(j, len(text)):
            if text[k] == "{":
                depth += 1
            elif text[k] == "}":
                depth -= 1
                if depth == 0:
                    return text[j : k + 1]
    return ""


def main() -> int:
    problems: list[str] = []
    if not SHIELD.exists():
        print("✗ P1 缺少 qml/components/PanelInputShield.qml")
        return 1
    shield = SHIELD.read_text(encoding="utf-8", errors="replace")
    for label, pattern in (
        ("MouseArea 根组件", r"^\s*MouseArea\s*\{"),
        ("objectName", r'objectName\s*:\s*"panelInputShield"'),
        ("铺满父项", r"anchors\.fill\s*:\s*parent"),
        ("收全部按键", r"acceptedButtons\s*:\s*Qt\.AllButtons\b"),
        ("onPressed 吞咽", r"onPressed\s*:[^\n]*accepted\s*=\s*true"),
        ("onReleased 吞咽", r"onReleased\s*:[^\n]*accepted\s*=\s*true"),
        ("onClicked 吞咽", r"onClicked\s*:[^\n]*accepted\s*=\s*true"),
        ("onDoubleClicked 吞咽", r"onDoubleClicked\s*:[^\n]*accepted\s*=\s*true"),
        ("onWheel 吞咽", r"onWheel\s*:[^\n]*wheel\.accepted\s*=\s*true"),
    ):
        if not re.search(pattern, shield, re.M):
            problems.append(f"P1 PanelInputShield 缺 {label}")
    if re.search(r"hoverEnabled\s*:\s*true", shield):
        problems.append("P1 PanelInputShield 不得开 hoverEnabled：会抢走面板内子控件的悬停")

    targets = [
        ("媒体库卡片", QML / "LibraryPanel.qml", "card"),
        ("播放队列面板", QML / "QueuePanel.qml", "dock"),
        ("覆盖层阻挡", QML / "Main.qml", "overlayBlocker"),
    ]
    for label, path, ident in targets:
        if not path.exists():
            problems.append(f"P2 缺文件：{path.relative_to(ROOT)}")
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        surface = surface_block(text, ident)
        if not surface:
            problems.append(f"P2 {label} 找不到 id: {ident}")
            continue
        if not re.search(r"PanelInputShield\s*\{", surface):
            problems.append(f"P2 {label} 没有挂 PanelInputShield：空白区按键/滚轮会穿透到视频层")
            continue
        if not re.search(r"PanelInputShield\s*\{[^}]*anchors\.fill\s*:\s*parent", surface, re.S):
            problems.append(f"P2 {label} 的 PanelInputShield 没有 anchors.fill: parent（盖不满整个表面）")
        # 防止退回「裸 MouseArea 只吃左键」的老写法（辅助控件自己的 MouseArea 不算：
        # 只检查与 PanelInputShield 平级的、直接以 anchors.fill: parent 铺满本表面的裸 MouseArea）。
        if re.search(r"(?m)^\s{8}MouseArea\s*\{\s*anchors\.fill\s*:\s*parent\s*\}", surface):
            problems.append(f"P2 {label} 仍有裸的整面 MouseArea，应并入 PanelInputShield")

    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8", errors="replace")
    if "qml/components/PanelInputShield.qml" not in cmake:
        problems.append("P1 PanelInputShield.qml 未登记到 CMakeLists.txt 资源清单")

    if problems:
        print(f"面板输入拦截判据未通过 {len(problems)} 条：")
        for p in problems:
            print("  ✗ " + p)
        return 1
    print("面板输入拦截判据通过：媒体库卡片 / 播放队列 / 覆盖层阻挡均使用整面 PanelInputShield")
    return 0


if __name__ == "__main__":
    sys.exit(main())
