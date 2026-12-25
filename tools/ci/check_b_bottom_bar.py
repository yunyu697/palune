#!/usr/bin/env python3
"""B 布局底栏：视频区铺满、右列让位、技术行与控制行合成一块底板（4.2.0）。

三版教训叠在一起：

* 4.1.3 之前底条铺到窗口右缘。同一根条横跨两种底（左段压黑场、右段压不透明的右列），
  alpha 叠出两截色，在列边界硬接。
* 4.1.4 把条压成固定 720 宽的短条来躲这个坑，宽窗下条右边空出一大片。
  用户的意图是「给右侧面板让位」，不是「做一根短条」。
* 4.1.5 让位量写成 `columnOpen ? columnReserve : 0`。可 B 的检查器是**常驻列**，
  `columnOpen` 只在挤压档为真，于是它恒 false，让位量恒 0，条照样压到列底上。
  旧版门禁只查「源码里有没有 columnReserve 字样」，正好被这行骗过去。

现在的形态（4.2.0，双栏拓扑）：
  * 右列通高、贴窗右缘；顶栏止于列左缘；整窗只有一条 1px 竖线。
  * 底栏左让 `barGap`、右让 `columnW + barGap`，`columnW` 是列占位的**唯一来源**
    （视频内缩、顶栏右端、容量账本、底栏右端都从它派生）。
  * 技术行（解码/帧率/时长）不再是独立的一条，收进底栏同一块底板，靠一条分隔线分层。

判据（结构层）：
  D1 controlBar 锚 right 时 rightMargin 必须含 columnW；不许再出现 columnReserve/columnOpen
     （那正是 4.1.5 「让位恒 0」的病根）
  D2 controlBar 不许写死像素宽度（会退回 4.1.4 的短条）
  D3 技术行必须在 controlBar 块**内部**（同一块底板），且不许再有顶层 `id: techBar`
  D4 controlBar 必须锚左并带 leftMargin
  D5 不许再有 sideBackdrop（右列通高后它只会在卡片下垫出一整片同色空带）
  D6 columnW 只能定义一次，且 videoInsetRight 必须等于它
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TARGET = ROOT / "qml" / "layouts" / "LayoutB" / "LayoutB.qml"


def block(text: str, ident: str) -> str:
    """取 `id: ident` 所在对象的声明块。

    QML 里 `{` 在 `id:` **之前**，所以从 id 位置向**前**找最近的 `{`，再向后配平。
    """
    m = re.search(rf"\bid:\s*{re.escape(ident)}\s*$", text, re.M)
    if not m:
        raise SystemExit(f"找不到 id: {ident}")
    start = text.rfind("{", 0, m.start())
    if start < 0:
        raise SystemExit(f"id: {ident} 前没有 {{")
    depth = 0
    for i in range(start, len(text)):
        ch = text[i]
        if ch == "{":
            depth += 1
        elif ch == "}":
            depth -= 1
            if depth == 0:
                return text[start + 1:i]
    raise SystemExit(f"id: {ident} 的块没有闭合")


def code_only(body: str) -> str:
    return "\n".join(line.split("//")[0] for line in body.splitlines())


def main() -> int:
    if not TARGET.is_file():
        print(f"FAIL 缺文件 {TARGET}")
        return 1
    text = TARGET.read_text(encoding="utf-8")
    problems: list[str] = []

    for gone, why in (
        ("techBar", "D3 技术行不许再是独立的一条（4.2.0 收进底栏同一块底板）"),
        ("sideBackdrop", "D5 右列通高后不许再有垫子层"),
    ):
        if re.search(rf"\bid:\s*{gone}\s*$", text, re.M):
            problems.append(why)

    try:
        ctrl = code_only(block(text, "controlBar"))
    except SystemExit as exc:
        print(f"FAIL {exc}")
        return 1

    # D1：铺满可以，但右缘必须按 columnW 让位，且不许退回「看挤压档」的写法
    if re.search(r"\bright\s*:\s*parent\.right\b", ctrl):
        if not re.search(r"\brightMargin\s*:[^\n]*\bcolumnW\b", ctrl):
            problems.append("D1 controlBar 锚了 right 却没按 columnW 让位（压到右列上，两截色回来）")
        if re.search(r"columnReserve|columnOpen", ctrl):
            problems.append("D1 controlBar 的让位量又看挤压档了（常驻列的 columnOpen 恒 false）")

    # D2
    if re.search(r"barMaxWidth|\bwidth\s*:\s*\d{3,}\b", ctrl):
        problems.append("D2 controlBar 写死了像素宽度（宽窗下会在条与列之间留一大片空白）")

    # D3：技术行在底板内部
    if not re.search(r"\bid:\s*techRow\s*$", ctrl, re.M):
        problems.append("D3 controlBar 里没有技术行（techRow）：技术条没并进底板")
    if re.search(r"\bcolor\s*:\s*tokens\.chromeSurface\b", ctrl):
        problems.append("D3 底板里出现 chromeSurface：一块底板只许一种材料（两支颜色就是两种底色）")

    # D4
    if not re.search(r"\bleft\s*:\s*parent\.left\b", ctrl):
        problems.append("D4 controlBar 没锚左")
    if not re.search(r"\bleftMargin\s*:", ctrl):
        problems.append("D4 controlBar 没有 leftMargin（贴边）")

    # D6：列宽单一来源
    defs = re.findall(r"readonly\s+property\s+int\s+columnW\s*:", text)
    if len(defs) != 1:
        problems.append(f"D6 columnW 定义了 {len(defs)} 次（右列占位必须只有一处来源）")
    inset = re.findall(r"readonly\s+property\s+int\s+videoInsetRight\s*:\s*([^\n]+)", text)
    if len(inset) != 1 or "columnW" not in inset[0]:
        problems.append("D6 videoInsetRight 没绑 columnW（视频内缩与列占位各算一遍就会错位）")

    if problems:
        print("FAIL")
        for p in problems:
            print("  " + p)
        return 1

    print("  通过：B 底栏 6 条结构判据全绿（单一列宽来源、让位、合块、无垫子）")
    return 0


if __name__ == "__main__":
    sys.exit(main())