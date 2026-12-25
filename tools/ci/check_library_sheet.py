#!/usr/bin/env python3
"""媒体库形态门禁（4.3.0）。

判据来源：4.3.0 把「媒体库 = 右侧列」这个决定推翻——媒体库是「从一大堆里找」，
要的是大面积；播放列表是「已确定的内容」，才用窄列。这条门禁把新口径钉成可核对
的静态判据，避免下一次改动又滑回 352 的列。

D1 媒体库不再是列：LibraryPanel 不许出现 railColumnWidth / railMode 驱动列宽，
   也不许再读 tokens.libraryRailW。
D2 滑出面板宽度 = 9/10 窗宽（sheetWidth 用 parent.width * 0.9）。
D3 滑出面板与抽屉都吃满窗高（height 分支里两者共用 parent.height）。
D4 A 的滑出面板打开时 chrome 全隐：LayoutA 顶栏与底栏的 visible 必须带
   `!layoutA.librarySheetOpen`。
D5 让位判定只服务队列：Dock.js 的 squeezePanel 不许有 library 分支，
   panelColumn 对 "library" 必须返回 0（否则 chrome 会为不存在的列让位）。
D6 海报格比例跟数据类型走：tileHeight 不许写死 * 3 / 2，必须走 tileAspect。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LIB = ROOT / "qml" / "LibraryPanel.qml"
LAYOUT_A = ROOT / "qml" / "layouts" / "LayoutA" / "LayoutA.qml"
DOCK = ROOT / "qml" / "components" / "Dock.js"
TOKENS = ROOT / "qml" / "tokens" / "Tokens.qml"

failures: list[str] = []


def read(path: Path) -> str:
    if not path.exists():
        failures.append(f"D0 缺文件：{path.relative_to(ROOT)}")
        return ""
    return path.read_text(encoding="utf-8")


def main() -> int:
    lib = read(LIB)
    layout_a = read(LAYOUT_A)
    dock = read(DOCK)
    tokens = read(TOKENS)

    # D1 媒体库不再是列
    for bad, why in (
        ("railColumnWidth", "LibraryPanel 仍按列宽算媒体库宽度"),
        ("libraryRailW", "仍在读已退休的 tokens.libraryRailW"),
    ):
        if bad in lib:
            failures.append(f"D1 LibraryPanel 出现 `{bad}`：{why}")
    if "libraryRailW" in tokens:
        failures.append("D1 Tokens 里仍有 libraryRailW：媒体库已不成列，这个令牌没有消费者")
    if not re.search(r"readonly property bool sheetMode:", lib):
        failures.append("D1 LibraryPanel 缺 sheetMode（媒体库在 A 是滑出面板）")

    # D2 9/10 宽
    if not re.search(r"sheetWidth:\s*Math\.round\(parent\.width\s*\*\s*0\.9\)", lib):
        failures.append("D2 sheetWidth 不是 9/10 窗宽（要求 Math.round(parent.width * 0.9)）")

    # D3 全高
    if not re.search(r"libraryPanel\.sheetMode \|\| libraryPanel\.drawerMode\s*\n\s*\? parent\.height", lib):
        failures.append("D3 滑出面板/抽屉没有共用 parent.height（必须全高）")

    # D4 A 打开媒体库时 chrome 全隐
    visible_lines = [line for line in layout_a.splitlines()
                     if re.search(r"visible: layoutA\.hasFile && uiState\.chromeReveal", line)]
    if len(visible_lines) < 2:
        failures.append("D4 LayoutA 顶栏/底栏的 visible 判据行没找全（应为 2 条）")
    for line in visible_lines:
        if "!layoutA.librarySheetOpen" not in line:
            failures.append("D4 LayoutA 的 chrome 可见行没有排除媒体库滑出面板")
    if not re.search(r"readonly property bool librarySheetOpen:", layout_a):
        failures.append("D4 LayoutA 缺 librarySheetOpen 判定")

    # D5 让位只服务队列
    squeeze = re.search(r"function squeezePanel\([^)]*\)\s*\{(?P<body>.*?)\n\}", dock, re.S)
    if squeeze is None:
        failures.append("D5 找不到 squeezePanel")
    elif "library" in squeeze.group("body"):
        failures.append("D5 squeezePanel 仍有 library 分支：媒体库不该再成列")
    if not re.search(r'if \(overlayName === "library"\)\s*\n\s*return 0', dock):
        failures.append('D5 panelColumn 对 "library" 没有返回 0：chrome 会为不存在的列让位')

    # D6 海报格比例
    if re.search(r"tileHeight:\s*Math\.round\(tileWidth \* 3 / 2\)", lib):
        failures.append("D6 tileHeight 仍写死 2:3：本地 16:9 缩略图会上下留灰底")
    if not re.search(r"tileAspect:", lib):
        failures.append("D6 缺 tileAspect（封面比例应跟数据类型走）")

    if failures:
        print(f"媒体库形态判据未通过 {len(failures)} 条：")
        for item in failures:
            print("  " + item)
        return 1
    print("媒体库形态判据通过：不成列 / 9:10 宽 / 全高 / chrome 全隐 / 让位只服务队列 / 封面比例跟数据走")
    return 0


if __name__ == "__main__":
    sys.exit(main())