#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""窗口表面 vs 控制条底板：两件事不许共用同一个带 alpha 的令牌。

为什么需要它：主窗是透明 QQuickView（OverlayWindow::setColor(Qt::transparent)），
视频窗只盖住视频区。任何 alpha < 1 的「窗口表面」都等于把自己交给下面那层决定颜色：
  · 盖在视频黑场上 → 浅色底板 0.55 叠黑 = #8D8E91，整条变灰；
  · 盖在窗口空白处 → 直接透出桌面壁纸，浅色档整窗发脏泛蓝。
4.2 之前 chromePlate 同时喂给「顶栏/技术条/控制条」，于是调一次不透明度就把表面一起拉下水。

判定（结构判据，改回任一形态即红）：
  D1  Tokens.qml 有 chromeSurface，且 alpha 恒为 1.0（不允许挂 chromeOpacity）
  D2  浅色档 chromeOpacityFloor ≥ 0.85（按「最坏情况是纯黑画面」算的下限）
  D3  顶栏 / 技术条这类窗口表面不许用 tokens.chromePlate
  D4  chromePlate 只允许出现在「压在画面上的控制条族」：三布局底条 + 迷你条 + 迷你头
  D5  控制条不透明度滑杆的下限必须读 chromeOpacityFloor（不许再写死一个数）
"""
from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"
TOKENS = QML / "tokens" / "Tokens.qml"

# 允许出现 chromePlate 的处数：只给「压在画面上的条」。
# 按处数而不是按 id 判，是因为有两处底板本来就没有 id（C 的顶部标题胶囊、迷你头底板）；
# 处数写死之后，多出一处就是「表面也去用了带 alpha 的令牌」。
PLATE_QUOTA = {
    "layouts/LayoutA/LayoutA.qml": 1,   # bottomBar
    "layouts/LayoutC/LayoutC.qml": 2,   # capsule + 顶部标题胶囊
    "Main.qml": 2,                      # 迷你头底板 + 迷你条
}

# 属于「窗口自己的面」的 id 前缀：出现 chromePlate 即判红
SURFACE_ID_HINTS = ("topBar", "techBar", "inspector", "sidePanel", "headerBar")


def strip_comments(text: str) -> str:
    return "\n".join(line.split("//")[0] for line in text.splitlines())


def block(text: str, start_pattern: str) -> str:
    """取 `id: xxx` 所归属的 QML 块（`{` 在 id 之前，先向前定位再配平）。"""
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
    tokens = TOKENS.read_text(encoding="utf-8", errors="replace")

    # D1
    m = re.search(r"property\s+color\s+chromeSurface\s*:\s*([^\n]+)", tokens)
    if not m:
        problems.append("D1 Tokens.qml 里没有 chromeSurface（窗口表面令牌）")
    else:
        body = m.group(1)
        if "chromeOpacity" in body:
            problems.append("D1 chromeSurface 挂了 chromeOpacity（表面又跟着控制条一起变透明）")
        if not re.search(r"dark\s*\?", body):
            problems.append("D1 chromeSurface 不是深/浅两套值（D14 会红，且无法判定表面明暗）")
        if not (re.search(r",\s*1\.0\s*\)\s*$", body.strip()) or re.search(r"#[0-9a-fA-F]{6}\b", body)):
            problems.append("D1 chromeSurface 的 alpha 不是恒 1.0（表面会透出桌面/黑场）")

    # D2
    m = re.search(r"property\s+real\s+chromeOpacityFloor\s*:\s*dark\s*\?\s*([0-9.]+)\s*:\s*([0-9.]+)", tokens)
    if not m:
        problems.append("D2 Tokens.qml 里找不到 chromeOpacityFloor")
    else:
        light = float(m.group(2))
        if light < 0.85:
            problems.append(f"D2 浅色档 chromeOpacityFloor = {light} < 0.85"
                            "（浅色底板压黑场会塌成灰，按纯黑画面重算下限）")

    # D3 / D4：逐文件看 chromePlate 出现在哪
    for path in sorted(QML.rglob("*.qml")):
        rel = path.relative_to(QML).as_posix()
        text = strip_comments(path.read_text(encoding="utf-8", errors="replace"))
        count = len(re.findall(r"tokens\.chromePlate\b", text))
        quota = PLATE_QUOTA.get(rel, 0)
        if count == 0:
            continue
        if count > quota:
            if quota == 0:
                problems.append(f"D4 {rel} 用 chromePlate 用了 {count} 处，"
                                "但它不是压在画面上的控制条（表面请用 chromeSurface）")
            else:
                problems.append(f"D4 {rel} 的 chromePlate 有 {count} 处，超过白名单 {quota} 处")
        # 表面块里出现 chromePlate：单独指出来，便于定位
        for hint in SURFACE_ID_HINTS:
            blk = block(text, r"id:\s*%s\w*\b" % hint)
            if blk and "tokens.chromePlate" in blk:
                problems.append(f"D3 {rel} 的 {hint}* 块里用了 chromePlate（表面必须不透明）")

    # D5：设置页拆到 qml/settings/ 后滑杆在通用页文件里，按目录全量搜。
    setting_files = sorted((QML / "settings").glob("*.qml"))
    ptext = "\n".join(p.read_text(encoding="utf-8", errors="replace") for p in setting_files)
    if "minValue: tokens.chromeOpacityFloor" not in ptext:
        problems.append("D5 控制条不透明度滑杆的下限不再读 chromeOpacityFloor")

    print("窗口表面与控制条底板：两件事两个令牌（表面不透明 / 条可调 alpha）")
    if problems:
        for p in problems:
            print(f"  ✗ {p}")
        return 1
    print("  通过：5 条结构判据全绿")
    return 0


if __name__ == "__main__":
    sys.exit(main())