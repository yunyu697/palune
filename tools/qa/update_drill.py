#!/usr/bin/env python3
"""更新通道离线演练：本地起清单源 + 测试私钥签发 + 客户端 --update-check 跑多场景。

用途：没有实机（装不了包、点不了界面）时，验证「清单能否解析、版本能否比较、
签名是否强制」这条链路。用仓库自带的 tools/release/gen_manifest.py 签发清单，
私钥用 tools/update/test-key.pem（与 resources/trust/update.pub 配对的测试密钥）。

用法：
    python tools/qa/update_drill.py                     # 默认跑全部场景
    python tools/qa/update_drill.py --exe build/Release/Palune.exe --keep

用例按**客户端当前版本现场推**（先拿一个 0.0.1 清单问一次，从报告读 currentVersion），
所以换版本后不用改脚本。客户端 1.2.0 时实际跑的是：

    同号 1.2.0 / 更旧 1.1.0      -> uptodate
    补丁 1.2.1 / 次版本 1.3.0 / 预发布 1.3.0-RC1 -> available
    签名被篡改                     -> error + UPD-004

任何一行与期望不符，脚本 exit 1（以前只打印、永远返回 0）。
"""

from __future__ import annotations

import argparse
import json
import os
import shutil
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def pick_port() -> int:
    with socket.socket() as s:
        s.bind(("127.0.0.1", 0))
        return s.getsockname()[1]


def sign_manifest(workdir: Path, version: str, base_url: str, key: Path) -> Path | None:
    dist = workdir / f"dist-{version}"
    dist.mkdir(parents=True, exist_ok=True)
    artifact = dist / f"Palune-{version}-win-x64.exe"
    if not artifact.exists():
        artifact.write_bytes(b"\x01" * (64 * 1024))
    env = dict(os.environ)
    env["PALUNE_UPDATE_PRIVATE_KEY"] = key.read_text(encoding="utf-8")
    proc = subprocess.run(
        [
            sys.executable,
            str(ROOT / "tools" / "release" / "gen_manifest.py"),
            "--dist", str(dist),
            "--version", version,
            "--channel", "stable",
            "--base-url", base_url,
            "--notes", f"离线演练 {version}",
            "--key-id", "palune-test",
        ],
        capture_output=True, text=True, encoding="utf-8", env=env, cwd=str(ROOT),
    )
    if proc.returncode != 0:
        print(f"[manifest FAIL] {version}: {(proc.stdout or proc.stderr).strip()[-200:]}")
        return None
    produced = dist / "latest.json"
    dst = workdir / f"latest-{version}.json"
    shutil.move(str(produced), str(dst))
    return dst


def run_client(exe: Path, workdir: Path, name: str, url: str) -> dict:
    # tag 只用于目录名：去掉冒号、空格等非法字符，避免真实清单文件名带 ":" 建目录失败
    tag = "".join(c if c.isalnum() or c in "._-" else "-" for c in name.split(" ")[0])[:24]
    report = workdir / f"report-{tag}.json"
    cfg = workdir / f"cfg-{tag}"
    dl = workdir / f"dl-{tag}"
    cfg.mkdir(exist_ok=True)
    dl.mkdir(exist_ok=True)
    env = dict(os.environ)
    env["PALUNE_CONFIG_DIR"] = str(cfg)     # 隔离 profile，不污染真实设置
    subprocess.run(
        [str(exe), "--update-check", "--update-url", url,
         "--report", str(report), "--download-dir", str(dl)],
        capture_output=True, text=True, encoding="utf-8", errors="replace",
        env=env, timeout=120,
    )
    if not report.exists():
        return {"name": name, "state": "no-report"}
    data = json.loads(report.read_text(encoding="utf-8"))
    return {
        "name": name,
        "state": data.get("state", ""),
        "current": data.get("currentVersion", ""),
        "available": data.get("availableVersion", ""),
        "errorCode": data.get("errorCode", ""),
        "errorMessage": data.get("errorMessage", ""),
    }


def parse_version(text: str) -> tuple[int, int, int, str]:
    """把 1.2.0 / 1.2.0-RC3 拆成 (major, minor, patch, 后缀)。"""
    core, _, suffix = text.strip().partition("-")
    parts = (core.split(".") + ["0", "0", "0"])[:3]
    try:
        nums = tuple(int(p) for p in parts)
    except ValueError:
        nums = (0, 0, 0)
    return nums[0], nums[1], nums[2], suffix


def fmt_version(nums: tuple[int, int, int], suffix: str = "") -> str:
    base = f"{nums[0]}.{nums[1]}.{nums[2]}"
    return f"{base}-{suffix}" if suffix else base


def build_cases(current: str) -> list[tuple[str, str, str]]:
    """按客户端当前版本生成用例：（场景名、清单版本、期望 state）。

    以前这里钉死 1.0.0 时代的一组版本，客户端升到 1.2.0 之后每个场景都变成「无更新」，
    正向路径（能发现新版本）悄悄失去了覆盖。现在按当前版本现场推。
    """
    major, minor, patch, _ = parse_version(current)
    if patch > 0:
        older = fmt_version((major, minor, patch - 1))
    elif minor > 0:
        older = fmt_version((major, minor - 1, 0))
    else:
        older = fmt_version((max(major - 1, 0), 0, 0))
    newer_patch = fmt_version((major, minor, patch + 1))
    newer_minor = fmt_version((major, minor + 1, 0))
    newer_prerelease = fmt_version((major, minor + 1, 0), "RC1")
    return [
        (f"同号 {current}", current, "uptodate"),
        (f"更旧 {older}", older, "uptodate"),
        (f"补丁 {newer_patch}", newer_patch, "available"),
        (f"次版本 {newer_minor}", newer_minor, "available"),
        (f"预发布 {newer_prerelease}", newer_prerelease, "available"),
    ]


def probe_current(exe: Path, workdir: Path, key: Path, base_url: str) -> str:
    """拿一个必定更旧的清单问一次，从报告的 currentVersion 读客户端版本。"""
    p = sign_manifest(workdir, "0.0.1", base_url, key)
    if not p:
        return ""
    shutil.copy(str(p), str(workdir / "latest.json"))
    row = run_client(exe, workdir, "探测当前版本", base_url + "latest.json")
    return row.get("current", "")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--exe", default=str(ROOT / "build" / "Release" / "Palune.exe"))
    ap.add_argument("--workdir", default="")
    ap.add_argument("--keep", action="store_true", help="保留工作目录")
    ap.add_argument("--real-manifest", nargs="*", default=[],
                    help="额外的真实清单文件（如从 Release 下载的 latest.json）")
    args = ap.parse_args()

    exe = Path(args.exe).resolve()
    if not exe.exists():
        print(f"[FAIL] 找不到客户端：{exe}")
        return 2

    workdir = Path(args.workdir).resolve() if args.workdir else Path(tempfile.mkdtemp(prefix="palune-upd-drill-"))
    workdir.mkdir(parents=True, exist_ok=True)
    key = ROOT / "tools" / "update" / "test-key.pem"
    port = pick_port()
    base_url = f"http://127.0.0.1:{port}/"

    server = subprocess.Popen(
        [sys.executable, "-m", "http.server", str(port), "--bind", "127.0.0.1", "--directory", str(workdir)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    time.sleep(1.5)

    rows = []
    failures = 0
    try:
        current = probe_current(exe, workdir, key, base_url)
        if not current:
            print("[FAIL] 读不到客户端当前版本（--update-check 没写出 currentVersion）")
            return 2
        cases = build_cases(current)
        print(f"客户端 {exe}（当前 {current}）")

        manifests: list[tuple[str, Path, str, str]] = []
        for label, version, expect in cases:
            p = sign_manifest(workdir, version, base_url, key)
            if p:
                manifests.append((label, p, expect, "—"))

        # 篡改签名：改签名末尾 4 位，必须被拒（UPD-004）
        if manifests:
            data = json.loads(manifests[0][1].read_text(encoding="utf-8"))
            sig = data["signature"]["value"]
            data["signature"]["value"] = sig[:-4] + ("AAAA" if sig[-4:] != "AAAA" else "BBBB")
            tampered = workdir / "latest-tampered.json"
            tampered.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
            manifests.append(("篡改签名", tampered, "error", "UPD-004"))

        for label, path, _expect, _code in manifests:
            shutil.copy(str(path), str(workdir / "latest.json"))
            row = run_client(exe, workdir, label, base_url + "latest.json")
            row["expectState"] = _expect
            row["expectCode"] = _code
            rows.append(row)

        for extra in args.real_manifest:
            p = Path(extra).resolve()
            if p.exists():
                shutil.copy(str(p), str(workdir / "latest.json"))
                row = run_client(exe, workdir, f"真实清单:{p.name}", base_url + "latest.json")
                row["expectState"] = "—"
                row["expectCode"] = "—"
                rows.append(row)
    finally:
        server.terminate()

    print(f"{'场景':<22}{'state':<12}{'期望':<12}{'current':<12}{'available':<16}{'code':<9}判定")
    for r in rows:
        expect, expect_code = r.get("expectState", "—"), r.get("expectCode", "—")
        if expect == "—":
            verdict = "—"
        else:
            ok = r["state"] == expect and (expect_code == "—" or r.get("errorCode", "") == expect_code)
            verdict = "OK" if ok else "FAIL"
            if not ok:
                failures += 1
        print(f"{r['name']:<22}{r['state']:<12}{expect:<12}{r.get('current',''):<12}"
              f"{r.get('available',''):<16}{r.get('errorCode',''):<9}{verdict}")
        if r.get("errorMessage"):
            print(f"     └ {r['errorMessage']}")

    (workdir / "drill-result.json").write_text(
        json.dumps(rows, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"\n工作目录：{workdir}")
    if not args.keep:
        shutil.rmtree(workdir, ignore_errors=True)
        print("（已清理，--keep 可保留）")
    if failures:
        print(f"[FAIL] {failures} 个场景与期望不符 —— 版本解析、比较或验签被改坏了，别发版")
        return 1
    print("[OK] 全部场景符合期望")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())