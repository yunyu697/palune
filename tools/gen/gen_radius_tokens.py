#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把 qml/tokens/Tokens.qml 的圆角阶梯生成为 C++ 常量（RadiusTokens.inc）。

为什么要有这一步：窗口圆角真身在 Tokens.qml（radiusXS/Chip/S/M/L），
而 C++ 侧 `ThemeRegistry::windowRadius` 以前直接写字面量 8/18/12、
只在注释里标「// radiusS」。D8 能判「值在阶梯内」，但判不出
「C++ 用的是哪一档」——把 A 从 radiusM 改成 radiusS，D8 依然绿，
而 A 的外框圆角就和内部卡片不同心了。生成之后 C++ 只能写
`RadiusTokens::m` 这类具名常量，改阶梯值自动跟随。

唯一真值：qml/tokens/Tokens.qml。本脚本与本产物都不入库
（产物落构建目录，CMake 的 DEPENDS 指向 Tokens.qml）。

用法：
  python tools/gen/gen_radius_tokens.py --out <build>/generated/RadiusTokens.inc
  python tools/gen/gen_radius_tokens.py --print     # 打到 stdout，供门禁核对
"""
import argparse
import io
import os
import re
import sys

TOKENS_QML = "qml/tokens/Tokens.qml"

# QML 属性名 → C++ 常量名。只认这五档，多一档少一档都算声明与阶梯不一致。
NAME_MAP = {
    "radiusXS": "xs",
    "radiusChip": "chip",
    "radiusS": "s",
    "radiusM": "m",
    "radiusL": "l",
}

PATTERN = re.compile(r"^\s*readonly\s+property\s+int\s+(radius[A-Za-z]*)\s*:\s*(\d+)\s*$")


def read_ladder(tokens_path):
    found = {}
    with io.open(tokens_path, encoding="utf-8") as f:
        for line in f:
            m = PATTERN.match(line)
            if m:
                found[m.group(1)] = int(m.group(2))
    missing = [k for k in NAME_MAP if k not in found]
    if missing:
        sys.stderr.write(
            "[gen_radius_tokens] Tokens.qml 缺少圆角声明：%s\n" % ", ".join(missing))
        raise SystemExit(2)
    extra = [k for k in found if k not in NAME_MAP]
    if extra:
        sys.stderr.write(
            "[gen_radius_tokens] Tokens.qml 有未登记的圆角档位：%s"
            "（要新增档位请同时改 NAME_MAP 与 D8 的阶梯校验）\n" % ", ".join(extra))
        raise SystemExit(2)
    return found


def render(ladder):
    out = []
    out.append("// 由 tools/gen/gen_radius_tokens.py 从 qml/tokens/Tokens.qml 生成，勿手改。")
    out.append("// 唯一真值是 Tokens.qml 的圆角阶梯；这里只做同一份数值的 C++ 投影。")
    out.append("#ifndef PALUNE_RADIUS_TOKENS_INC")
    out.append("#define PALUNE_RADIUS_TOKENS_INC")
    out.append("")
    out.append("namespace RadiusTokens {")
    for qml_name, cpp_name in NAME_MAP.items():
        out.append("constexpr int %s = %d;  // %s" % (cpp_name, ladder[qml_name], qml_name))
    out.append("}  // namespace RadiusTokens")
    out.append("")
    out.append("#endif  // PALUNE_RADIUS_TOKENS_INC")
    out.append("")
    return "\n".join(out)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--out", help="输出路径（构建目录）")
    ap.add_argument("--tokens", default=TOKENS_QML, help="Tokens.qml 路径")
    ap.add_argument("--print", dest="do_print", action="store_true", help="打到 stdout")
    args = ap.parse_args()

    ladder = read_ladder(args.tokens)
    text = render(ladder)

    if args.do_print:
        sys.stdout.write(text)
        return 0
    if not args.out:
        sys.stderr.write("[gen_radius_tokens] 需要 --out 或 --print\n")
        return 2
    # 干净检出时 build/generated 还不存在：Windows 上碰巧早被建过，Linux CI 会
    # FileNotFoundError 直接断构建。生成器自己把父目录建出来，别赌构建树的状态。
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with io.open(args.out, "w", encoding="utf-8", newline="\n") as f:
        f.write(text)
    sys.stderr.write("[gen_radius_tokens] 写出 %s（5 档）\n" % args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())