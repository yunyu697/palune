#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把 specs/mpv-props.tsv 里 mode=simple 的属性生成为 X-macro 清单（MpvProps.inc）。

为什么只生成 simple：MpvClient 现有 33 个属性几乎都带业务副作用——
duration 里还跑直播 DVR 判定与 updateLiveState()，track-list / video-params 要走
解析，live / available 是算出来的。生成器表达得了的只有「赋值 + 发信号」这一种形状，
把有副作用的属性也塞进来只会把逻辑撕成两半。所以本表用 mode 列把两类分开：
新增一个纯镜像标量 → TSV 加一行；带副作用的 → 手写，并在表里标 manual 留账。

本轮只支持 double + MPV_FORMAT_DOUBLE（画面调参这一族）。其它类型等有真实用例
再开——没跑通的类型不生成，免得造出一条没人验证过的路径。

用法：
  python tools/gen/gen_mpv_props.py --out <build>/generated/MpvProps.inc
  python tools/gen/gen_mpv_props.py --print
  python tools/gen/gen_mpv_props.py --ids      # 供门禁核对 id 分配
"""
import argparse
import io
import os
import re
import sys

TSV = "specs/mpv-props.tsv"
BASE_ID = 100
SUPPORTED = {("double", "MPV_FORMAT_DOUBLE")}


def parse(tsv_path):
    rows = []
    with io.open(tsv_path, encoding="utf-8") as f:
        for raw in f:
            line = raw.rstrip("\n")
            if not line.strip() or line.lstrip().startswith("#"):
                continue
            if line.startswith("id\t"):
                continue
            cols = line.split("\t")
            if len(cols) != 8:
                sys.stderr.write("[gen_mpv_props] 列数不是 8：%r\n" % line)
                raise SystemExit(2)
            rows.append(dict(zip(
                ["id", "qml", "type", "mpv", "format", "group", "mode", "note"], cols)))
    return rows


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out")
    ap.add_argument("--tsv", default=TSV)
    ap.add_argument("--print", dest="do_print", action="store_true")
    ap.add_argument("--ids", action="store_true")
    args = ap.parse_args()

    rows = parse(args.tsv)
    simple = [r for r in rows if r["mode"] == "simple"]
    manual = [r for r in rows if r["mode"] == "manual"]
    bad_mode = [r["id"] for r in rows if r["mode"] not in ("simple", "manual")]
    if bad_mode:
        sys.stderr.write("[gen_mpv_props] mode 只能是 simple/manual：%s\n" % bad_mode)
        return 2
    for r in simple:
        if (r["type"], r["format"]) not in SUPPORTED:
            sys.stderr.write(
                "[gen_mpv_props] %s 的类型 %s/%s 暂不支持生成"
                "（当前只支持 double + MPV_FORMAT_DOUBLE）\n"
                % (r["id"], r["type"], r["format"]))
            return 2
        if r["mpv"] == "-":
            sys.stderr.write("[gen_mpv_props] %s 是 simple 却没有 mpv 属性名\n" % r["id"])
            return 2
    seen = {}
    for r in simple:
        if r["mpv"] in seen:
            sys.stderr.write("[gen_mpv_props] mpv 属性名重复：%s（%s 与 %s）\n"
                             % (r["mpv"], seen[r["mpv"]], r["id"]))
            return 2
        seen[r["mpv"]] = r["id"]

    if args.ids:
        for i, r in enumerate(simple):
            sys.stdout.write("%s\t%d\n" % (r["qml"], BASE_ID + i))
        return 0

    camel = lambda s: s[:1].upper() + s[1:]
    lines = []
    lines.append("// 由 tools/gen/gen_mpv_props.py 从 specs/mpv-props.tsv 生成，勿手改。")
    lines.append("// 只含 mode=simple 的纯镜像标量：mpv 有同名属性，动作只有「赋值 + 发信号」。")
    lines.append("// 带业务副作用的属性一律手写，见 TSV 里 mode=manual 的 33 行账。")
    lines.append("#ifndef PALUNE_MPV_PROPS_INC")
    lines.append("#define PALUNE_MPV_PROPS_INC")
    lines.append("")
    lines.append("// X(枚举, 驼峰名, QML 名, C++ 类型, mpv 格式, mpv 属性名, 比较方式)")
    if simple:
        lines.append("#define PALUNE_MPV_SIMPLE_PROPS(X) \\")
        for i, r in enumerate(simple):
            tail = " \\" if i + 1 < len(simple) else ""
            lines.append("    X(Obs%s, %s, %s, %s, %s, \"%s\", FUZZY)%s"
                         % (camel(r["qml"]), camel(r["qml"]), r["qml"],
                            r["type"], r["format"], r["mpv"], tail))
    else:
        lines.append("// 本表暂无 simple 项：清单为空（门禁仍要求 .h 的属性都在表里）。")
        lines.append("#define PALUNE_MPV_SIMPLE_PROPS(X)")
    lines.append("")
    lines.append("// 观察 id 从 %d 起，避开 MpvClient::ObservedProperty 已用的 1..13。" % BASE_ID)
    lines.append("// 用法：在 ObservedProperty 枚举尾部展开本宏，生成项与手写项就是同一个")
    lines.append("// 枚举类型——observe() 与 switch 不需要任何 cast，也不会出现两套 id 空间。")
    if simple:
        lines.append("#define PALUNE_MPV_SIMPLE_IDS \\")
        for i, r in enumerate(simple):
            tail = " \\" if i + 1 < len(simple) else ""
            first = (" = %d" % BASE_ID) if i == 0 else ""
            lines.append("    Obs%s%s,%s" % (camel(r["qml"]), first, tail))
    else:
        lines.append("// 本表暂无 simple 项：id 清单为空")
        lines.append("#define PALUNE_MPV_SIMPLE_IDS")
    lines.append("")
    lines.append("#endif  // PALUNE_MPV_PROPS_INC")
    lines.append("")
    text = "\n".join(lines)

    if args.do_print:
        sys.stdout.write(text)
        return 0
    if not args.out:
        sys.stderr.write("[gen_mpv_props] 需要 --out 或 --print\n")
        return 2
    # 干净检出时 build/generated 还不存在：Windows 上碰巧早被建过，Linux CI 会
    # FileNotFoundError 直接断构建。生成器自己把父目录建出来，别赌构建树的状态。
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with io.open(args.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    sys.stderr.write("[gen_mpv_props] 写出 %s（simple %d / manual %d）\n"
                     % (args.out, len(simple), len(manual)))
    return 0


if __name__ == "__main__":
    sys.exit(main())