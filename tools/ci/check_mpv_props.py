#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""mpv 属性生成链静态检查。

为什么有这条门禁：MpvClient 的属性要「声明 / getter / setter / 观察注册 / switch 分支 /
成员缓存」六处同步，漏一处不会编译失败——属性照样能读写，只是值永远不动，界面看上去
像「参数不起作用」。生成器把 simple 类属性的六处绑成一份清单，本门禁负责证明清单与
手写代码没有互相脱开。

规则：
- C11-1 MpvClient.h 里每个手写的 Q_PROPERTY 都必须在 specs/mpv-props.tsv 有账
     （生成之后仍然手写 = 表里没记 = 下次改的人不知道它存在）
- C11-2 TSV 里每个 manual 行都必须在 MpvClient.h 有手写 Q_PROPERTY（空账）
- C11-3 TSV 结构合法：8 列、id 与 qml 同名、mode ∈ {simple, manual}、simple 必须有 mpv 名。
     门禁不重复判类型支持度——那是生成器的活（不支持的类型生成器直接退出 2）
- C11-4 simple 行不得与手写 Q_PROPERTY 重名（会重复声明，moc 报错但信息难读）
- C11-5 simple 行的 mpv 属性名不得与手写 observe() 的 mpv 名相同（同一属性挂两个 id，
     两边都发信号，界面跟着抖两次）
- C11-6 三处消费必须接线：.h 展开 PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_QL)、
     ObservedProperty 枚举展开 PALUNE_MPV_SIMPLE_IDS、.cpp 展开
     PALUNE_PROP_OBSERVE / PALUNE_PROP_CASE / PALUNE_PROP_SETTER_IMPL
"""
import io
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TSV = os.path.join(ROOT, "specs", "mpv-props.tsv")
HEADER = os.path.join(ROOT, "src", "mpv", "MpvClient.h")
IMPL = os.path.join(ROOT, "src", "mpv", "MpvClient.cpp")

COLS = ["id", "qml", "type", "mpv", "format", "group", "mode", "note"]


def read(path):
    with io.open(path, encoding="utf-8") as f:
        return f.read()


def load_tsv():
    rows, errs = [], []
    for no, raw in enumerate(read(TSV).splitlines(), 1):
        line = raw.rstrip("\r")
        if not line.strip() or line.lstrip().startswith("#") or line.startswith("id\t"):
            continue
        cols = line.split("\t")
        if len(cols) != len(COLS):
            errs.append("C11-3 specs/mpv-props.tsv:%d 列数 %d（应为 %d）"
                        % (no, len(cols), len(COLS)))
            continue
        row = dict(zip(COLS, cols))
        row["line"] = no
        rows.append(row)
    return rows, errs


def main():
    red = []
    rows, struct_errs = load_tsv()
    red.extend(struct_errs)

    h = read(HEADER)
    cpp = read(IMPL)

    # 手写 Q_PROPERTY：跳过宏定义体（PALUNE_PROP_QL 里的 `Q_PROPERTY(type name …)`）
    hand = []
    for line in h.splitlines():
        s = line.strip()
        if not s.startswith("Q_PROPERTY(") or "##" in s:
            continue
        m = re.match(r"Q_PROPERTY\(\s*[\w:<>&*\s]+?\s(\w+)\s+READ\b", s)
        if not m:
            red.append("C11-1 无法解析的 Q_PROPERTY：%s" % s)
            continue
        hand.append(m.group(1))

    for row in rows:
        if row["id"] != row["qml"]:
            red.append("C11-3 line %d：id=%s 与 qml=%s 不同名" % (row["line"], row["id"], row["qml"]))
        if row["mode"] not in ("simple", "manual"):
            red.append("C11-3 line %d：mode=%s（只能 simple/manual）" % (row["line"], row["mode"]))
        if row["mode"] == "simple" and row["mpv"] in ("", "-"):
            red.append("C11-3 line %d：%s 是 simple 却没有 mpv 属性名" % (row["line"], row["id"]))

    manual = [r for r in rows if r["mode"] == "manual"]
    simple = [r for r in rows if r["mode"] == "simple"]
    manual_qml = [r["qml"] for r in manual]
    simple_qml = [r["qml"] for r in simple]

    # C11-1 / C11-2
    for name in hand:
        if name not in manual_qml:
            red.append("C11-1 MpvClient.h 的 Q_PROPERTY %s 没有登记进 specs/mpv-props.tsv" % name)
    for name in manual_qml:
        if name not in hand:
            red.append("C11-2 specs/mpv-props.tsv 的 manual 行 %s 在 MpvClient.h 里不存在（空账）" % name)

    # C11-4
    for name in simple_qml:
        if name in hand:
            red.append("C11-4 %s 既是 simple 生成项又在 MpvClient.h 手写声明（重复定义）" % name)

    # C11-5：手写 observe() 用到的 mpv 属性名
    hand_mpv = set(re.findall(r'observe\(Obs\w+\s*,\s*"([^"]+)"', cpp))
    for row in simple:
        if row["mpv"] in hand_mpv:
            red.append("C11-5 %s 的 mpv 属性 %s 已被手写 observe() 观察（会收到两路事件）"
                       % (row["id"], row["mpv"]))
    dup = [r["mpv"] for r in simple if [x["mpv"] for x in simple].count(r["mpv"]) > 1]
    for name in sorted(set(dup)):
        red.append("C11-5 simple 行的 mpv 属性名重复：%s" % name)

    # C11-6：三处消费
    need_h = ["PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_QL)", "PALUNE_MPV_SIMPLE_IDS"]
    for token in need_h:
        if token not in h:
            red.append("C11-6 MpvClient.h 没有展开 %s（生成的清单没接进声明）" % token)
    need_cpp = ["PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_OBSERVE)",
                "PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_CASE)",
                "PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_SETTER_IMPL)"]
    for token in need_cpp:
        if token not in cpp:
            red.append("C11-6 MpvClient.cpp 没有展开 %s（生成清单没接进实现）" % token)

    if red:
        print("C11 红（%d 条）：" % len(red))
        for r in red:
            print("  - %s" % r)
        return 1

    print("C11 绿：%d 个 mpv 属性（simple %d 生成 / manual %d 手写），"
          "无空账无重名，三处消费已接线"
          % (len(rows), len(simple), len(manual)))
    return 0


if __name__ == "__main__":
    sys.exit(main())