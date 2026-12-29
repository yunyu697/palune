#!/usr/bin/env python3
"""check_layers.py 的会红自证（4.9.0 / T-82 附带修复）。

背景：c7118a9（T-74 单窗渲染管线）在 VideoHost.qml 的注释里写了
「mpv 自己按同一底色填输出面（MpvClient::setStageBackground）」，门禁把注释当代码，
从此主分支的「分层静态检查」一直红着，而真正的越层反而没人再看。

自证要同时证明两件事，缺一条都不算修好：
- 反向：注释里出现后端 API 名字（`// mpv.command(...)` / `MpvClient`）必须**不红**；
- 正向：真的调用（`mpv.command(...)` / `player.seek(...)` / 布局里碰 VideoHost）必须**红**。
只做正向，剥注释就可能顺手把判据一起剥没了；只做反向，则等于把门禁关掉。
"""

from __future__ import annotations

import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
GATE = ROOT / "tools" / "ci" / "check_layers.py"
QUEUE = ROOT / "qml" / "QueuePanel.qml"
LAYOUT_A = ROOT / "qml" / "layouts" / "LayoutA" / "LayoutA.qml"

ANCHOR_QUEUE = "// 播放队列（shell 层，不属于任何布局）。"
ANCHOR_LAYOUT = "import QtQuick\n"

# (标签, 目标文件, 锚点, 替换成, 期望红?)
CASES = [
    (
        "注释里提到后端 API 不算越层（c7118a9 那条误红）",
        QUEUE,
        ANCHOR_QUEUE,
        '// mpv.command("quit")；无片时由 MpvClient::setStageBackground 铺底色。\n' + ANCHOR_QUEUE,
        False,
    ),
    (
        "面板里真调用 mpv.command",
        QUEUE,
        ANCHOR_QUEUE,
        'Item { Component.onCompleted: mpv.command("quit") }\n' + ANCHOR_QUEUE,
        True,
    ),
    (
        "面板里真调用播放器后端方法",
        QUEUE,
        ANCHOR_QUEUE,
        "Item { Component.onCompleted: player.seek(5) }\n" + ANCHOR_QUEUE,
        True,
    ),
    (
        "布局树里出现 VideoHost",
        LAYOUT_A,
        ANCHOR_LAYOUT,
        ANCHOR_LAYOUT + "// VideoHost 必须在布局树外\nItem { property var v: VideoHost {} }\n",
        True,
    ),
]


def run_gate() -> int:
    return subprocess.run([sys.executable, str(GATE)], cwd=str(ROOT)).returncode


def main() -> int:
    if run_gate() != 0:
        print("基线未绿，先修代码再谈自证")
        return 2

    failures: list[str] = []
    for label, path, needle, replacement, expect_red in CASES:
        original = path.read_text(encoding="utf-8")
        if needle not in original:
            failures.append(f"{label}：注入锚点不存在（{path.name}）")
            continue
        try:
            path.write_text(original.replace(needle, replacement, 1), encoding="utf-8", newline="")
            red = run_gate() != 0
            if expect_red and not red:
                failures.append(f"{label}：注入后仍然绿（判据无效）")
            if not expect_red and red:
                failures.append(f"{label}：注释被当成违规（判据误红）")
        finally:
            path.write_text(original, encoding="utf-8", newline="")
        if path.read_text(encoding="utf-8") != original:
            failures.append(f"{label}：还原后内容不一致")

    if run_gate() != 0:
        failures.append("还原后未复绿")

    if failures:
        print(f"会红自证：{len(failures)} 项不通过")
        for item in failures:
            print(f"  - {item}")
        return 1
    print(f"会红自证：{len(CASES)}/{len(CASES)} 项符合预期（3 真红 + 1 不误判），还原后复绿且逐字节一致")
    return 0


if __name__ == "__main__":
    sys.exit(main())