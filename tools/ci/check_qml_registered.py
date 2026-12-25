#!/usr/bin/env python3
"""QML/JS 资源注册门禁（4.3.0）。

存在理由（2026-12-26 真事）：新增 `qml/components/WheelAction.js` 后忘了把它加进
`CMakeLists.txt` 的 `qt_add_resources(... FILES ...)`，QML 侧 `import` 在运行时解析失败，
应用停在错误层不退出、`--ui-capture` 不出图、stderr 一个字都没有。qmllint 也不报，
因为源文件本身合法——坏的是「有没有被编进 qrc」。

判据：
R1 `qml/` 下每个 .qml / .js 都必须在 CMakeLists 的资源清单里（导入即必须可解析）；
R2 清单里列出的文件必须真实存在（防止改名后留下幽灵条目）。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CMAKE = ROOT / "CMakeLists.txt"
QML = ROOT / "qml"

failures: list[str] = []


def main() -> int:
    cmake = CMAKE.read_text(encoding="utf-8")
    block = re.search(r"qt_add_resources\(Palune \"app_resources\"(.*?)\n\)", cmake, re.S)
    if block is None:
        print("R0 找不到 qt_add_resources(Palune \"app_resources\")")
        return 1
    listed = set(re.findall(r"(qml/[^\s\"]+\.(?:qml|js))", block.group(1)))

    on_disk = {p.relative_to(ROOT).as_posix() for p in QML.rglob("*") if p.suffix in (".qml", ".js")}

    for missing in sorted(on_disk - listed):
        failures.append(f"R1 {missing} 没有注册进 qrc：QML 里 import 它在运行时会解析失败")
    for ghost in sorted(listed - on_disk):
        failures.append(f"R2 CMakeLists 列了不存在的 {ghost}")

    if failures:
        print(f"QML 资源注册判据未通过 {len(failures)} 条：")
        for item in failures:
            print("  " + item)
        return 1
    print(f"QML 资源注册判据通过：{len(on_disk)} 个 qml/js 全部在 qrc 清单内")
    return 0


if __name__ == "__main__":
    sys.exit(main())