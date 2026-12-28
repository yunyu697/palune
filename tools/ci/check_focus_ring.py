#!/usr/bin/env python3
"""焦点环口径门禁（4.9.0 / T-80）。

起因是用户实测的两句话：「按键高亮做得很粗糙」「鼠标点过的键为什么一直亮着」。
根因不是某一处的颜色不好看，而是**口径本身**：每个控件各自拿 `activeFocus` 改自己的
`border.width`，而 `MouseArea.onClicked` 里又 `forceActiveFocus()`——鼠标点一下，
那个 2px 强调色环就永久留在按钮上，且它和控件自己的 1px 描边抢同一条边。

所以这里守四条，全部是「口径」而不是「某处的像素」：

  F1 组件不得再用 `activeFocus ? tokens.strokeFocus` 直接改 border（焦点环必须走 FocusRing 叠层）；
  F2 五类可聚焦控件必须各自挂一个 FocusRing（少一个就有一枚键点完常亮）；
  F3 FocusRing 自己必须「只在键盘输入时画」且带淡入——读 `uiState.focusRingArmed` + `Behavior on opacity`；
  F4 输入来源必须两端都接线：主窗事件过滤器与设置窗各要给出指针 false / 按键 true 两条写入口，
     只做一半就等于「环永远亮」或「环永远不亮」；
  F5 FocusRing.qml 必须登记进 CMake 资源列表（未登记时 qmllint 也绿、运行时找不到组件）。

任何一条注入都会红，注入方式见 tools/ci/verify_focus_ring_red.py。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"

# 焦点环必须挂在这五个控件上：控制条图标键 / 胶囊键 / 文字链 / 设置页下拉 / 设置页开关。
FOCUSABLE = [
    QML / "components" / "IconButton.qml",
    QML / "components" / "PillButton.qml",
    QML / "components" / "LinkButton.qml",
    QML / "components" / "SettingSelect.qml",
    QML / "components" / "SettingSwitch.qml",
]

BANNED = re.compile(r"activeFocus\s*\?\s*tokens\.strokeFocus")


def rel(path: Path) -> str:
    return str(path.relative_to(ROOT)).replace("\\", "/")


def check_f1() -> list[str]:
    """F1：组件不得用 activeFocus 直接改描边（那正是「点过常亮」的写法）。"""
    out: list[str] = []
    for path in sorted(QML.rglob("*.qml")):
        if path.name == "FocusRing.qml":
            continue
        for lineno, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            stripped = line.strip()
            if stripped.startswith("//"):
                continue
            if BANNED.search(line):
                out.append(f"{rel(path)}:{lineno} 用 activeFocus 直接决定描边宽度（应改用 FocusRing）")
    return out


def check_f2() -> list[str]:
    """F2：五类可聚焦控件必须各自挂 FocusRing。"""
    out: list[str] = []
    for path in FOCUSABLE:
        if not path.exists():
            out.append(f"缺少控件文件：{rel(path)}")
            continue
        if "FocusRing {" not in path.read_text(encoding="utf-8"):
            out.append(f"{rel(path)} 没有挂 FocusRing（该控件的焦点环会退化或缺失）")
    return out


def check_f3() -> list[str]:
    """F3：FocusRing 只认「键盘输入」这一个开关，且必须淡入。"""
    path = QML / "components" / "FocusRing.qml"
    if not path.exists():
        return ["缺少 qml/components/FocusRing.qml"]
    body = path.read_text(encoding="utf-8")
    out: list[str] = []
    # 只看「armed 这个属性怎么定义的」，不看注释里的提及——否则把定义改成 true、
    # 注释还留着字段名，判据会假绿（这条是首轮自证时抓出来的）。
    if not re.search(r"armed:\s*[^\n]*focusRingArmed", body):
        out.append("FocusRing.qml 没读 uiState.focusRingArmed（会退回「有焦点就画」，鼠标点过又常亮）")
    if not re.search(r"Behavior\s+on\s+opacity", body):
        out.append("FocusRing.qml 缺 Behavior on opacity（环会硬闪进场，读作粗糙）")
    if re.search(r"availableFocus|activeFocus\s*\?\s*1\s*:\s*0", body):
        out.append("FocusRing.qml 用 activeFocus 直接控制显隐（必须与 focusRingArmed 合取）")
    return out


def check_f4() -> list[str]:
    """F4：输入来源两端接线，指针 false / 按键 true 缺一条都不算做完。"""
    out: list[str] = []
    pairs = [
        ("src/window/WindowController.cpp", "主窗事件过滤器"),
        ("src/window/SettingsWindow.cpp", "设置窗"),
    ]
    for relpath, label in pairs:
        path = ROOT / relpath
        if not path.exists():
            out.append(f"缺少 {relpath}")
            continue
        body = path.read_text(encoding="utf-8")
        if "setFocusRingArmed(false)" not in body:
            out.append(f"{relpath}（{label}）没有把指针按下写成 focusRingArmed=false")
        if "setFocusRingArmed(true)" not in body:
            out.append(f"{relpath}（{label}）没有把按键写成 focusRingArmed=true")
    return out


def check_f5() -> list[str]:
    """F5：FocusRing.qml 必须进资源列表，否则运行期缺组件、而静态检查全绿。"""
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    if "qml/components/FocusRing.qml" not in cmake:
        return ["CMakeLists.txt 资源列表缺少 qml/components/FocusRing.qml"]
    return []


def main() -> int:
    failures: list[str] = []
    for check in (check_f1, check_f2, check_f3, check_f4, check_f5):
        failures.extend(check())
    if failures:
        print(f"焦点环门禁：{len(failures)} 项不通过")
        for item in failures:
            print(f"  - {item}")
        return 1
    print("焦点环门禁：F1～F5 全绿（焦点环只在键盘输入时画，五类控件同源，两端接线齐）")
    return 0


if __name__ == "__main__":
    sys.exit(main())