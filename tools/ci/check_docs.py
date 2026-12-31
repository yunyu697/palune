#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""文档预算与职责边界门禁（4.4.0 起）。

背景：docs/ 曾膨胀到 190 个 md / 1.6 MB，其中交接文件单份 321 KB、66% 是
"每版追加一节"的落地流水，而这些内容在 git log / release-notes / CHANGELOG
里各有一份。文档一旦被当成"发布流程的必填字段"，就必然逐版膨胀，所以本门禁
把三件事钉成判据：

  D1 预算    每份长期文档的行数与体积上限（超一行也红）
  D2 名单    只允许存在的长期文档；其余必须移出仓库（历史索引进 docs/HISTORY.md）
  D3 引用    禁止跨文档章节号引用（`HANDOFF §3.4x` 这类），历史 release-notes 豁免
  D4 证据    docs/evidence/ 只留当前批：目录数 ≤ 2、总体积 ≤ 40 MB
  D5 双语    3.8.0 起每份发版说明中英各一份（英文只从 <版本>.en.md 取，缺了就静默降级）

D3 的理由：章节号是"位置"，不是"事实"。一旦别的文档按位置引用，被引用的
文档就删不掉了——这是 HANDOFF 长成 321 KB 的结构性原因。

历史文档不再有 docs/archive/ 目录：原文移出仓库，锚点提交与本机副本登记在
docs/HISTORY.md，一个入口、一张表，不允许第二份存档。

用法：
    python tools/ci/check_docs.py            # 红则 exit 1
    python tools/ci/check_docs.py --report   # 只列清单，exit 0
"""

from __future__ import annotations

import argparse
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]

# D1：相对仓库根的 posix 路径 -> (最大行数, 最大 KB)
BUDGET = {
    "docs/PRODUCT.md": (240, 16),
    "docs/STRUCTURE-CATALOG.md": (480, 40),
    "docs/ARCHITECTURE.md": (700, 80),
    "docs/DESIGN-SYSTEM.md": (820, 80),
    "docs/INTERACTION.md": (310, 28),      # 4.9.0 T-81：队列行口径（单目录不切段 / 右省略 / 当前项跟随）要连判据入口一起写，24 KB 时文件已在 24.5 KB 贴着上限；4.9.0 T-82 再加 §F 右键菜单定则八条（唯一实现 / 内容与外观分开 / 勾选位对齐 / 可滚与贴边 / 危险项 / 二级一层 / 行级入口），26 KB 到 27.0 KB
    "docs/runbook.md": (500, 47),      # 4.9.0 T-86：§6.1 要写清「本机包为什么曾缺 opengl32sw.dll」与新的两道闸，46 KB 差 280 B 不够，46 -> 47 KB
    "docs/RELEASES.md": (240, 24),
    "docs/HISTORY.md": (120, 12),
    "docs/decisions": (1600, 120),          # 目录合计
    "TODO.md": (520, 64),             # 4.9.0 T-84～T-87：成项正文要带读数（包大小 / 门禁注入数 / 角部读数 / 探针两轮读数 / 台架红绿证 / 环境前提）与「为什么这么判」，压不动；T-86 收口时到 50.6 KB（50 -> 52 KB），T-73 台架重写 + T-87 挂账后 53.3 KB（52 -> 54 KB）；T-89～T-93 功能对账补登五条欠账后 56.4 KB（54 -> 57 KB）；T-98～T-106 用户一轮提 10 条实机缺陷/交互重构，九条各占一行（问题描述 + 出口判据）后 58.9 KB（57 -> 60 KB）；T-113 进度条缩略图补登一行后 60.2 KB（60 -> 64 KB）。条目只增不删，这一项预算会随版本线性长，抬预算时必须同时写清是谁涨的；下一次撞线时先想清楚是不是该把已完成的读数行挪进 CHANGELOG，而不是继续抬
}

# D2：允许出现在根目录的 md
ROOT_ALLOWED = {"README.md", "CHANGELOG.md", "TODO.md", "NOTICE.md"}

# D2：允许出现在 docs/ 顶层的文件与目录
DOCS_TOP_ALLOWED_FILES = {
    "PRODUCT.md",
    "STRUCTURE-CATALOG.md",
    "ARCHITECTURE.md",
    "DESIGN-SYSTEM.md",
    "INTERACTION.md",
    "runbook.md",
    "RELEASES.md",
    "HISTORY.md",
}
DOCS_TOP_ALLOWED_DIRS = {"decisions", "design", "evidence", "release-notes"}

# D3：跨文档章节号引用（`docs/HANDOFF.md` §3.4v / `HANDOFF §3.4x` / `RELEASES.md` §11）
CROSS_REF = re.compile(
    r"(?:HANDOFF|STATE|SETTINGS-GAP|FEATURE-GAP|GAP-AUDIT|MAINPATH|OSD-SPEC|"
    r"MOUSE-INTERACTION|runbook|RELEASES|ARCHITECTURE|DESIGN-SYSTEM|STRUCTURE-CATALOG|INTERACTION)"
    r"(?:\.md)?[^\n]{0,6}?§"
)
# 历史记录类文档冻结，不改写
CROSS_REF_EXEMPT_PREFIX = ("docs/release-notes/", "CHANGELOG.md", "docs/HISTORY.md")

# D4
EVIDENCE_MAX_DIRS = 2
EVIDENCE_MAX_MB = 40.0

# D5：英文发版说明从 3.8.0 起是更新提示的取数来源，之后每版都要有
EN_NOTES_SINCE = (3, 8, 0)


def kb(path: Path) -> float:
    return path.stat().st_size / 1024.0


def lines(path: Path) -> int:
    with path.open("r", encoding="utf-8", errors="replace") as fh:
        return sum(1 for _ in fh)


def check_budget() -> list[str]:
    bad: list[str] = []
    for rel, (max_lines, max_kb) in BUDGET.items():
        target = ROOT / rel
        if not target.exists():
            continue
        if target.is_dir():
            total = sum(p.stat().st_size for p in target.rglob("*") if p.is_file())
            total_lines = sum(lines(p) for p in target.rglob("*.md") if p.is_file())
            if total / 1024.0 > max_kb or total_lines > max_lines:
                bad.append(
                    f"D1 {rel}/（目录）{total_lines} 行 / {total / 1024.0:.0f} KB "
                    f"超过预算 {max_lines} 行 / {max_kb} KB"
                )
            continue
        ln, sz = lines(target), kb(target)
        over = []
        if ln > max_lines:
            over.append(f"{ln} 行 > {max_lines}")
        if sz > max_kb:
            over.append(f"{sz:.0f} KB > {max_kb} KB")
        if over:
            bad.append(f"D1 {rel} 超预算：" + "；".join(over))
    return bad


def check_allowlist() -> list[str]:
    bad: list[str] = []
    for p in sorted(ROOT.glob("*.md")):
        if p.name not in ROOT_ALLOWED:
            bad.append(f"D2 根目录多出长期文档 {p.name}（应合并进 PRODUCT/STRUCTURE-CATALOG/runbook 或归档）")
    docs = ROOT / "docs"
    if docs.is_dir():
        for p in sorted(docs.iterdir()):
            if p.is_file() and p.suffix == ".md" and p.name not in DOCS_TOP_ALLOWED_FILES:
                bad.append(f"D2 docs/{p.name} 不在允许清单（应为 PRODUCT/STRUCTURE-CATALOG/ARCHITECTURE/DESIGN-SYSTEM/INTERACTION/runbook/RELEASES/HISTORY）")
            if p.is_dir() and p.name not in DOCS_TOP_ALLOWED_DIRS:
                bad.append(f"D2 docs/{p.name}/ 不在允许目录清单")
    return bad


def check_cross_ref() -> list[str]:
    bad: list[str] = []
    forbidden_names = {
        "HANDOFF.md", "STATE.md", "SETTINGS-GAP.md", "FEATURE-GAP.md",
        "GAP-AUDIT.md", "MAINPATH-1.0.md", "runbook-1.0.0.md",
    }
    scan = list(ROOT.glob("*.md")) + list((ROOT / "docs").rglob("*.md"))
    for p in scan:
        rel = p.relative_to(ROOT).as_posix()
        if rel.startswith(CROSS_REF_EXEMPT_PREFIX):
            continue
        # 被引用文档自身不算
        if p.name in forbidden_names:
            continue
        try:
            text = p.read_text(encoding="utf-8", errors="replace")
        except OSError:
            continue
        for m in CROSS_REF.finditer(text):
            snippet = text[max(0, m.start() - 10): m.end() + 12].replace("\n", " ")
            bad.append(f"D3 {rel} 出现跨文档章节号引用：…{snippet}…（改指向 release-notes/版本号 或 直接写事实）")
    return bad


def check_evidence() -> list[str]:
    bad: list[str] = []
    ev = ROOT / "docs" / "evidence"
    if not ev.is_dir():
        return bad
    dirs = [p for p in ev.iterdir() if p.is_dir()]
    total = sum(p.stat().st_size for p in ev.rglob("*") if p.is_file())
    mb = total / 1024.0 / 1024.0
    if len(dirs) > EVIDENCE_MAX_DIRS:
        bad.append(f"D4 docs/evidence/ 有 {len(dirs)} 个批次目录 > 上限 {EVIDENCE_MAX_DIRS}（历史批次移出仓库，只留当前批）")
    if mb > EVIDENCE_MAX_MB:
        bad.append(f"D4 docs/evidence/ 体积 {mb:.0f} MB > 上限 {EVIDENCE_MAX_MB:.0f} MB")
    return bad


def check_bilingual() -> list[str]:
    """D5：3.8.0 起每份发版说明要有中英各一份。

    3.8.0 把英文更新提示接到 `docs/release-notes/<版本>.en.md`，但没有任何
    判据要求这份文件存在——取不到就静默退回"只显示版本号"，中文界面完全
    正常，只有英文界面看得出来。4.9.0-beta1～beta9 九版就这样空转了一个系列。
    """
    bad: list[str] = []
    d = ROOT / "docs" / "release-notes"
    if not d.is_dir():
        return bad
    for p in sorted(d.glob("*.md")):
        if p.name.endswith(".en.md"):
            zh = p.with_name(p.name[: -len(".en.md")] + ".md")
            if not zh.exists():
                bad.append(f"D5 {p.name} 没有对应的中文说明（英文版跟着中文版写，不许单独立）")
            continue
        m = re.match(r"^(\d+)\.(\d+)\.(\d+)", p.name)
        if not m or tuple(int(x) for x in m.groups()) < EN_NOTES_SINCE:
            continue
        en = p.with_name(p.name[:-3] + ".en.md")
        if not en.exists():
            bad.append(
                f"D5 {p.name} 缺英文版 {en.name}"
                f"（3.8.0 起每份发版说明中英各一份；更新提示的英文说明只从 <版本>.en.md 取）"
            )
    return bad


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--report", action="store_true", help="只列清单，不判红")
    args = ap.parse_args()

    bad: list[str] = []
    for fn in (check_budget, check_allowlist, check_cross_ref, check_evidence, check_bilingual):
        bad.extend(fn())

    if not bad:
        print("docs 预算与边界 OK")
        return 0

    print(f"docs 门禁：{len(bad)} 项")
    for item in bad:
        print("  - " + item)
    if args.report:
        return 0
    print("\n口径：docs/PRODUCT.md（做什么）、STRUCTURE-CATALOG.md（怎么搭）、"
          "ARCHITECTURE.md（内部怎么跑）、DESIGN-SYSTEM.md（长什么样怎么判）、"
          "INTERACTION.md（怎么交互）、runbook.md（怎么操作）、RELEASES.md（发过什么）、"
          "HISTORY.md（历史去哪了）、decisions/（为什么这么定）。"
          "其余一律移出仓库；历史批次证据不进仓库。")
    return 1


if __name__ == "__main__":
    sys.exit(main())