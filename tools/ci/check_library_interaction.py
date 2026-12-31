#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""媒体库鼠标交互门禁（4.9.0 / T-118）。

钉住用户确认过的五条行为口径，避免「整卡热区、悬停反馈、滚轮不穿透、空白不响应、
行级右键菜单」只靠人眼在实机上试错：

  L1 海报卡片：整卡（封面 + 标题 + 副行）同一热区，热区不在 tile 内部；封面底色/描边、
     标题颜色一起跟同一悬停态；左键只走 activateItem，不改成单击选中/双击播放。
  L2 列表行：整行热区、悬停行底色与标题颜色联动、左键同走 activateItem。
  L3 最近项 ×：只在该卡/行悬停时显示，点它只移除最近记录并吞掉事件，不触发播放。
  L4 行级右键：点击右键按 scene 坐标弹 ContextMenu；菜单含 播放/打开剧集、加入队列、
     打开所在文件夹、从库移除、从最近移除；且 C++ 提供 hideItems / revealInExplorer。
  L5 隐藏条目只有一处来源：设置落盘 library.hiddenPaths，rebuildItems 统一过滤
     items/localItems/serverItems 三路视图，并有单测覆盖重开与重扫。
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"
LIB = QML / "LibraryPanel.qml"
LIB_H = ROOT / "src" / "media" / "MediaLibraryService.h"
LIB_CPP = ROOT / "src" / "media" / "MediaLibraryService.cpp"
TEST = ROOT / "tests" / "unit" / "tst_media.cpp"


def brace_block_at(text: str, j: int) -> str:
    depth = 0
    for k in range(j, len(text)):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return text[j : k + 1]
    return ""


def block_for_id(text: str, ident: str) -> str:
    m = re.search(r"\bid\s*:\s*%s\b" % re.escape(ident), text)
    if not m:
        return ""
    j = text.rfind("{", 0, m.start())
    return brace_block_at(text, j) if j >= 0 else ""


def block_after(text: str, pattern: str) -> str:
    m = re.search(pattern, text)
    if not m:
        return ""
    brace = m.end() - 1 if m.end() > m.start() and text[m.end() - 1] == "{" else text.find("{", m.end())
    if brace < 0:
        return ""
    return brace_block_at(text, brace)


def main() -> int:
    problems: list[str] = []
    if not LIB.exists():
        print("✗ 缺少 qml/LibraryPanel.qml")
        return 1
    qml = LIB.read_text(encoding="utf-8", errors="replace")
    h = LIB_H.read_text(encoding="utf-8", errors="replace") if LIB_H.exists() else ""
    cpp = LIB_CPP.read_text(encoding="utf-8", errors="replace") if LIB_CPP.exists() else ""
    test = TEST.read_text(encoding="utf-8", errors="replace") if TEST.exists() else ""

    card = block_for_id(qml, "card")
    if "PanelInputShield" not in card or not re.search(
        r"PanelInputShield\s*\{[^}]*anchors\.fill\s*:\s*parent", card, re.S
    ):
        problems.append("L0 媒体库卡片缺整面 PanelInputShield：空白区/滚轮会穿透到视频层")

    poster = block_for_id(qml, "posterGrid")
    poster_delegate = block_after(poster, r"delegate\s*:\s*Item\s*\{")
    if not poster_delegate:
        problems.append("L1 找不到海报 GridView 的 Item delegate")
    else:
        tile = block_for_id(poster_delegate, "tile")
        hover = block_for_id(poster_delegate, "hoverArea")
        if not tile:
            problems.append("L1 找不到海报 tile 块")
        if tile:
            if re.search(r"\bid\s*:\s*hoverArea\b", tile):
                problems.append("L1 海报热区仍写在 tile 内部：标题/副行点不到，悬停也只认封面")
            if "hoverArea.containsMouse" not in tile:
                problems.append("L1 封面悬停反馈没有绑定整卡 hoverArea")
        if not hover:
            problems.append("L1 缺少海报整卡热区 hoverArea")
        else:
            for label, pat in (
                ("铺满整张卡片", r"anchors\.fill\s*:\s*parent"),
                ("开启悬停", r"hoverEnabled\s*:\s*true"),
                ("收左键+右键", r"acceptedButtons\s*:\s*Qt\.LeftButton\s*\|\s*Qt\.RightButton"),
                ("右键弹行级菜单", r"mouse\.button\s*===?\s*Qt\.RightButton[\s\S]{0,220}openItemMenu"),
                ("左键走 activateItem", r"activateItem\s*\(\s*modelData\s*\)"),
            ):
                if not re.search(pat, hover):
                    problems.append(f"L1 海报热区缺：{label}")
        if tile and "hoverArea.containsMouse" not in tile:
            pass
        if not re.search(r"color:\s*hoverArea\.containsMouse\s*\?\s*tokens\.accent", poster_delegate):
            problems.append("L1 海报标题没有随整卡悬停一起反馈")
        if "isRecent" not in poster_delegate or not re.search(
            r"visible:\s*isRecent\s*&&\s*hoverArea\.containsMouse", poster_delegate
        ):
            problems.append("L3 海报最近项 × 不是「仅整卡悬停显示」")
        if not re.search(r"mouse\.accepted\s*=\s*true\s*[\r\n\s]*win\.removeRecentFile\(modelData\.path\)", poster_delegate):
            problems.append("L3 海报最近项 × 点击没有先吞事件再移除最近记录")

    listview = block_after(qml, r"id\s*:\s*posterGrid[\s\S]*?\bListView\s*\{")
    if not listview:
        listview = block_after(qml, r"\bListView\s*\{")
    row_hover = block_for_id(listview, "rowHover")
    if not listview or not row_hover:
        problems.append("L2 找不到列表 ListView / rowHover")
    else:
        for label, pat in (
            ("整行热区", r"anchors\.fill\s*:\s*parent"),
            ("开启悬停", r"hoverEnabled\s*:\s*true"),
            ("收左键+右键", r"acceptedButtons\s*:\s*Qt\.LeftButton\s*\|\s*Qt\.RightButton"),
            ("右键弹行级菜单", r"mouse\.button\s*===?\s*Qt\.RightButton[\s\S]{0,220}openItemMenu"),
            ("左键走 activateItem", r"activateItem\s*\(\s*modelData\s*\)"),
        ):
            if not re.search(pat, row_hover):
                problems.append(f"L2 列表行热区缺：{label}")
        if not re.search(r"rowHover\.containsMouse\s*\?\s*tokens\.stateHover", listview):
            problems.append("L2 列表行悬停底色没有走 stateHover")
        if not re.search(r"color:\s*rowHover\.containsMouse\s*\?\s*tokens\.accent", listview):
            problems.append("L2 列表标题没有随整行悬停一起反馈")
        if not re.search(r"visible:\s*isRecent\s*&&\s*rowHover\.containsMouse", listview):
            problems.append("L3 列表最近项 × 不是「仅整行悬停显示」")
        if not re.search(r"mouse\.accepted\s*=\s*true\s*[\r\n\s]*win\.removeRecentFile\(modelData\.path\)", listview):
            problems.append("L3 列表最近项 × 点击没有先吞事件再移除最近记录")

    if not re.search(r"activateItem\s*\(\s*modelData\s*\)", poster_delegate or ""):
        problems.append("L1 海报左键没有共用 activateItem")
    if qml.count("libraryPanel.activateItem(modelData)") != 2:
        problems.append("L1/L2 左键入口应只有海报/列表两处且都走 activateItem（不新增单击选中分支）")

    open_menu = block_after(qml, r"function\s+openItemMenu\s*\([^)]*\)\s*\{")
    queue_helper = block_after(qml, r"function\s+queueItem\s*\([^)]*\)\s*\{")
    remove_helper = block_after(qml, r"function\s+removeLibraryItem\s*\([^)]*\)\s*\{")
    menu_all = "\n".join((open_menu, queue_helper, remove_helper))
    if not open_menu:
        problems.append("L4 缺少 openItemMenu")
    else:
        for label, token in (
            ("打开剧集", "打开剧集"),
            ("播放", "播放"),
            ("加入队列", "加入队列"),
            ("打开所在文件夹", "打开所在文件夹"),
            ("从最近移除", "从最近移除"),
            ("从库移除", "从库移除"),
            ("library.hideItems", "library.hideItems"),
            ("library.revealInExplorer", "library.revealInExplorer"),
            ("queue.appendPath", "queue.appendPath"),
            ("queue.append", "queue.append("),
            ("剧集组按整组展开", "groupEpisodePaths"),
        ):
            if token not in menu_all:
                problems.append(f"L4 行级菜单缺 {label}")
    if not re.search(r"ContextMenu\s*\{\s*id\s*:\s*itemMenu", qml):
        problems.append("L4 缺少 itemMenu ContextMenu 实例")

    if "Q_INVOKABLE void hideItems(const QVariantList &paths);" not in h:
        problems.append("L5 MediaLibraryService.h 缺 Q_INVOKABLE hideItems")
    if "Q_INVOKABLE bool revealInExplorer(const QString &path);" not in h:
        problems.append("L5 MediaLibraryService.h 缺 Q_INVOKABLE revealInExplorer")
    for label, pat in (
        ("持久化隐藏集合", r'library\.hiddenPaths'),
        ("rebuildItems 过滤两个内部列表", r"m_visibleLocalItems\s*=\s*visibleOf\(m_localItems\)[\s\S]{0,200}m_visibleRemoteItems\s*=\s*visibleOf\(m_remoteItems\)"),
        ("items 由两路可见列表合并", r"m_items\s*=\s*m_visibleLocalItems;\s*m_items\.append\(m_visibleRemoteItems\)"),
        ("删除时不删文件", r"revealInExplorer|QProcess::startDetached|explorer\.exe"),
    ):
        if not re.search(pat, cpp):
            problems.append(f"L5 实现缺：{label}")
    if "QVariantList localItems() const { return m_visibleLocalItems; }" not in h:
        problems.append("L5 localItems() 仍返回未过滤原始列表")
    if "QVariantList serverItems() const { return m_visibleRemoteItems; }" not in h:
        problems.append("L5 serverItems() 仍返回未过滤原始列表")
    if "hiddenItemStaysHiddenAcrossReloadAndRescan" not in test:
        problems.append("L5 缺少隐藏条目重启/重扫单测")

    if problems:
        print(f"媒体库鼠标交互判据未通过 {len(problems)} 条：")
        for p in problems:
            print("  ✗ " + p)
        return 1
    print("媒体库鼠标交互判据通过：整卡/整行热区、悬停联动、最近项 ×、行级菜单与隐藏落盘全部在位")
    return 0


if __name__ == "__main__":
    sys.exit(main())
