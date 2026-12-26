# Palune 1.0.0 正式版发布操作单（已于 2026-12-17 执行完毕）

> 一页纸执行单：照抄命令即可。前置结论——**1.0.0 只做缺陷修复，不加功能**；生产签名按产品决策不做。
> 已执行：2026-12-17，基线 `1.0.0-RC12`（tag → `1.0.0-RC12`），17 条体验走查清单清零，主链路 A 除 A5 全部落地。本单保留为后续 `1.0.x` 补丁版的参照。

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

出包后必跑 `tools\release\verify_windows_install.ps1`，判决以 `verdict = PASS` 为准。脚本按主题各起一次窗（`cfg-theme-a` / `cfg-theme-b` 两份临时配置，谁也不依赖机器现状），两次都要过三关：**退出码 = 0、报告 verdict = PASS 且主题对得上、配置目录里没有 `crashes/crash-*.json`**。报告是在收尾之前写出的，进程在析构阶段崩掉时报告照样 PASS，所以退出码优先。**只看第一次等于没验 B**——1.1.1 时代 B 皮肤的关窗崩溃就是这么漏过去的（2026-12-19 出包才被发现，详见 HANDOFF §3.4v / 台账 DT-1037、DT-1038）。

macOS / Linux 是同一件事，用 `tools/release/verify_dual_theme.sh`：`bash tools/release/verify_dual_theme.sh <二进制> qa/runtime`。它已接进 CI 矩阵（macOS / Linux）与 Release 的两个打包作业（macOS 跑装出来的 `.app`，Linux 跑要发出去的 AppImage）。

## 2. 改版本号（T-1 或 T 日早上）

1. `VERSION` → `1.0.0`（**不带任何后缀**；`check_version.py` 只认 `1.0.0` 为正式版）。
2. `CHANGELOG.md`：把 `[1.0.0-RC10]` 之后的内容整理成 `## [1.0.0] — 2026-12-22`，并在首行把"1.0.0 正式版尚未发布"改成"已发布"。
3. `README.md`：版本行改成 `1.0.0`；新增"1.0.0 当前发布状态"块，RC5 块降为历史。
4. `docs/release-notes/1.0.0.md`：从 RC10 说明改写，去掉"预发布"字样。
5. 重跑 `python tools\version\check_version.py`，必须是 `[OK] 版本号合规：1.0.0`。

改完 `VERSION` **必须重新 configure 一次**，否则打的包还是旧版本号——`VERSION` 是 cmake configure 阶段读进构建的（`CMakeLists.txt` 第 6 行 `file(STRINGS ...)`），只跑 `--build` 不会刷新：

```powershell
& $cmake -S . -B build
& $cmake --build build --config Release
& ".\build\Release\Palune.exe" --version    # 必须打印 Palune 1.0.0
```

（2026-12-16 实测：改 `VERSION` 为 RC5 后只跑增量构建，`--version` 仍打印 RC4；重新 configure 才对。）

## 3. 打 tag 前确认没有裸 `1.0.0` 遗留 tag

2026-11-08 曾留下两个指向旧提交的 tag（`1.0.0` → `187bd8f`、`1.0.0-RC` → `bb90158`）。**2026-12-17 已实测清理完毕**（`git tag --list '1.0.0*'` 只剩 `1.0.0-RC1…RC10` 与 `alpha*`，远端 `ls-remote` 对裸 tag 无输出），但发版当天仍要再确认一次——有裸 tag 就会被 `git push --tags` 顶掉正式版：

```powershell
& $git tag --list '1.0.0'
& $git ls-remote --tags origin 'refs/tags/1.0.0'   # 远端应无输出
```

任一处有输出就 `git tag -d 1.0.0` / `git push origin :refs/tags/1.0.0` 清掉再往下走。

### 3.1 硬前置：main 最新提交的 CI 必须全绿

2026-12-18 的教训：本机 8 项门禁全绿、`ctest 22/22`，直接打了 tag，结果 CI 一上来 Windows 的 `qmllint` 与 Linux 的三个单测全红。**本机门禁跑的是 Qt 6.8.3，CI 跑的是 6.9.3，同一份 QML 两套结论**。所以打 tag 之前必须看远端结论，不看本地绿：

```powershell
gh run list --limit 3 --workflow CI --json headSha,status,conclusion,databaseId
gh run view <最新 main 的 run-id> --json jobs | ConvertFrom-Json |
  % { $_.jobs | % { "{0} => {1} {2}" -f $_.name,$_.status,$_.conclusion } }
```

三行（Windows / Linux / macOS）必须都是 `success`，任何一行不是就先把 `main` 修绿再打 tag。本地 `check_qml.ps1` 已经补了不依赖 Qt 版本的判据（`.item` 成员访问必须显式转换），但 `ctest` 的平台差异只有 CI 能证。

**版本已收敛（2026-12-19）**：本机装了 Qt 6.9.3（`C:\Qt\6.9.3\msvc2022_64`），`check_qml.ps1` 优先用它并在输出里打印版本——跑门禁时先看那行是不是 `qmllint 6.9.3 (…)`，不是就说明还落回了 6.8.3，结论不能当放行依据。本机构建树是 `build-693`（`cmake --build build-693 --config Release --parallel 4`、`ctest -C Release --test-dir build-693`），旧的 `build\` 是 6.8.3 历史树，别再拿它出结论。

## 4. 打 tag 并推送

```powershell
& $git add VERSION README.md CHANGELOG.md docs
& $git commit -q -m "chore(release): 1.0.0"
& $git push origin main
& $git tag -a 1.0.0 -m "Palune 1.0.0"
& $git push origin 1.0.0
```

推完立刻看 run：`gh run list --limit 2`。**tag 一旦推上去就不再重指**——见 §7 回退。

### 4.1 唯一例外：Release 因为代码缺陷整轮红、一个资产都没产出

2026-12-18 的 1.1.1 撞过一次：tag `1.1.1` 推上去后 Windows 的 `qmllint` 门禁与 Linux 的三个单测直接红，Release run 结束时 `releases/tag/1.1.1` 不存在、没有任何产物。这种情况按下面走（**只允许一次**）：

1. 在 `main` 上把缺陷修掉，推到 `origin/main`，等 `CI` 三平台全绿（`gh run view <id> --json jobs`，Windows / Linux / macOS 三行都是 success）。
2. 删远端 tag、按绿灯提交重打：`git push origin :refs/tags/1.1.1` → `git tag -d 1.1.1` → `git tag -a 1.1.1 -m "Palune 1.1.1" <绿灯提交>` → `git push origin 1.1.1`。
3. 重跑后照 §6 核对，并在 `docs/release-notes/<版本>.md` 的「发版事故」段记下「首轮红的原因、重指后的 tag 对象号」。

只要 Release 里已经出现任何一个资产（哪怕只是 `latest.json`），就**不再适用本例外**，改走 §7 的补丁版。

### 4.2 tag 生成后本机包要不要重打

tag 指向的提交与本机出包用的提交必须同一个。本机包若早于 tag，重打一次并更新交付里的内外双 sha256；行为没变的也要更新哈希，否则「哈希对不上 tag」会被后来的核对当成篡改。

### 4.3 换更新密钥（Ed25519）的正确顺序

客户端从 2026-12-19 起支持**同时信任多把公钥**（`UpdateCrypto::parsePublicKeys` 一行一把，任一钥验过即通过）。换钥必须三步走，**不能跳步**：

1. **先发双钥版**：把新公钥追加到 `resources/trust/update.pub`（新一行，旧钥保留），发一个正常补丁版。此时客户端同时信任新旧两把，旧钥签的清单照样能更新。
2. **隔一版再用新钥签**：清单与安装包都用新私钥签（`tools/release/` 里的签名步骤不变），因为覆盖面已经包含双钥版。
3. **最后删旧钥**：再发一版，`update.pub` 只留新钥。此时还停在单钥版的极老客户端会卡在失败上，所以第 1 步与第 3 步之间至少隔两个版本。

自查：`tst_update` 的 `anyKeyVerifiesRotatedSignature` 用真实 Ed25519 向量锁住「单钥失败 / 双钥通过」这两个结论；若哪天把多钥逻辑改回单钥，这条会直接红。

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
| 资产数 | 6 个安装包 + 附带（附带数量随证据文件增减：1.0.0 为 13，1.2.0 为 14） |
| `latest.json` 的 `payload.version` | `1.0.0` |
| `SHA256SUMS` vs GitHub `digest` | 6/6 一致 |
| `releases/latest` | **200**，指向 `1.0.0`（RC 期间一直是 404，正式版必须接管） |
| 更新通道 | `releases/latest` 返回的 `latest.json` 里 `payload.version=1.0.0`；没实机就用 §9 的 `--update-check` 跑一次 |

核对完补文档：`docs/RELEASES.md` 的版本索引加一行、`docs/release-notes/<版本>.md` 写本版事实（详细清单见 §8）。**不再回填交接文件**——交接物按 `docs/runbook.md` §「交接」现场生成。

## 7. 回退

| 情形 | 动作 |
|---|---|
| job 被 cancelled / 外部抖动，Release 未创建 | `gh run rerun <run-id>`，tag 不动 |
| Release 已创建但清单 version 或资产错了 | 记下 tag 指向，`gh release delete 1.0.0`（保留 tag）→ 重跑同一 run |
| 发出去后才发现有缺陷 | **走 `1.0.1` 补丁版**，不重指 `1.0.0`。重指 tag 会让已装用户的更新源指向不一致的产物。客户端版本解析器已支持 `1.0.1`（2026-12-16 修复并用 §9 演练回归），前提是用户装的是 1.0.0——**RC5 及更早的客户端仍只认 `1.0.0`**，所以补丁只能推给已升到 1.0.0 的用户 |

## 8. 发完别忘

下面五条按顺序做，缺一条下个版本就要重新考古：

1. **回填 `docs/RELEASES.md`**：版本索引加一行（版本 / 日期 / tag 指向的 commit / Release run 号 / 交付包字节与 sha256），正文不回填长文——细节进 `docs/release-notes/<版本>.md`。
2. **不回填交接文件**（2026-12-26 定论）：版本流水此前逐版追加到 `docs/HANDOFF.md`，单份膨胀到 321 KB、其中 66% 是与 `git log` + `release-notes` 重复的落地记录，已整份下线。现在的事实源是：代码事实看 `git log`、本版事实看 `release-notes/<版本>.md`、为什么这么定看 `docs/decisions/`、怎么操作看 `docs/runbook.md`。**不要再新建"每版追加一节"的文档**，`tools/ci/check_docs.py` 会把超预算与超额文档判红。
3. **CHANGELOG 收口**：把 `## [未发布]` 改成 `## [版本] - 日期`，空掉就删掉这个段。
4. **交付口径**：本机包和 CI 包体积不一样是常态（CI runner 与本地工具链/压缩参数不同，1.2.0 差 6.8 MB），报给用户时给体积与 sha256，不解释成"打包出错"。**对外只认 Release 资产体积**——本机包只用于本地验装与自查，用户侧下载、更新清单、文档里引用的体积一律取 Release 资产（DP-32 定案，2026-12-19）。
5. **台账**：有新的坑就补一条（`project-pitfalls`），没有就不写。补之前先现场重读最大号。

更新通道切到新版本这一步收不回：发之前先把上一版 → 新版的升级路径点一遍（无实机时用 §9 的 `--update-check` 走同一份清单，脚本会自己判通过与否）。

## 9. 离线更新演练（没有实机时用这个）

没有第二台机器、装不了包点界面时，用客户端自带的 headless 入口在**本机内部**把整条链跑通：本地 http server + 测试私钥签发清单 + `--update-check`。

```powershell
# 1) 起本地清单源（目录里放 latest.json）
python -m http.server 8766 --bind 127.0.0.1 --directory "$env:TEMP\upd_drill2"

# 2) 让客户端去读本地源，输出 report；profile 隔离到临时目录，不污染 %APPDATA%\Palune
& ".\build\Release\Palune.exe" --update-check `
    --update-url "http://127.0.0.1:8766/latest.json" `
    --report "$env:TEMP\upd_drill2\report.json" `
    --download-dir "$env:TEMP\upd_drill2\dl"
```

脚本版见 `tools/qa/update_drill.py`（一条命令签清单、起源、跑全部场景）：

```powershell
python tools\qa\update_drill.py --exe build-693\Release\Palune.exe --keep
```

归档证据在 `docs/evidence/update-drill-2026-12-16/`。

**判定规则按客户端当前版本现场推**（脚本先用一份 `0.0.1` 清单问出 `currentVersion`，再据此生成用例），所以换版本不用改脚本，也不会像之前那样——客户端升到 1.2.0 后所有场景都变成「无更新」、正向路径悄悄失去覆盖。客户端 `1.2.0` 时实际跑的是：

| 场景 | 清单 `payload.version` | 期望 `state` | 期望 `errorCode` |
|---|---|---|---|
| 同号 | `1.2.0` | `uptodate` | — |
| 更旧 | `1.1.0` | `uptodate` | — |
| 补丁 | `1.2.1` | `available` | — |
| 次版本 | `1.3.0` | `available` | — |
| 预发布 | `1.3.0-RC1` | `available` | — |
| 签名被改 | 任意，签名动过 | `error` | `UPD-004` |

**这几行就是回归基线**：任何一行不符，说明版本解析、比较或验签被改坏了，别发版。脚本会自己判定，有一行不符就 `exit 1`（早期版本只打印、永远返回 0，等于没有门禁）。