#!/usr/bin/env python3
"""check_queue_rows.py 的会红自证（4.9.0 / T-81）。

五条判据各注入一次，要求每条都能被单独判红；全部还原后必须复绿并逐字节一致。
没有这一步，「单目录不切段」「右省略」这类口径就只是注释里的一句话。
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GATE = ROOT / "tools" / "ci" / "check_queue_rows.py"
QUEUE = ROOT / "qml" / "QueuePanel.qml"

CASES = [
    (
        "G1 单目录也切段",
        QUEUE,
        "const grouped = order.length > 1",
        "const grouped = true",
    ),
    (
        "G2 行名回到中间省略",
        QUEUE,
        '                            text: rowItem.modelData.kind === "item" ? rowItem.modelData.display : ""',
        '                            text: rowItem.modelData.kind === "item" ? rowItem.modelData.display : ""\n'
        '                            elide: Text.ElideMiddle',
    ),
    (
        "G3 当前项不再跟随",
        QUEUE,
        "function onChanged() { queuePanel.followCurrent() }",
        "function onChanged() { queuePanel.rows }",
    ),
    (
        "G4 行号换算被拿掉",
        QUEUE,
        "function rowIndexOfQueue(index) {",
        "function rowIndexOfQueueLegacy(index) {",
    ),
    (
        "G5 提示不看是否真截断",
        QUEUE,
        "ToolTip.visible: queueHover.containsMouse && rowTitle.truncated",
        "ToolTip.visible: queueHover.containsMouse",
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
