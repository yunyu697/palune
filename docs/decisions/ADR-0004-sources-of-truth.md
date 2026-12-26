# ADR-0004 真源规则：文案、证据、交接物

- 状态：已采纳（4.4.0）
- 上下文：出现过"名义单源但脚本跑不动"、"截图证据进仓库把仓库撑到 151 MB"、"每版追加交接章节把单份文档写到 321 KB"。

## 决定

1. 文案唯一真源是 `i18n/palune_en_US.ts`（手工维护）；`.qm` 是入库产物，靠 `.qm.stamp` 守同步（`.ts` 哈希按**行尾归一成 LF** 后取，否则本机与 CI 两个值）。声称的单源若跑不动，就当它不存在，删掉并写清真源。
2. 证据图不进仓库：仓库只留结论，图存 `D:\palune-qa\archive\palune-evidence\`（`.gitignore` 写 `docs/evidence/*` + `!README.md`，写成整目录会让例外失效）。
3. 交接物不落长期文档：需要交接就现场生成 `git log`、`release-notes/<版本>.md`、`TODO.md` 计数三样。
4. 每份文档只回答一个问题，超预算由 `check_docs.py` 拦下。

## 影响

- 新增用户可见文案必须在同一次提交补 `.ts` 并重编 `.qm`，否则 CI 的 i18n 门禁红，并连带 skipped 后续静态检查。

## 依据

HANDOFF（已移出仓库，索引见 `docs/HISTORY.md`）中 i18n 真源与新增文案约束的记录、`docs/evidence/README.md`。