#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""C10 能力声明源门禁。

守的是「动作只有一处声明」这件事，不是动作本身的正确性：
  C10-1 唯一源：ActionRegistry::actionTable() 体内必须是 include 生成物，
        不得再出现手写的 QStringLiteral(...) 行（防「抽出表之后又抄回去」）。
  C10-2 实现者：kind=command 的每条动作必须在源码（src/ 或 qml/）里出现为字符串字面量，
        防止「在表里加了一条，但没有任何地方执行它」。
  C10-3 无野生 id：WindowController 里 name == "xxx" 的分支必须在表里声明（任意 kind），
        防止「执行了但不在声明里、键位体系与指令面板都看不见」。
  C10-4 表合法：列齐、id 唯一、kind/scope 合法、中英名非空、internal 不得带默认键位、
        面板排位（rank）非负且不重复、internal 不得占排位、占排位的动作必须自带默认键位。
  C10-5 面板同源：命令面板（qml/CommandPalette.qml）的数据必须来自 actions.actions()，
        且文件里不得出现任何动作 id 字面量——防止「面板里再抄一份动作清单」。
        设置项同一条判据：面板必须从 win.settingEntries() 取索引（来源是各页 SettingRow），
        不许在面板里列一遍设置行，也不许把设置行登记进本表（kind 白名单只到 command/internal）。

判据边界（写清楚，避免把自己骗过去）：
  本门禁只证明「声明 ↔ 实现」的静态对齐，不证明运行时真的生效，
  也不判「有没有 UI 入口」。

  曾经加过一条判据（当时编号 C10-5，已撤；该编号现由上面「面板同源」占用）
  「无默认键位就必须有一处 action("id") 字面量派发」，跑出来红了 4 条，
  核实后判定这条判据本身错，已撤：
    · clearQueue：队列面板直接调 queue.clear()（同一个 C++ PlayQueue），与 action("clearQueue") 等价；
    · resetOrientation：由 AspectPopup 的 modelData.action 变量派发，字面量正则看不见；
    · showAudioMenu / showSubtitleMenu：是 showTrackMenu 的兼容别名，真派发在 WindowController 分支里。
  「按钮走直接方法、快捷键走 action」这类入口分叉属于 T-33（入口去重）的设计问题，
  它不是「声明与实现不对齐」，用静态门禁冒充能查出来只会造成误判连环。
"""
import io
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
TSV = os.path.join(ROOT, "specs", "capabilities.tsv")
ACTION_CPP = os.path.join(ROOT, "src", "ui", "ActionRegistry.cpp")
WINDOW_CPP = os.path.join(ROOT, "src", "window", "WindowController.cpp")
SOURCE_DIRS = [os.path.join(ROOT, "src"), os.path.join(ROOT, "qml")]
TEXT_EXT = (".cpp", ".h", ".qml", ".js", ".inc")

red = []


def bad(rule, msg):
    red.append("%s %s" % (rule, msg))


def load_generator():
    sys.path.insert(0, os.path.join(ROOT, "tools", "gen"))
    import gen_capabilities  # noqa: E402
    return gen_capabilities


def read(path):
    with io.open(path, encoding="utf-8") as f:
        return f.read()


def function_body(text, signature):
    i = text.find(signature)
    if i < 0:
        return None
    j = text.find("{", i)
    depth, k = 0, j
    while k < len(text):
        if text[k] == "{":
            depth += 1
        elif text[k] == "}":
            depth -= 1
            if depth == 0:
                return text[j + 1:k]
        k += 1
    return None


def main():
    gen = load_generator()
    if not os.path.exists(TSV):
        print("C10 红：找不到声明源 %s" % TSV)
        return 1
    try:
        rows = gen.parse(TSV)
        ids, ranks = gen.validate(rows)
    except SystemExit:
        print("C10 红：%s 不合法（见上方生成器报错）" % TSV)
        return 1
    by_id = {rec["id"]: rec for _, rec in rows}

    # C10-1
    cpp = read(ACTION_CPP)
    body = function_body(cpp, "const QVector<ActionRegistry::Action> &ActionRegistry::actionTable()")
    if body is None:
        bad("C10-1", "ActionRegistry::actionTable() 找不到")
    else:
        if '#include "generated/ActionTable.inc"' not in body:
            bad("C10-1", "actionTable() 没有 include generated/ActionTable.inc")
        elif "QStringLiteral(" in body:
            bad("C10-1", "actionTable() 里仍有手写 QStringLiteral（唯一源被破）")

    blobs = {}
    for base in SOURCE_DIRS:
        for dirpath, dirnames, filenames in os.walk(base):
            dirnames[:] = [d for d in dirnames if d not in ("__pycache__",)]
            for fn in filenames:
                if fn.endswith(TEXT_EXT):
                    p = os.path.join(dirpath, fn)
                    try:
                        blobs[p] = read(p)
                    except UnicodeDecodeError:
                        continue

    # C10-2
    for aid, lineno in sorted(ids.items(), key=lambda kv: kv[1]):
        rec = by_id[aid]
        if rec["kind"] != "command":
            continue
        if not any('"%s"' % aid in t for t in blobs.values()):
            bad("C10-2", "%s（TSV 第 %d 行）在 src/ 与 qml/ 里都没有实现者" % (aid, lineno))

    # C10-3
    wc = read(WINDOW_CPP)
    branches = set(re.findall(r'name\s*==\s*(?:QLatin1String|QStringLiteral)\("([^"]+)"\)', wc))
    for aid in sorted(branches):
        if aid not in ids:
            bad("C10-3", "WindowController 分支 \"%s\" 未在 %s 声明" % (aid, os.path.basename(TSV)))

    # C10-5：命令面板只搬不写——数据必须来自 actions.actions()，文件里不得出现动作 id 字面量。
    # 面板里一旦内嵌清单，就又变回「改表不改面板」的双份事实源。
    palette = os.path.join(ROOT, "qml", "CommandPalette.qml")
    if os.path.exists(palette):
        palette_text = read(palette)
        if "actions.actions(" not in palette_text:
            bad("C10-5", "CommandPalette.qml 没有从 actions.actions() 取数")
        leaked = sorted(aid for aid in ids if '"%s"' % aid in palette_text)
        if leaked:
            bad("C10-5", "CommandPalette.qml 内嵌了动作 id：%s" % ",".join(leaked))
        # C10-5b：设置项同源。面板搜设置必须向设置页要索引（win.settingEntries()），
        # 不许自己列一遍设置行——那是第二份清单。设置行也不许进声明表：
        # kind 白名单只有 command/internal，登记 setting 会被 C10-4 判红。
        if "win.settingEntries(" not in palette_text:
            bad("C10-5", "CommandPalette.qml 没有从 win.settingEntries() 取设置索引")

    # C10-6：状态读法同源 + 资源清单不漏文件。
    #
    # 6a「状态提示带只读 playerState」：哪个状态算非默认，判据只写在
    # PlayerState::chipKeys() 一处。组件里一旦出现 player.xxx，就等于在界面层
    # 又写了一份判据，两处迟早说不到一起（控制条说有字幕、提示带说没有）。
    # C10-6a 的匹配必须先剥注释：判据自己的说明文字里就有「不读 player.xxx」这句，
    # 直接搜正文会把注释当成违规，红在对的地方之外就是误判（判据本身也要先验证）。
    def strip_qml_comments(text):
        text = re.sub(r"/\*.*?\*/", "", text, flags=re.S)
        return re.sub(r"//[^\n]*", "", text)

    chips = os.path.join(ROOT, "qml", "components", "StatusChips.qml")
    if os.path.exists(chips):
        chips_text = read(chips)
        chips_code = strip_qml_comments(chips_text)
        if "playerState.chipKeys" not in chips_code:
            bad("C10-6", "StatusChips.qml 没有从 playerState.chipKeys 取状态")
        if re.search(r"\bplayer\.", chips_code):
            bad("C10-6", "StatusChips.qml 里出现 player. 直读（状态判据必须只在 PlayerState）")
    # 6b「新 QML 必须进资源清单」：qml/ 是显式 FILES 清单，新建文件忘了登记时
    # 编译一切正常、运行期才报 "StatusChips is not a type"，而且是整窗起不来。
    # 这条判据会红（本轮实测漏登记后 --qml-check exit 2）。
    cmake_text = read(os.path.join(ROOT, "CMakeLists.txt"))
    listed = set(re.findall(r"(qml/[\w./-]+\.qml)", cmake_text))
    on_disk = set()
    for dirpath, dirnames, filenames in os.walk(os.path.join(ROOT, "qml")):
        dirnames[:] = [d for d in dirnames if d not in ("__pycache__",)]
        for fn in filenames:
            if fn.endswith(".qml"):
                rel = os.path.relpath(os.path.join(dirpath, fn), ROOT).replace("\\", "/")
                on_disk.add(rel)
    missing = sorted(on_disk - listed)
    for rel in missing:
        bad("C10-6", "%s 没有登记进 CMakeLists 的 qml 资源清单（运行期会报 is not a type）" % rel)

    if red:
        print("C10 红（%d 条）：" % len(red))
        for r in red:
            print("  - %s" % r)
        return 1
    cmds = sum(1 for r in by_id.values() if r["kind"] == "command")
    print("C10 绿：%d 条声明（command %d / internal %d，高频 %d 条），唯一源 + 实现者 + 无野 id + 表合法 + 面板同源 + 状态同源 + 资源清单全"
          % (len(ids), cmds, len(ids) - cmds, len(ranks)))
    return 0


if __name__ == "__main__":
    sys.exit(main())