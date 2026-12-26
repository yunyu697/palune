#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把 specs/capabilities.tsv 生成为 C++ 初始化列表（ActionTable.inc）。

唯一声明源是 TSV；本脚本与它的产物都不入库（产物落在构建目录）。
手改 TSV 后增量构建会自动重生成（CMake 的 DEPENDS 指向 TSV 本身）。

用法：
  python tools/gen/gen_capabilities.py --out <build>/generated/ActionTable.inc [--tsv specs/capabilities.tsv]
"""
import argparse
import io
import os
import sys

COLUMNS = ["id", "kind", "group", "scope", "keys", "zh", "en", "rank"]
VALID_SCOPES = {"global", "window", "ui"}
VALID_KINDS = {"command", "internal"}


def fail(msg):
    sys.stderr.write("[gen_capabilities] %s\n" % msg)
    sys.exit(1)


def parse(path):
    rows, header = [], None
    with io.open(path, encoding="utf-8") as f:
        for lineno, raw in enumerate(f, 1):
            line = raw.rstrip("\n")
            if not line.strip() or line.lstrip().startswith("#"):
                continue
            cells = line.split("\t")
            if header is None:
                header = cells
                missing = [c for c in COLUMNS if c not in header]
                if missing:
                    fail("表头缺列：%s（第 %d 行）" % (",".join(missing), lineno))
                continue
            if len(cells) != len(header):
                fail("第 %d 行有 %d 列，表头 %d 列" % (lineno, len(cells), len(header)))
            rec = dict(zip(header, cells))
            rows.append((lineno, rec))
    if not rows:
        fail("没有读到任何数据行")
    return rows


def validate(rows):
    seen = {}
    ranks = {}
    for lineno, rec in rows:
        aid = rec["id"].strip()
        if not aid:
            fail("第 %d 行 id 为空" % lineno)
        if aid in seen:
            fail("id 重复：%s（第 %d 行与第 %d 行）" % (aid, seen[aid], lineno))
        seen[aid] = lineno
        if rec["scope"] not in VALID_SCOPES:
            fail("%s 的 scope 非法：%s" % (aid, rec["scope"]))
        if rec["kind"] not in VALID_KINDS:
            fail("%s 的 kind 非法：%s" % (aid, rec["kind"]))
        if rec["kind"] == "internal" and rec["keys"]:
            fail("%s 是 internal（不进口令面板）却有默认键位：%s" % (aid, rec["keys"]))
        rank_text = rec["rank"].strip()
        if not rank_text.isdigit():
            fail("%s 的 rank 不是非负整数：%r" % (aid, rec["rank"]))
        rank = int(rank_text)
        if rank > 99:
            fail("%s 的 rank 超出 0..99：%d" % (aid, rank))
        # rank 只对 command 有意义：internal 不进口令面板，占了排位就是死条。
        if rec["kind"] == "internal" and rank != 0:
            fail("%s 是 internal（不进口令面板）却占了面板排位：%d" % (aid, rank))
        if rank > 0:
            # 「高频 2 键内可达」的实现口径就是这条：进排位的动作必须自带默认键位，
            # 否则它只能靠面板里逐条 down 过去，2 键内根本到不了。
            if not rec["keys"].strip():
                fail("%s 占了面板排位 rank=%d 却没有默认键位（高频动作必须一键可达）"
                     % (aid, rank))
            if rank in ranks:
                fail("rank %d 重复：%s 与 %s" % (rank, ranks[rank], aid))
            ranks[rank] = aid
        if not rec["zh"] or not rec["en"]:
            fail("%s 的中文名或英文名为空" % aid)
        if '"' in "".join(rec.values()):
            fail("%s 含双引号，会破坏 C++ 字面量" % aid)
    return seen, ranks


def cpp_literal(value):
    if value == "":
        return "QString()"
    return 'QStringLiteral("%s")' % value


def emit(rows, out_path, tsv_path):
    """只把 kind=command 的行写进 C++ 表；internal 由门禁守覆盖，不进键位体系。"""
    commands = [rec for _, rec in rows if rec["kind"] == "command"]
    groups, order = {}, []
    for rec in commands:
        g = rec["group"]
        if g not in groups:
            groups[g] = []
            order.append(g)
        groups[g].append(rec)

    buf = []
    buf.append("// 由 %s 生成，不要手改；改动作/键位/分区/面板排位请改该表后重编。" % os.path.basename(tsv_path))
    buf.append("// 生成器：tools/gen/gen_capabilities.py；门禁：tools/ci/check_capability_source.py")
    for g in order:
        buf.append("// %s（%d）" % (g, len(groups[g])))
        for rec in groups[g]:
            buf.append("{%s, %s, %s, %s, %s, %s, %d}," % (
                cpp_literal(rec["id"]), cpp_literal(rec["zh"]), cpp_literal(rec["en"]),
                cpp_literal(rec["group"]), cpp_literal(rec["scope"]), cpp_literal(rec["keys"]),
                int(rec["rank"].strip())))
    text = "\n".join(buf) + "\n"

    old = None
    if os.path.exists(out_path):
        with io.open(out_path, encoding="utf-8") as f:
            old = f.read()
    os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
    if old != text:
        with io.open(out_path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
        return True
    return False


def main():
    here = os.path.dirname(os.path.abspath(__file__))
    repo = os.path.dirname(os.path.dirname(here))
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", required=True)
    ap.add_argument("--tsv", default=os.path.join(repo, "specs", "capabilities.tsv"))
    args = ap.parse_args()

    if not os.path.exists(args.tsv):
        fail("找不到声明源：%s" % args.tsv)
    rows = parse(args.tsv)
    _, ranks = validate(rows)
    changed = emit(rows, args.out, args.tsv)
    cmds = sum(1 for _, r in rows if r["kind"] == "command")
    print("[gen_capabilities] 声明 %d 条（command %d 写入表 / internal %d 不写，高频 %d 条）→ %s（%s）"
          % (len(rows), cmds, len(rows) - cmds, len(ranks), args.out,
             "已更新" if changed else "无变化"))


if __name__ == "__main__":
    main()