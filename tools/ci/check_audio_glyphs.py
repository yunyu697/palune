#!/usr/bin/env python3
"""声道布局映射完备性检查（4.1.0 判据一）。

声场图的价值全在「布局 ↔ 方位」这张真值表上：表里少一档，那一档会画成空场；
表里把 5.1 与 5.1(side) 画成同一套，这个图就只剩装饰价值。

四条判据：
1. `ChannelLayouts.js` 的布局集合与设置页声道下拉**双向相等**（多一档少一档都红）；
2. 每个布局的喇叭数等于布局名的标称声道数；
3. 每个非 LFE 声道都在 ANGLES 与 SLOT_GEOM 里有几何定义（否则画不出来）；
4. 两对「同名不同位」的布局必须真的不同：5.1 用后环绕、5.1(side) 用侧环绕，
   7.1(wide) 走 FLC/FRC 而不是 SL/SR。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LAYOUTS_FILE = ROOT / "qml" / "components" / "ChannelLayouts.js"
PANEL_FILE = ROOT / "qml" / "SettingsPanel.qml"

# 布局名 → 标称声道数（mpv / ffmpeg 的定义）。auto 不指定布局，按 0 记。
NOMINAL = {
    "auto": 0,
    "mono": 1,
    "stereo": 2,
    "2.1": 3,
    "3.0": 3,
    "4.0": 4,
    "quad": 4,
    "5.0": 5,
    "5.1": 6,
    "5.1(side)": 6,
    "6.1": 7,
    "7.0": 7,
    "7.1": 8,
    "7.1(wide)": 8,
}

# 方位真值：这几对必须互不相同，否则声场图读不出「换布局到底换了什么」。
SIDE_ONLY = {"SL", "SR"}
BACK_ONLY = {"BL", "BR"}
WIDE_ONLY = {"FLC", "FRC"}


def block_between(source: str, start_marker: str, open_ch: str, close_ch: str) -> str:
    """从 start_marker 起找到第一个 open_ch，返回与之配平的块内容。"""
    start = source.find(start_marker)
    if start < 0:
        return ""
    i = source.find(open_ch, start)
    if i < 0:
        return ""
    depth = 0
    for j in range(i, len(source)):
        if source[j] == open_ch:
            depth += 1
        elif source[j] == close_ch:
            depth -= 1
            if depth == 0:
                return source[i + 1 : j]
    return ""


def parse_layouts(source: str) -> dict[str, list[str]]:
    """LAYOUTS = { "name": ["FL", ...], ... }"""
    body = block_between(source, "var LAYOUTS", "{", "}")
    layouts: dict[str, list[str]] = {}
    for m in re.finditer(r'"([^"]+)"\s*:\s*\[([^\]]*)\]', body):
        name = m.group(1)
        keys = [k.strip().strip('"') for k in m.group(2).split(",") if k.strip()]
        layouts[name] = keys
    return layouts


def parse_simple_keys(source: str, marker: str) -> set[str]:
    """ANGLES / SLOT_GEOM 这类「键: 值」表的键集合。"""
    body = block_between(source, marker, "{", "}")
    return set(re.findall(r'"([A-Z]+)"\s*:', body))


def parse_panel_layouts(source: str) -> set[str]:
    """设置页声道下拉的 value 集合。定位靠 shotKey: "channels" 之后的 options 块。"""
    anchor = source.find('shotKey: "channels"')
    if anchor < 0:
        return set()
    body = block_between(source[anchor:], "options", "[", "]")
    return set(re.findall(r'value:\s*"([^"]+)"', body))


def main() -> int:
    for path in (LAYOUTS_FILE, PANEL_FILE):
        if not path.is_file():
            print(f"找不到文件：{path.relative_to(ROOT)}")
            return 1

    js = LAYOUTS_FILE.read_text(encoding="utf-8")
    panel = PANEL_FILE.read_text(encoding="utf-8")

    layouts = parse_layouts(js)
    angles = parse_simple_keys(js, "var ANGLES")
    geoms = parse_simple_keys(js, "var SLOT_GEOM")
    ui_values = parse_panel_layouts(panel)

    problems: list[str] = []

    if not ui_values:
        problems.append('设置页声道下拉里没解析到任何 value（shotKey: "channels" 那段被改动了？）')

    missing_in_js = sorted(ui_values - set(layouts))
    for name in missing_in_js:
        problems.append(f"下拉有 {name}，ChannelLayouts.js 里没有对应映射（这一档会画成空场）")

    extra_in_js = sorted(set(layouts) - ui_values)
    for name in extra_in_js:
        problems.append(f"ChannelLayouts.js 有 {name}，下拉里已经没有这一档（多余映射）")

    for name in sorted(NOMINAL):
        if name not in layouts:
            continue
        keys = layouts[name]
        expect = NOMINAL[name]
        if len(keys) != expect:
            problems.append(f"{name}：喇叭 {len(keys)} 个，标称声道数 {expect}")
        if name == "auto" and keys:
            problems.append("auto 必须显式写成空数组（跟随片源，不画喇叭）")
        if name != "auto" and not keys:
            problems.append(f"{name}：映射为空，会画成空场")
        for key in keys:
            if key == "LFE":
                continue
            if key not in angles:
                problems.append(f"{name}：声道 {key} 缺方位角（ANGLES）")
            if key not in geoms:
                problems.append(f"{name}：声道 {key} 缺摆放几何（SLOT_GEOM）")

    # 同名不同位：这两对是全图的立论点，写成判据防止被「统一简化」掉。
    def has(name: str, keys: set[str]) -> bool:
        return bool(set(layouts.get(name, [])) & keys)

    if "5.1" in layouts and "5.1(side)" in layouts:
        if not has("5.1", BACK_ONLY) or has("5.1", SIDE_ONLY):
            problems.append("5.1 必须用后环绕 BL/BR，不能画成侧环绕 SL/SR")
        if not has("5.1(side)", SIDE_ONLY) or has("5.1(side)", BACK_ONLY):
            problems.append("5.1(side) 必须用侧环绕 SL/SR，不能画成后环绕 BL/BR")
        if set(layouts["5.1"]) == set(layouts["5.1(side)"]):
            problems.append("5.1 与 5.1(side) 的喇叭集合完全相同——两档在图上再也分不出来")
    if "7.1" in layouts and "7.1(wide)" in layouts:
        if not has("7.1(wide)", WIDE_ONLY):
            problems.append("7.1(wide) 必须有 FLC/FRC（宽声道的定义）")
        if has("7.1(wide)", SIDE_ONLY):
            problems.append("7.1(wide) 用的是 FLC/FRC，不该出现侧环绕 SL/SR")
        if set(layouts["7.1"]) == set(layouts["7.1(wide)"]):
            problems.append("7.1 与 7.1(wide) 的喇叭集合完全相同——两档在图上再也分不出来")

    print(f"布局映射：{len(layouts)} 档；下拉：{len(ui_values)} 档；方位：{len(angles)} 个；几何：{len(geoms)} 个")
    if problems:
        print(f"命中 {len(problems)} 处问题：")
        for item in problems:
            print("  " + item)
        return 1
    print("声道映射完备性检查通过：双向对齐，14 档逐一位，两对同名不同位可分")
    return 0


if __name__ == "__main__":
    sys.exit(main())