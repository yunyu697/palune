#!/usr/bin/env python3
"""chrome 接缝判据（S1 三型 / S2 探针可寻址 / S3 动效不得用 binding 驱动）。

背景：用户批注「A 主题控制条给右侧栏让位后要和左侧间距一样」。这条要求最初被写成
「三皮肤都用同一个 barWidth 函数、Layout 里不许出现让位算式」——该判据是错的：
A 的条横跨全窗只在右侧让位、B 的顶栏是通栏而控制条是浮起的卡片、C 是一条居中胶囊，
三者结构不同，几何必然不同，硬塞进一个函数只会做出一堆 if。真正确立的判据按条的类型分三型：

  S1 分型判据（只能读运行期，见 PALUNE_SHOT_GEOM）
     型① 浮起条（左右都有内距）：左缝 == 右缝。
     型② 通栏条（贴窗缘）：左端贴窗缘，右端贴面板左缘。
     型③ 居中条（胶囊）：中心 == 画面区中心。

本脚本只做能静态判、且一旦回退必然出错的部分：
  S2 探针可寻址：三皮肤的 chrome 条必须有 objectName，否则 PALUNE_SHOT_GEOM 读不到，
     S1 就退化成「靠猜」——上一轮正是这样把动画残值当成几何误差读的。
  S3 动效驱动：面板 reveal 不得写成 `property real reveal: want ? 1 : 0` 这种 binding。
     binding 每次重算都会把 reveal 重新赋成目标值，Behavior 从「当前动画值」再起跑，
     目标恒不可达（实测队列面板入场 20s 后仍差 3.7px，读数 0.7/2.6/3.7 无收敛趋势）。
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# 每个皮肤里必须存在的 chrome 条寻址名（S2）。
REQUIRED_NAMES = {
    "qml/layouts/LayoutA/LayoutA.qml": ["chromeTopA", "chromeBottomA"],
    "qml/layouts/LayoutB/LayoutB.qml": ["chromeTopB", "chromeBottomB"],
    "qml/layouts/LayoutC/LayoutC.qml": ["chromeBottomC"],
}

# Main.qml 里三个覆盖面板的 reveal 驱动（S3）。
PANEL_LOADERS = ["settingsLoader", "libraryLoader", "queueLoader"]

BINDING_FORM = re.compile(r"property\s+real\s+reveal\s*:\s*want\s*\?")


def read(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def check_s2() -> list[str]:
    bad: list[str] = []
    for rel, names in REQUIRED_NAMES.items():
        text = read(rel)
        for name in names:
            # 必须整行匹配：查子串会把 `// objectName: "x"` 这种注释掉的赋值也算通过。
            pattern = re.compile(rf'^\s*objectName:\s*"{re.escape(name)}"\s*$', re.MULTILINE)
            if not pattern.search(text):
                bad.append(f"S2 {rel} 缺 objectName: \"{name}\"（PALUNE_SHOT_GEOM 读不到这条）")
    return bad


def check_s3() -> list[str]:
    bad: list[str] = []
    text = read("qml/Main.qml")
    for line_no, line in enumerate(text.splitlines(), 1):
        # 注释行要跳过：注释里正是写反例的地方（说明这种写法为什么不行），
        # 不跳过就会把「解释错误的句子」判成错误本身。
        if line.strip().startswith("//"):
            continue
        if BINDING_FORM.search(line):
            bad.append(
                f"S3 qml/Main.qml:{line_no} reveal 仍用 binding 驱动 Behavior"
                f"（目标不可达，改成 onWantChanged 赋一次值）"
            )
    # 三个面板都必须有「只赋一次」的驱动，缺一个就是漏改。
    for loader in PANEL_LOADERS:
        block = _loader_block(text, loader)
        if block is None:
            bad.append(f"S3 找不到 {loader} 定义")
            continue
        if "onWantChanged" not in block:
            bad.append(f"S3 {loader} 缺 onWantChanged，reveal 不会落到 0/1 终值")
    return bad


def _loader_block(text: str, loader_id: str) -> str | None:
    """取某个 Loader 的属性块（从 id 行到同类下一个 Loader 之前）。"""
    lines = text.splitlines()
    start = None
    for i, line in enumerate(lines):
        if re.search(rf"^\s*id:\s*{re.escape(loader_id)}\s*$", line):
            start = i
            break
    if start is None:
        return None
    end = len(lines)
    for j in range(start + 1, len(lines)):
        if re.search(r"^\s*(Loader|Item|Rectangle|Connections)\s*\{", lines[j]):
            end = j
            break
    return "\n".join(lines[start:end])


def main() -> int:
    problems = check_s2() + check_s3()
    if problems:
        for p in problems:
            print(f"  ✗ {p}")
        print(f"chrome 接缝判据：{len(problems)} 项不通过")
        return 1
    print("chrome 接缝判据：S2 探针可寻址 5/5、S3 面板驱动 3/3 通过"
          "（S1 三型读数见 PALUNE_SHOT_GEOM）")
    return 0


if __name__ == "__main__":
    sys.exit(main())