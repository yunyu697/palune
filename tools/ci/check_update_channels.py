#!/usr/bin/env python3
"""更新通道门禁（CI 与 Release 共用）。

判据来自 4.9.0-beta40 实测故障：设置里切到测试版后检查不到更新。
根因有三层：
1. 客户端把 beta feed 拼成 releases/latest/download/latest-beta.json，而预发布不接管
   releases/latest、该路径必然 404；
2. 发布流水线从未刷新固定指针 release update-rc 的 latest.json，指针停留在 beta38；
3. beta 发版后没人把指针纳入匿名断言，坏了也全绿。

门禁只锁不变量：源码/QML 不再引用 latest-beta.json；beta 指向 update-rc/latest.json；
三份发布工作流都刷新指针；release.yml 的匿名断言检查指针版本。
"""

from __future__ import annotations

import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


def fail(msg: str) -> None:
    print(f"[FAIL] {msg}")
    sys.exit(1)


def text(rel: str) -> str:
    path = ROOT / rel
    if not path.is_file():
        fail(f"缺少文件：{rel}")
    return path.read_text(encoding="utf-8")


def main() -> None:
    client_files = [
        "src/update/UpdateService.cpp",
        "src/update/UpdateService.h",
        "src/app/AppController.cpp",
        "qml/settings/SettingsPageAbout.qml",
    ]
    for rel in client_files:
        if "latest-beta.json" in text(rel):
            fail(f"{rel} 仍引用不存在的 latest-beta.json；beta 通道必须读 update-rc/latest.json")

    cpp = text("src/update/UpdateService.cpp")
    if "https://github.com/yunyu697/palune/releases/download/update-rc/latest.json" not in cpp:
        fail("UpdateService.cpp 缺少预发布指针 URL：releases/download/update-rc/latest.json")
    if "kStableFeedUrl" not in cpp or "managedFeed" not in cpp:
        fail("UpdateService.cpp 的 setChannel 必须区分官方 stable/beta feed 与自定义 feed")

    for rel in [
        ".github/workflows/release.yml",
        ".github/workflows/macos-backfill.yml",
        ".github/workflows/repair-manifest.yml",
    ]:
        if "gh release upload update-rc" not in text(rel):
            fail(f"{rel} 未刷新固定指针 update-rc/latest.json")

    release_yml = text(".github/workflows/release.yml")
    if "pointer.json" not in release_yml:
        fail("release.yml 的匿名断言没有校验 update-rc 指针版本")

    print("[OK] 更新通道门禁通过：beta 指向 update-rc，三处工作流均刷新指针并断言")


if __name__ == "__main__":
    main()
