#!/usr/bin/env python3
"""播放队列行显示口径门禁（4.9.0 / T-81）。

起因是用户实测的一句「播放列表的显示逻辑也需要优化」，配合 beta3 截图里
「Brazil in 4K - Incr...overing Hidden Gems」——文件名从中间被挖掉了。

守的是四条口径，不是某一行的像素：

  G1 单目录不切段：组头必须在「来源目录 > 1」时才出现（`const grouped = order.length > 1`
     且组头 push 被 `if (grouped)` 包着）。否则最常见的单目录队列白吃一行，第一集还不在顶端；
  G2 列表文字右省略：队列行/组头/最近打开都不得用 `ElideMiddle`——剧集靠尾部（S01E07 /
     第 7 集）区分，挖中段正好把区分点挖掉；
  G3 当前项自动跟随：必须有 `followCurrent()` 且通过 Connections 挂在 queue 的 changed 上，
     否则自动下一集之后高亮行在视口外，用户读到的是「没切过去」；
  G4 行号换算不许直接用队列 index 去 positionViewAtIndex：组头也占行，
     必须走 rowIndexOfQueue()（这条是 G3 的实现前提，分开守才不会互相掩盖）；
  G5 截断提示只在真截断时出：`ToolTip.visible` 必须与 `truncated` 合取，
     不然每条都弹一遍全文。

任何一条注入都会红，注入方式见 tools/ci/verify_queue_rows_red.py。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QUEUE = ROOT / "qml" / "QueuePanel.qml"


def rel(path: Path) -> str:
    return str(path.relative_to(ROOT)).replace("\\", "/")


def body() -> str:
    return QUEUE.read_text(encoding="utf-8") if QUEUE.exists() else ""


def check_g1() -> list[str]:
    """G1：组头只在多目录时出现。"""
    if not QUEUE.exists():
        return ["缺少 qml/QueuePanel.qml"]
    text = body()
    out: list[str] = []
    if not re.search(r"const\s+grouped\s*=\s*order\.length\s*>\s*1", text):
        out.append("QueuePanel.qml 没有 `const grouped = order.length > 1`（单目录也会切段）")
    if not re.search(r"if\s*\(grouped\)\s*\n\s*list\.push\(\{\s*kind:\s*\"header\"", text):
        out.append("组头 push 没有被 if (grouped) 包住（判据失效或组头恒出现）")
    return out


def check_g2() -> list[str]:
    """G2：队列里的文字不得中间省略。"""
    out: list[str] = []
    for lineno, line in enumerate(body().splitlines(), 1):
        stripped = line.strip()
        if stripped.startswith("//"):
            continue
        if "ElideMiddle" in line:
            out.append(f"{rel(QUEUE)}:{lineno} 用 ElideMiddle（剧集区分点在尾部，必须 ElideRight）")
    return out


def check_g3() -> list[str]:
    """G3：当前项换人要把列表跟过去。"""
    text = body()
    out: list[str] = []
    if "function followCurrent()" not in text:
        out.append("QueuePanel.qml 没有 followCurrent()（当前项切到视口外就没人滚）")
    if not re.search(r"function\s+onChanged\(\)\s*\{\s*queuePanel\.followCurrent\(\)", text):
        out.append("没有把 followCurrent() 挂到 queue 的 changed 信号上")
    if not re.search(r"positionViewAtIndex\(\s*row\s*,\s*ListView\.Contain\s*\)", text):
        out.append("followCurrent() 没调 positionViewAtIndex(..., ListView.Contain)")
    return out


def check_g4() -> list[str]:
    """G4：定位必须走行号换算，不能拿队列 index 顶替。"""
    text = body()
    out: list[str] = []
    if "function rowIndexOfQueue(" not in text:
        out.append("QueuePanel.qml 没有 rowIndexOfQueue()（组头占行，队列 index ≠ 行号）")
    if re.search(r"positionViewAtIndex\(\s*(?:queue|queuePanel)\.currentIndex", text):
        out.append("用队列 index 直接 positionViewAtIndex（跳过组头会定位错行）")
    return out


def check_g5() -> list[str]:
    """G5：截断提示只在真截断时出。"""
    out: list[str] = []
    hits = [line for line in body().splitlines() if "ToolTip.visible" in line]
    if not hits:
        out.append("队列行没有 ToolTip.visible（右省略之后就没有看全名的入口）")
        return out
    for line in hits:
        if "truncated" not in line:
            out.append(f"ToolTip.visible 未与 truncated 合取：{line.strip()}")
    return out


def main() -> int:
    failures: list[str] = []
    for check in (check_g1, check_g2, check_g3, check_g4, check_g5):
        failures.extend(check())
    if failures:
        print(f"队列行口径门禁：{len(failures)} 项不通过")
        for item in failures:
            print(f"  - {item}")
        return 1
    print("队列行口径门禁：G1～G5 全绿（单目录不切段、右省略、当前项跟随、行号换算、截断才出提示）")
    return 0


if __name__ == "__main__":
    sys.exit(main())
