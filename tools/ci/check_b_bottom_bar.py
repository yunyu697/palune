#!/usr/bin/env python3
"""B 布局底条：必须是靠左的浮动短条，不许横贯整幅。

4.1.4 之前，B 的控制条铺到窗口右缘（列开时收到列左缘），技术条干脆铺满全宽。
同一条水平带上于是出现两种底色：左段是 chromePlate 压在黑场上（0.8 白 → #dadbde），
右段是同一层压在不透明的右列上（更白），两者在列边界处硬接；右列本身是一根到底的
白柱，又被条截断。用户原话「控制栏下面的底色有两种，非常难看」。

判据（结构层，真机几何拿不到时也能钉住）：
  D1 controlBar 不许再锚 right（一锚就回到横贯）
  D2 controlBar 必须有内容上限宽度（barMaxWidth），不能纯 fill
  D3 techBar 的 width 必须绑 controlBar.width（否则两套宽度错位）
  D4 两者都必须锚左并带 leftMargin（靠左、不贴边）
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TARGET = ROOT / "qml" / "layouts" / "LayoutB" / "LayoutB.qml"


def block(text: str, ident: str) -> str:
    """取 `id: ident` 所在对象的声明块。

    注意方向：QML 里 `{` 在 `id:` **之前**（`Rectangle {` 换行 `id: x`），
    所以要从 id 位置向**前**找最近的 `{`，再向后配平。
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

    try:
        ctrl = code_only(block(text, "controlBar"))
        tech = code_only(block(text, "techBar"))
    except SystemExit as exc:
        print(f"FAIL {exc}")
        return 1

    # D1
    if re.search(r"\bright\s*:\s*parent\.right\b", ctrl):
        problems.append("D1 controlBar 又锚了 right: parent.right（横贯整幅，一条两种底色回来）")

    # D2
    if "barMaxWidth" not in ctrl:
        problems.append("D1 controlBar 没有 barMaxWidth 上限（宽度会随窗口长成整幅）")

    # D3
    if not re.search(r"\bwidth\s*:\s*controlBar\.width\b", tech):
        problems.append("D1 techBar 的 width 没绑 controlBar.width（两套宽度错位）")

    # D4
    for name, body in (("controlBar", ctrl), ("techBar", tech)):
        if not re.search(r"\bleft\s*:\s*parent\.left\b", body):
            problems.append(f"D1 {name} 没锚左")
        if not re.search(r"\bleftMargin\s*:", body):
            problems.append(f"D1 {name} 没有 leftMargin（贴边）")

    if problems:
        print("FAIL")
        for p in problems:
            print("  " + p)
        return 1

    print("  通过：B 底条 4 条结构判据全绿（靠左浮动短条，不再横贯右列）")
    return 0


if __name__ == "__main__":
    sys.exit(main())