"""生成 Palune 文件关联图标（合并版：纸张轮廓 + 折角 + 上一版的三条斜置竖条 + 大号扩展名）。

三种画法同文件内并存，便于出三方对照：
- legacy：上一版复刻（深色圆角方块 + 三条斜置圆角竖条 + 大号扩展名）。
          原脚本与旧预览在上一轮重做时已被覆盖，且未纳入 git，这里按原描述与同一套
          字号适配参数复刻，用于同尺寸、同算法的对照与笔画实测。
- paper ：上一版纸张方案（竖版纸张 + 折角 + 底部色条 + 分类标识）。
- merged：本轮交付方案。纸张轮廓 + 右上折角保留；主视觉回到三条斜置圆角竖条 +
          同位置的大号扩展名，字号与适配逻辑与 legacy 完全一致（不收小）；
          暖冷色系沿用。

输出：
- assets/icons/formats/<ext>.ico（merged，16/24/32/48/64/128/256 逐尺寸原生绘制）
- qa/evidence/icons-preview.png（merged，18 格式 128px 总览）
- qa/evidence/file-icons-sizes.png（merged，16/24/32/48/256 整数放大）
- qa/evidence/icons-compare-3way.png（legacy/paper/merged 同尺寸并排对照）
- qa/evidence/icon-stroke-metrics.txt（16px 扩展名笔画像素实测）

运行：python tools/assets/make_format_icons.py
"""
from __future__ import annotations

import colorsys
import io
import os
import struct

from PIL import Image, ImageDraw, ImageFont

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT_DIR = os.path.join(ROOT, "assets", "icons", "formats")
PREVIEW_DIR = os.path.join(ROOT, "qa", "evidence")
SIZES = [16, 24, 32, 48, 64, 128, 256]

VIDEO = ["mp4", "mkv", "mov", "webm", "avi", "ts", "m2ts", "flv", "wmv", "mpg", "mpeg", "ogv"]
AUDIO = ["m4a", "mp3", "flac", "wav", "aac", "opus"]

PAPER = (243, 245, 249, 255)
PAPER_FOLD = (205, 212, 223, 255)
EDGE = (168, 177, 191, 255)
INK = (24, 30, 40, 255)
LEGACY_BG = (31, 36, 46, 255)
LEGACY_TEXT = (245, 247, 251, 255)
WHITE = (255, 255, 255, 255)

# 超采样倍数：每个尺寸单独绘制。
SS = {16: 8, 24: 6, 32: 5, 48: 4, 64: 3, 128: 2, 256: 1}

# 三条竖条与扩展名共用的构图参数（legacy 与 merged 必须完全一致）。
BAR_ANGLE = -18.0
BAR_W = 0.125          # 单条宽度（占画布）
BAR_GAP = 0.060        # 条间距
BAR_CX = 0.47          # 竖条组中心 x（纸面略偏左，避开折角）
BAR_CY = 0.35          # 竖条组中心 y
BAR_HEIGHTS = (0.28, 0.42, 0.33)
TEXT_TOP = 0.58        # 扩展名区域上沿
TEXT_BOTTOM = 0.92     # 扩展名区域下沿
TEXT_MAX_W = 0.80      # 扩展名最大宽度


def _palette(n: int, base_hue: float, span: float, sat: float, val: float):
    out = []
    for i in range(n):
        t = i / (n - 1) if n > 1 else 0.5
        h = (base_hue + span * t) % 360.0
        # 相邻两档交替明度，避免同一条色带里 12 个色相挤在一起分不开。
        v = val - 0.07 * (i % 2)
        r, g, b = colorsys.hsv_to_rgb(h / 360.0, sat, v)
        out.append((int(r * 255), int(g * 255), int(b * 255), 255))
    return out


_VIDEO_PAL = _palette(len(VIDEO), 350, 55, 0.80, 0.97)   # 暖：红->橙->琥珀
_AUDIO_PAL = _palette(len(AUDIO), 165, 95, 0.62, 0.93)  # 冷：青->蓝紫
COLOR = {s: _VIDEO_PAL[i] for i, s in enumerate(VIDEO)}
COLOR.update({s: _AUDIO_PAL[i] for i, s in enumerate(AUDIO)})


def _font_file() -> str | None:
    for name in ("seguisb.ttf", "arialbd.ttf", "segoeuib.ttf", "segoeui.ttf"):
        candidate = os.path.join(os.environ.get("WINDIR", r"C:\Windows"), "Fonts", name)
        if os.path.exists(candidate):
            return candidate
    return None


def _ui_font(px: int):
    for name in ("msyh.ttc", "msyhbd.ttc", "segoeui.ttf"):
        p = os.path.join(os.environ.get("WINDIR", r"C:\Windows"), "Fonts", name)
        if os.path.exists(p):
            try:
                return ImageFont.truetype(p, px)
            except OSError:
                pass
    return ImageFont.load_default()


def _font(px: int):
    p = _font_file()
    if p:
        try:
            return ImageFont.truetype(p, px)
        except OSError:
            pass
    return ImageFont.load_default()


def _fit_font(draw: ImageDraw.ImageDraw, text: str, max_w: float, max_h: float):
    """在给定像素盒内找最大可读字号（legacy / merged 共用）。"""
    best = None
    lo, hi = 6, max(8, int(max_h * 1.6))
    while lo <= hi:
        mid = (lo + hi) // 2
        f = _font(mid)
        b = draw.textbbox((0, 0), text, font=f)
        w, h = b[2] - b[0], b[3] - b[1]
        if w <= max_w and h <= max_h:
            best = (mid, f, b)
            lo = mid + 1
        else:
            hi = mid - 1
    return best


def _draw_bars(img: Image.Image, S: int, color) -> None:
    """三条斜置圆角竖条。整层旋转后合成，避免逐条多边形在斜边出现锯齿。"""
    bw = S * BAR_W
    gap = S * BAR_GAP
    cx, cy = S * BAR_CX, S * BAR_CY
    total = len(BAR_HEIGHTS) * bw + (len(BAR_HEIGHTS) - 1) * gap
    layer = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(layer)
    x = cx - total / 2
    for ratio in BAR_HEIGHTS:
        hh = S * ratio
        d.rounded_rectangle([x, cy - hh / 2, x + bw, cy + hh / 2],
                            radius=bw / 2, fill=color)
        x += bw + gap
    layer = layer.rotate(BAR_ANGLE, resample=Image.BICUBIC, center=(cx, cy))
    img.alpha_composite(layer)


def _ext_fit(S: int, suffix: str):
    scratch = Image.new("RGBA", (1, 1))
    d = ImageDraw.Draw(scratch)
    top, bottom = S * TEXT_TOP, S * TEXT_BOTTOM
    return _fit_font(d, suffix.upper(), S * TEXT_MAX_W, bottom - top)


def _draw_ext(img: Image.Image, S: int, suffix: str, fill) -> None:
    fit = _ext_fit(S, suffix)
    if not fit:
        return
    _, f, b = fit
    tw, th = b[2] - b[0], b[3] - b[1]
    top, bottom = S * TEXT_TOP, S * TEXT_BOTTOM
    cx = S * 0.5
    ty = top + (bottom - top - th) / 2 - b[1]
    ImageDraw.Draw(img).text((cx - tw / 2 - b[0], ty), suffix.upper(), font=f, fill=fill)


def draw_legacy(size: int, suffix: str) -> Image.Image:
    """上一版复刻：深色圆角方块 + 三条斜置竖条 + 大号扩展名。"""
    k = SS[size]
    S = size * k
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    m = S * 0.04
    ImageDraw.Draw(img).rounded_rectangle([m, m, S - m, S - m], radius=S * 0.20,
                                          fill=LEGACY_BG)
    _draw_bars(img, S, COLOR[suffix])
    _draw_ext(img, S, suffix, LEGACY_TEXT)
    return img.resize((size, size), Image.LANCZOS)


def draw_paper(size: int, suffix: str) -> Image.Image:
    """纸张版：竖版纸张 + 折角 + 内嵌底部色条 + 分类标识。"""
    k = SS[size]
    S = size * k
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    color = COLOR[suffix]

    x0, x1 = S * 0.145, S * 0.855
    y0, y1 = S * 0.045, S * 0.955
    w, h = x1 - x0, y1 - y0
    r = max(0.5, S * 0.035)
    edge_w = max(1, round(S * 0.010))
    d.rounded_rectangle([x0, y0, x1, y1], radius=r, fill=PAPER,
                        outline=EDGE, width=edge_w)

    fold = w * 0.36
    d.polygon([(x1 - fold, y0), (x1 - fold, y0 + fold), (x1, y0 + fold)], fill=PAPER_FOLD)
    d.line([(x1 - fold, y0), (x1 - fold, y0 + fold)], fill=EDGE, width=edge_w)
    d.line([(x1 - fold, y0 + fold), (x1, y0 + fold)], fill=EDGE, width=edge_w)

    bh = h * 0.30
    bt = y1 - bh
    d.rounded_rectangle([x0, bt, x1, y1], radius=r, fill=color)
    d.rectangle([x0, bt, x1, bt + r], fill=color)

    if suffix in VIDEO:
        cx, cy = (x0 + x1) / 2, bt + bh / 2
        hh = max(3.0, size * 0.26) * k
        ww = max(2.6, size * 0.22) * k
        d.polygon([(cx - ww * 0.42, cy - hh * 0.5), (cx - ww * 0.42, cy + hh * 0.5),
                   (cx + ww * 0.58, cy)], fill=WHITE)
    else:
        cx, cy = (x0 + x1) / 2, bt + bh / 2
        bar_w = max(1.6, size * 0.11) * k
        gap = max(1.4, size * 0.10) * k
        hs = (0.55, 1.0, 0.7)
        total = len(hs) * bar_w + (len(hs) - 1) * gap
        sx = cx - total / 2
        for i, ratio in enumerate(hs):
            hh = max(3.0, size * 0.30) * ratio * k
            xx = sx + i * (bar_w + gap)
            d.rounded_rectangle([xx, cy - hh / 2, xx + bar_w, cy + hh / 2],
                                radius=bar_w / 2, fill=WHITE)

    top, bottom = y0 + h * 0.10, bt - h * 0.05
    fit = _fit_font(d, suffix.upper(), w * 0.80, bottom - top)
    if fit:
        _, f, b = fit
        tw, th = b[2] - b[0], b[3] - b[1]
        d.text(((x0 + x1) / 2 - tw / 2 - b[0], top + (bottom - top - th) / 2 - b[1]),
               suffix.upper(), font=f, fill=INK)

    return img.resize((size, size), Image.LANCZOS)


def draw_merged(size: int, suffix: str) -> Image.Image:
    """合并版：纸张 + 折角（文件形态）+ 上一版的三条竖条与大号扩展名（识别度）。"""
    k = SS[size]
    S = size * k
    img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    color = COLOR[suffix]

    # 纸面尽量撑满画布，给竖条和扩展名留出与上一版相同的可用面积。
    x0, x1 = S * 0.08, S * 0.92
    y0, y1 = S * 0.03, S * 0.97
    w = x1 - x0
    r = max(0.5, S * 0.045)
    edge_w = max(1, round(S * 0.008))
    d.rounded_rectangle([x0, y0, x1, y1], radius=r, fill=PAPER,
                        outline=EDGE, width=edge_w)

    # 折角收小一档，避免与竖条组右上角相撞；16px 仍保留缺口。
    fold = w * 0.22
    d.polygon([(x1 - fold, y0), (x1 - fold, y0 + fold), (x1, y0 + fold)], fill=PAPER_FOLD)
    d.line([(x1 - fold, y0), (x1 - fold, y0 + fold)], fill=EDGE, width=edge_w)
    d.line([(x1 - fold, y0 + fold), (x1, y0 + fold)], fill=EDGE, width=edge_w)

    _draw_bars(img, S, color)
    _draw_ext(img, S, suffix, INK)
    return img.resize((size, size), Image.LANCZOS)


RENDERERS = {"legacy": draw_legacy, "paper": draw_paper, "merged": draw_merged}


def write_ico(path: str, frames: dict[int, Image.Image]) -> None:
    """写多尺寸 ICO：每个尺寸单独存一张 PNG 数据，保留各自的原生绘制结果。"""
    sizes = sorted(frames)
    header = struct.pack("<HHH", 0, 1, len(sizes))
    entries = bytearray()
    blobs = []
    offset = 6 + 16 * len(sizes)
    for s in sizes:
        buf = io.BytesIO()
        frames[s].save(buf, format="PNG")
        data = buf.getvalue()
        blobs.append(data)
        dim = 0 if s >= 256 else s
        entries += struct.pack("<BBBBHHII", dim & 0xFF, dim & 0xFF, 0, 0, 1, 32,
                               len(data), offset)
        offset += len(data)
    with open(path, "wb") as fh:
        fh.write(header)
        fh.write(bytes(entries))
        for data in blobs:
            fh.write(data)


def _measure_16(suffix: str, variant: str):
    """在 16px 成品上量扩展名笔画：按行/列扫描连续墨迹，取中位宽度。

    判定墨迹：以区域背景亮度为基准，亮度差 >55 且低饱和（排除彩色竖条）。
    这样深底白字与白纸黑字用同一把尺子，数值可直接对比。
    """
    im = RENDERERS[variant](16, suffix).convert("RGBA")
    px = im.load()
    y0, y1 = int(round(16 * 0.58)), int(round(16 * 0.96))
    x0, x1 = int(round(16 * 0.10)), int(round(16 * 0.90))

    def lum(c):
        return 0.299 * c[0] + 0.587 * c[1] + 0.114 * c[2]

    samples = []
    for y in range(y0, y1):
        for x in range(x0, x1):
            r, g, b, a = px[x, y]
            if a > 128:
                samples.append(lum((r, g, b)))
    samples.sort()
    bg = samples[len(samples) // 2] if samples else 0.0

    def is_ink(x: int, y: int) -> bool:
        r, g, b, a = px[x, y]
        if a < 128:
            return False
        if abs(lum((r, g, b)) - bg) <= 55:
            return False
        return max(r, g, b) - min(r, g, b) < 45  # 扩展名是中性色，竖条是彩色

    runs_h, runs_v = [], []
    ink_px = 0
    bx0, by0, bx1, by1 = 99, 99, -1, -1
    for y in range(y0, y1):
        run = 0
        for x in range(x0, x1):
            if is_ink(x, y):
                run += 1
                ink_px += 1
                bx0, by0 = min(bx0, x), min(by0, y)
                bx1, by1 = max(bx1, x), max(by1, y)
            elif run:
                runs_h.append(run)
                run = 0
        if run:
            runs_h.append(run)
    for x in range(x0, x1):
        run = 0
        for y in range(y0, y1):
            if is_ink(x, y):
                run += 1
            elif run:
                runs_v.append(run)
                run = 0
        if run:
            runs_v.append(run)

    def stat(vals):
        if not vals:
            return (0, 0, 0)
        vals = sorted(vals)
        n = len(vals)
        return (vals[n // 4], vals[n // 2], vals[(3 * n) // 4])

    fit = _ext_fit(16 * SS[16], suffix)
    font_px = round(fit[0] / SS[16], 1) if fit else 0.0
    return {
        "suffix": suffix,
        "variant": variant,
        "font_px": font_px,
        "text_bbox": (bx1 - bx0 + 1, by1 - by0 + 1) if bx1 >= bx0 else (0, 0),
        "ink_px": ink_px,
        "h_run": stat(runs_h),
        "v_run": stat(runs_v),
    }


def main() -> None:
    os.makedirs(OUT_DIR, exist_ok=True)
    os.makedirs(PREVIEW_DIR, exist_ok=True)

    all_formats = VIDEO + AUDIO

    # 交付图标：merged，逐尺寸原生绘制。
    merged_cache: dict[int, dict[str, Image.Image]] = {s: {} for s in SIZES}
    for suffix in all_formats:
        frames = {}
        for s in SIZES:
            im = draw_merged(s, suffix)
            merged_cache[s][suffix] = im
            frames[s] = im
        write_ico(os.path.join(OUT_DIR, f"{suffix}.ico"), frames)

    # 1) merged 总览：全部格式 128px。
    per_row, cell, label_h = 6, 150, 30
    rows = (len(all_formats) + per_row - 1) // per_row
    sheet = Image.new("RGB", (per_row * cell, rows * (cell + label_h)), (12, 14, 17))
    d = ImageDraw.Draw(sheet)
    f = _ui_font(20)
    for i, suffix in enumerate(all_formats):
        col, row = i % per_row, i // per_row
        x, y = col * cell, row * (cell + label_h)
        icon = merged_cache[128][suffix]
        sheet.paste(icon, (x + (cell - 128) // 2, y + 16), icon)
        d.text((x + 10, y + cell + 2), f".{suffix}", font=f, fill=(200, 205, 214))
    sheet.save(os.path.join(PREVIEW_DIR, "icons-preview.png"))

    # 2) merged 尺寸阶梯。
    cols = ["mp4", "mkv", "m2ts", "mp3", "flac", "opus"]
    ladder_sizes = [16, 24, 32, 48, 256]
    box, gap_x, gap_y, row_label_w, head_h = 256, 24, 20, 110, 44
    ladder = Image.new("RGB", (row_label_w + len(cols) * (box + gap_x) + gap_x,
                               head_h + len(ladder_sizes) * (box + gap_y) + gap_y),
                       (16, 18, 22))
    d = ImageDraw.Draw(ladder)
    fl = _ui_font(22)
    for c, suffix in enumerate(cols):
        d.text((row_label_w + c * (box + gap_x) + box // 2 - 20, 12), f".{suffix}",
               font=fl, fill=(210, 216, 226))
    for r, s in enumerate(ladder_sizes):
        y = head_h + r * (box + gap_y)
        d.text((14, y + box // 2 - 12), f"{s}px", font=fl, fill=(200, 205, 214))
        factor = max(1, 256 // s)
        shown = s * factor
        for c, suffix in enumerate(cols):
            x = row_label_w + c * (box + gap_x)
            big = merged_cache[s][suffix].resize((shown, shown), Image.NEAREST)
            ladder.paste(big, (x + (box - shown) // 2, y + (box - shown) // 2), big)
    ladder.save(os.path.join(PREVIEW_DIR, "file-icons-sizes.png"))

    # 3) 三方对照：上一版 / 纸张版 / 合并版，mp4 与 mp3 各一组。
    variants = ["legacy", "paper", "merged"]
    vnames = {"legacy": "上一版", "paper": "纸张版", "merged": "合并版"}
    groups = ["mp4", "mp3"]
    cellw, gap = 256, 18
    left = 96
    head1, head2, head = 40, 30, 70
    width = left + len(groups) * len(variants) * (cellw + gap) + gap
    height = head + len(ladder_sizes) * (cellw + 22) + 22
    cmp_img = Image.new("RGB", (width, height), (14, 16, 20))
    d = ImageDraw.Draw(cmp_img)
    fg, fs, fr = _ui_font(24), _ui_font(18), _ui_font(20)
    for g, suffix in enumerate(groups):
        gx = left + g * len(variants) * (cellw + gap)
        d.text((gx + (len(variants) * (cellw + gap) - gap) // 2 - 22, 8),
               f".{suffix}", font=fg, fill=(226, 231, 240))
        for v, variant in enumerate(variants):
            vx = gx + v * (cellw + gap)
            d.text((vx + cellw // 2 - 28, head1 + 2), vnames[variant],
                   font=fs, fill=(170, 178, 190))
    for r, s in enumerate(ladder_sizes):
        y = head + r * (cellw + 22)
        d.text((14, y + cellw // 2 - 12), f"{s}px", font=fr, fill=(200, 205, 214))
        factor = max(1, 256 // s)
        shown = s * factor
        for g, suffix in enumerate(groups):
            for v, variant in enumerate(variants):
                x = left + g * len(variants) * (cellw + gap) + v * (cellw + gap)
                icon = RENDERERS[variant](s, suffix)
                big = icon.resize((shown, shown), Image.NEAREST)
                cmp_img.paste(big, (x + (cellw - shown) // 2,
                                    y + (cellw - shown) // 2), big)
    cmp_img.save(os.path.join(PREVIEW_DIR, "icons-compare-3way.png"))

    # 4) 16px 笔画实测：legacy / merged 同算法对比。
    metric_suffixes = ["mp4", "mkv", "m2ts", "mp3", "flac", "opus"]
    lines = ["16px 扩展名笔画实测（连续墨迹游程，px）",
             "variant\tsuffix\tfont_px\ttext_w*h\tink_px\th_run_p25/median/p75\tv_run_p25/median/p75"]
    for variant in ("legacy", "merged"):
        for suffix in metric_suffixes:
            m = _measure_16(suffix, variant)
            lines.append("{}\t{}\t{}\t{}x{}\t{}\t{}/{}/{}\t{}/{}/{}".format(
                m["variant"], m["suffix"], m["font_px"], m["text_bbox"][0], m["text_bbox"][1],
                m["ink_px"], m["h_run"][0], m["h_run"][1], m["h_run"][2],
                m["v_run"][0], m["v_run"][1], m["v_run"][2]))
    with open(os.path.join(PREVIEW_DIR, "icon-stroke-metrics.txt"), "w", encoding="utf-8") as fh:
        fh.write("\n".join(lines) + "\n")

    print("\n".join(lines))
    print(f"icons: {len(all_formats)} -> {OUT_DIR}")
    print(f"preview: {os.path.join(PREVIEW_DIR, 'icons-preview.png')}")
    print(f"sizes:   {os.path.join(PREVIEW_DIR, 'file-icons-sizes.png')}")
    print(f"compare: {os.path.join(PREVIEW_DIR, 'icons-compare-3way.png')}")


if __name__ == "__main__":
    main()
