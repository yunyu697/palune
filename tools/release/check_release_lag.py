#!/usr/bin/env python3
"""发版节奏检查：本地 VERSION 是否已经发出去。

2026-12-23 的教训：2.2.3–2.7.0 七版连续提交却一直没打 tag，线上 `releases/latest`
停在 2.2.2，客户端更新提示也一直指向两个版本前一天的内容——对桌面客户端来说，
「提交了但不发版」等于「用户永远停在旧版」。所以每版收口就跑一次本脚本：

    python tools/release/check_release_lag.py            # 严格：未发版返回 1
    python tools/release/check_release_lag.py --warn-only # 只提示，永远返回 0

判据只有一条：线上清单（默认 `releases/latest/download/latest.json`）里的
`payload.version` 必须等于本地 `VERSION`。清单取不到（断网、代理没开）时报
`SKIP` 而不是 FAIL——网络不可用不能证明「没发版」，也不能证明「发了」。
"""

from __future__ import annotations

import argparse
import json
import re
import sys
import urllib.error
import urllib.request
from pathlib import Path

DEFAULT_FEED = "https://github.com/yunyu697/palune/releases/latest/download/latest.json"
ROOT = Path(__file__).resolve().parents[2]


def read_version() -> str:
    return (ROOT / "VERSION").read_text(encoding="utf-8").strip()


def parse_version(text: str) -> tuple:
    """把 2.7.0 / 1.0.0-RC3 拆成可比较的元组；解析不了就返回空元组（只比字符串）。"""
    m = re.match(r"^(\d+)\.(\d+)\.(\d+)(?:-([A-Za-z]+)(\d+))?$", text.strip())
    if not m:
        return ()
    major, minor, patch, stage, num = m.groups()
    # 正式版排在预发布之后：同号正式 > RC > beta > alpha
    rank = {"alpha": 0, "beta": 1, "RC": 2, "rc": 2}.get(stage or "", 3)
    return (int(major), int(minor), int(patch), rank, int(num or 0))


def fetch_feed(url: str, timeout: float) -> dict | None:
    req = urllib.request.Request(url, headers={"Cache-Control": "no-cache"})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as resp:
            return json.loads(resp.read().decode("utf-8"))
    except (urllib.error.URLError, TimeoutError, json.JSONDecodeError, OSError) as exc:
        print(f"[SKIP] 取不到线上清单：{url}\n       {exc}")
        return None


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--feed", default=DEFAULT_FEED, help="线上清单地址（预发布可指向 tag 定点 URL）")
    ap.add_argument("--timeout", type=float, default=15.0)
    ap.add_argument("--warn-only", action="store_true", help="未发版也只提示，不返回非零")
    args = ap.parse_args()

    local = read_version()
    feed = fetch_feed(args.feed, args.timeout)
    if feed is None:
        print(f"本地 VERSION = {local}；线上状态未知（跳过判定）")
        return 0

    published = str((feed.get("payload") or {}).get("version", "")).strip()
    if not published:
        print(f"[SKIP] 清单里没有 payload.version：{args.feed}")
        return 0

    print(f"本地 VERSION = {local}")
    print(f"线上版本     = {published}")
    if published == local:
        print("[OK] 当前版本已发布")
        return 0

    local_key, published_key = parse_version(local), parse_version(published)
    newer = local_key > published_key if (local_key and published_key) else local != published
    if newer:
        print(f"[FAIL] 本地 {local} 还没发出去，线上仍指向 {published}")
        print("       收口即发版：打 tag → push → 等 Release run 全绿 → 复核 latest.json")
        print("       步骤见 docs/RELEASES.md §12；只在本地改了 VERSION 不算发布。")
        return 0 if args.warn_only else 1

    print(f"[WARN] 线上 {published} 比本地 {local} 新：本地仓库落后，先 git pull")
    return 0


if __name__ == "__main__":
    sys.exit(main())