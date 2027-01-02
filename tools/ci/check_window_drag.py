#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""非控件区整窗拖窗门禁（T-102）。

用户口径：现在只有标题栏能拖；除控件区外整窗可拖，chrome 全隐藏时点任意位置都要能拖窗口；
按钮/滑块命中不误拖，同时不能把原来的单击播放/暂停、双击全屏、右键菜单、滚轮丢掉。

判定（静态源码）：
  G1 视频区 MouseArea 带 objectName: "videoMouseArea"，仍保留单击/双击/右键/滚轮处理器；
  G2 左键按下只记基线，移动超过系统拖动阈值才进入 win.startSystemMove()，且全屏不拖；
  G3 进入拖窗时停掉待触发的单击闸门并清空挂起动作；
  G4 拖动后的 onClicked / onDoubleClicked 必须早退，不能拖完又触发播放/暂停或全屏；
  G5 顶部标题拖拽带仍保留（按下即拖 + 双击最大化）；
  G6 拖动阈值来自 Windows/Qt 系统设置（WindowController.startDragDistance → QStyleHints），不写死像素。
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"
MAIN = QML / "Main.qml"
JS = QML / "components" / "WindowDrag.js"
WIN_H = ROOT / "src" / "window" / "WindowController.h"
WIN_CPP = ROOT / "src" / "window" / "WindowController.cpp"


def find_named_block(text: str, object_name: str) -> str:
    m = re.search(r'objectName\s*:\s*"%s"' % re.escape(object_name), text)
    if not m:
        return ""
    j = m.start() - 1
    while j >= 0 and text[j] != "{":
        j -= 1
    if j < 0:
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
    main_qml = MAIN.read_text(encoding="utf-8", errors="replace")
    js = JS.read_text(encoding="utf-8", errors="replace") if JS.exists() else ""
    win_h = WIN_H.read_text(encoding="utf-8", errors="replace")
    win_cpp = WIN_CPP.read_text(encoding="utf-8", errors="replace")

    if "function shouldBegin(" not in js or "Math.abs(" not in js:
        problems.append("qml/components/WindowDrag.js 缺少可单测的 shouldBegin() 阈值判定")

    area = find_named_block(main_qml, "videoMouseArea")
    if not area:
        problems.append("Main.qml 视频区 MouseArea 缺少 objectName: \"videoMouseArea\"（无法定位整窗拖窗层）")
    else:
        if "dragArmed = mouse.button === Qt.LeftButton" not in area:
            problems.append("videoMouseArea.onPressed 未只在左键按下时武装拖动（右键/侧键不能误拖）")
        if not re.search(r"dragStarted\s*=\s*false", area):
            problems.append("videoMouseArea 按下/新姿势没有重置 dragStarted")
        if "WindowDrag.shouldBegin(" not in area or "win.startSystemMove()" not in area:
            problems.append("videoMouseArea 未按阈值调用 WindowDrag.shouldBegin + win.startSystemMove（整窗不可拖）")
        if "win.fullscreen" not in area:
            problems.append("videoMouseArea 没有排除全屏态（全屏下拖窗会变成无意义系统移动）")
        if "clickGate.stop()" not in area or "root.pendingClickAction = \"\"" not in area:
            problems.append("进入拖窗时没有撤掉挂起的单击（拖完会冒一次播放/暂停）")
        if not re.search(r"onClicked\s*:[^\n]*\n\s*if\s*\(dragStarted\)", area):
            problems.append("videoMouseArea.onClicked 没有 dragStarted 早退（拖窗松手会触发播放/暂停）")
        if not re.search(r"onDoubleClicked\s*:[^\n]*\n\s*if\s*\(dragStarted\)", area):
            problems.append("videoMouseArea.onDoubleClicked 没有 dragStarted 早退（拖窗会误触双击全屏）")
        for handler in ("onClicked", "onDoubleClicked", "onWheel", "onPressed"):
            if not re.search(r"\b%s\s*:" % handler, area):
                problems.append(f"videoMouseArea 缺少 {handler}（原有视频区交互被删）")

    strip = find_named_block(main_qml, "dragStrip")
    if not strip:
        # dragStrip 没有 objectName 时退回按 id 找块
        m = re.search(r"id:\s*dragStrip\b", main_qml)
        if m:
            j = m.start() - 1
            while j >= 0 and main_qml[j] != "{":
                j -= 1
            depth = 0
            for k in range(j, len(main_qml)):
                if main_qml[k] == "{":
                    depth += 1
                elif main_qml[k] == "}":
                    depth -= 1
                    if depth == 0:
                        strip = main_qml[j:k + 1]
                        break
    if not strip:
        problems.append("Main.qml 找不到标题拖拽带 dragStrip")
    else:
        if "win.startSystemMove()" not in strip or "win.toggleMaximize()" not in strip:
            problems.append("标题拖拽带 dragStrip 缺按下拖动或双击最大化")
        if "visible: !win.fullscreen" not in strip:
            problems.append("标题拖拽带 dragStrip 未在全屏时隐藏")

    if "startDragDistance" not in win_h:
        problems.append("WindowController.h 未声明 startDragDistance()，QML 拿不到系统拖动阈值")
    if "styleHints()->startDragDistance()" not in win_cpp:
        problems.append("WindowController.cpp 的 startDragDistance() 未取 QStyleHints 系统阈值")

    if problems:
        print(f"非控件区整窗拖窗判据未通过 {len(problems)} 条：")
        for p in problems:
            print("  ✗ " + p)
        return 1
    print("非控件区整窗拖窗判据通过：视频区左键过系统阈值进系统移动，单击/双击/右键/滚轮保留，控件层仍在上层")
    return 0


if __name__ == "__main__":
    sys.exit(main())
