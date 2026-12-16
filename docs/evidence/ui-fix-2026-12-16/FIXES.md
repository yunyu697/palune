# 界面修复批次 1 证据（2026-12-16）

对应台账：`docs/audit-ledger.md` → 修复批次 1。自检报告：`docs/evidence/ui-audit-2026-12-16/report.md`。
（`summary.md` / `results.json` 是走查脚本自写的原始记录，本文件是人工说明。）

采集方式与自检一致：`tools/qa/run_experience_audit.ps1`，隔离配置 `qa\cfg-audit`，1440×900 的 qml 侧截图。
本目录是**改后**截图；改前对照见 `docs/evidence/ui-audit-2026-12-16/` 同名文件。

| 场景 | 文件 | 用来看什么 |
|---|---|---|
| A5 设置·字幕页 | `A5-设置字幕页.png` | UI-04：hint 行右侧「参数」触发器、配置键默认不出现；BT.2390 键名已移出默认面；曲线与坐标说明不再重叠 |
| B1 设置·媒体库（无服务器） | `B1-媒体库设置页.png` | UI-07：新建态下「新建服务器」按钮不出现；UI-10：解释长文压成一行、索引文件不再占位；UI-13：底部按钮完整可见 |
| C1 设置·媒体库（服务器列表） | `C1-服务器列表.png` | UI-05：角标「连接失败」+ 原因行不重复状态词；UI-07：有已保存服务器时「新建服务器」出现 |
| D1 播放队列 | `D1-播放队列.png` | UI-06：「清空队列」与「清空最近」作用域分清 |

未截到的状态（残余风险）：点开「参数」后的展开态、点「新建服务器」后的按钮消失路径 —— 走查脚本按场景抓图，不含交互后状态。

## 门禁与测试

- `python tools/ci/check_layers.py`：通过
- `python tools/ci/check_brand_terms.py`：0 命中
- `python tools/ci/check_hardcoded_text.py`：0 命中
- `python tools/ci/check_i18n.py`：0 缺失 / 0 未完成
- `python tools/ci/check_design_tokens.py`：OK
- `python tools/ci/check_action_parity.py`：3 布局各 11 项必备 + 2 项可选
- `ctest -C Release`：15/15 通过

## i18n 顺带修复

`tools/qa/gen_i18n.py` 的 `TRANSLATIONS` 此前落后于 `.ts`（媒体库空态、库面板、队列、服务器区共 23 条只有 `.ts` 里有、表里没有），导致生成器跑不通、只能手改 `.ts`。本轮把 23 条补齐并入表，`.ts` 恢复由生成器单源产出（579 条），`lrelease` 0 unfinished，`docs/SETTINGS-GAP.md` 的「英文翻译覆盖 PARTIAL」随之关闭。