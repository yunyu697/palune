#!/usr/bin/env python3
"""check_context_menu.py 的会红自证（4.9.0 / T-82）。

五条判据（G4 注入两次）逐个注入，要求每条都能被单独判红；全部还原后必须复绿并逐字节一致。
没有这一步，「唯一菜单实现 / 结构完整 / 动作已登记」就只是注释里的一句话。
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GATE = ROOT / "tools" / "ci" / "check_context_menu.py"
MENU = ROOT / "qml" / "components" / "ContextMenu.qml"
MAIN = ROOT / "qml" / "Main.qml"

CASES = [
    (
        "G1 又把 Controls 菜单写回来",
        MAIN,
        "    // 右键菜单（T-82）：一张自绘表，内容在每次打开时按当前状态现算。",
        "    MenuItem { text: \"回退\" }\n"
        "    // 右键菜单（T-82）：一张自绘表，内容在每次打开时按当前状态现算。",
    ),
    (
        "G2 分隔线分支被改名",
        MENU,
        'entryRow.modelData.kind === "sep"',
        'entryRow.modelData.kind === "separator"',
    ),
    (
        "G2 打开位置不再钳制",
        MENU,
        "root.x = Math.max(gap, Math.min(px, boundsW - root.width - gap))",
        "root.x = px",
    ),
    (
        "G4 高度预算丢了行数上限",
        MENU,
        "tokens.rowH * tokens.menuMaxRows",
        "boundsH",
    ),
    (
        "G4 高度预算不再裁整行",
        MENU,
        "root.listMaxH = root.snapToRows(Math.min(root.wantedContentH, room))",
        "root.listMaxH = Math.min(root.wantedContentH, room)",
    ),
    (
        "G3 派发未登记动作",
        MAIN,
        'win.action("playPause")',
        'win.action("playPauseTypo")',
    ),
]


def run_gate() -> int:
    return subprocess.run([sys.executable, str(GATE)], cwd=str(ROOT)).returncode


def main() -> int:
    if run_gate() != 0:
        print("基线未绿，先修代码再谈自证")
        return 2

    failures: list[str] = []
    for label, path, needle, replacement in CASES:
        original = path.read_text(encoding="utf-8")
        if needle not in original:
            failures.append(f"{label}：注入锚点不存在（{path.name}）")
            continue
        try:
            path.write_text(original.replace(needle, replacement, 1), encoding="utf-8")
            if run_gate() == 0:
                failures.append(f"{label}：注入后仍然绿（判据无效）")
        finally:
            path.write_text(original, encoding="utf-8")
        if path.read_text(encoding="utf-8") != original:
            failures.append(f"{label}：还原后内容不一致")

    if run_gate() != 0:
        failures.append("还原后未复绿")

    if failures:
        print(f"会红自证：{len(failures)} 项不通过")
        for item in failures:
            print(f"  - {item}")
        return 1
    print(f"会红自证：{len(CASES)}/{len(CASES)} 注入均判红，还原后复绿且逐字节一致")
    return 0


if __name__ == "__main__":
    sys.exit(main())