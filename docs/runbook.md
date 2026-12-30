# Palune 操作手册（runbook）

> 唯一操作手册：怎么构建、怎么跑门禁、怎么发版、怎么回退、怎么取证、怎么交接。
> 本文只写"怎么做"；"做什么"看 `PRODUCT.md`，"怎么搭"看 `STRUCTURE-CATALOG.md`，"内部怎么跑"看 `ARCHITECTURE.md`，"长什么样怎么判"看 `DESIGN-SYSTEM.md` + `INTERACTION.md`。
> 五条铁律：① 一批只出一次包；② 打 tag 前 CI 必须绿；③ 对外体积只认 Release 资产；④ 删除一律不可逆且删前先列清单；⑤ 每一次都要跑全量门禁，局部绿不算绿。

## 适用范围

本单原为 1.0.0 正式版操作单（2026-12-17 执行完毕），自 4.4.0 起改为**常驻操作手册**：发布流程、回退规则、验收清单长期有效；凡出现某具体版本号的地方，按当次版本替换。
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

出包后必跑 `tools\release\verify_windows_install.ps1`，判决以 `verdict = PASS` 为准。脚本按主题各起一次窗（`cfg-theme-a` / `cfg-theme-b` 两份临时配置，谁也不依赖机器现状），两次都要过三关：**退出码 = 0、报告 verdict = PASS 且主题对得上、配置目录里没有 `crashes/crash-*.json`**。报告是在收尾之前写出的，进程在析构阶段崩掉时报告照样 PASS，所以退出码优先。**只看第一次等于没验 B**——1.1.1 时代 B 皮肤的关窗崩溃就是这么漏过去的（2026-12-19 出包才被发现，见 台账 DT-1037、DT-1038）。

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

**路径含空格会让 qmllint 空转（2026-12-27 查明）**：`Start-Process -ArgumentList` 不做引号转义，仓库路径 `D:\Users\Tyler Zhang\…` 里的空格把每个文件参数切成碎片，qmllint 一个文件都没扫却照样 `exit 0`，脚本还用「44 个文件」的计数替它作证——本地全绿、CI 红一次（4.5.0 的 `CommandPalette.qml` 写了 `Qt.application.font.family`）。现在脚本自己给每个路径加引号，并且多了一条前置判据：**输出里必须能数出被扫到的 `.qml` 文件，数到 0 就 `exit 6`**（判据没生效不算绿）。另外版本不符不再只提示，直接 `exit 5`，要按旧版本出结论必须显式 `-AllowOlderQmllint`。自证脚本：`D:\palune-qa\ufa\verify_qml_gate_red.py`（4 案例，含「注入真缺陷必须红」与「恢复后 SHA256 一致」）。

**生成器必须自己建输出目录（2026-12-27 查明）**：`gen_mpv_props.py` / `gen_radius_tokens.py` 直接 `io.open(..., "w")` 写 `<build>/generated/*.inc`，而 `gen_capabilities.py` 里那句 `os.makedirs(exist_ok=True)` 它们没有。本机 `build-693/generated` 早被建过，所以本地永远绿；CI 干净检出 → `FileNotFoundError: …/build/generated/MpvProps.inc`，Linux 构建与覆盖率构建双双 `gmake Error 1`（4.5.0 的 `3d289a5` 上暴露）。两个生成器已补 `os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)`。教训：gen 类工具要往「测试用的不存在的深层目录」写一次才算验过，本轮写到 `D:\palune-qa\gentest\nope1\nope2\`，产物与 `build-693\generated` 现有文件 SHA256 一致。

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

核对完补文档：`docs/RELEASES.md` 的版本索引加一行、`docs/release-notes/<版本>.md` 写本版事实（详细清单见 §8）。**不再回填交接文件**——交接物按 本文的交接物一节现场生成。

### 6.1 发布产物对账（必做）

CI 出的包和本机打包链出的包**不是同一个集合**：本机 `windeployqt` 用 `C:\Qt\6.9.3`（没有 `translations\*.qm`），CI 用 aqt 拉的同版本 Qt（带整套语言包）。4.8.0 实测 CI 66,018,859 B / 本机 59,238,886 B，差 33 个文件、26.55 MB，差的全是 Qt 自带语言包与压缩参数。

4.9.0-beta8 及更早，本机安装树里**没有** `opengl32sw.dll`（Qt 的软件 OpenGL 兜底），CI 的 aqt Qt 带，于是本机包在没有硬件 GL 的机器上打不开（T-86）。现在由 CMake 安装阶段显式补进 `bin`，来源见 `third_party/MANIFEST.md`，闸口是打包白名单与 `tools/qa/probe_software_gl.ps1`。

```powershell
pwsh -File tools\release\verify_release_artifact.ps1 -LocalStageDir build-693\stage-record `
     -WorkDir D:\palune-qa\verify -Proxy http://127.0.0.1:7897 -SmokeShots -ShotDir D:\palune-qa\verify\shots
```

脚本先按 `SHA256SUMS` 校验下载到的安装器（对不上直接失败），再解包逐文件比。**红只有一种**：发布产物缺本地安装树里存在的文件——那意味着「你验过的东西用户拿不到」。发布多出的 Qt 语言包、`opengl32sw.dll`、D3D 编译器、NSIS 的 `$PLUGINSDIR` 属允许清单。`-SmokeShots` 用解包出来的发布产物抓两张关键状态图，证明发的能跑、画面与本地一致；结论贴进发行说明。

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

---

# 人工验收清单（无法自动断言 / 必须真人确认的项）

日期：建立 2026-11-13；**2026-12-19 随 1.2.1 复核一次（口径未变；「库面板开着时关库」已改为自动探针，移出本清单）**
适用版本：`1.2.1`（当前发布版）；标「1.3.0 新增」的项属 1.3.0 功能线在途项，随 1.3.0 验收

> 进入本清单只代表“自动化无法在不打扰用户的前提下给出结论”，不代表已通过。
> 每项须由验收人勾选并写明日期与机器环境；未勾选项不得计入已完成。
> **现状（2026-12-19）**：原 11 项里「构建树直接运行」已在 MS-7B54 勾过（附注），「媒体库门控第 4 条」已由 `--library-gate-probe` 自动化（见 §4），其余 **9 项仍是 1.0.0 起的未取证面**，已在 release notes 与 `docs/RELEASES.md` 作为「已知限制」写明。它不阻塞出货；§8 判定第 1 条（关库后完整放完一部片）已由 `docs/evidence/gate-probe-2026-12-17/` 的进程级取证补上，不必等这里。

## 1. 外部程序与系统集成

- [ ] **打开许可文件（`openLicense`）**：设置 → 关于 → 打开许可，系统默认查看器成功打开安装目录的 `NOTICE.md`，内容为 Palune 许可与开源声明。
  自动化只能断言到“路径解析正确、进程发起了打开请求、日志有记录”；**外部查看器是否真的拉起、是否显示正确内容，无法在不弹出窗口的前提下断言**，故列为人工验收。
- [ ] **外部字幕文件关联打开**：双击/右键用 Palune 打开 `.srt`/`.ass`，应用加载对应字幕轨道。
- [ ] **托盘行为**：开启“关闭/最小化到托盘”后，托盘图标出现、菜单“退出”能真正结束进程。

## 2. 媒体服务器（真机与真实账号）

- [ ] **真实 Emby 服务器**：连接 → 认证 → 拉库 → 播放 → 进度回写。自动化只在真实 Jellyfin 上换 `Kind` 验证了同一协议路径。
- [ ] **真实极空间设备**：类型选「其他 Jellyfin」，完成连接与播放。
- [ ] **真实飞牛设备**：类型选「其他 Jellyfin」，完成连接与播放。
- [ ] **Plex 全链路（保持“未完成”）**：需要真实 Plex 账号 + Plex 服务器；验证 PIN 授权完成后的 `authToken`、资源列表、媒体库 XML、`/:/timeline` 与 `/:/scrobble`。
      远端/中继播放还需服务器端 **Plex Pass**；无 Plex Pass 时只能验证本地直连。
- [ ] **大量媒体库分页**：>2000 条目时海报墙滚动、缩略图缓存上限淘汰表现。

## 3. 系统凭据存储（跨平台）

- [ ] **macOS Keychain**：保存媒体服务器连接后，`security find-generic-password -s Palune -a media-server` 能读到条目，`settings.toml` 无 token。
- [ ] **Linux libsecret**：`secret-tool search service Palune` 能读到条目，`settings.toml` 无 token。
- 说明：本轮只在 Windows Credential Manager 上做了真机取证（见 `docs/evidence/media-server/server-connect-probe.json`）；macOS/Linux 代码路径已实现但未在本机验证。

## 4. 视频画面与播放

- [x] **媒体库门控第 4 条（面板开着时关库）** —— **已自动化，不再需要真人点（2026-12-19）**：同一条断言改由 `Palune.exe --library-gate-probe --report <路径>` 给出，退出码 0 即通过；判据是面板打开 → 收起 → 开关落盘为关 → 焦点离开面板（`focusControl` 必须为真作正对照）。本机实测 `verdict=PASS`（`openMs` 3377 / `closeMs` 153 / `focusInLibraryAfter=false`）。另两条（关库无出站、关库播完整片）已由 `docs/evidence/gate-probe-2026-12-17/` 进程级取证，无需再点。

- [ ] **应用内视频画面截图**：取证机会话锁屏 + GPU 渲染 surface，`PrintWindow` 只能得到黑帧；需在正常桌面会话下人工确认画面、HDR 映射与字幕渲染。
- [ ] **退出时 stop 事件**：探针 `WM_CLOSE` 未能让进程退出，需人工关闭窗口后确认服务端收到 `/Sessions/Playing/Stopped` 且进度落库。
- [ ] **音频直通在功放侧点亮（1.3.0 新增）**：接 SPDIF / HDMI 的功放或回音壁，设置 → 音频打开「音频直通（SPDIF / HDMI）」，播 AC3 / E-AC3 / DTS / TrueHD 片源，确认功放面板显示对应格式（Dolby Digital / DTS / TrueHD）且声音正常；再关掉开关、重开同一片，确认回落到 PCM。自动化只能证 `audio-spdif` 写入与回读（`docs/evidence/audio-spdif-2026-12-19/`），**证不了设备侧识别与出声**；本机（MS-7B54）无 SPDIF/HDMI 输出，故列为人工验收。切换后按界面口径「从下一个文件开始算」。
- [ ] **响度处理的听感（1.3.0 新增）**：取一部对白轻、爆炸响的片（如动作片），同一段做三次对比：全关 / 只开音量归一化 / 再叠夜间模式。确认 ① 归一化后换片、换集不用来回调音量；② 夜间模式下同一段爆炸声明显不吵，对白仍听得清；③ 两开关都关时声音与 1.2.1 一致（没有被常驻滤镜染色）。自动化只能证 `af` 链写入与 mpv 解析（`docs/evidence/audio-loudness-2026-12-19/`），**证不了听感**。
- [ ] **均衡器四档的听感与档位是否合用（1.3.0 新增）**：同一段对白模糊的片，设置 → 音频 →「音色预设」依次切「人声清晰 / 低音增强 / 影院 / 清亮 / 关闭」，确认 ① 人声清晰档对白真的更清楚、齿音不过分；② 低音增强档低频更饱满但中频没被糊掉；③ 影院档低频与高频两端都抬，人声不闷；④ 清亮档不是「尖」，只是收掉低频染色；⑤ 关闭档与切之前一致（没有被常驻滤镜染色）。再换一个文件播，确认预设仍在生效（`af` 是 per-file 选项，本批已做换片重写）。自动化只能证 `af` 链写入与 mpv 解析回读（`docs/evidence/audio-eq-2026-12-19/`），**证不了四个档位听感是否合用**——档位与曲线命名是否要调，也请在这一项里一并判断。
- [ ] **声道 2.1 / 7.1 的实际输出布局（1.3.0 新增）**：接对应声道数的设备（或系统音频设置里能显示布局的虚拟设备），设置 → 音频 →「声道」切 `2.1` / `7.1` / `单声道`，确认 ① 系统/功放侧显示的布局跟着变；② 切回「自动（原样）」恢复源片布局。本批修的就是「界面显示已选中、mpv 静默忽略」这个缺陷（自动探针已从 `audio-channels` 回读证白名单与外回落 `auto`，见 `docs/evidence/audio-eq-2026-12-19/`），但**设备侧真按该布局出声证不了**；本机无多声道输出。
- [ ] **硬件媒体键真的能控制 Palune（1.4.0 扩到三平台）**：播一部片，切到别的应用（Windows：浏览器/资源管理器；macOS：访达；Linux：任一窗口），按键盘上的播放/暂停键、上一首、下一首（以及耳机的线控键、AirPods 双击），确认 Palune 即刻响应且不弹窗抢焦点。自动化只能证「系统通道 → 应用内动作 → mpv 状态」这一段（`docs/evidence/media-controls-2026-12-19/` 的 `--media-controls-probe`；Linux 那条 `systemChannelPlayPauseReachesPlayer` 是真的过 D-Bus 发一次 `PlayPause`），**证不了 OS 把物理按键投递给本会话**那一段。
- [ ] **系统媒体面板的外观与信息层级（1.4.0 扩到三平台）**：播一部连播剧集，看系统面板那张卡片——Windows 音量浮层与锁屏、macOS 控制中心与锁屏、Linux GNOME/KDE 媒体部件。确认 ① 片名、副标题（「第几集 / 共几集」）、进度条、播放态都对；② 封面是默认占位而不是乱码/空白；③ 点面板上的上一集/下一集真的换集；④ 面板里拖进度画面跟着跳。自动化只验数据（`nowPlayingInfo` / D-Bus 属性 / SMTC 会话），**验不了渲染**——runner 是 headless。
- [ ] **系统媒体会话不抢别的播放器（1.4.0 扩到三平台）**：同一台机器同时开 Palune 与另一个支持媒体键的播放器。确认 ① 谁在播媒体键归谁；② 在设置 → 通用关掉「系统媒体控制」后，系统面板里 Palune 立刻消失、媒体键回到上一个播放器（不重启本进程）；③ 重开开关后面板与按键回来。自动化已从系统侧断言「关掉后查不到本服务」（`disableDropsSystemSession`），但「另一个播放器因此拿回键」属系统行为，需真人确认。
- [ ] **直播态真的像直播（1.5.0 新增）**：打开一个公开直播源（如 Red Bull TV 的 `https://d2e1asnsl7br7b.cloudfront.net/7782e205e72f43aeb4a48ec97f66ebbe/index.m3u8`），确认 ① 开播数秒后进度条右侧出现强调色「直播」，不再显示跳动的总时长；② 进度条拖不动、鼠标不再变手形；③ 播十分钟不出现「时长忽然变长」的闪烁；④ 关掉重开同一地址仍判直播。自动化已覆盖判定函数与界面标签（`tst_live_detection` 9 例 + `docs/evidence/1.5.0/` 实拍），**「像不像直播」这种观感与不同源站的兼容面需真人看**。
- [ ] **直播断流的重连提示（1.5.0 新增，1.5.1 收窄）**：播直播时拔网线（或断 Wi-Fi）再插回。确认 ① 第一次断开出现「直播中断，正在重连（1/2）」，2 秒后自动恢复播放；② 网络持续不通时两次后改提示「直播已断开，自动重连两次没有成功；可以重新打开这个地址」，不再空转；③ 恢复网络后手动重开地址能正常回来；④ 提示不会压在「继续观看」浮层之上。**判定与文案已自动化**：处置判定由 `LiveRetry.h` 三例单测钉住，提示条排版见 `docs/evidence/1.5.0/reconnect-notice.png`；剩下的只是「真实网络抖动时提示是否一闪而过、两秒重开是否合适」这一层观感。

## 5. 安装包与失败态

- [ ] **真实安装目录缺 `platforms/qwindows.dll` 的提示**：装完后人为把 `bin\platforms` 改名/删除再启动，确认是中文提示（含“安全软件信任安装目录”），且 `palune.log` 有 `[ERROR] 启动自检失败`；自动化已在等价部署树上验证，见 `docs/evidence/dialogs/`。
- [ ] **安全软件拦截安装**：在开启安全软件（360/火绒/Defender 受控文件夹访问等）的干净机器上安装，确认安装结束时若关键文件缺失会弹中文提示并生成 `install-check.log`，补信任后重装可恢复。自动化无法安全制造隔离，故列为人工验收。
- [ ] **安装 → 启动 → 卸载**：在干净 Windows 用户环境复演（已有自动化记录，但属机器相关）。
- [x] **构建树直接运行**：2026-12-17 在 MS-7B54 直接跑 `build\Release\Palune.exe`（进程 PATH 未注入 Qt），启动到首帧正常、mpv 与 libsodium 均从同目录动态加载（日志可证）。**注**：这仍是本机（已装 Qt 6.8.3 的机器），「另一台没装 Qt 的开发机」这一条仍未复演。
- [ ] **构建树直接运行（异机复演）**：在没装 Qt 的开发机上双击 `build\Release\Palune.exe`。

## 9. 本地构建与门禁（本机 7B54）

```powershell
Set-Location "D:\Users\Tyler Zhang\Documents\Trae-CN\temp_20261106_08\palune"
$cmake = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
taskkill /F /IM Palune.exe 2>$null
& $cmake -S . -B build-693                      # 约 173 s 配置 + 44 s 生成；不加 -A x64
& $cmake --build build-693 --config Release --target Palune   # 5~7 分钟，超 300 s 用后台任务跑
```

- **新增 QML / JS 文件必须先登记进 `CMakeLists.txt`**，再 configure；漏登记会在运行时 import 失败，而不是编译失败。
- 全量门禁：`Get-ChildItem tools\ci\check_*.py` 逐个 `python`（`check_exe_deps.py` 需构建产物、`check_pixels.py` 需 exe 与片源，这两个出包前单独跑）；外加 `python tools\version\check_version.py`、`pwsh -NoProfile -File .\tools\release\check_qml.ps1`。
- 单测：`build-693\Release\tst_*.exe`（当前 25 个），`-o "<path>,txt"` 落结果。
- 文档门禁：`python tools\ci\check_docs.py`（预算 / 名单 / 跨文档章节号引用 / 证据体积 / 发版说明中英配对）。

## 10. 机侧取证（CLI）

```powershell
$Exe = "D:\Users\Tyler Zhang\Documents\Trae-CN\temp_20261106_08\palune\build-693\Release\Palune.exe"
$env:PALUNE_CONFIG_DIR = "D:\palune-qa\c440\cfg-light"   # settings.toml 里 [ui] appearance 决定明暗
$env:PALUNE_SHOT_DELAY  = "20000"                          # 必须 ≥20000，12000 会抓到 reveal≈0.5 的中间帧
$args = @("--ui-theme","A","--ui-size","1600x900","--ui-capture","D:\palune-qa\c440\m440-A-1600-light.png","--ui-panel","queue","--open","D:\palune-qa\c421\sample60.mp4")
Start-Process -FilePath $Exe -ArgumentList $args -PassThru -Wait
```

- 截图尺寸是窗口客户区（`--ui-capture`），像素扫描时 x 上界取 `W-1`（1600 宽用 1599，越界会抛"x 必须 < Width"）。
- 相关开关：`PALUNE_SHOT_UNCLAMP`、`PALUNE_SHOT_CHROME=force`、`PALUNE_SHOT_SEED_QUEUE=1`、`PALUNE_SHOT_KEEP=1`、`PALUNE_SHOT_PIN=<逗号分隔>`（`chrome-hover` / `no-cover` / `overflow` / `abloop`，用于把控制条悬停态、溢出菜单、A-B 循环态摆进画面）；明暗**没有** `PALUNE_SHOT_THEME_MODE`，只能改配置目录里的 `settings.toml`。
- 形状取证与截图要同一次运行：先 `GetWindowRgn` 读区域类型，再抓图，否则两次运行状态不可比。
- **像素回归门禁（C9）**：`python tools\ci\check_pixels.py --exe build-693\Release\Palune.exe --clip D:\palune-qa\c421\sample60.mp4 --out D:\palune-qa\pixels` 现场按 **9 场景**出图并比对（4.6.0 起含 `C-dark-library` 媒体库覆盖态，共 54 条断言）；已有图时用 `--shots <目录>` 免构建；`--measure` 只打读数、`--bless` 把实测导出到 `pixel_baseline.measured.json`（人工确认后才改 `pixel_baseline.json`）、`--only <场景>` 单跑。
- `--ui-capture` 现在自动把动效档位设为 `off`（动画中间帧不进判据），所以不必为等动画放大 `PALUNE_SHOT_DELAY`；截图若拿到全透明帧（遮罩窗口没渲染出内容），进程以退出码 **3** 结束且不保存文件——看到 3 就是通道问题，不是界面问题。
- 每场景必须用**全新 cfg 目录**，并在运行前重写 `settings.toml`（只留 `[ui] appearance/theme`）：续播断点写在 `[resume]` 段，只删 `watch-history.json` 清不掉，会拍出「已从 xx 继续」toast 污染画面。
- **取媒体库形态必须显式开库**：全新 cfg 里 `MediaLibraryService::load()` 在 `library.enabled` 缺键时按「配过目录或服务器才开」推断，默认是关。只写 `[ui]` 的话 `openLibrary` 会被 `libraryEnabled` 拦成空窗，看起来像「媒体库按钮消失了」——这是配置问题，不是界面问题。取证时补 `[library]` + `enabled = true` + `roots = ["<素材目录>"]`；C9 的 `pixel_baseline.json` 场景直接写 `shot.library` 让 `capture()` 自动补这一段。
- **两行控制条皮肤（B）拍浮层要抬整条技术带**：`TransportOverflow` 只按一行高度抬会压住码率/帧率；B 传 `riseExtra: controlBar.techVisible ? layoutB.techBarHeight + tokens.spaceS : 0`，拍前确认技术条可见。
- **每次跑之前先 `Get-Process Palune | %{ $_.Kill() }`**：残留进程会让新实例的遮罩窗口拿不到 exposed 帧，截图纯黑或只剩 toast，而 `PALUNE_SHOT_GEOM` 照样读出完整对象树、`chrome*` 照样报 `可见=是`——两路读数一个有一个没有，极易被当成界面 bug 查半天。图 < 15 KB 或只剩 toast，先查进程，别先查 QML。

### 10.1 体验走查脚本（全界面，约 45 分钟起）

```powershell
pwsh -File tools\qa\run_experience_audit.ps1 -Exe <Palune.exe> -OutDir D:\palune-qa\<批次>\audit [-Only "^(A1|N1)-"]
```

- **独占机器**（并行会让读数漂）；缺样本调 `tools\qa\provision_samples.ps1` 补齐。`-Only` 是**正则**（匹配场景 id 或链名，多场景写交替 `^(A1|N1)-`），过滤剩 0 个场景直接抛错，不再假绿。
- **单跑不等于判据通过**：判定按链触发（现为「J 链或 A1 任一存在即判」），读到 `exit=0` 先去 summary 确认那行判定真的在。
- **报告先落盘**：`results.json` / `summary.md` 在判定前写完，红项集中列在「判据红项」段；修之前 A1 一红就带走整轮记录、只剩 PNG。
- **冷启动只判 A1**，按本机基线（`tools\qa\baselines\startup.json`，键为「机器名|抓图尺寸」）：interactive ≤ 基线×(1+40%)+200ms，另有 4000ms 天花板；本机同构建抖动 2092–2847ms，容差留窄就是每轮抽签。换机器首跑只判天花板并提示采样：`-Only "A1-" -UpdateStartupBaseline`。其余场景只把时间轴记进 `startup` 字段，不判时长。
- **退出码 3 有两个来由**：①`KnownGap` —— 静置隐藏画面本就全透明、抓图器拒存，只判对照那张（钉住热区）要有控件亮像素；②自退竞态 —— 应用按「抓图延迟+700ms」自退，抓图却先等淡出（≤6s）与 exposed（≤5s），机器慢时自退先到、窗口已收 → 全透明被拒存；脚本一律 `PALUNE_SHOT_KEEP=1` 自己收进程，应用侧待修。

### 10.2 GUI 阻塞台架

`pwsh -File tools\qa\measure_gui_block.ps1 -Exe <Palune.exe> -Media qa\runtime\samples\01-h264-1080p-aac.mp4 -OutDir <目录> -Rounds 3 -PlaySeconds 30`

- 量 `MpvClient::poll()` 看门狗（`>120ms` 才 warn）出几次、多少毫秒、相对启动第几秒，并收下 `启动时间轴`；产物 `baseline.json`。
- **`-PlaySeconds` 别给 15**：软件光栅器下 `interactive` 要 4～7.6s，15s 会有一半轮次没加载完就掐掉。判定：每轮 `>200ms` 事件为 0；静机闸（CPU 5 拍均值 ≤35%、无编译进程）不过别下结论。**替不了走查**——D24 / I3 抓图链路的阻塞这里看不见。

## 11. 交接物怎么生成（2026-12-26 定论）

不再有"每版追加一节"的交接文件。需要交接时现场生成三样，**不落长期文档**：

1. `git log --oneline <上个 tag>..HEAD`：这一版真实改了什么；
2. `docs/release-notes/<版本>.md`：本版对用户说了什么、已知限制是什么；
3. `TODO.md` 首行计数 + 挂账单：现在卡在哪、下一步做什么。

理由：这类内容按版本增长，写进长期文档必然膨胀（曾单份 321 KB、66% 与 `git log` 重复）。`check_docs.py` 会拦下超预算文档与"每版追加"式的新文件。


## 12. 发布链路与版本号规则（原 RELEASES 的发布链路与版本号规则）

更新时间：2026-12-03
适用版本：`1.0.0-RC4` 起（2026-12-03 发布；RC 序号无上限，后缀规则见 §11）

### 12.1 仓库关系（两仓 → 单仓）

| 仓库 | 可见性 | 内容 | 当前角色 |
|---|---|---|---|
| `yunyu697/palune` | **公开** | 源码、构建脚本、CI、文档、提交历史，以及全部发行物（安装包、`latest.json`、`SHA256SUMS`、安装验证证据） | **唯一发布仓** |
| `yunyu697/palune-releases` | 公开 / **已归档**（2026-11-08） | 历史发行物（`1.0.0-alpha6`、`1.0.0-RC`、`1.0.0-alpha8/9/10`） | 只作取证保留；**不再作为发布源**，不再产生新 Release |

```
yunyu697/palune ──(构建)──> 三平台产物 ──(GITHUB_TOKEN 写本仓)──> 本仓 Release
                                                                     │
客户端 ──匿名 GET latest.json（固定 URL）────────────────────────────┘
```

客户端更新源（唯一主链）：

```
https://github.com/yunyu697/palune/releases/latest/download/latest.json
```

- 该 URL 不需要任何凭据，客户端不带 `Authorization` 头。
- **分界时点：2026-11-08**。自该时点起清单只在源码仓生成与发布；旧仓地址不再更新（详见 §7）。
- **预发布口径**：带序号的 `-alphaN` / `-betaN` / `-RCn` tag 一律 `prerelease=true`，`releases/latest` 只指向正式版；裸后缀（`-alpha` / `-beta` / `-RC`）在 CI 直接失败（见 §11）。代价是预发布清单不在固定主链上，需走 tag 定点 URL：`https://github.com/yunyu697/palune/releases/download/<tag>/latest.json`。
- 当前本仓全部 Release 均为预发布，因此 **`releases/latest` 目前是 404**（实测），要等首个正式版（`1.0.0`）发布后才有主链。旧仓 `1.0.0-alpha6` 的 `Latest` 标记随归档保留在旧仓，不参与本仓主链。

### 12.2 发布凭据

发布 job 写的是**本仓自身**，使用 GitHub Actions 自带的 `GITHUB_TOKEN`：

```yaml
permissions:
  contents: write
```

- 不再需要 `RELEASE_REPO_TOKEN`，也不再需要任何跨仓 PAT 或 GitHub App token。
- 历史遗留的 `RELEASE_REPO_TOKEN` Secret 已无任何引用点；如仍在仓库 Secrets 中，可安全删除（`gh secret delete RELEASE_REPO_TOKEN -R yunyu697/palune`）。
- 原先的"把 `RELEASE_REPO_TOKEN` 轮换为细粒度 PAT"待办随之作废。

更新签名密钥（Ed25519，签名 `latest.json` 与安装包，未变化）：

| Secret 名 | 说明 |
|---|---|
| `PALUNE_UPDATE_PRIVATE_KEY` | PEM 或其 base64，或 32 字节种子 base64。当前 alpha 阶段使用与 `resources/trust/update.pub` 配对的测试私钥（`tools/update/test-key.pem`，未入库） |
| `PALUNE_UPDATE_KEY_ID` | 清单签名的 `keyId`，当前 `palune-test` |

正式发布前必须换成离线保管的生产密钥，并同步替换 `resources/trust/update.pub`；轮换窗口内旧公钥仍需保留，否则已安装客户端无法验证新清单。

#### 12.2.1 测试签名密钥现状（2026-11-15 审计，只查未改）

`resources/trust/update.pub` **就是测试公钥**：与 `resources/trust/test-update.pub` 文件内容完全相同（SHA-256 `c7e28969bb7796e6857c8fbe179fa2da58f51d20c2d5b875fcf59517d752606f`），对应 `keyId=palune-test`。它只服务 RC/测试通道，**不代表生产信任**；一旦用于 stable，等于用仓库可见的测试体系给正式更新链背书。

私钥去向（审计结论）：

| 位置 | 结论 |
|---|---|
| 仓库历史 | **从未入库**。`tools/update/test-key.pem` 被 [.gitignore](file:///D:/Users/Tyler%20Zhang/Documents/Trae-CN/temp_20261106_08/palune/.gitignore) 第 24 行忽略；`git log --all --full-history -- tools/update/test-key.pem`、`git log --all -S"BEGIN PRIVATE KEY"`、`--name-only -- "*test-key*"`、`-- "*key*.pem"` 四条检索均为空；远端只有 `origin/main` + 10 个 tag，无其他分支可藏 |
| CI Secret | `PALUNE_UPDATE_PRIVATE_KEY`、`PALUNE_UPDATE_KEY_ID`（2026-11-07 创建），仅 release 工作流的 `manifest` job 读取 |
| 本机 | 只有 `tools/update/test-key.pem`（2026-11-06 生成）；未进安装树（`build/stage-record` 无 `*.pem`），也未随安装包发布 |

风险：公钥公开、私钥同时存在于本机文件与 CI Secret 两处；任何能读到 Secret 的人都可签出被现有客户端接受、但实际是测试信任链的清单。

stable 之前的轮转步骤（未开始）：

1. 离线（air-gapped）生成新密钥对，`keyId` 改为 `palune-prod-1`，私钥只落离线介质 + 受控签名环境，不再进 CI Secret 的可读变量。
2. 先发一版过渡 RC：客户端同时内置旧测试公钥与新生产公钥（`resources/trust/` 双文件），保证已安装客户端仍能验证过渡期的清单；客户端是否支持多公钥需先验证，不支持则本步不可跳过。
3. 用生产私钥重签 `latest.json` 与产物签名，`--base-url` 与 `SHA256SUMS` 同步；CI 侧改为注入签名结果或走离线签名产物，Secret 换成生产密钥并删掉测试密钥。
4. 过渡期结束后从客户端移除测试公钥，只认 `palune-prod-*`；旧测试密钥的 `latest.json` 一律按验签失败（`UPD-004`）丢弃。
5. 轮转窗口内保留旧公钥，窗口结束后再删；期间任何一次清单漏签都会让老客户端拒绝更新，需在发布清单里显式记录切换版本号。


### 12.3 发布流水线

`.github/workflows/release.yml`：

1. `version`：校验 `VERSION` 规则，取出通道；**按 tag 后缀**判定 `prerelease`（`-alphaN` / `-betaN` / `-RCn` 为预发布，裸后缀直接失败）。
2. `windows` / `macos` / `linux`：各自构建、跑相关单测、打包；Windows 额外做「安装 → 启动 → 卸载」验证。
3. `manifest`：生成 `latest.json` 与 `SHA256SUMS`，`--base-url` 指向本仓 `https://github.com/yunyu697/palune/releases/download/<tag>`；**断言**清单签名与每个产物签名都存在，未签名直接失败。
4. `publish`：用 `GITHUB_TOKEN` 把顶层资产发到**本仓** Release。`prerelease=true` 时带 `--prerelease`，不接管 `releases/latest`；只有正式 tag 才发普通 Release。
5. `assert-public-feed`：**不带任何凭据** GET 本仓清单（正式版走 `releases/latest/download/latest.json`，预发布走 `releases/download/<tag>/latest.json`）：
   - HTTP 必须 200，401/404 直接让流水线失败；
   - 必须能取到 `payload.version`，且等于本次发布版本；
   - 清单必须已签名；
   - 对清单里每个安装包 URL 做匿名 HEAD，必须 200。
   原始响应头会打印在日志里作为证据。

触发：推送 tag（`refs/tags/*`）。`workflow_dispatch` 只构建与生成清单，不发布。

### 12.4 更新源、镜像与回退

#### 12.4.1 清单（多源）

1. **直连**：`https://github.com/yunyu697/palune/releases/latest/download/latest.json`（beta 为 `latest-beta.json`）。
2. **预发布指针**：`https://github.com/yunyu697/palune/releases/download/update-rc/latest.json`（仅在 feed 仍是官方 `releases/latest/download/` 地址时追加）。GitHub 的 `releases/latest` 只指向最新正式版，RC 期间必然 404，所以预发布另设固定 tag `update-rc` 的指针 release：**该 release 必须始终 `prerelease=true`**，否则会顶掉 `releases/latest`；资产只有一个 `latest.json`，内容是当前最新预发布的签名清单。
3. **内置镜像**：`https://ghfast.top/` + 原始清单 URL（仅 GitHub 主链启用）。候选来自 2026-11-08 实测：ghfast.top 返回 200 且清单验签通过；ghproxy.net / gh-proxy.com 在该出口仍 504，gh-proxy.net 返回 JS 挑战页，其余候选 404/429/525/证书过期/不可达，均未纳入。
4. **配置镜像**：环境变量 `PALUNE_UPDATE_MANIFEST_MIRRORS`，完整清单 URL，分号或逗号分隔；设置后**替代**内置镜像，供测试与自建源使用。

- **404 不等于没有清单**：单个来源 404 只表示这条通道没有清单，客户端继续试下一条；全部 404 才落 `NoManifest`（界面报「该通道暂无清单」）。
- **RC 清单的通道字段**：`channel` 必须写 `stable`。客户端判定规则是「版本号带 `-alpha` 才算预发布」，`-RCn` 配 `alpha`/`beta` 会被判成「通道与版本不一致」而丢掉整份清单（`UPD-003`）。
- **发新预发布的操作顺序**：出包 → `gen_manifest.py --channel stable --base-url https://github.com/yunyu697/palune/releases/download/<tag>/` → `gh release create <tag> --prerelease` 并把 `latest.json` 一起挂上 → `gh release upload update-rc latest.json --clobber` 覆盖指针。资产覆盖上传后 GitHub CDN 约需数分钟生效，期间客户端可能仍拿到旧字节。

- **超时**：单源 15 s（ghfast 冷启动实测约 13 s），整轮 45 s；单源超时即换下一个。
- **逐源验签**：每个来源都必须用内置 `resources/trust/update.pub` 对 payload 做 Ed25519 验签；验签失败立即丢弃该来源并换下一个，全部失败才报 `UPD-004`。解析失败 `UPD-003`，HTTP 非 200 `UPD-002`，网络错误/超时 `UPD-001`。
- 每次尝试记录来源名、URL、HTTP 状态、耗时、响应字节数与 SHA-256（`manifestAttempts`），随 update-check 报告落盘。
- 取证：`docs/evidence/release-1.0.0-rc/manifest-multisource-probe.json`（直连注入失败 → 签名错误镜像被丢弃 → 下一镜像验签成功）。

#### 12.4.2 安装包

- **下载通道顺序**：直连 → 清单 `mirrors[]`（可选，`gen_manifest.py --mirrors-file` 注入）→ 内置实测加速（同一代理前缀 + 原始资产 URL）。
- **失败自动切换**：网络错误/HTTP 错误或内容校验不通过时，丢弃当前通道、自动切到下一条；全部失败才报 `UPD-006/007`。
- **镜像内容三重验证**：任何通道下载到的包都要通过
  1) `SHA-256` 与清单一致；
  2) 清单 Ed25519 签名复核；
  3) 安装包条目自身的 Ed25519 签名。
  任一不通过即整包删除并切换通道，防止反代投毒。
- 镜像未配置且不适用内置加速时，客户端只有直连通道。

### 12.5 发布失败的回退

| 故障 | 处置 |
|---|---|
| 某平台构建失败 | 修复后重跑整个 workflow；已成功的平台产物由 artifact 复用，不需要重发 |
| 资产上传中断 | `gh release upload <tag> <文件> --repo yunyu697/palune --clobber` 补传 |
| `latest.json` 内容错误（版本/哈希/签名） | 重新生成并 `--clobber` 覆盖；不要删除 Release |
| 新版本本身有问题，需要回退 | 把客户端更新源临时指向上一版本 tag 的固定 URL：`https://github.com/yunyu697/palune/releases/download/<上一个tag>/latest.json`；旧 Release 与资产不删除，已安装客户端仍能取到可用清单 |
| 匿名断言失败（401/404） | 先确认本仓仍是 Public、资产已上传；`releases/latest` 只在存在正式版时有效，预发布改为核对 `releases/download/<tag>/latest.json`；修复后重跑 `assert-public-feed` job |
| 发布凭据问题 | 本仓发布只用 `GITHUB_TOKEN`；检查 `permissions: contents: write` 与仓库 Actions 设置，无需任何外部 PAT |

回退原则：**只追加和覆盖，不删除历史 Release**；任何一次发布都必须能被「上一版可用清单」兜住。

### 12.6 为什么客户端不能内嵌 token

1. 桌面客户端是可反编译的二进制；内嵌的只读 token 等价于公开 token。
2. 该 token 无法按用户吊销、无法限流、无法审计，一旦泄露可被用于抓取或滥用 API 配额。
3. 旧方案需要"私有源码仓 + 公开发行仓"两仓拆分；现在源码仓本身已公开，客户端不需要任何凭据即可匿名读取本仓 Release。
4. 正确边界：**需要凭据的写操作只发生在 CI**（使用作用域限于本仓的 `GITHUB_TOKEN`）；**客户端只做匿名只读**。



