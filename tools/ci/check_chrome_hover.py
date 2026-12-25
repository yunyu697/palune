#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""控制条自动隐藏检查：判定必须是「热区 ∪ 控制条本体」，不能只看底部热区。

为什么需要它：4.1.2 用户报「鼠标停在控制条上，控制条一直闪」。结构上这是一条
自反馈回路：控制条压在底部热区之上，是更上层的 hover 目标；只让热区那一层作数时，
热区判成「鼠标已离开」→ 2500ms 后隐藏 → 光标落回热区 → 又亮起 → 再被控制条抢走
→ 再隐藏。本机是无头桌面（屏幕 640×480，GetForegroundWindow/WindowFromPoint 都不指向
Palune），真实鼠标注入进不了 QML，所以这条回路只能靠结构判据钉住，不靠一次截图。

判定（全部结构判据，改回任一形态即红）：
  D1  Main.qml 的 chromeBarHovered 读 uiState.barHovered（不是自己养一份 bool）
  D2  chromeHideTimer.running 含 `!root.chromeBarHovered`
  D3  三套布局的控制条根项里各有一个 HoverHandler 往 uiState.barHovered 写值
  D4  底部热区 controlZone 与顶部热区 topZone 的 HoverHandler 都是 blocking: false
      （任一为 true 都会把下层/条内控件的悬停吃掉）
  D5  任何地方都不许把状态写到 `Window.window` 上（4.1.2 的写法：属性不在窗口对象上，
      赋值被静默丢弃，判定恒 false，所以「修了照样闪」，且 qmllint 不报错）
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"
MAIN_QML = QML / "Main.qml"
BAR_FILES = {
    "A": (QML / "layouts" / "LayoutA" / "LayoutA.qml", "bottomBar"),
    "B": (QML / "layouts" / "LayoutB" / "LayoutB.qml", "controlBar"),
    "C": (QML / "layouts" / "LayoutC" / "LayoutC.qml", "capsule"),
}


def block(text: str, start_pattern: str) -> str:
    """取 `id: xxx` 所归属的那个 QML 块。

    声明块的 `{` 在 id 之前（`Rectangle {\\n  id: bottomBar`），所以先向前跳过空白，
    确认遇到的是 `{`，再从那个位置配平。向后找 `{` 会落到第一个子项上，取出来的
    是子块——门禁会因此误报「没上报 hover」。
    """
    m = re.search(start_pattern, text)
    if not m:
        return ""
    j = m.start() - 1
    while j >= 0 and text[j] in " \t\r\n":
        j -= 1
    if j < 0 or text[j] != "{":
        return ""
    depth = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return text[j:k + 1]
    return ""


def main() -> int:
    problems: list[str] = []
    main = MAIN_QML.read_text(encoding="utf-8", errors="replace")

    if not re.search(r"property\s+bool\s+chromeBarHovered\s*:", main):
        problems.append("D1 Main.qml 里没有 chromeBarHovered（跨布局上报口被删）")
    elif not re.search(r"chromeBarHovered\s*:[^\n]*uiState\.barHovered", main):
        problems.append("D1 chromeBarHovered 不再读 uiState.barHovered"
                        "（自己养一份 bool 就没人写它，判定恒 false → 照旧闪）")

    timer = block(main, r"id:\s*chromeHideTimer")
    if not timer:
        problems.append("D2 找不到 chromeHideTimer")
    elif "chromeBarHovered" not in timer:
        problems.append("D2 chromeHideTimer.running 不再读 chromeBarHovered（鼠标在条上也会照常隐藏 → 闪烁）")
    elif "cursorInChromeBand" not in timer:
        # 4.2.0：hover 判定有四方在抢独占（底热区、顶热区、底条本体、条内按钮），
        # 任何一方在某个子控件上判成「不在」，2.5s 后就闪一次。到点时按光标与
        # 两条界面带的几何关系再核一遍，是这条闪烁链上的最后一道闸，不许被删。
        problems.append("D2 chromeHideTimer 到点没有做几何复核（cursorInChromeBand）"
                        "：只信 hover 判定时，光标停在条上仍会 2.5s 闪一次")

    for theme, (path, bar_id) in BAR_FILES.items():
        if not path.exists():
            problems.append(f"D3 找不到 {path}")
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        bar = block(text, r"id:\s*%s\b" % re.escape(bar_id))
        if not bar:
            problems.append(f"D3 {path.name} 里找不到控制条根项 id: {bar_id}")
            continue
        if not re.search(r"uiState\.barHovered\s*=\s*hovered", bar):
            problems.append(f"D3 {theme} 布局控制条（{bar_id}）没有把 hover 上报到 uiState.barHovered")

    for zone_id in ("controlZone", "topZone"):
        zone = block(main, r"id:\s*%s\b" % zone_id)
        if not zone:
            problems.append(f"D4 找不到热区 {zone_id}")
            continue
        if not re.search(r"blocking\s*:\s*false", zone):
            problems.append(f"D4 {zone_id} 的 HoverHandler 不是 blocking: false（会吃掉条内控件的悬停）")

    # D5：往 Window.window 写状态。属性不在 QQuickView 上，赋值静默丢弃，qmllint 也不报。
    # 只认「取属性再赋值」的形状；`const w = Window.window` 这种读取不算。
    write_re = re.compile(r"(?:Window\.window|shellWindow)\.\w+\s*=(?!=)")
    for path in sorted(QML.rglob("*.qml")):
        text = path.read_text(encoding="utf-8", errors="replace")
        for line_no, line in enumerate(text.splitlines(), start=1):
            code = line.split("//")[0]
            if write_re.search(code):
                problems.append(f"D5 {path.relative_to(ROOT)}:{line_no} 往 Window.window 写状态"
                                "（属性不在窗口对象上，赋值被静默丢弃）")

    print("控制条自动隐藏：判定 = 热区 ∪ 控制条本体（三套布局各自上报）")
    if problems:
        for p in problems:
            print(f"  ✗ {p}")
        return 1
    print("  通过：5 条结构判据全绿（鼠标停在条上不会判成离开，无自反馈闪烁）")
    return 0


if __name__ == "__main__":
    sys.exit(main())