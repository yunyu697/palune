#!/usr/bin/env python3
"""check_focus_ring.py 的会红自证（4.9.0 / T-80）。

五条判据各注入一次，要求每条都能被单独判红；全部还原后必须复绿并逐字节一致。
写判据不带自证就是「写了个看着对的字符串匹配」——这个仓库里已经吃过
WT-741（qmllint 一个文件没扫也 exit 0）那种假绿的亏。
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GATE = ROOT / "tools" / "ci" / "check_focus_ring.py"

CASES = [
    (
        "F1 组件用 activeFocus 直接改描边",
        ROOT / "qml" / "components" / "LinkButton.qml",
        "    border.width: 0",
        "    border.width: activeFocus ? tokens.strokeFocus : 0",
    ),
    (
        "F2 可聚焦控件没挂 FocusRing",
        ROOT / "qml" / "components" / "SettingSwitch.qml",
        "        FocusRing {",
        "        Item {",
    ),
    (
        "F3 FocusRing 不看输入来源",
        ROOT / "qml" / "components" / "FocusRing.qml",
        'readonly property bool armed: typeof uiState === "undefined" ? false : uiState.focusRingArmed',
        "readonly property bool armed: true",
    ),
    (
        "F4 指针侧没撤环",
        ROOT / "src" / "window" / "WindowController.cpp",
        "            m_uiState->setFocusRingArmed(false);",
        "            m_uiState->setFocusRingArmed(true);",
    ),
    (
        "F5 资源列表漏登记",
        ROOT / "CMakeLists.txt",
        "        qml/components/FocusRing.qml\n",
        "",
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