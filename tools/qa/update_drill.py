#!/usr/bin/env python3
"""更新通道离线演练：本地起清单源 + 测试私钥签发 + 客户端 --update-check 跑多场景。

用途：没有实机（装不了包、点不了界面）时，验证「清单能否解析、版本能否比较、
签名是否强制」这条链路。用仓库自带的 tools/release/gen_manifest.py 签发清单，
私钥用 tools/update/test-key.pem（与 resources/trust/update.pub 配对的测试密钥）。

用法：
    python tools/qa/update_drill.py                     # 默认跑全部场景
    python tools/qa/update_drill.py --exe build/Release/Palune.exe --keep

判定（2026-12-16 基线，客户端 1.0.0-RC5）：
    清单版本 1.0.0 / 1.0.1 / 1.1.0  -> available
    清单版本 1.0.0-RC6              -> available
    清单版本 1.0.0-RC5（同号）       -> 无更新
    清单版本 0.9.9（更旧）           -> 无更新
    签名被篡改                        -> UPD-004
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

    versions = ["1.0.0", "1.0.1", "1.1.0", "0.9.9", "1.0.0-RC6"]
    manifests: list[tuple[str, Path]] = []
    for v in versions:
        p = sign_manifest(workdir, v, base_url, key)
        if p:
            manifests.append((v, p))

    # 篡改签名：改签名末尾 4 位
    if manifests:
        data = json.loads(manifests[0][1].read_text(encoding="utf-8"))
        sig = data["signature"]["value"]
        data["signature"]["value"] = sig[:-4] + ("AAAA" if sig[-4:] != "AAAA" else "BBBB")
        tampered = workdir / "latest-tampered.json"
        tampered.write_text(json.dumps(data, ensure_ascii=False), encoding="utf-8")
        manifests.append(("篡改签名", tampered))

    for extra in args.real_manifest:
        p = Path(extra).resolve()
        if p.exists():
            manifests.append((f"真实清单:{p.name}", p))

    server = subprocess.Popen(
        [sys.executable, "-m", "http.server", str(port), "--bind", "127.0.0.1", "--directory", str(workdir)],
        stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL,
    )
    time.sleep(1.5)

    rows = []
    try:
        for label, path in manifests:
            shutil.copy(str(path), str(workdir / "latest.json"))
            rows.append(run_client(exe, workdir, label, base_url + "latest.json"))
    finally:
        server.terminate()

    print(f"客户端 {exe}")
    print(f"{'场景':<14}{'state':<12}{'current':<12}{'available':<14}{'code':<9}")
    for r in rows:
        print(f"{r['name']:<14}{r['state']:<12}{r.get('current',''):<12}"
              f"{r.get('available',''):<14}{r.get('errorCode',''):<9}")
        if r.get("errorMessage"):
            print(f"     └ {r['errorMessage']}")

    (workdir / "drill-result.json").write_text(
        json.dumps(rows, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"\n工作目录：{workdir}")
    if not args.keep:
        shutil.rmtree(workdir, ignore_errors=True)
        print("（已清理，--keep 可保留）")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())