#!/usr/bin/env python3
"""把 i18n/palune_en_US.ts 编译成 .qm，并写同步戳（.qm.stamp）。

为什么需要这个脚本：`.qm` 是入库产物（CMake 直接把它打进 qrc），构建期不会重新
生成它。手改 `.ts` 之后忘了重编，`check_i18n.py` 旧版只查「.qm 文件存在」，于是
门禁全绿、运行时新串却没有英文。现在 `.ts` 的 sha256 写进同步戳，门禁比对
「戳里的 ts_sha256 == 当前 .ts 的 sha256」且「戳里的 qm_sha256 == 当前 .qm 的
sha256」，任何一头改了没重编都会红。

用法：
    python tools/i18n/build_qm.py            # 编译并写戳
    python tools/i18n/build_qm.py --check    # 只比对，不写（门禁用的逻辑）
"""

from __future__ import annotations

import argparse
import hashlib
import json
import os
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
TS_FILE = ROOT / "i18n" / "palune_en_US.ts"
QM_FILE = ROOT / "i18n" / "palune_en_US.qm"
STAMP_FILE = ROOT / "i18n" / "palune_en_US.qm.stamp"


def sha256(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as handle:
        for block in iter(lambda: handle.read(1 << 20), b""):
            digest.update(block)
    return digest.hexdigest()


def sha256_text(path: Path) -> str:
    """按「行尾归一成 LF」后取哈希。

    `.ts` 是文本且仓库里存 LF，Windows 检出会按 `core.autocrlf` 变 CRLF；
    直接对字节取哈希会让同一份内容在两台机器算出不同的值——CI（Linux, LF）与
    本机（Windows, CRLF）必然一个红。归一化后两边同值，戳才跨平台可用。
    """
    raw = path.read_bytes().replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    return hashlib.sha256(raw).hexdigest()


def ts_message_count() -> int:
    import re

    text = TS_FILE.read_text(encoding="utf-8")
    return len(re.findall(r"<message\b", text))


def candidate_lreleases() -> list[Path]:
    """按「环境变量 → PATH → 各平台常见安装位置」的顺序找 lrelease。"""
    found: list[Path] = []

    override = os.environ.get("PALUNE_LRELEASE")
    if override:
        found.append(Path(override))

    for name in ("lrelease", "lrelease-qt6", "lrelease6", "pyside6-lrelease"):
        hit = shutil.which(name)
        if hit:
            found.append(Path(hit))

    home = Path.home()
    patterns = [
        # Windows：Qt 官方安装器。注意 6.9.3 的 bin 里没有 lrelease，6.8.x 才有。
        Path("C:/Qt"),
        Path("D:/Qt"),
    ]
    for base in patterns:
        if base.is_dir():
            found.extend(sorted(base.glob("*/msvc*/bin/lrelease.exe"), reverse=True))
            found.extend(sorted(base.glob("*/mingw*/bin/lrelease.exe"), reverse=True))
    # macOS / Linux
    for path in (
        Path("/opt/homebrew/opt/qt/bin/lrelease"),
        Path("/usr/local/opt/qt/bin/lrelease"),
        Path("/opt/homebrew/bin/lrelease"),
        Path("/usr/lib/qt6/bin/lrelease"),
        Path("/usr/lib/x86_64-linux-gnu/qt6/bin/lrelease"),
        Path("/usr/bin/lrelease"),
        home / "Qt" / "6.9.3" / "macos" / "bin" / "lrelease",
        home / "Qt" / "6.8.3" / "macos" / "bin" / "lrelease",
    ):
        if path.exists():
            found.append(path)

    seen: set[str] = set()
    unique: list[Path] = []
    for path in found:
        key = str(path).lower()
        if path.exists() and key not in seen:
            seen.add(key)
            unique.append(path)
    return unique


def lrelease_version(exe: Path) -> str:
    try:
        out = subprocess.run(
            [str(exe), "-version"], capture_output=True, text=True, timeout=30
        )
    except (OSError, subprocess.SubprocessError):
        return "unknown"
    blob = f"{out.stdout}\n{out.stderr}"
    for line in blob.splitlines():
        if "version" in line.lower():
            return line.strip()
    return "unknown"


def compile_ts() -> int:
    if not TS_FILE.exists():
        print(f"缺少翻译源文件：{TS_FILE.relative_to(ROOT)}")
        return 1

    errors: list[str] = []
    for exe in candidate_lreleases():
        result = subprocess.run(
            [str(exe), "-silent", str(TS_FILE), str(QM_FILE)],
            capture_output=True,
            text=True,
        )
        blob = f"{result.stdout}\n{result.stderr}".strip()
        if result.returncode == 0 and QM_FILE.exists() and QM_FILE.stat().st_size > 0:
            version = lrelease_version(exe)
            stamp = {
                "note": "由 tools/i18n/build_qm.py 生成；不要手改，改了就重跑脚本",
                "ts": TS_FILE.relative_to(ROOT).as_posix(),
                "ts_sha256": sha256_text(TS_FILE),
                "ts_sha256_note": "行尾归一成 LF 后取哈希，跨平台可复现",
                "ts_messages": ts_message_count(),
                "qm": QM_FILE.relative_to(ROOT).as_posix(),
                "qm_sha256": sha256(QM_FILE),
                "qm_bytes": QM_FILE.stat().st_size,
                "lrelease": str(exe),
                "lrelease_version": version,
            }
            STAMP_FILE.write_text(
                json.dumps(stamp, ensure_ascii=False, indent=2) + "\n", encoding="utf-8"
            )
            print(f"lrelease：{exe}")
            print(f"            {version}")
            print(
                f"编译完成：{QM_FILE.relative_to(ROOT)} {stamp['qm_bytes']} B，"
                f"{stamp['ts_messages']} 条消息"
            )
            print(f"同步戳：  {STAMP_FILE.relative_to(ROOT)}")
            if blob:
                print(blob)
            return 0
        errors.append(
            f"  {exe} -> exit {result.returncode}"
            + (f"：{blob.splitlines()[0]}" if blob else "")
        )

    if not errors:
        print("没找到 lrelease。装 Qt 的翻译工具，或用 PALUNE_LRELEASE 指到它：")
        print("  $env:PALUNE_LRELEASE = 'C:\\Qt\\6.8.3\\msvc2022_64\\bin\\lrelease.exe'")
        return 1
    print("以下 lrelease 都没编译成功：")
    print("\n".join(errors))
    return 1


def check_sync() -> int:
    """门禁逻辑：.ts / .qm / 戳三者必须自洽。"""
    for path in (TS_FILE, QM_FILE, STAMP_FILE):
        if not path.exists():
            print(f"缺少 {path.relative_to(ROOT)}（先运行 python tools/i18n/build_qm.py）")
            return 1

    try:
        stamp = json.loads(STAMP_FILE.read_text(encoding="utf-8"))
    except (OSError, ValueError) as exc:
        print(f"同步戳读不出来：{STAMP_FILE.relative_to(ROOT)}：{exc}")
        return 1

    ts_now = sha256_text(TS_FILE)
    qm_now = sha256(QM_FILE)
    if stamp.get("ts_sha256") != ts_now:
        print("i18n 不同步：.ts 改过，但 .qm 没有重编。")
        print("  改完 .ts 必须跑：python tools/i18n/build_qm.py，并把 .qm 与戳一起提交。")
        return 1
    if stamp.get("qm_sha256") != qm_now:
        print("i18n 不同步：.qm 与同步戳不符（被手改，或不是本仓脚本产出）。")
        print("  跑 python tools/i18n/build_qm.py 重新生成，别直接改二进制。")
        return 1

    count = ts_message_count()
    if stamp.get("ts_messages") != count:
        print(f"i18n 不同步：戳记 {stamp.get('ts_messages')} 条，当前 .ts {count} 条。")
        print("  跑 python tools/i18n/build_qm.py 重新生成。")
        return 1

    print(
        f"翻译产物同步：.ts ↔ .qm 一致（{count} 条消息，"
        f"{stamp.get('qm_bytes')} B，{stamp.get('lrelease_version', 'unknown')}）"
    )
    return 0


def main() -> int:
    parser = argparse.ArgumentParser(description="编译 .ts → .qm 并维护同步戳")
    parser.add_argument("--check", action="store_true", help="只比对同步状态，不编译")
    args = parser.parse_args()
    return check_sync() if args.check else compile_ts()


if __name__ == "__main__":
    sys.exit(main())