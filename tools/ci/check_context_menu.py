#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""右键菜单门禁（4.9.0 / T-82）。

为什么要有它：`qml/Main.qml` 里的右键菜单长期是 Controls 的 `Menu`/`MenuItem`——只补了
palette 三色与 background，行高、内距、悬停、勾选位、分隔线、子菜单箭头全是 Basic 默认。
于是「补了颜色」在静态检查里是绿的、在截图里也有一块底色，但用户的判断是「右键菜单完全没做」。
更糟的是这种退步不报错：谁把 `MenuItem` 写回来，界面立刻回到系统默认且没有一条判据会红。

判据（每条都能红）：
  G1 默认菜单退场：`qml/**` 里不许再出现 `Menu {` / `MenuItem {` / `MenuSeparator {`
     元素（注释里提到不算）。三皮肤只有一份菜单实现。
  G2 自绘菜单结构不退化：`qml/components/ContextMenu.qml` 必须仍然画得出
     勾选位 / 分隔线 / 子菜单 / 危险行，并且能滚、会贴边钳制。
  G3 菜单派发的动作必须已登记：`Main.qml` 与 `QueuePanel.qml` 里 `win.action("x")`
     的 x 必须在 `specs/capabilities.tsv` 里有一行——未登记的动作运行期静默失败，
     界面照常弹出、点了没反应，肉眼与截图都看不出来。
  G4 高度口径不退化：`openAt()` 的高度预算必须同时受「窗口剩余高度」与「行数上限
     `menuMaxRows`」夹，并裁到整行边界——只夹窗口时菜单顶满整窗，不裁整行时最后一行
     被切一半，两者都会被读成「菜单没做好」。

用法：
    python tools/ci/check_context_menu.py            # 违规即退出码 1
    python tools/ci/check_context_menu.py --report   # 只列清单，退出码 0
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"
MENU = ROOT / "qml" / "components" / "ContextMenu.qml"
CAPS = ROOT / "specs" / "capabilities.tsv"
CALLERS = ["qml/Main.qml", "qml/QueuePanel.qml"]

failures: list[str] = []

# G1：Controls 默认菜单的元素形态。`Menu {` 与 `MenuItem {` 是判据主体；
# `MenuBar`/`MenuSeparator` 一并算进来——它们同样是「另一套菜单口径」。
CONTROLS_MENU = re.compile(r"(?<![\w.])(MenuBar|MenuSeparator|MenuItem|Menu)\s*\{")

# G2：结构标记。缺一条就意味着自绘菜单少了一块（用户上一轮正是按这几项判「没做」）。
STRUCTURE = [
    ("勾选位", r'checkable', "没有勾选位的判定：置顶 / 迷你模式 / 循环三档看不出当前状态"),
    ("勾号", r'isChecked', "勾选位没有勾号绘制：checkable 行点了不会有任何视觉变化"),
    ("分隔线", r'entryRow\.modelData\.kind\s*===\s*"sep"', "没有分隔线分支：35 项糊成一列"),
    ("子菜单", r'kind\s*===\s*"sub"', "没有子菜单分支：「打开最近」「循环播放」无处可去"),
    ("危险行", r'danger', "没有危险行分支：移除 / 退出与普通项同样颜色"),
    ("可滚动", r'Flickable', "菜单不可滚动：比窗口高的表下半截（截图 / 设置 / 退出）永远点不到"),
    ("贴边钳制", r'Math\.(min|max)', "打开位置不做钳制：右键点右下角时菜单有一半落在窗口外"),
]
CLAMP = re.compile(r"function\s+openAt")


def rel(p: Path) -> str:
    return str(p.relative_to(ROOT)).replace("\\", "/")


def strip_comment(line: str) -> str:
    return line.split("//")[0]


def check_g1() -> None:
    hits: list[str] = []
    for path in sorted(QML.rglob("*.qml")):
        for i, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            code = strip_comment(line)
            if not code.strip():
                continue
            m = CONTROLS_MENU.search(code)
            if m:
                hits.append(f"{rel(path)}:{i}  {m.group(1)} {{  ← {line.strip()[:80]}")
    if hits:
        failures.append(
            f"G1 又写回了 Controls 默认菜单 {len(hits)} 处（唯一菜单实现应为 "
            f"qml/components/ContextMenu.qml）：\n    " + "\n    ".join(hits)
        )


def check_g2() -> None:
    if not MENU.is_file():
        failures.append("G2 缺少 qml/components/ContextMenu.qml（右键菜单的唯一实现）")
        return
    text = MENU.read_text(encoding="utf-8")
    code = "\n".join(strip_comment(l) for l in text.splitlines())
    missing: list[str] = []
    for name, pattern, why in STRUCTURE:
        if not re.search(pattern, code):
            missing.append(f"{name}：{why}")
    # 钳制按两个轴分别判：只看「函数里出现过 Math.max」会被一半钳制骗过
    # （2026-12-29 自证实测：把 x 那行改成 `root.x = px`，y 那行的 Math.min/max
    #  仍在同一段里，判据照样绿）。
    clamped = {}
    m = CLAMP.search(code)
    if m:
        body = code[m.start(): m.start() + 1200]
        for axis in ("x", "y"):
            line = re.search(rf"root\.{axis}\s*=\s*(.+)", body)
            expr = line.group(1) if line else ""
            clamped[axis] = ("Math.min" in expr and "Math.max" in expr)
    missing_axis = [a for a in ("x", "y") if not clamped.get(a, False)]
    if not m or missing_axis:
        missing.append(
            "贴边钳制：" + ("openAt() 不存在" if not m else
                            f"root.{'/root.'.join(missing_axis)} 赋值缺 Math.min + Math.max")
            + "（打开位置会越出窗口）"
        )
    if missing:
        failures.append(
            f"G2 自绘菜单结构退化 {len(missing)} 项（qml/components/ContextMenu.qml）：\n    "
            + "\n    ".join(missing)
        )


def check_g4() -> None:
    """G4：高度预算必须同时被「窗口剩余高度」与「行数上限」夹，并裁到整行边界。

    这一条是从实机帧里长出来的：只夹窗口高度时，35 项主菜单在 900 高的窗里被拉到
    y=spaceXS、高度等于整窗——菜单变成一个挡住半个画面的板，光标在哪完全看不出关系；
    再往前一版则根本没被夹，菜单从窗口底边溢出去。两种都是绿的「能滚」「有 Math.min」，
    所以必须单独判「上限里有没有行数这一项」和「有没有按整行裁」。
    """
    if not MENU.is_file():
        return  # G2 已经报缺文件
    text = MENU.read_text(encoding="utf-8")
    code = "\n".join(strip_comment(l) for l in text.splitlines())
    m = CLAMP.search(code)
    if not m:
        return  # G2 已经报 openAt 不存在
    body = code[m.start(): m.start() + 1600]
    problems: list[str] = []
    if "menuMaxRows" not in body:
        problems.append("高度预算没有行数上限（menuMaxRows）：长菜单会顶满整窗、与光标脱钩")
    if "root.snapToRows(" not in body:
        problems.append("高度预算没有裁到整行边界：最后一行会被切一半，看着像裁切 bug")
    if problems:
        failures.append(
            "G4 菜单高度口径退化（qml/components/ContextMenu.qml openAt）：\n    "
            + "\n    ".join(problems)
        )


def capability_ids() -> set[str]:
    ids: set[str] = set()
    if not CAPS.is_file():
        return ids
    for line in CAPS.read_text(encoding="utf-8").splitlines():
        if not line.strip() or line.lstrip().startswith("#"):
            continue
        ids.add(line.split("\t")[0].strip())
    return ids


def check_g3() -> None:
    ids = capability_ids()
    if not ids:
        failures.append("G3 读不到 specs/capabilities.tsv（动作登记是唯一真身）")
        return
    missing: list[str] = []
    for relpath in CALLERS:
        path = ROOT / relpath
        if not path.is_file():
            failures.append(f"G3 缺少 {relpath}")
            continue
        for i, line in enumerate(path.read_text(encoding="utf-8").splitlines(), 1):
            code = strip_comment(line)
            for m in re.finditer(r'win\.action\(\s*"([^"]+)"', code):
                if m.group(1) not in ids:
                    missing.append(f"{relpath}:{i}  win.action(\"{m.group(1)}\") 未在 capabilities.tsv 登记")
    if missing:
        failures.append(
            f"G3 菜单派发了未登记的动作 {len(missing)} 处（运行期静默失败，点了没反应）：\n    "
            + "\n    ".join(missing)
        )


def main() -> int:
    report_only = "--report" in sys.argv
    for fn in (check_g1, check_g2, check_g3, check_g4):
        fn()
    if failures:
        print("== 违规 ==")
        for f in failures:
            print(f)
        print(f"\n共 {len(failures)} 类违规。")
        return 0 if report_only else 1
    print("check_context_menu: 全部通过（唯一菜单实现 / 结构完整 / 高度口径 / 动作已登记）")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())