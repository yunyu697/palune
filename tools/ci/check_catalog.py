#!/usr/bin/env python3
"""结构目录门禁（4.4.0 设计基线，T-42）。

判据来源：`docs/STRUCTURE-CATALOG.md`。壳层（顶栏 / 控制条 / 让位 / 形状）此前没有唯一实现点，
三套布局各写一份几何，所以同一个 bug 必须在三处各改一遍，漏一处就是下一批的"新 bug"。
本门禁不判"好不好看"，只判**有没有第二份实现**。

C1 壳层几何就地算式：`qml/layouts/**` 与 `Main.qml` 里不许再出现条宽 / 让位的就地算式
   （应读 LayoutMetrics 的派生值）。
C2 让位 token 族：定义体引用队列列宽 / 让位带的标识符只允许一个族，出现新族即视为分叉。
C3 裸按钮：`Rectangle` + `MouseArea` 自造按钮（应用 IconButton / PillButton / LinkButton）。
C4 配色写死字面值：`palette.*` 赋 `Qt.*` / `#rrggbb`（应赋 tokens.*）。
C5 目录漂移：`qml/components/*.qml` 未登记进目录，或目录里写的路径不存在。
C6 文件级覆盖：`qml/**` 下每个 .qml / .js 都必须在目录 §8 文件表登记。
C7 形状落笔点：窗口形状（Region 构造）只允许出现在 `src/window/SurfaceShape.h`。
C8 引用数二值：目录 §7 写「0 引用」的组件必须真没人用，写「>0」的必须真有人用。
   （2026-12-26：`AdjustOsd` / `StackBar` 曾被记成 0 引用并据此判定"删掉或用起来"，
   实际两者都在用——错因是只数了组件目录内部引用、没跨目录查调用点。）

用法：
    python tools/ci/check_catalog.py            # 违规即退出码 1
    python tools/ci/check_catalog.py --report   # 只列清单，退出码 0（搬迁期用）
"""

from __future__ import annotations

import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
QML = ROOT / "qml"
CATALOG = ROOT / "docs" / "STRUCTURE-CATALOG.md"

failures: list[str] = []
notes: list[str] = []

# C1：壳层几何算式出现的位置（这些量应只在 LayoutMetrics 里算一次）
GEOM_TOKENS = ("barWidth", "barRightReserve", "dockReserve", "dockInsetRight", "chromeReserve")
GEOM_ALLOWED = {  # 唯一真值处（建好后只留这里）
    "qml/components/LayoutMetrics.qml",
}

# C2：允许的让位 token 族
ALLOWED_YIELD_FAMILY = {"dockReserve", "dockInsetRight", "dockBand", "dockColumnWidth"}
# 状态谓词不是几何，不参与"token 分叉"判定
ALLOWED_STATE = {"dockSqueezing", "queueMode", "squeezePanel", "dockOpen", "compact"}

# C7：窗口形状的唯一落笔点（Region 构造只许在这里）
SHAPE_API = ("CreateRoundRectRgn", "SetWindowRgn", "CombineRgn", "CreateRectRgn")
SHAPE_ALLOWED = {"src/window/SurfaceShape.h"}


def rel(p: Path) -> str:
    try:
        return str(p.relative_to(ROOT)).replace("\\", "/")
    except ValueError:
        return str(p)


def qml_files() -> list[Path]:
    return sorted(QML.rglob("*.qml"))


def check_c1() -> None:
    """只判「定义了一个几何量并就地算它」，不判「读取派生值」。

    两种情况都合规：
      - 定义体委托给共享函数（`Dock.*` / `Metrics.*`，可能跨 2–3 行）；
      - 别的量引用已定义的派生值（如 `freeWidth: barWidth - spaceXXL * 2` 是扣内边距的容量账，
        不是重算条宽）。
    """
    hits: list[str] = []
    for p in qml_files():
        r = rel(p)
        if r in GEOM_ALLOWED:
            continue
        lines = p.read_text(encoding="utf-8").splitlines()
        for i, line in enumerate(lines):
            if line.strip().startswith("//"):
                continue
            for tok in GEOM_TOKENS:
                defines = re.match(
                    rf"\s*(?:readonly\s+)?property\s+\w+\s+{tok}\s*:", line
                ) or re.match(rf"\s*{tok}\s*:", line)
                if not defines:
                    continue
                body = "\n".join(lines[i: i + 3])
                if "Dock." in body or "Metrics." in body:
                    break
                hits.append(f"{r}:{i + 1}  {line.strip()[:110]}")
                break
    if hits:
        failures.append(
            f"C1 壳层几何就地算式 {len(hits)} 处（应读 LayoutMetrics 派生值）：\n    "
            + "\n    ".join(hits)
        )


YIELD_SOURCE = re.compile(r"(dockColumnWidth|Dock\.chromeReserve|dockInsetRight|dockReserve)")


def check_c2() -> None:
    """只判「语义属于让位」的标识符：其定义表达式引用了队列列宽 / 让位带。

    按名字猜（Reserve/Inset）会把 OSD、toast、选中标记的内距全部误判成让位族，
    第一版就是这个错——所以这里改成按定义体判语义。
    """
    suspects: dict[str, set[str]] = {}
    for p in qml_files():
        lines = p.read_text(encoding="utf-8").splitlines()
        for i, line in enumerate(lines):
            m = re.match(r"\s*(?:readonly\s+)?property\s+\w+\s+([A-Za-z_]\w*)\s*:", line)
            if not m:
                continue
            name = m.group(1)
            if name in ALLOWED_YIELD_FAMILY or name in ALLOWED_STATE:
                continue
            # 取该属性定义到下一行结束（简单括号配平：最多看 3 行）
            body = "\n".join(lines[i: i + 4])
            if "Dock." in body or "Metrics." in body:  # 委托 = 合规
                continue
            if YIELD_SOURCE.search(body):
                suspects.setdefault(name, set()).add(rel(p))
    if suspects:
        detail = "\n    ".join(
            f"{k}  ({', '.join(sorted(v))})" for k, v in sorted(suspects.items())
        )
        failures.append(f"C2 让位 token 分叉：除允许族外还有 {len(suspects)} 个\n    {detail}")


BUTTONISH = ("IconButton", "PillButton", "LinkButton", "WindowButtons")


def check_c3() -> None:
    """裸按钮只判「组件目录之外」的文件：组件自己内部用 Rectangle+MouseArea 是本分。"""
    hits: list[str] = []
    for p in qml_files():
        if rel(p).startswith("qml/components/"):
            continue
        text = p.read_text(encoding="utf-8")
        if "MouseArea" not in text or "Rectangle" not in text:
            continue
        if any(b in text for b in BUTTONISH):
            continue
        hits.append(f"{rel(p)}  （{text.count('MouseArea')} 个 MouseArea，无按钮组件）")
    if hits:
        notes.append(
            f"C3 疑似裸按钮 {len(hits)} 个文件（待核，不是全部都要改）：\n    " + "\n    ".join(hits)
        )


def check_c4() -> None:
    """palette 覆写本身是必需的（原生控件跟随主题），违规的是「赋字面色值」。"""
    hits: list[str] = []
    for p in qml_files():
        for i, line in enumerate(p.read_text(encoding="utf-8").splitlines(), 1):
            if "palette." not in line or line.strip().startswith("//"):
                continue
            if re.search(r"palette\.\w+\s*:\s*(Qt\.|#[0-9a-fA-F]{3,8}|\"#)", line):
                hits.append(f"{rel(p)}:{i}  {line.strip()[:100]}")
    if hits:
        failures.append(f"C4 配色写死字面值 {len(hits)} 处（应赋 tokens.*）：\n    " + "\n    ".join(hits))


def check_c5() -> None:
    text = CATALOG.read_text(encoding="utf-8") if CATALOG.exists() else ""
    if not text:
        failures.append("C5 缺 docs/STRUCTURE-CATALOG.md")
        return
    unregistered = [
        rel(p) for p in sorted((QML / "components").glob("*.qml")) if p.name not in text
    ]
    if unregistered:
        failures.append(
            f"C5 组件未登记进目录 {len(unregistered)} 个：\n    " + "\n    ".join(unregistered)
        )
    missing = [
        m.group(1)
        for m in re.finditer(r"`(qml/[\w/\-]+\.qml)`", text)
        if not (ROOT / m.group(1)).exists()
    ]
    if missing:
        failures.append(f"C5 目录里写的文件不存在 {len(missing)} 个：\n    " + "\n    ".join(missing))


def check_c6() -> None:
    """文件级覆盖：`qml/**` 下每个 .qml / .js 必须在 §8 文件表出现一次。

    C5 只守 `qml/components/*.qml` 的文件名，管不到 layouts / 顶层 / shell / tokens，
    也管不到 .js —— 于是"新开一个只在这里才有的结构"不会被任何判据拦住。T-41 的
    出口判据是"全部文件归位"，所以这里按全量文件判：缺一个就红。
    """
    text = CATALOG.read_text(encoding="utf-8") if CATALOG.exists() else ""
    if not text:
        failures.append("C6 缺 docs/STRUCTURE-CATALOG.md")
        return
    files = sorted(p for p in QML.rglob("*") if p.suffix in (".qml", ".js"))
    unregistered = [rel(p) for p in files if rel(p) not in text]
    if unregistered:
        failures.append(
            f"C6 未登记进目录的文件 {len(unregistered)} / {len(files)} 个"
            f"（先在 §8 文件表加一行，再写代码）：\n    " + "\n    ".join(unregistered)
        )


def check_c7() -> None:
    """窗口形状只有一个落笔点：`src/window/SurfaceShape.h`。

    形状可来自两套机制（DWM 圆角、原生 Region）。两套掩码同时生效时半径不同，
    四角内侧会留一条 1px 缝——浅色桌面上就是那圈白边；而"哪个窗口用哪套、半径取几"
    若由各窗口自己判断，开合侧栏 / 切皮肤 / 换 DPI 就必然漂移（窗角跳一下、
    一边圆一边直）。收敛后语句只判调用点：除 SurfaceShape.h 外出现即红。
    """
    src = ROOT / "src"
    offenders: list[str] = []
    for p in sorted(src.rglob("*")):
        if p.suffix not in (".cpp", ".h"):
            continue
        r = rel(p)
        if r in SHAPE_ALLOWED:
            continue
        for i, line in enumerate(p.read_text(encoding="utf-8", errors="ignore").splitlines(), 1):
            s = line.strip()
            if s.startswith("//") or s.startswith("*") or s.startswith("/*"):
                continue
            if any(api in line for api in SHAPE_API):
                offenders.append(f"{r}:{i}  {s}")
    if offenders:
        failures.append(
            "C7 窗口形状出现第二个落笔点（应改 surface::applySurfaceShape）：\n    "
            + "\n    ".join(offenders)
        )


def _section7_rows() -> list[tuple[str, int]]:
    """目录 §7 组件表里的 (组件名, 声明的引用数)。"""
    if not CATALOG.exists():
        return []
    text = CATALOG.read_text(encoding="utf-8")
    block = re.search(r"^## 7\.(.*?)(?=^## 8\.)", text, re.S | re.M)
    if not block:
        return []
    row = re.compile(r"^\|\s*`([A-Za-z]+)\.qml`\s*\|[^|]*\|\s*(\d+)\s*\|", re.M)
    return [(m.group(1), int(m.group(2))) for m in row.finditer(block.group(1))]


def _instantiations(comp: str) -> int:
    """组件在 `qml/` 下被实例化的次数（不含自身定义文件）。

    只数 `组件名 {` —— QML 里实例化就长这样；`组件名.附属性` 不是实例化。
    注意必须扫**全目录**：只数 `qml/components/` 内部会漏掉 Main.qml、
    SettingsPanel.qml、layouts 这些真正的调用方。
    """
    pattern = re.compile(r"\b" + re.escape(comp) + r"\s*\{")
    total = 0
    for p in sorted(QML.rglob("*")):
        if p.suffix not in (".qml", ".js"):
            continue
        if rel(p) == f"qml/components/{comp}.qml":
            continue
        total += len(pattern.findall(p.read_text(encoding="utf-8", errors="ignore")))
    return total


def check_c8() -> None:
    """引用数二值一致性：目录说「没人用」的必须真没人用，说「有人用」的必须真有人用。

    2026-12-26 的事故：`AdjustOsd` 与 `StackBar` 在目录里被记成「0 引用」，
    并据此写进「删掉或用起来」的结论——实际 `AdjustOsd` 是主界面 OSD 层
    （`Main.qml:1002`）、`StackBar` 是设置页存储占用条（`SettingsPanel.qml:4805`）。
    判据错了，结论就整个错，而这条错结论还挂在目录末尾当"待收口"。

    只判二值、不判精确数字：精确比对会让"多加一个按钮"也判红，维护成本
    高到只能靠人工乱填，反而把这表废掉。漂移只提示条数，不判红。
    """
    rows = _section7_rows()
    if not rows:
        failures.append("C8 读不到目录 §7 组件表（表头应为：组件文件 / 用途 / 引用数 / 处置）")
        return
    wrong: list[str] = []
    drift = 0
    for comp, declared in rows:
        actual = _instantiations(comp)
        if (declared == 0) != (actual == 0):
            wrong.append(f"{comp}.qml 目录写 {declared} 引用，实测实例化 {actual}")
        elif declared != actual:
            drift += 1
    if wrong:
        failures.append(
            "C8 引用数二值判错（0 与非 0 反了，结论会跟着错）：\n    " + "\n    ".join(wrong)
        )
    if drift:
        notes.append(f"C8 提示：{drift} / {len(rows)} 项的引用数有小幅漂移（不判红，改结构时顺手校准）")


def main() -> int:
    report_only = "--report" in sys.argv
    for fn in (check_c1, check_c2, check_c3, check_c4, check_c5, check_c6, check_c7, check_c8):
        fn()

    if notes:
        print("== 提示 ==")
        for n in notes:
            print(n)
    if failures:
        print("== 违规 ==")
        for f in failures:
            print(f)
        print(f"\n共 {len(failures)} 类违规。")
        return 0 if report_only else 1
    print("check_catalog: 全部通过")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())