#!/usr/bin/env python3
"""动作数门禁（4.4.0，T-31 附带）。

为什么要有这条：`docs/PRODUCT.md` 与 `TODO.md` 上一轮把「71 条动作 + 40 条键位预设」的
**行数合计 111** 写成了「111 条动作」，并以此为证据去论证「动作都在、只是找不到」。结论方向
没错，但数字是错的——错的不是判断，是判据。文档里的数字只要没人核，就会一路被引用、被当依据。

本门禁把「动作数」变成可复算的事实：
- 动作数的实测来源是唯一声明源 `specs/capabilities.tsv`（`kind=command` 的行数）。
  4.5.0 起 `ActionRegistry::actionTable()` 只是 `#include` 生成物，再去解析 cpp 等于让门禁
  相信产物而不是源；cpp 里已经没有可数的行了，数出来只会是 0。
- 键位预设数仍来自 `src/ui/ActionRegistry.cpp` 的 `presetTable()`（本批未迁移，手写仍是事实）。
- 两者**不是一回事**，谁也不能替代谁；文档里写了就必须等于实测值，否则判红。
- 只判这两个数字，不判别的数字：判得越宽，越容易逼人改写措辞绕过去，反而失去意义。

用法：
    python tools/ci/check_action_count.py            # 违规即退出码 1
    python tools/ci/check_action_count.py --print    # 只打印实测值
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REGISTRY = ROOT / "src" / "ui" / "ActionRegistry.cpp"
CAPS = ROOT / "specs" / "capabilities.tsv"

# 扫全部文档而不是白名单：本轮就吃过这个亏——`docs/INTERACTION.md` 的 B4 标题写着
# 「完整 40 条」而实测 71 条，白名单式扫描根本不会看它。宁可多扫几个文件，也不留下
# 「文档里还躺着一个旧数字」这种没人管的角落。
def doc_files() -> list[Path]:
    files = sorted((ROOT / "docs").rglob("*.md"))
    todo = ROOT / "TODO.md"
    if todo.exists():
        files.append(todo)
    return files

ROW_RE = re.compile(r'^\s*\{\s*QStringLiteral\(')
NUM_ACTION_RE = re.compile(r'(\d+)\s*条动作')
NUM_PRESET_RE = re.compile(r'(\d+)\s*条键位预设')

failures: list[str] = []


def _table_span(lines: list[str], anchor: str) -> tuple[int, int]:
    """返回 anchor 所指 static 表的 [起, 止) 行号区间。找不到就抛错，不静默返回空。"""
    start = None
    for i, line in enumerate(lines):
        if anchor in line:
            start = i
            break
    if start is None:
        raise SystemExit(f"红 找不到锚点：{anchor}（ActionRegistry.cpp 结构变了，请同步本门禁）")
    for j in range(start + 1, len(lines)):
        if lines[j].strip() == "};":
            return start, j
    raise SystemExit(f"红 锚点 {anchor} 之后没有找到表结束符 }};")


def count_rows(lines: list[str], span: tuple[int, int]) -> int:
    return sum(1 for line in lines[span[0] : span[1]] if ROW_RE.match(line))


def measure() -> tuple[int, int]:
    actions = count_commands()
    lines = REGISTRY.read_text(encoding="utf-8", errors="replace").splitlines()
    presets = count_rows(lines, _table_span(lines, "static const QVector<KeyPreset> presets = {"))
    return actions, presets


def count_commands() -> int:
    """动作数 = 声明源里 kind=command 的行数（internal 不进口令面板，不计入）。"""
    if not CAPS.exists():
        raise SystemExit(f"红 找不到动作声明源：{CAPS}")
    total, header = 0, None
    for raw in CAPS.read_text(encoding="utf-8", errors="replace").splitlines():
        if not raw.strip() or raw.lstrip().startswith("#"):
            continue
        cells = raw.split("\t")
        if header is None:
            header = cells
            if "kind" not in header:
                raise SystemExit("红 specs/capabilities.tsv 缺 kind 列（本门禁按 kind=command 计数）")
            continue
        rec = dict(zip(header, cells))
        if rec.get("kind") == "command":
            total += 1
    return total


def main() -> int:
    actions, presets = measure()
    if "--print" in sys.argv:
        print(f"动作 {actions} 条 / 键位预设 {presets} 条（合计 {actions + presets}，合计不能当动作数）")
        return 0

    for path in doc_files():
        if not path.exists():
            continue
        rel = path.relative_to(ROOT).as_posix()
        for lineno, line in enumerate(path.read_text(encoding="utf-8", errors="replace").splitlines(), 1):
            # 只校验「明确在讲动作总数」的句子：行内必须点出数字的出处（`ActionRegistry`
            # 或 `actionTable()`）。否则会误伤「控制条触达 13 条动作」这种局部说法——
            # 那种句子里的数字不是总数，比对必然红，红的次数多了人只会去改措辞绕开，
            # 门禁就废了。规矩反过来定：谁写总数，谁就得写出处。
            if "ActionRegistry" not in line and "actionTable" not in line:
                continue
            for m in NUM_ACTION_RE.finditer(line):
                if int(m.group(1)) != actions:
                    failures.append(
                        f"红 {rel}:{lineno} 写「{m.group(1)} 条动作」，实测 {actions} 条"
                        f"（`ActionRegistry::actionTable()`）"
                    )
            for m in NUM_PRESET_RE.finditer(line):
                if int(m.group(1)) != presets:
                    failures.append(
                        f"红 {rel}:{lineno} 写「{m.group(1)} 条键位预设」，实测 {presets} 条"
                        f"（`ActionRegistry::presetTable()`）"
                    )

    if failures:
        for f in failures:
            print(f)
        print(f"\n动作数门禁：{len(failures)} 处不符")
        return 1

    print(f"[OK] 动作数 {actions} 条 / 键位预设 {presets} 条，文档声明一致")
    return 0


if __name__ == "__main__":
    sys.exit(main())