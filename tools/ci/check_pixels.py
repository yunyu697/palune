#!/usr/bin/env python3
"""C9 像素回归：固定场景出图，按区域读数比对，失败给出差异坐标。

为什么不存基线图：一张 1600×900 的 PNG 三四十 KB，八张进仓库就是几百 KB 的二进制，
每次改配色都得重存一遍，diff 里什么都看不见。门禁真正要比的是「读数」——内容包围盒、
条带边界、主色占比、某块矩形里有没有露底。所以基线只存 JSON 读数，图留在本机 qa 目录。

为什么分两类断言：
- 关系型（左右同值、条与面板不重叠、缝宽、贴边）：守的是判据本身，和具体像素值解耦，
  设计微调不会误红，判据被破坏才红。
- 指纹型（主色、占比、包围盒）：抓配色与尺寸回归，改设计要 --bless 重记并人工确认。
只写指纹型会「一改就红」逼着人乱 bless；只写关系型会「配色错了也不红」。

用法：
  python tools/ci/check_pixels.py --exe build-693/Release/Palune.exe --clip <mp4>
  python tools/ci/check_pixels.py --shots D:/palune-qa/pixels
  python tools/ci/check_pixels.py --shots ... --measure        # 只打印读数，不判
  python tools/ci/check_pixels.py --shots ... --bless          # 打印并提示怎样写回基线
"""

from __future__ import annotations

import argparse
import json
import os
import subprocess
import sys
from collections import Counter
from pathlib import Path

try:
    from PIL import Image
except ImportError:  # pragma: no cover
    print("缺少 Pillow：pip install pillow")
    sys.exit(2)

if hasattr(sys.stdout, "reconfigure"):
    sys.stdout.reconfigure(encoding="utf-8")

ROOT = Path(__file__).resolve().parents[2]
BASELINE = ROOT / "tools" / "ci" / "pixel_baseline.json"


# ---------- 读数原语 ----------

def load(path: Path) -> Image.Image:
    return Image.open(path).convert("RGB")


def stage_color(img: Image.Image) -> tuple[int, int, int]:
    """舞台色 = 全图出现最多的颜色。窗口外与透明处都由它填充。"""
    c = Counter(img.getdata())
    return c.most_common(1)[0][0]


def near(a, b, tol: int) -> bool:
    return all(abs(int(x) - int(y)) <= tol for x, y in zip(a, b))


def content_box(img: Image.Image, bg, step: int = 1):
    px = img.load()
    w, h = img.size
    xs, ys = [], []
    for y in range(0, h, step):
        for x in range(0, w, step):
            if px[x, y] != bg:
                xs.append(x)
                ys.append(y)
    if not xs:
        return None
    return [min(xs), min(ys), max(xs), max(ys)]


def band_segments(img: Image.Image, bg, y0: int, y1: int, min_run: int = 4):
    """水平带内，逐行找非舞台色的连续段，取出现最多的那组分段边界。

    取众数是为了抗掉单行噪点（文字抗锯齿、进度条端点）；min_run 挡掉一两个像素的毛刺。
    """
    px = img.load()
    w = img.size[0]
    votes = Counter()
    for y in range(y0, y1):
        segs = []
        start = None
        for x in range(w):
            if px[x, y] != bg:
                if start is None:
                    start = x
            elif start is not None:
                if x - start >= min_run:
                    segs.append((start, x - 1))
                start = None
        if start is not None and w - start >= min_run:
            segs.append((start, w - 1))
        votes[tuple(segs)] += 1
    if not votes:
        return []
    return [list(s) for s in votes.most_common(1)[0][0]]


def column_span(img: Image.Image, bg, x: int, min_run: int = 4):
    px = img.load()
    h = img.size[1]
    ys = [y for y in range(h) if px[x, y] != bg]
    if len(ys) < min_run:
        return None
    return [ys[0], ys[-1]]


def rect_stats(img: Image.Image, rect, bg):
    x0, y0, x1, y1 = rect
    crop = img.crop((max(0, x0), max(0, y0), min(img.size[0], x1), min(img.size[1], y1)))
    data = list(crop.getdata())
    total = len(data) or 1
    c = Counter(data)
    top_color, top_n = c.most_common(1)[0]
    non_bg = sum(1 for p in data if p != bg)
    return {
        "total": total,
        "top_color": list(top_color),
        "top_ratio": round(top_n / total, 4),
        "non_bg_ratio": round(non_bg / total, 4),
        "bg_count": total - non_bg,
    }


# ---------- 场景出图 ----------

def capture(exe: Path, clip: Path, out_dir: Path, scene: dict) -> tuple[Path, str]:
    # 场景字典分两层：外层是断言与 id，出图参数在 shot 里。以前这里按单层取值，
    # 结果 --exe 直跑分支一直 KeyError（--shots 复用旧图时走不到这行，所以从未被执行过）。
    shot = scene.get("shot")
    if not isinstance(shot, dict) or not shot.get("appearance") or not shot.get("theme"):
        raise SystemExit(f"基线场景 {scene.get('id')!r} 缺 shot.appearance / shot.theme，先修 pixel_baseline.json")
    name = scene["id"]
    png = out_dir / f"{name}.png"
    if png.exists():
        png.unlink()
    cfg = out_dir / "cfg" / name
    if cfg.exists():
        subprocess.run(["cmd", "/c", "rd", "/s", "/q", str(cfg)], check=False)
    cfg.mkdir(parents=True, exist_ok=True)
    toml = '[ui]\nappearance = "{ap}"\ntheme = "{th}"\nchromeAutoHide = "never"\n'.format(
        ap=shot["appearance"], th=shot["theme"])
    # 媒体库默认是关的（MediaLibraryService::load 在缺键时按「配过目录才开」推断，
    # 全新安装不背后台索引）。覆盖态场景必须自己把库打开并把索引根指向素材目录，
    # 否则 openLibrary 会被 libraryEnabled 拦掉，拍到的是一张空窗，断言全绿也毫无意义。
    if shot.get("library"):
        toml += '\n[library]\nenabled = true\nroots = ["{}"]\n'.format(clip.parent.as_posix())
    (cfg / "settings.toml").write_text(toml, encoding="utf-8")
    env = dict(os.environ)
    env["PALUNE_CONFIG_DIR"] = str(cfg)
    # 默认 20 s：runbook 第 10 节实测 12 s 会抓到 chromeReveal≈0.5 的中间帧，
    # 那时控制条与面板都只有半透明，颜色断言会按「配色回归」误红（本判据自伤过一次）。
    env["PALUNE_SHOT_DELAY"] = str(shot.get("delay", 20000))
    # 把「控制条该在」这件事钉住：PALUNE_SHOT_PIN=chrome-hover 让两处 hoverLocked 恒真，
    # 由它把 chromeVisible 顶成 true。只设 PALUNE_SHOT_CHROME=force 时，C++ 置真一次之后
    # QML 仍可能回落，实测同一 exe 两张图读到 reveal 0.70 与 1.00 两种值 —— 像素断言按
    # 绝对色值比较，这种漂移会整批误红。
    env["PALUNE_SHOT_PIN"] = "chrome-hover,no-cover"
    env["PALUNE_SHOT_CHROME"] = "force"
    env.pop("PALUNE_SHOT_SEED_QUEUE", None)
    if shot.get("seed_queue"):
        env["PALUNE_SHOT_SEED_QUEUE"] = str(shot["seed_queue"])
    args = [str(exe), "--ui-theme", shot["theme"], "--ui-size", shot.get("size", "1600x900"),
            "--ui-capture", str(png), "--open", str(clip)]
    if shot.get("panel"):
        args += ["--ui-panel", shot["panel"]]
    proc = subprocess.run(args, env=env, capture_output=True)
    if not png.exists():
        return png, f"出图失败（exit={proc.returncode}）"
    return png, ""


# ---------- 断言 ----------

def check_scene(img: Image.Image, scene: dict):
    bg = stage_color(img)
    results = []
    measured = {
        "size": list(img.size),
        "stage": list(bg),
        "content_box": content_box(img, bg),
        "bands": {},
        "rects": {},
    }
    for band in scene.get("measure_bands", []):
        key = f"{band[0]}-{band[1]}"
        measured["bands"][key] = band_segments(img, bg, band[0], band[1])
    for rect in scene.get("measure_rects", []):
        key = ",".join(str(v) for v in rect)
        measured["rects"][key] = rect_stats(img, rect, bg)
    for col in scene.get("measure_cols", []):
        measured["bands"][f"col{col}"] = column_span(img, bg, col)

    # 判据自检：no_color 是拿舞台色去比，若控件底色与舞台色的距离落在容差内，
    # 正确的控件会被判成「露底」，整条断言就废了——而且废得很安静（永远红或永远绿）。
    # 暗色档实测控件色 (15,17,20)/(16,18,21) 与舞台色 (11,12,16) 只差 4~6，
    # 容差 ±6 时必然误判，所以这里先验证「可分」，不可分就直接判红，不许往下走。
    cs = scene.get("control_surface")
    if cs:
        dist = max(abs(int(x) - int(y)) for x, y in zip(cs, bg))
        for a in scene.get("asserts", []):
            if a.get("probe") != "no_color":
                continue
            ctol = a.get("ctol", 6)
            if dist <= ctol * 2:
                results.append({
                    "id": a["id"] + "/判据不可分", "why": "门禁自检",
                    "ok": False,
                    "detail": f"控件底色 {tuple(cs)} 与舞台色 {tuple(bg)} 最大差 {dist}，"
                              f"容差 ±{ctol} 内无法区分，这条 no_color 会把正常控件判成露底",
                })

    for a in scene.get("asserts", []):
        kind = a["probe"]
        ok, detail = True, ""
        if kind == "not_empty":
            st = rect_stats(img, a["rect"], bg)
            ok = st["non_bg_ratio"] >= a.get("min", 0.01)
            detail = f"非舞台色占比 {st['non_bg_ratio']}，要求 ≥ {a.get('min', 0.01)}"
        elif kind == "dominant":
            st = rect_stats(img, a["rect"], bg)
            ok = near(st["top_color"], a["color"], a.get("ctol", 6)) and st["top_ratio"] >= a.get("min", 0.4)
            detail = (f"主色 {tuple(st['top_color'])} 占比 {st['top_ratio']}，"
                      f"要求 {tuple(a['color'])} ±{a.get('ctol', 6)} 且占比 ≥ {a.get('min', 0.4)}")
        elif kind == "no_color":
            st = rect_stats(img, a["rect"], bg)
            want = bg if a.get("color") == "stage" else tuple(a["color"])
            crop = img.crop(tuple(a["rect"]))
            n = sum(1 for p in crop.getdata() if near(p, want, a.get("ctol", 6)))
            ok = n <= a.get("max", 0)
            detail = f"矩形内 {tuple(want)} 出现 {n} 个像素，上限 {a.get('max', 0)}"
        elif kind == "segments":
            segs = band_segments(img, bg, a["band"][0], a["band"][1])
            idx = a.get("index", 0)
            seg = segs[idx] if len(segs) > idx else None
            detail = f"条带 {a['band']} 分段 {segs}（取第 {idx} 段）"
            if "count" in a:
                ok = ok and len(segs) == a["count"]
                detail += f"，要求 {a['count']} 段"
            if "edge_left" in a:
                got = seg[0] if seg else None
                ok = ok and got is not None and abs(got - a["edge_left"]) <= a.get("tol", 2)
                detail += f"；左界 {got}，要求 {a['edge_left']}±{a.get('tol', 2)}"
            if "edge_right" in a:
                got = seg[1] if seg else None
                ok = ok and got is not None and abs(got - a["edge_right"]) <= a.get("tol", 2)
                detail += f"；右界 {got}，要求 {a['edge_right']}±{a.get('tol', 2)}"
            if "symmetric" in a:
                last = segs[-1][1] if segs else None
                w = img.size[0]
                if segs and last is not None:
                    left, right = segs[0][0], w - 1 - last
                    ok = ok and abs(left - right) <= a.get("tol", 1)
                    detail += f"；左右留白 {left} / {right} 须同值 ±{a.get('tol', 1)}"
                else:
                    ok = False
        elif kind == "empty":
            st = rect_stats(img, a["rect"], bg)
            ok = st["non_bg_ratio"] <= a.get("max", 0.0)
            detail = f"非舞台色占比 {st['non_bg_ratio']}，要求 ≤ {a.get('max', 0.0)}"
        elif kind == "vspan":
            got = column_span(img, bg, a["x"])
            ok = got is not None and abs(got[0] - a["expect"][0]) <= a.get("tol", 2) \
                and abs(got[1] - a["expect"][1]) <= a.get("tol", 2)
            detail = f"列 {a['x']} 竖直范围 {got}，要求 {a['expect']}±{a.get('tol', 2)}"
        elif kind == "box":
            got = content_box(img, bg)
            ok = got is not None and all(abs(g - e) <= a.get("tol", 2) for g, e in zip(got, a["expect"]))
            detail = f"内容包围盒 {got}，要求 {a['expect']}±{a.get('tol', 2)}"
        else:
            ok, detail = False, f"未知探针 {kind}"
        results.append({"id": a["id"], "why": a.get("why", ""), "ok": ok, "detail": detail})
    return results, measured


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe")
    ap.add_argument("--clip")
    ap.add_argument("--shots", help="已有截图的目录；不给则用 --exe/--clip 现场出图")
    ap.add_argument("--out", default=None, help="出图目录，默认与 --shots 相同")
    ap.add_argument("--measure", action="store_true", help="只打印读数")
    ap.add_argument("--bless", action="store_true", help="打印读数并导出可写回的 JSON 片段")
    ap.add_argument("--only", default=None, help="只跑某个场景 id")
    args = ap.parse_args()

    if not BASELINE.exists():
        print(f"缺少基线：{BASELINE}")
        return 2
    base = json.loads(BASELINE.read_text(encoding="utf-8"))
    scenes = base["scenes"]
    if args.only:
        scenes = [s for s in scenes if s["id"] == args.only]

    out_dir = Path(args.out or args.shots or ".")
    if not args.shots:
        if not (args.exe and args.clip):
            print("要么给 --shots <目录>，要么同时给 --exe 与 --clip")
            return 2
        out_dir = Path(args.out or (ROOT / "qa" / "pixels"))
        out_dir.mkdir(parents=True, exist_ok=True)

    failures, measures = [], {}
    for scene in scenes:
        if args.shots:
            png = Path(args.shots) / f"{scene['id']}.png"
            err = "" if png.exists() else "截图不存在"
        else:
            png, err = capture(Path(args.exe), Path(args.clip), out_dir, scene)
        if err:
            failures.append({"scene": scene["id"], "id": "capture", "why": "取证图缺失",
                             "detail": err})
            print(f"红 {scene['id']}: {err}")
            continue
        img = load(png)
        results, measured = check_scene(img, scene)
        measures[scene["id"]] = measured
        if args.measure or args.bless:
            print(f"== {scene['id']} 读数")
            print("   size", measured["size"], "stage", measured["stage"],
                  "box", measured["content_box"])
            for k, v in measured["bands"].items():
                print(f"   band {k}: {v}")
            for k, v in measured["rects"].items():
                print(f"   rect {k}: top={tuple(v['top_color'])} {v['top_ratio']} "
                      f"nonbg={v['non_bg_ratio']} bg={v['bg_count']}")
        bad = [r for r in results if not r["ok"]]
        for r in bad:
            failures.append({"scene": scene["id"], **r})
            print(f"红 {scene['id']} · {r['id']}: {r['detail']}" + (f"（{r['why']}）" if r["why"] else ""))
        if not bad and not (args.measure or args.bless):
            print(f"绿 {scene['id']}（{len(results)} 条断言）")

    if args.bless:
        dest = BASELINE.with_name("pixel_baseline.measured.json")
        dest.write_text(json.dumps(measures, ensure_ascii=False, indent=2), encoding="utf-8")
        print(f"\n读数已导出：{dest}（人工核对后把需要的值抄进 {BASELINE.name}）")
        return 0

    if args.measure:
        return 0

    total = sum(len(s.get("asserts", [])) for s in scenes)
    if failures:
        print(f"\n共红 {len(failures)} 条 / 断言 {total} 条")
        return 1
    print(f"\n全部通过：{len(scenes)} 个场景 / {total} 条断言")
    return 0


if __name__ == "__main__":
    sys.exit(main())