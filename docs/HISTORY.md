# 历史存档索引（HISTORY）

> 仓库只留「现在还要按它做事」的文档。历史文档不留在 `docs/` 下占位，也不再维护——它们的结论已经进了现行文档、`git log`、`release-notes/` 或台账。
> 本文件是唯一的历史入口：要原文按下面的命令取回，不要新建第二份存档。

## 1. 取回方式

```powershell
git show 3b78640:docs/archive/<文件名>              # 直接看原文
git show 3b78640:docs/archive/<文件名> > out.md     # 落盘
```

- 锚点提交：`3b78640`（2026-12-26，T-44 收口，最后一份完整存档）。
- 本机副本：`D:\palune-qa\archive\palune-docs\`（10 份 / 830,937 B，与提交内字节一致）。

## 2. 索引

| 原文件 | 字节 | 当年用途 | 现在看哪里 |
| --- | ---: | --- | --- |
| `HANDOFF.md` | 328,272 | 跨会话交接：状态、待办、逐版落地小节（约 90 节） | `git log`、`docs/release-notes/<版本>.md`、`TODO.md` |
| `RELEASES-ledger-2026-12-26.md` | 175,993 | 47 条版本的完整发行记录（凭据、流水线、迁移、逐版正文） | `docs/RELEASES.md` 索引 + `docs/release-notes/`（86 份）+ `CHANGELOG.md` |
| `ARCHITECTURE-design-phase.md` | 67,017 | 评估期技术方案对照（四种嵌入途径、UI 框架选型、平台矩阵、逐项否决） | `docs/decisions/ADR-0001-tech-baseline.md` |
| `audit-ledger.md` | 62,294 | 逐轮界面审计流水（缺陷、处置、复查结论） | `git log`、`TODO.md` 已完成表、`project-pitfalls` 台账 |
| `STATE.md` | 52,183 | 里程碑收口记录（alpha → 4.x 每轮做了什么） | `CHANGELOG.md`、`docs/RELEASES.md` |
| `DESIGN-SYSTEM-normalization-log.md` | 39,538 | 2026-12 全站归一化的逐项偏差与处置 | 门禁即判据：`tools/ci/check_design_tokens.py`（D14/D17）、`tools/ci/check_qml.ps1` |
| `SETTINGS-GAP.md` | 27,869 | 设置页与内核能力的差距盘点 | `TODO.md` 功能线 T-27～T-37 |
| `FEATURE-GAP.md` | 27,372 | 功能差距盘点（播放/字幕/音频/画面/媒体库/交互/快捷键/网络） | `TODO.md` 功能线；方向否决见挂账 T-25/T-26 |
| `GAP-AUDIT.md` | 26,698 | M0–M3 审计总表、补丁子项对应、追责 | `project-pitfalls` 台账；结论已并入 `TODO.md` 已完成 |
| `MAINPATH-1.0.md` | 23,701 | 1.0 主链路计划（本地播放器必做、媒体库可选、一套皮肤） | `docs/PRODUCT.md` 三条任务与不做清单 |

## 3. 为什么删

1. **两处真值比没有真值更糟**：每一份都能在 `git log` / `release-notes/` / `CHANGELOG` / 台账 / `TODO.md` 里找到同源内容，留着就要同步两份，不同步就互相打脸。
2. **交接文件长成 321 KB 是制度造成的**：旧 runbook 要求每个版本「再回填 HANDOFF 一节」，于是文档随发版次数单调膨胀。现在的规则是交接物**现场生成**（`git log` + `release-notes/<版本>.md` + `TODO.md` 计数三样），不再有需要长期维护的交接文档。
3. **历史事实没有丢**：改写历史才叫丢；这里只是把原文移出工作区，锚点提交与本机副本都在。

## 4. 以后有历史要留怎么办

- 不要新建「某某-GAP」「某某-LEDGER」「HANDOFF」这类长期文档：`tools/ci/check_docs.py` 的 D2 会判红（`docs/` 顶层只允许 PRODUCT / STRUCTURE-CATALOG / ARCHITECTURE / DESIGN-SYSTEM / INTERACTION / runbook / RELEASES / HISTORY）。
- 一次性的过程记录写进对应版本 `docs/release-notes/<版本>.md`，或写进 `CHANGELOG.md` 的一行。
- 真需要长期留证且会被反复查的结论，进现行文档的一节或 `docs/decisions/ADR-*.md`，并在本表补一行「原文件 / 用途 / 现在看哪里」。