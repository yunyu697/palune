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

第五条（4.1.1 加）：标签不出画布、同布局内两两不重叠。
4.1.0 把 FC 上推到 −14、BC 下推到 +21，14 档一档都没测到「字被画布上下缘切掉」——
判据 1–4 全是「画不画得出来」，没有一条问「画出来之后字还在不在」。
缺口补在几何上：按 LABEL_OFFSET（与 ChannelField 同一份真值）+ 圆心 / 画布高 / 字号
复算每个标签的文字框，越小越红的都算。
"""

from __future__ import annotations

import math
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
LAYOUTS_FILE = ROOT / "qml" / "components" / "ChannelLayouts.js"
# T-122：音频页已从 SettingsPanel.qml 拆到独立页文件（按页懒加载）。
PANEL_FILE = ROOT / "qml" / "settings" / "SettingsPageAudio.qml"
FIELD_FILE = ROOT / "qml" / "components" / "ChannelField.qml"
TOKENS_FILE = ROOT / "qml" / "tokens" / "Tokens.qml"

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


def parse_int_prop(source: str, pattern: str) -> int | None:
    """取一个整数属性值，如 centerY: 66 / audioFieldH: 128 / fontCaption: Math.round(10 * ...)。"""
    m = re.search(pattern, source)
    if not m:
        return None
    return int(m.group(1))


# 轴向默认标签（FL/FR/SL/SR）的外推距离，与 ChannelField.paintLabel 的 14 同值。
AXIAL_PUSH = 14
# 大写字母的平均字宽占字号的比例（CJK 字体下量出来的保守值，只用来判重叠）。
CHAR_W_RATIO = 0.66


def label_box(key: str, cx: float, center_y: int, angles: dict, geoms: dict,
              offsets: dict, font_px: int) -> tuple[float, float, float, float] | None:
    """返回某声道标签的文字框 (x0, y0, x1, y1)，坐标系为画布像素。"""
    angle = angles.get(key)
    geom = geoms.get(key)
    if angle is None or geom is None:
        return None
    rad = angle * math.pi / 180.0
    bx = cx + geom["r"] * math.sin(rad)
    by = center_y - geom["r"] * math.cos(rad)
    spec = offsets.get(key)
    if spec:
        lx = bx + spec["dx"]
        ly = by + spec["dy"]
        align = spec["align"]
    else:
        lx = bx + math.sin(rad) * AXIAL_PUSH
        ly = by - math.cos(rad) * AXIAL_PUSH
        align = "right" if math.sin(rad) < 0 else "left"
    w = len(key) * font_px * CHAR_W_RATIO
    h = font_px
    if align == "center":
        x0, x1 = lx - w / 2, lx + w / 2
    elif align == "right":
        x0, x1 = lx - w, lx
    else:
        x0, x1 = lx, lx + w
    return (x0, ly - h / 2, x1, ly + h / 2)


def parse_float_geoms(source: str) -> dict[str, dict]:
    """SLOT_GEOM 的 r 值（布局几何），键 → {r}。"""
    body = block_between(source, "var SLOT_GEOM", "{", "}")
    out: dict[str, dict] = {}
    for m in re.finditer(r'"([A-Z]+)"\s*:\s*\{\s*r:\s*(\d+)', body):
        out[m.group(1)] = {"r": float(m.group(2))}
    return out


def parse_float_angles(source: str) -> dict[str, float]:
    body = block_between(source, "var ANGLES", "{", "}")
    return {k: float(v) for k, v in re.findall(r'"([A-Z]+)"\s*:\s*(-?\d+)', body)}


def parse_label_offsets(source: str) -> dict[str, dict]:
    """LABEL_OFFSET：键 → {dx, dy, align}。"""
    body = block_between(source, "var LABEL_OFFSET", "{", "}")
    out: dict[str, dict] = {}
    for m in re.finditer(
        r'"([A-Z]+)"\s*:\s*\{\s*dx:\s*(-?\d+)\s*,\s*dy:\s*(-?\d+)\s*,\s*align:\s*"(\w+)"', body
    ):
        out[m.group(1)] = {"dx": float(m.group(2)), "dy": float(m.group(3)), "align": m.group(4)}
    return out


def main() -> int:
    for path in (LAYOUTS_FILE, PANEL_FILE, FIELD_FILE, TOKENS_FILE):
        if not path.is_file():
            print(f"找不到文件：{path.relative_to(ROOT)}")
            return 1

    js = LAYOUTS_FILE.read_text(encoding="utf-8")
    panel = PANEL_FILE.read_text(encoding="utf-8")
    field = FIELD_FILE.read_text(encoding="utf-8")
    tokens = TOKENS_FILE.read_text(encoding="utf-8")

    layouts = parse_layouts(js)
    angles = parse_simple_keys(js, "var ANGLES")
    geoms = parse_simple_keys(js, "var SLOT_GEOM")
    ui_values = parse_panel_layouts(panel)

    geo_r = parse_float_geoms(js)
    angle_v = parse_float_angles(js)
    offsets = parse_label_offsets(js)
    center_y = parse_int_prop(field, r"readonly property int centerY:\s*(\d+)")
    field_h = parse_int_prop(tokens, r"readonly property int audioFieldH:\s*(\d+)")
    font_px = parse_int_prop(tokens, r"readonly property int fontCaption:\s*Math\.round\((\d+)")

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

    # 判据五：标签不出画布、同布局内两两不重叠。
    # 4.1.0 的 14 档全部「画得出来」，但 FC 被上缘切掉、BC 被下缘切掉 —— 判据 1–4
    # 一条都没问「字还在不在」。这里按 LABEL_OFFSET 复算文字框，越界与叠字都红。
    if None in (center_y, field_h, font_px):
        problems.append("读不到 centerY / audioFieldH / fontCaption（判据五无法计算）")
    elif center_y is not None and field_h is not None and font_px is not None:
        for name in sorted(layouts):
            keys = [k for k in layouts[name] if k != "LFE"]
            boxes: list[tuple[str, tuple[float, float, float, float]]] = []
            for key in keys:
                box = label_box(key, 0.0, center_y, angle_v, geo_r, offsets, font_px)
                if box is None:
                    continue
                boxes.append((key, box))
                if box[1] < 0 or box[3] > field_h:
                    problems.append(
                        f"{name}：{key} 标签越出画布（文字框 y {box[1]:.1f}–{box[3]:.1f}，"
                        f"画布高 {field_h}）"
                    )
            for i in range(len(boxes)):
                for j in range(i + 1, len(boxes)):
                    a, b = boxes[i][1], boxes[j][1]
                    if a[0] < b[2] and b[0] < a[2] and a[1] < b[3] and b[1] < a[3]:
                        problems.append(f"{name}：{boxes[i][0]} 与 {boxes[j][0]} 的标签文字框重叠")

    print(f"布局映射：{len(layouts)} 档；下拉：{len(ui_values)} 档；方位：{len(angles)} 个；几何：{len(geoms)} 个")
    print(f"标签几何：圆心 {center_y}；画布高 {field_h}；字号 {font_px}；定值档 {len(offsets)} 个")
    if problems:
        print(f"命中 {len(problems)} 处问题：")
        for item in problems:
            print("  " + item)
        return 1
    print("声道映射完备性检查通过：双向对齐，14 档逐一位，两对同名不同位可分，标签全在画布内且不叠")
    return 0


if __name__ == "__main__":
    sys.exit(main())