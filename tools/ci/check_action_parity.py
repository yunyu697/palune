#!/usr/bin/env python3
"""三主题「动作 -> 位置」一致性门禁（体验走查 EX-09 / EX-10）。

规则：
- 唯一来源是 qml/shell/action_map.json。
- 每个 theme 的布局文件（qml/layouts/Layout*/Layout*.qml）都必须出现 action_map 里的
  每一条 actionId（用 `actionId: "xxx"` 声明）；少一条即失败——这就是"某主题悄悄少一个入口"。
- 布局里出现 actionId: "xxx" 但 action_map 里没有的，也失败（先登记再实现，避免各主题私加）。
- 只在布局文件里查：面板、菜单不属于三主题对照范围。
- 4.6.0（T-53）起加一条**顺序**判据：transport 区在三主题里的出现顺序必须等于
  action_map.transport 的数组顺序。理由不是洁癖——播放→前后 10 秒→上一集→下一集→
  跳片头是一条动线，某皮肤把它排成「播放→下一集→后退」时，用户的肌肉记忆每换一次
  皮肤就要重建一次；此前只查「有没有」，这类错位全绿。

说明：同一动作在不同主题的**位置**可以不同（A/C 在控制条右端、B 在顶栏与检查器页签），
门禁管的是"有没有"与"transport 相对顺序"，位置差异由 action_map.json 的 _zones 说明约束。

违规即退出码 1，供 CI 直接判红。
"""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MAP_PATH = ROOT / "qml" / "shell" / "action_map.json"
CAPS = ROOT / "specs" / "capabilities.tsv"
LAYOUTS = sorted((ROOT / "qml" / "layouts").glob("Layout*/Layout*.qml"))

ACTION_RE = re.compile(r'actionId:\s*"([^"]+)"')


def declared_commands() -> set[str]:
    """已声明的可派发动作 = 声明源里 kind=command 的 id。

    4.5.0 起动作表是 specs/capabilities.tsv 生成的，本门禁此前直接从
    ActionRegistry.cpp 正则抓 id；表改成 include 之后那样抓只会抓到空集，
    于是「映射表里全是未注册动作」的假红。判据跟着唯一源走。
    """
    if not CAPS.is_file():
        return set()
    ids: set[str] = set()
    header: list[str] | None = None
    for raw in CAPS.read_text(encoding="utf-8").splitlines():
        if not raw.strip() or raw.lstrip().startswith("#"):
            continue
        cells = raw.split("\t")
        if header is None:
            header = cells
            continue
        rec = dict(zip(header, cells))
        if rec.get("kind") == "command":
            ids.add(rec.get("id", ""))
    return ids


def main() -> int:
    if not MAP_PATH.is_file():
        print(f"缺少动作映射表：{MAP_PATH.relative_to(ROOT)}")
        return 1
    if not LAYOUTS:
        print("没找到 qml/layouts/Layout*/Layout*.qml")
        return 1

    data = json.loads(MAP_PATH.read_text(encoding="utf-8"))
    transport: list[str] = list(data.get("transport", []))
    required: list[str] = transport + list(data.get("session", []))
    optional: list[str] = list(data.get("optional", []))
    canonical: list[str] = required + optional
    if not required:
        print("action_map.json 里 transport / session 都是空的")
        return 1

    failures: list[str] = []
    # 映射表里的 id 必须真的在声明源里登记过，否则布局写了一个不存在的动作，
    # 点击只会静默失败——这类错别字靠肉眼看不出来。
    registered = declared_commands()
    if not registered:
        failures.append("specs/capabilities.tsv 里没有读到任何 command（声明源缺失或列名变了）")
    unknown = [a for a in canonical if a not in registered]
    if unknown:
        failures.append(f"action_map.json 里有未声明动作：{', '.join(unknown)}")

    for path in LAYOUTS:
        text = path.read_text(encoding="utf-8")
        found_list = ACTION_RE.findall(text)
        found = set(found_list)
        missing = [a for a in required if a not in found]
        extra = sorted(a for a in found if a not in canonical)
        rel = path.relative_to(ROOT).as_posix()
        if missing:
            failures.append(f"{rel} 缺少 {len(missing)} 项：{', '.join(missing)}")
        if extra:
            failures.append(f"{rel} 多出未登记的动作：{', '.join(extra)}")
        # 顺序判据：只看 transport 区，按源文件出现顺序比。
        order = [a for a in found_list if a in transport]
        seen: list[str] = []
        for name in order:
            if name not in seen:
                seen.append(name)
        if not missing and seen != transport:
            failures.append(
                f"{rel} 的 transport 顺序与 action_map 不符："
                f"实际 {' → '.join(seen)}；应为 {' → '.join(transport)}"
            )
        print(f"{rel}: {len(found)} 个动作项，缺 {len(missing)}，未登记 {len(extra)}，"
              f"transport 顺序 {'一致' if seen == transport else '不一致'}")

    if failures:
        print("\n三主题动作不一致：")
        for line in failures:
            print("  " + line)
        print("改法：先改 qml/shell/action_map.json，再补到对应布局；不要只在一两个主题上加减。")
        return 1

    print(f"三主题动作一致性通过：{len(LAYOUTS)} 个布局，各 {len(required)} 项必备 + {len(optional)} 项可选")
    return 0


if __name__ == "__main__":
    sys.exit(main())