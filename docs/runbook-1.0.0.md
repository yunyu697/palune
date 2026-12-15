# Palune 1.0.0 正式版发布操作单（计划 2026-12-22）

> 一页纸执行单：照抄命令即可。前置结论——**1.0.0 只做缺陷修复，不加功能**；生产签名按产品决策不做。
> 当前基线：`1.0.0-RC5`（tag → `749769d`），17 条体验走查清单已清零。

## 0. 冻结期（2026-12-16 ~ 12-21）

- 只收"装完就能看出不对"的缺陷，一条缺陷一个 commit，不攒批次。
- 不动布局骨架、不改交互定稿、不加功能。
- 每天的 main 必须 CI 全绿；红的先修红，不带着红往 12-22 推。

## 1. 发布前一天的检查（T-1）

```powershell
Set-Location "D:\Users\Tyler Zhang\Documents\Trae-CN\temp_20261106_08\palune"
$git = 'C:\Program Files\Git\cmd\git.exe'
$cmake = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ctest = 'C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe'

& $git status --short           # 必须干净
& $git log --oneline -5         # 确认没有半成品提交
python tools\version\check_version.py
foreach ($s in 'check_layers','check_brand_terms','check_hardcoded_text','check_i18n','check_design_tokens','check_action_parity') { python "tools\ci\$s.py" }
& $cmake --build build --config Release
& $ctest --test-dir build -C Release
```

全部为 0 / 全绿才继续。

## 2. 改版本号（T-1 或 T 日早上）

1. `VERSION` → `1.0.0`（**不带任何后缀**；`check_version.py` 只认 `1.0.0` 为正式版）。
2. `CHANGELOG.md`：把 `[1.0.0-RC5]` 之后的内容整理成 `## [1.0.0] — 2026-12-22`，并在首行把"1.0.0 正式版尚未发布"改成"已发布"。
3. `README.md`：版本行改成 `1.0.0`；新增"1.0.0 当前发布状态"块，RC5 块降为历史。
4. `docs/release-notes/1.0.0.md`：从 RC5 说明改写，去掉"预发布"字样。
5. 重跑 `python tools\version\check_version.py`，必须是 `[OK] 版本号合规：1.0.0`。

## 3. 打 tag 前先清掉遗留 tag

本机存在两个 2026-11-08 的遗留 tag，指向旧提交（`1.0.0` → `187bd8f`、`1.0.0-RC` → `bb90158`），**不删就会在 `git push --tags` 时把旧指向推上去，正式版 tag 被顶掉**：

```powershell
& $git tag --list '1.0.0*'
& $git tag -d 1.0.0        # 若仍存在
& $git tag -d 1.0.0-RC     # 若仍存在（裸后缀本来就不合规）
& $git ls-remote --tags origin 'refs/tags/1.0.0'   # 远端应无输出
```

## 4. 打 tag 并推送

```powershell
& $git add VERSION README.md CHANGELOG.md docs
& $git commit -q -m "chore(release): 1.0.0"
& $git push origin main
& $git tag -a 1.0.0 -m "Palune 1.0.0"
& $git push origin 1.0.0
```

推完立刻看 run：`gh run list --limit 2`。**tag 一旦推上去就不再重指**——见 §7 回退。

## 5. 盯 run（约 40 ~ 60 分钟）

```powershell
gh run rerun <run-id>          # 只在 job 被 cancelled / 外部抖动时重跑同一 run
gh run view <run-id> --json jobs | ConvertFrom-Json | % { $_.jobs | % { "{0} {1}/{2}" -f $_.name,$_.status,$_.conclusion } }
```

- macOS job 15 分钟没分到机器（`cancelled` + `runner_name` 空）→ 直接 `gh run rerun <run-id>`，**不要动 tag**。
- Qt 下载失败（`jurplel/install-qt-action` outcome=failure）→ 同上，重跑即可。

## 6. 发布后核对（一条都不能省）

```powershell
gh release view 1.0.0 --json isPrerelease,isDraft,assets | ConvertFrom-Json
gh api repos/yunyu697/palune/releases/latest | ConvertFrom-Json | % { $_.tag_name }
```

| 检查项 | 期望 |
|---|---|
| `isPrerelease` | **false**（正式版） |
| `isDraft` | false |
| 资产数 | 13（6 安装包 + 7 附带） |
| `latest.json` 的 `payload.version` | `1.0.0` |
| `SHA256SUMS` vs GitHub `digest` | 6/6 一致 |
| `releases/latest` | **200**，指向 `1.0.0`（RC 期间一直是 404，正式版必须接管） |
| 更新通道 | 客户端「检查更新」能从 RC5 升到 1.0.0（在真机点一次，别只看接口） |

核对完补文档：`docs/RELEASES.md` 新增 `### 11.6 1.0.0（2026-12-22）`、`docs/HANDOFF.md` 的 §1/§3 换成正式版口径。

## 7. 回退

| 情形 | 动作 |
|---|---|
| job 被 cancelled / 外部抖动，Release 未创建 | `gh run rerun <run-id>`，tag 不动 |
| Release 已创建但清单 version 或资产错了 | 记下 tag 指向，`gh release delete 1.0.0`（保留 tag）→ 重跑同一 run |
| 发出去后才发现有缺陷 | **走 `1.0.1` 补丁版**，不重指 `1.0.0`。重指 tag 会让已装用户的更新源指向不一致的产物 |

## 8. 发完别忘

- 更新通道已切到正式版，**这一步收不回**：发之前先在真机把 RC5 → 1.0.0 的升级路径点一遍。
- 台账补一条（`project-pitfalls`），若有新的坑；没有就不写。
- 打完版把 `docs/HANDOFF.md` 的"1.0.0 正式版目标日期"改成实际发布日期。