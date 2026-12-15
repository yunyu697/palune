#!/usr/bin/env python3
"""三主题「动作 -> 位置」一致性门禁（体验走查 EX-09 / EX-10）。

规则：
- 唯一来源是 qml/shell/action_map.json。
- 每个 theme 的布局文件（qml/layouts/Layout*/Layout*.qml）都必须出现 action_map 里的
  每一条 actionId（用 `actionId: "xxx"` 声明）；少一条即失败——这就是"某主题悄悄少一个入口"。
- 布局里出现 actionId: "xxx" 但 action_map 里没有的，也失败（先登记再实现，避免各主题私加）。
- 只在布局文件里查：面板、菜单不属于三主题对照范围。

说明：同一动作在不同主题的**位置**可以不同（A/C 在控制条右端、B 在顶栏与检查器页签），
门禁管的是"有没有"，位置差异由 action_map.json 的 _zones 说明约束。

违规即退出码 1，供 CI 直接判红。
"""

from __future__ import annotations

import json
import re
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
MAP_PATH = ROOT / "qml" / "shell" / "action_map.json"
LAYOUTS = sorted((ROOT / "qml" / "layouts").glob("Layout*/Layout*.qml"))

ACTION_RE = re.compile(r'actionId:\s*"([^"]+)"')
REGISTRY = ROOT / "src" / "ui" / "ActionRegistry.cpp"
REGISTRY_ID_RE = re.compile(r'\{\s*QStringLiteral\("(\w+)"\)')


def main() -> int:
    if not MAP_PATH.is_file():
        print(f"缺少动作映射表：{MAP_PATH.relative_to(ROOT)}")
        return 1
    if not LAYOUTS:
        print("没找到 qml/layouts/Layout*/Layout*.qml")
        return 1

    data = json.loads(MAP_PATH.read_text(encoding="utf-8"))
    required: list[str] = list(data.get("transport", [])) + list(data.get("session", []))
    optional: list[str] = list(data.get("optional", []))
    canonical: list[str] = required + optional
    if not required:
        print("action_map.json 里 transport / session 都是空的")
        return 1

    failures: list[str] = []
    # 映射表里的 id 必须真的在动作注册表里登记过，否则布局写了一个不存在的动作，
    # 点击只会静默失败——这类错别字靠肉眼看不出来。
    if REGISTRY.is_file():
        registered = set(REGISTRY_ID_RE.findall(REGISTRY.read_text(encoding="utf-8")))
        unknown = [a for a in canonical if a not in registered]
        if unknown:
            failures.append(f"action_map.json 里有未注册动作：{', '.join(unknown)}")

    for path in LAYOUTS:
        text = path.read_text(encoding="utf-8")
        found = set(ACTION_RE.findall(text))
        missing = [a for a in required if a not in found]
        extra = sorted(a for a in found if a not in canonical)
        rel = path.relative_to(ROOT).as_posix()
        if missing:
            failures.append(f"{rel} 缺少 {len(missing)} 项：{', '.join(missing)}")
        if extra:
            failures.append(f"{rel} 多出未登记的动作：{', '.join(extra)}")
        print(f"{rel}: {len(found)} 个动作项，缺 {len(missing)}，未登记 {len(extra)}")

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