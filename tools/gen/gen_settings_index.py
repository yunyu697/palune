#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""把设置页里的 SettingRow 文案生成为 C++ 搜索索引表（SettingsSearchIndex.inc）。

唯一声明源是 qml/SettingsPanel.qml 各页内的 SettingRow（label / tech / hint）。
设置页自 T-122 起按页懒加载，运行时不再实例化全部页面来递归收集 SettingRow；
搜索/命令面板需要静态索引，因此在构建期从同一份 QML 抽取，避免再维护第二份清单。

用法：
  python tools/gen/gen_settings_index.py --pages-dir qml/settings --out <build>/generated/SettingsSearchIndex.inc
"""
import argparse
import io
import json
import os
import re
import sys

# T-122 起各设置页独立成文件（qml/settings/），这里按文件顺序登记页 key。
PAGE_FILES = [
    ("SettingsPageGeneral.qml", "general"),
    ("SettingsPageAssociations.qml", "associations"),
    ("SettingsPagePlayback.qml", "playback"),
    ("SettingsPageMouse.qml", "mouse"),
    ("SettingsPageSubtitle.qml", "subtitle"),
    ("SettingsPageAudio.qml", "audio"),
    ("SettingsPageShortcuts.qml", "shortcuts"),
    ("SettingsPageLibrary.qml", "library"),
    ("SettingsPageStorage.qml", "storage"),
    ("SettingsPageAbout.qml", "about"),
]

QS = re.compile(r'qsTr\(("(?:\\.|[^"\\])*")\)')
QSTR_LITERAL = re.compile(r'^"(?:\\.|[^"\\])*"$')
PROP = re.compile(r'^(\s*)([A-Za-z_][\w.]*)\s*:\s*(.*)$')


def fail(msg):
    sys.stderr.write("[gen_settings_index] %s\n" % msg)
    sys.exit(1)


def decode_qml_string(token):
    return json.loads(token)


def strip_strings_and_comments(text):
    """用于数花括号：去掉字符串与注释里的括号，避免误计。"""
    out = []
    i = 0
    n = len(text)
    state = "code"
    while i < n:
        c = text[i]
        if state == "code":
            if c == "/" and i + 1 < n and text[i + 1] == "/":
                break
            if c == "/" and i + 1 < n and text[i + 1] == "*":
                state = "block"
                i += 2
                continue
            if c == '"':
                state = "dq"
                out.append(" ")
                i += 1
                continue
            if c == "'":
                state = "sq"
                out.append(" ")
                i += 1
                continue
            out.append(c)
            i += 1
        elif state == "block":
            if c == "*" and i + 1 < n and text[i + 1] == "/":
                state = "code"
                i += 2
            else:
                i += 1
        elif state == "dq":
            if c == "\\":
                i += 2
                continue
            if c == '"':
                state = "code"
            i += 1
        elif state == "sq":
            if c == "\\":
                i += 2
                continue
            if c == "'":
                state = "code"
            i += 1
    return "".join(out)


def find_block_end(lines, open_idx, start_depth=0):
    depth = start_depth
    for j in range(open_idx, len(lines)):
        s = strip_strings_and_comments(lines[j])
        depth += s.count("{") - s.count("}")
        if depth <= 0 and j >= open_idx:
            return j
    return None


def extract_qs_literals(expr):
    vals = []
    for m in QS.finditer(expr):
        vals.append(decode_qml_string(m.group(1)))
    return vals


def parse_rows(lines, page_key, start, end):
    rows = []
    i = start
    while i <= end:
        if not re.match(r'^\s*SettingRow\s*\{\s*$', lines[i]):
            i += 1
            continue
        finish = find_block_end(lines, i, 0)
        if finish is None or finish > end:
            fail("SettingRow 块未闭合（第 %d 行）" % (i + 1))
        props = {}
        j = i + 1
        depth = 1
        while j < finish:
            s = strip_strings_and_comments(lines[j])
            if depth == 1:
                m = PROP.match(lines[j])
                if m and m.group(2) in ("label", "hint", "tech") and m.group(2) not in props:
                    key = m.group(2)
                    indent = len(m.group(1))
                    buf = [m.group(3)]
                    k = j + 1
                    # 续行：直到同为该缩进层的属性或块结束
                    while k < finish:
                        line = lines[k]
                        if line.strip() and (len(line) - len(line.lstrip())) <= indent:
                            break
                        buf.append(line.strip())
                        k += 1
                    props[key] = " ".join(buf).strip()
                    j = k
                    continue
            depth += s.count("{") - s.count("}")
            j += 1

        label_expr = props.get("label", "")
        label_vals = extract_qs_literals(label_expr)
        if not label_vals:
            if QSTR_LITERAL.match(label_expr):
                label_vals = [decode_qml_string(label_expr)]
            else:
                fail("第 %d 行 SettingRow 的 label 不是可静态抽取的文案：%s" % (i + 1, label_expr))
        if len(label_vals) != 1:
            fail("第 %d 行 SettingRow 的 label 含多个 qsTr：%s" % (i + 1, label_expr))
        label = label_vals[0]

        tech_expr = props.get("tech", "")
        if QSTR_LITERAL.match(tech_expr):
            tech = decode_qml_string(tech_expr)
        elif tech_expr == "":
            tech = ""
        else:
            fail("第 %d 行 SettingRow 的 tech 不是字符串字面量：%s" % (i + 1, tech_expr))

        hint_expr = props.get("hint", "")
        hint_vals = extract_qs_literals(hint_expr)
        if not hint_vals:
            hint_vals = []
        hint = " ".join(dict.fromkeys(v for v in hint_vals if v))
        rows.append({"pageKey": page_key, "label": label, "tech": tech, "hint": hint,
                     "line": i + 1})
        i = finish + 1
    return rows


def parse(pages_dir):
    if not os.path.isdir(pages_dir):
        fail("找不到设置页目录：%s" % pages_dir)
    rows = []
    for filename, key in PAGE_FILES:
        path = os.path.join(pages_dir, filename)
        if not os.path.isfile(path):
            fail("缺少设置页文件：%s" % path)
        text = io.open(path, encoding="utf-8").read()
        rows.extend(parse_rows(text.splitlines(), key, 0, len(text.splitlines()) - 1))
    if not rows:
        fail("没有读到任何 SettingRow")
    return rows


def cpp_string(s):
    return json.dumps(s, ensure_ascii=False)


def emit(rows, out_path, label):
    buf = []
    buf.append("// 由 %s 生成，不要手改；改设置页 SettingRow 后重编。" % label)
    buf.append("// 生成器：tools/gen/gen_settings_index.py")
    for r in rows:
        buf.append("{%s, %s, %s, %s}," % (
            "QStringLiteral(" + cpp_string(r["pageKey"]) + ")",
            "QStringLiteral(" + cpp_string(r["label"]) + ")",
            "QStringLiteral(" + cpp_string(r["tech"]) + ")",
            "QStringLiteral(" + cpp_string(r["hint"]) + ")"))
    text = "\n".join(buf) + "\n"
    old = None
    if os.path.exists(out_path):
        old = io.open(out_path, encoding="utf-8").read()
    if old != text:
        os.makedirs(os.path.dirname(os.path.abspath(out_path)), exist_ok=True)
        io.open(out_path, "w", encoding="utf-8", newline="\n").write(text)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--pages-dir", required=True)
    ap.add_argument("--out", required=True)
    args = ap.parse_args()
    rows = parse(args.pages_dir)
    emit(rows, args.out, os.path.basename(os.path.normpath(args.pages_dir)) + "/")
    print("SettingsSearchIndex.inc: %d 条（来自 %s）" % (len(rows), os.path.basename(os.path.normpath(args.pages_dir))))


if __name__ == "__main__":
    main()
