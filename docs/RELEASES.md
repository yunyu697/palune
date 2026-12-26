# 发行与更新链路（单仓：yunyu697/palune）

更新时间：2026-12-03
适用版本：`1.0.0-RC4` 起（2026-12-03 发布；RC 序号无上限，后缀规则见 §11）

## 1. 仓库关系（两仓 → 单仓）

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

## 2. 发布凭据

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

### 2.1 测试签名密钥现状（2026-11-15 审计，只查未改）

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


## 3. 发布流水线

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

## 4. 更新源、镜像与回退

### 4.1 清单（多源）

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

### 4.2 安装包

- **下载通道顺序**：直连 → 清单 `mirrors[]`（可选，`gen_manifest.py --mirrors-file` 注入）→ 内置实测加速（同一代理前缀 + 原始资产 URL）。
- **失败自动切换**：网络错误/HTTP 错误或内容校验不通过时，丢弃当前通道、自动切到下一条；全部失败才报 `UPD-006/007`。
- **镜像内容三重验证**：任何通道下载到的包都要通过
  1) `SHA-256` 与清单一致；
  2) 清单 Ed25519 签名复核；
  3) 安装包条目自身的 Ed25519 签名。
  任一不通过即整包删除并切换通道，防止反代投毒。
- 镜像未配置且不适用内置加速时，客户端只有直连通道。

## 5. 发布失败的回退

| 故障 | 处置 |
|---|---|
| 某平台构建失败 | 修复后重跑整个 workflow；已成功的平台产物由 artifact 复用，不需要重发 |
| 资产上传中断 | `gh release upload <tag> <文件> --repo yunyu697/palune --clobber` 补传 |
| `latest.json` 内容错误（版本/哈希/签名） | 重新生成并 `--clobber` 覆盖；不要删除 Release |
| 新版本本身有问题，需要回退 | 把客户端更新源临时指向上一版本 tag 的固定 URL：`https://github.com/yunyu697/palune/releases/download/<上一个tag>/latest.json`；旧 Release 与资产不删除，已安装客户端仍能取到可用清单 |
| 匿名断言失败（401/404） | 先确认本仓仍是 Public、资产已上传；`releases/latest` 只在存在正式版时有效，预发布改为核对 `releases/download/<tag>/latest.json`；修复后重跑 `assert-public-feed` job |
| 发布凭据问题 | 本仓发布只用 `GITHUB_TOKEN`；检查 `permissions: contents: write` 与仓库 Actions 设置，无需任何外部 PAT |

回退原则：**只追加和覆盖，不删除历史 Release**；任何一次发布都必须能被「上一版可用清单」兜住。

## 6. 为什么客户端不能内嵌 token

1. 桌面客户端是可反编译的二进制；内嵌的只读 token 等价于公开 token。
2. 该 token 无法按用户吊销、无法限流、无法审计，一旦泄露可被用于抓取或滥用 API 配额。
3. 旧方案需要"私有源码仓 + 公开发行仓"两仓拆分；现在源码仓本身已公开，客户端不需要任何凭据即可匿名读取本仓 Release。
4. 正确边界：**需要凭据的写操作只发生在 CI**（使用作用域限于本仓的 `GITHUB_TOKEN`）；**客户端只做匿名只读**。

## 7. 旧仓归档与失效范围（2026-11-08）

旧仓 `yunyu697/palune-releases` 已通过 `PATCH /repos/{owner}/{repo}` 置 `archived=true`，**不删除**，作为发布历史取证保留。

归档后的实际状态（2026-11-08 匿名实测）：

| 链接 / 能力 | 结果 | 说明 |
|---|---|---|
| 旧仓 API `https://api.github.com/repos/yunyu697/palune-releases` | 200 | 仓库仍可读，但只读 |
| 旧仓 `releases/latest/download/latest.json` | 200（1,120 B，`version=1.0.0-alpha6`） | 停在归档时点，**不再更新** |
| 旧仓 `releases/download/1.0.0-RC/latest.json` | 200（1,297 B） | 历史资产仍可下载 |
| 旧仓 `releases/download/1.0.0-RC/Palune-1.0.0-win-x64.exe`（HEAD） | 200 | 历史资产仍可下载 |
| 新发布 / 新清单写入旧仓 | 不可能 | 归档 = 只读，且发布 job 已改为写本仓 |

因此"旧仓地址失效"的准确含义是：

- **作为发布源失效**：旧仓不会再产生任何新 Release、新清单或新安装包；
- **不是 404**：历史 Release 与资产在 GitHub 上仍可匿名下载（取证需要）；
- 仍指向旧仓清单地址的客户端只会一直读到 `1.0.0-alpha6`，永远看不到 `1.0.0-RC` 及之后的版本，表现为"更新不上"。

**本轮明确不做过渡**：不在旧仓保留指向新地址的签名清单，不做兼容跳转，也不改旧仓内容。老客户端（`1.0.0-alpha6` 及更早）的处置方式是**重装一次**新包；新构建的客户端默认清单地址已切到本仓。

## 8. 存量 Release 迁移记录（2026-11-08）

`1.0.0-RC` 与 `1.0.0-alpha8/9/10` 已在本仓按原样重建：资产名、字节、SHA-256、`prerelease=true` 与旧仓一致；先逐字节复核哈希，再归档旧仓。

| Release | 资产 | 字节数 | SHA-256 | GitHub `digest` 核对 |
|---|---|---|---|---|
| `1.0.0-RC` | `Palune-1.0.0-win-x64.exe` | 59,649,289 | `4f1cb5cadf4aa304ab2c53c7404ec984b38cdc532d57af8c6a16bde43917b82c` | 一致 |
| `1.0.0-RC` | `latest.json` | 1,297 | `b2d33ee7e16602a1ca75ca4efaeae7125054eb1c6372904b2211ef9b61d538da` | 一致 |
| `1.0.0-RC` | `SHA256SUMS` | 92 | `8ca3753cf388c7969c078a5201b2f44a97b464a807fe650993396f35dc9aaa7b` | 一致 |
| `1.0.0-RC` | `windows-install-evidence.json` | 1,991 | `2d255fd39e1ec6cc1333d9814e28c315b66d069c6a087e1dc19eba0ea111541f` | 一致 |
| `1.0.0-RC` | `install-launch.json` | 424 | `1a6de6ff731abe7692ca6ea63187fdfbf7f163903115636253dc7233936ff340` | 一致 |
| `1.0.0-alpha8` | `Palune-1.0.0-alpha8-win-x64.exe` | 59,218,560 | `f763585fa65613728dd15a5f11d18af1b9cac2dcb4e0c8d77a1d9bc1bf349d67` | 一致 |
| `1.0.0-alpha8` | `SHA256SUMS-1.0.0-alpha8` | 98 | `db58c0c2d5fdb312b1eb39b366b5d069f83621ca7c235887f05e8125f64649a6` | 一致 |
| `1.0.0-alpha9` | `Palune-1.0.0-alpha9-win-x64.exe` | 59,601,594 | `6e68fbd4f883d98d20d99bc92c6bb2f2472811c6532d0807a06a61f2fc66ca6f` | 一致 |
| `1.0.0-alpha9` | `SHA256SUMS-1.0.0-alpha9` | 98 | `3d05b44f3ee12209a683153da051a132e11ef2a4f44e0166a23b88df6af6c2c8` | 一致 |
| `1.0.0-alpha10` | `Palune-1.0.0-alpha10-win-x64.exe` | 59,604,798 | `d7b64b8cd76bbadf6fa0e8f2720b686d593a8d41431863310d9621ec1d326465` | 一致 |
| `1.0.0-alpha10` | `SHA256SUMS-1.0.0-alpha10` | 99 | `c043357385070db34fec515777dae26e686b651908957cf86a6236e03fa5a0b0` | 一致 |

迁移细节：

- 安装包取自迁移前的本地产物原件（与旧仓资产逐字节相同），小文件（清单/校验值/证据）从旧仓原资产取得；上传后 GitHub 侧 `digest` 与本地 SHA-256、旧仓 `digest` 三方一致。
- `1.0.0-RC` 的 tag 原先只存在于旧仓，本仓由 `gh release create --target main` 在 `bb90158` 上创建（迁移期间临时停用 Release 工作流，避免 tag 触发重建覆盖原资产）。
- 迁移期间 `1.0.0-alpha8/9/10` 使用本仓已有 tag，未新增 tag。
- 原始核对记录：`docs/evidence/release-migration-20261108.json`。

## 9. 1.0.0-RC 发布记录（原发布 + 迁移）

| 项 | 值 |
|---|---|
| Release | `1.0.0-RC`，`prerelease=true`，未接管 `releases/latest` |
| 清单 | `version=1.0.0`、`channel=stable`、`keyId=palune-test`；`--base-url .../releases/download/1.0.0-RC`（旧仓地址，随资产原样迁入；资产 URL 字段仍指向旧仓，历史清单不改写） |
| 验签 | `tools/release/verify_manifest.py` 用 `resources/trust/update.pub` 独立复算 SHA-256 并验 Ed25519，`PASS` |
| 发布方式 | 旧仓由本地 `gh release create` 发布；2026-11-08 迁入本仓 |
| 内容寻址 | GitHub 侧资产 `digest` 与本地 SHA-256 一致（exe `4f1cb5ca…b82c`） |
| 匿名可达（本仓） | `1.0.0-RC/latest.json` 与安装包匿名可达（200） |
| 未提供 | macOS/Linux 产物、MSI、生产签名 |

## 10. 源码仓 tag 现状（2026-11-08）

- 远端已补齐 `1.0.0-alpha8` / `alpha9` / `alpha10`；`1.0.0-RC` 已按 RC 序号规则改名为 `1.0.0-RC1`（旧 tag 已删除，旧链接 404）；`1.0.0` 暂不推送，等 RC 收口、P0 全闭合后按正式通道处理。
- **推送前必须先确认 tag 指向提交里的工作流版本**：GitHub 对 push 事件使用被推提交里的工作流文件。工作流修正只对之后的新提交生效。
- 本轮迁移时 `gh workflow disable Release` → 创建 Release → 核对无新 run → `gh workflow enable Release`；未触发任何重建。
- 2026-11-08 起 `publish` / `assert-public-feed` 均指向本仓，但仍**没有一次真实 tag 触发的端到端记录**；等 `1.0.0` 正式通道开启时一并验证。
- **2026-12-16 清理本机遗留 tag**：`1.0.0`（annotated，tag object `fe05580` → 提交 `187bd8f`，2026-11-08 的 M4 提交）与 `1.0.0-RC`（裸后缀，提交 `bb90158`）均已从本地删除，二者**从未推送远端**（`git ls-remote --tags origin refs/tags/1.0.0` 无输出）。删除是为了避免正式版打 tag 时被旧指向顶掉、或被 `--tags` 顺带推上去；两个 sha 记录在此备查。正式版按 `docs/runbook-1.0.0.md` §3 重新打 tag。

## 11. 版本号规则（alpha / beta / RC）

唯一来源是仓库根目录的 `VERSION`：`PALUNE_VERSION` 宏、安装包文件名、应用内「关于」、`latest.json` 的 `payload.version`、`build-record.json` 与 README 必须与它逐字一致。

| 阶段 | 写法 | 编号范围 | 上限 | 推进方式 |
|---|---|---|---|---|
| 开发期 | `MAJOR.MINOR.PATCH-alphaN` | N = 1..10 | **10** | 只递增 N；`alpha10` 之后转 `beta1` |
| 测试期 | `MAJOR.MINOR.PATCH-betaN` | N = 1..10 | **10** | 只递增 N；`beta10` 之后转 `RC1` |
| 候选期 | `MAJOR.MINOR.PATCH-RCn` | n = 1, 2, 3 … **无上限** | **无上限** | 每次迭代递增 n（RC10 之后可继续 RC11、RC12…），通过后直接发正式版 |
| 正式版 | `MAJOR.MINOR.PATCH` | — | — | 修缺陷升 PATCH（`1.0.0` → `1.0.1`），加功能升 MINOR；不限 `1.0.0` |

硬约束：

- **预发布必须带序号**：`1.0.0-RC`、`1.0.0-alpha`、`1.0.0-beta` 这类裸后缀一律不合规，不能用同一个 tag 反复顶替新一轮 RC；每次 RC 迭代都必须新 tag（`-RC2`、`-RC3`…）。
- **「除首位外每段 ≤ 10、不出现 11」只管 major.minor.patch**（`0.11.x` 这类越界段不允许）；这条**不约束 RC 计数**，RC 序号只要求是从 1 开始的正整数（无前导零）、无上限。
- **alpha / beta 仍是 1..10**，不随 RC 放开。
- semver 序：`1.0.0-alpha1 < … < 1.0.0-beta1 < … < 1.0.0-RC1 < … < 1.0.0 < 1.0.1`。
- 预发布一律 `prerelease=true`，不接管 `releases/latest`；`-RCn` 不会被当成正式版。
- **客户端解析端必须同步**（2026-12-16 教训）：`src/update/Version.cpp` 曾长期只认 `-alphaN` 且硬要求正式版等于 `1.0.0`，导致 `1.0.1` 清单被 `UPD-003` 拒绝。改版本号规则时，脚本（`check_version.py`）与客户端解析器必须一起改，并用 `python tools\qa\update_drill.py` 回归。

执行点：

- `python tools/version/check_version.py`：裸后缀、alpha/beta 越界、版本段 >10、CI 里 tag 与 VERSION 不一致，都会 `[FAIL]` 并退出 1；`ci.yml` 与 `release.yml` 第一步都跑它。
- `release.yml` 的 `prerelease` 由 tag 后缀 `-alphaN` / `-betaN` / `-RCn` 判定；裸后缀 tag 直接 `::error::` 失败并退出。

### 11.1 `1.0.0-RC` → `1.0.0-RC1`（2026-11-14）

已发布的 `1.0.0-RC` 视作 RC1：tag 与 Release 改名为 `1.0.0-RC1`，安装包按 `VERSION=1.0.0-RC1` 重新构建（版本字符串进入 exe 文件名与 `latest.json`）。

**旧链接直接失效，不做兼容或跳转**：

- `releases/tag/1.0.0-RC`、`releases/download/1.0.0-RC/...` 均为 404；
- 旧 `latest.json`（`version=1.0.0`）里的资产 URL 指向旧 tag，随之失效；
- 已安装 `1.0.0-RC` 的用户重装 `1.0.0-RC1` 即可；
- 已归档旧仓 `yunyu697/palune-releases` 里的历史 `1.0.0-RC` Release 不受影响，仅作历史取证。

### 11.2 `1.0.0-RC2`（2026-11-15）

| 项 | 实测值 |
| --- | --- |
| tag / commit | `1.0.0-RC2` → `e1eca1479a8362f3247ef7599e9109448f68ddec`（`refs/tags/1.0.0-RC2` 指向该提交，type=commit） |
| 安装包 | `Palune-1.0.0-RC2-win-x64.exe`，**59,870,056 B**，SHA-256 `2a088fcebe06883cefec7ab83dc1ac1173465afeb3847b115c28355b47cac1c2` |
| 资产（4 个） | 上述 exe、`latest.json`（1,127 B，`d20c0aa5…f7efbfbee`）、`SHA256SUMS`（181 B，`6f8d8060…d2d30537`）、`build-record.json`（3,210 B，`d2fb0522…90051ed7`）；GitHub 远端 digest 与本地 SHA-256 逐条一致 |
| 清单 | `--channel stable`、`version 1.0.0-RC2`、`keyId palune-test`、`--base-url .../releases/download/1.0.0-RC2`、artifact 1 条（windows/x86_64/nsis，size 与 sha256 均与本地一致）；`resources/trust/update.pub` 独立验签 **PASS**，`manifestSignature/versionMatches/sha256sums/artifacts` 四项全 true（`docs/evidence/release-1.0.0-rc2/manifest-verify.json`） |
| 预发布 | `prerelease=true`、`isDraft=false`；`releases/latest` 仍为 **404**（不接管 Latest） |
| 可访问性 | 匿名 GET `releases/tag/1.0.0-RC2`、`.../download/1.0.0-RC2/latest.json`、`.../download/1.0.0-RC2/Palune-1.0.0-RC2-win-x64.exe` 均 **200**（curl 无凭据） |
| 出包门禁 | 构建树 12 个 exe 依赖检查 **PASS**；`cmake --install` 暂存树白名单 10 项齐全 + 依赖检查 **PASS**（1 个 exe / 16 个同目录二进制） |
| 本机校验 | `check_version.py` 0；`ctest` 12/12 通过（0 失败）；`check_qml.ps1` 0；`check_design_tokens.py` 0 |
| 未做 | 安装→启动→卸载自检（本机验证会弹窗，按「不占前台/不弹窗」跳过）；macOS/Linux 产物、MSI、生产签名 |
| 已知红（已修） | 该提交 CI（run 43699085001）红：① `check_layers.py` 3 处；② 覆盖率 job 的 `qml_check`。已修复：`5e946a5` 把 LayoutB/SettingsPanel 改走 `win.action` 并把 `tst_playqueue` 改 `QTEST_GUILESS_MAIN`；`e3d7fe3` 去掉排序的 locale 依赖、补 40 条英文翻译；`9d06bbc` 修 macOS 组合键查表顺序与 qmllint 字体回退。CI run 43701809740 **6/6 全绿**。RC2 安装包仍为 `e1eca14` 构建，未重新打包 |
| 流程偏差（记录在案） | 按 §10 应先停用 Release 工作流再建 tag；本次漏做，`gh release create` 触发 run 43699395430，`version` job 通过后在 `windows` 构建阶段被取消，未触达 `publish`，资产未被覆盖（取消后重新核对远端 4 个资产 digest 与本地一致） |



### 11.3 `1.0.0-RC3`（2026-12-01）

| 项 | 实测值 |
| --- | --- |
| tag / commit | `1.0.0-RC3` → `05e042e2e614d7ee5a2d087f606e53cbcfb81227`（type=commit） |
| 基线 | RC2 之后 3 个提交：`1ba49d1` 功能（单实例/文件关联/队列/贴合比例/字幕自动选择）、`4653327` qmllint 输出目录、`05e042e` 安装器与 macOS 单测修复 |
| 产物（6 个安装包） | `Palune-1.0.0-RC3-win-x64.exe` 61,579,498 B `4a3e3d7c…c107b7`；`.msi` 82,220,027 B `bbbaf12c…79c669`；`macos-arm64.dmg` 69,420,499 B `8e16445f…76a34`；`linux-x86_64.AppImage` 124,996,088 B `525158b9…ff0334`；`.deb` 108,928,370 B `e51d1b8f…4af7`；`.rpm` 132,971,344 B `95aa9e28…454d5` |
| 附带资产 | `latest.json`（3,807 B，已签名 `keyId=palune-test`）、`SHA256SUMS`（1,027 B）、`build-record.json`、`windows-install-evidence.json`、`install-launch.json`、`install-qml-check.json`、`qmllint.txt`；远端 digest 与本地 SHA-256 逐条一致 |
| 清单 | `--channel stable`、`version 1.0.0-RC3`、`--base-url .../releases/download/1.0.0-RC3`；`artifacts` 三条（windows/nsis、macos/dmg、linux/appimage），msi/deb/rpm 进 `extraArtifacts`；用 `resources/trust/update.pub` 独立验签 **PASS**（`docs/evidence/release-1.0.0-rc3/latest.json`） |
| 预发布 | `prerelease=true`、`isDraft=false`；`releases/latest` 仍为 **404**（不接管 Latest） |
| CI | run `46666456068` 7/7 全绿：版本校验、Windows（含安装→启动→卸载验证）、macOS、Linux、清单签名、发布、匿名断言；匿名 GET `releases/download/1.0.0-RC3/latest.json` **200**，三个主产物匿名 HEAD 均 **200** |
| 本机校验 | 8 项门禁全 0；`ctest` 15/15；`check_version.py` 0；安装→启动→QML 自检→卸载 `verdict=PASS`（`dist/release-1.0.0-rc3/verify/`） |
| 本轮修复 | ① `check_qml.ps1` 自动创建输出目录；② CPack 引号转义导致 `ExecWait` 非法 → 自检弹框在 `/S` 下永久挂起，改用相对路径 + `IfSilent`；③ 卸载 `SetOutPath` 残留 `bin` 目录；④ macOS 单测 `libsodium.dylib` 搜索路径 |
| 未提供 | 生产签名（`palune-test` 测试密钥）、macOS 真机视觉验证、Plex 全链路、商标检索 |
| 流程偏差 | tag 共重指两次（`1ba49d1` → `4653327` → `05e042e`），前两次 run（`46654093739`、`46657261673`）均未触达 `publish`，Release 资产为零，未产生覆盖或残留 |

### 11.4 `1.0.0-RC4`（2026-12-03）

| 项 | 实测值 |
| --- | --- |
| tag / commit | `1.0.0-RC4` → `a7510f04f594df6b7c49107d8894ede1b157c02a`（type=commit） |
| 基线 | RC3（`05e042e`）之后 26 个提交：章节归属/菜单、Plex PIN 登录与多服务器聚合、媒体库页签/最近/剧集、队列与托盘、更新下载取消/代理、i18n 与截图证据；最后一个提交 `a7510f0` 升版本 |
| 产物（6 个安装包） | `Palune-1.0.0-RC4-win-x64.exe` 61,652,475 B `3ea9096e…f5a9650`；`.msi` 82,314,235 B `0fa2eb70…dce435`；`macos-arm64.dmg` 69,520,169 B `bf51cb40…d66f40`；`linux-x86_64.AppImage` 125,114,872 B `346bd3c0…27bf9`；`.deb` 109,045,262 B `0e75383e…4ad9ae`；`.rpm` 133,092,272 B `4327c5d0…61db0b6` |
| 附带资产 | `latest.json`（3,761 B，已签名 `keyId=palune-test`）、`SHA256SUMS`（1,027 B）、`build-record.json`（3,383 B）、`windows-install-evidence.json`（2,128 B）、`install-launch.json`（428 B）、`install-qml-check.json`（2,419 B）、`qmllint.txt`（341,304 B） |
| 清单 | `--channel stable`、`version 1.0.0-RC4`、`--base-url .../releases/download/1.0.0-RC4`；`artifacts` 三条（windows/nsis、macos/dmg、linux/appimage），msi/deb/rpm 进 `extraArtifacts`；用 `resources/trust/update.pub` 独立验签 **PASS** |
| 哈希核对 | 六个安装包的 `SHA256SUMS`、签名清单 `payload.sha256`、GitHub 资产 `digest` 三方逐条一致（2026-12-03 独立脚本核对，6/6 PASS） |
| 预发布 | `prerelease=true`、`isDraft=false`；`releases/latest` 仍为 **404**（不接管 Latest） |
| CI | run `46922994940` **7/7 全绿**：版本校验、Windows（含安装→启动→卸载验证）、macOS、Linux、清单签名、发布、匿名断言；匿名 GET `releases/download/1.0.0-RC4/latest.json` **200**，三个主产物匿名 HEAD 均 **200** |
| 本机校验 | 8 项静态门禁全 0；`ctest` 15/15；`check_version.py` 0 |
| 已知红（已修） | ① main CI run `46922979368` 的 Linux/覆盖率 job 中 `media_server` 两条用例失败：Ubuntu 无 Secret Service，`saveServerConnection` 写凭据返回 false。`f398cc1` 在两条用例前探测凭据写入，不可用则 `QSKIP`。② main CI run `46931409728` 的 macOS job：`file_associations::defaultIconPointsToMultiSizeIco` 断言 `DefaultIcon` 指向 `icons/<ext>.ico`，该键为 Windows 注册表专属；`5ee4e75` 加 `Q_OS_WIN` 保护 |
| 覆盖率（已补） | main CI run `46935036583` **6/6 job 全绿**：整体覆盖率 **77%**（3,731/4,821），高于 70% 门槛；`MediaLibraryService.cpp` 从 28%（430/1,494）提升到 66%（996/1,494）。`a22bd4f` 新增无凭据配置的别名/主服务器切换/删除回退、旧版明文 token 迁移后的并行聚合、Plex 分区与续播映射/进度回写、token 占位还原、异步入口拒绝分支等用例；本机 `ctest` 15/15 |
| 未提供 | 生产签名（`palune-test` 测试密钥）、macOS 真机视觉验证、Plex 真机全链路、商标检索 |

### 11.5 `1.0.0-RC5`（2026-12-15）

| 项 | 实测值 |
| --- | --- |
| tag / commit | `1.0.0-RC5` → `749769d590a67454502c086be6f24c6041e9dc5f`（annotated tag object `460f4e8`，type=commit） |
| 基线 | RC4（`a7510f0`）之后 14 个提交：12 场景体验走查与 17 条摩擦清单、P0 修复、动作位置单一来源 `qml/shell/action_map.json` + `check_action_parity.py`、轨道可读名、B 技术条分档、队列分组与最近列表后缀过滤、媒体库粘贴路径、服务器卡片文字状态与失败详情折叠、走查改跑隔离 profile；最后两个提交 `8f05068`、`749769d` 升版本 |
| 产物（6 个安装包） | `Palune-1.0.0-RC5-win-x64.exe` 65,582,311 B `8238f28c…293e541e`；`.msi` 87,707,018 B `96e8ea5d…d4789cea`；`macos-arm64.dmg` 69,935,954 B `43a6b932…12392794f2`；`linux-x86_64.AppImage` 125,143,544 B `6e273d8f…05305ac5128`；`.deb` 109,070,942 B `8b54a331…918cc8aa9e0`；`.rpm` 133,125,666 B `c965c2e7…7313873ed2f4cd` |
| 附带资产 | `latest.json`（3,691 B，`publishedAt` **2026-12-15T16:18:11Z**，`payload.version` = `1.0.0-RC5`）、`SHA256SUMS`（1,027 B）、`build-record.json`（3,383 B）、`windows-install-evidence.json`（2,126 B）、`install-launch.json`（426 B）、`install-qml-check.json`（2,419 B）、`qmllint.txt`（344,488 B） |
| 清单 | `--channel stable`、`version 1.0.0-RC5`；三平台 `artifacts` + msi/deb/rpm 进 `extraArtifacts`；清单签名 job 在 CI 内用 `resources/trust/update.pub` 验签通过 |
| 哈希核对 | 本机下载 `SHA256SUMS` 与 GitHub 资产 `digest` 逐条比对 **6/6 一致**（2026-12-15） |
| 预发布 | `prerelease=true`、`isDraft=false`；`releases/latest` 仍为 **404**（不接管 Latest） |
| CI | run `49575076851` **7/7 全绿**：版本校验、Windows（含安装→启动→卸载验证）、macOS、Linux、清单签名、发布、匿名断言（`releases/download/1.0.0-RC5/latest.json` 与三个主产物匿名访问均 200） |
| 本机校验 | 6 项静态门禁全 0；`check_version.py` 0；`ctest` 15/15；本机构建 Qt 6.8.3（产物以 CI 的 Qt 6.9.3 为准） |
| 流程偏差（记录在案） | 该 run 前两次触发的 `macOS 打包` job 在 `macos-latest` 排队 15 分钟未获 runner 被 `cancelled`（Windows/Linux 正常，同期 main CI 的 macOS job 正常）。**未重指 tag**，改为 `gh run rerun` 重跑同一 run，第三次 7/7 全绿；远端 Release 在成功前不存在，无资产覆盖或残留。排查过程见 `docs/HANDOFF.md` §5.8 |
| 本版定位 | **体验收口**：EX-01…EX-17 全清零，无新增功能；走查脚本默认写 `qa/cfg-audit` 隔离 profile，抓图不再动本机真实设置 |
| 正式版计划 | **`1.0.0` 定于 2026-12-22**；期间只做缺陷修复。生产签名按产品决策**不做**，正式版继续使用 `palune-test` 测试密钥 |
| 未提供 | 生产签名（决策不做）、macOS / Linux 真机视觉验证、Plex 真机全链路、商标检索、宽屏（≥1100）机侧截图 |

### 11.6 `1.0.0-RC6`（2026-12-16）

| 项 | 实测值 |
| --- | --- |
| tag / commit | `1.0.0-RC6`（prerelease；首次发布时指向 `951c713`，因随后补入更新通道代码而**重指**到本提交，重指已记录在案） |
| 基线 | RC5 之后 8 个提交：界面自检 14 项修复批次 1–4（`c82a7fe`、`4a869e1`、`9c06293`、`da09cb7`、`c17312f`）、`951c713` 升版本、本提交的预发布更新通道 |
| 产物 | Windows：`Palune-1.0.0-RC6-win-x64.exe` 65,583,193 B、`win-x64.msi` 87,707,018 B；macOS `arm64.dmg` 69,966,722 B；Linux `AppImage` 125,143,544 B / `.deb` 109,067,708 B / `.rpm` 133,130,303 B（均 CI Qt 6.9.3 产物）。本机另出 Windows 包 64,417,034 B `5c44cf1603ca…` 与交付 zip 63,985,101 B `246865a7bcd9…`（Qt 6.8.3，仅本机验证用） |
| 附带资产 | `latest.json`（3,739 B，`channel=stable`、`version=1.0.0-RC6`、三平台 artifacts）、`SHA256SUMS`（1,027 B）、`build-record.json`（3,383 B）、安装验证 3 份 JSON、`qmllint.txt`（344,536 B） |
| 指针 release | `update-rc`（`prerelease=true`，资产只有 `latest.json`，与 RC6 清单同字节 3,739 B） |
| 更新通道实测 | 官方源 404 → 预发布通道 200 验签通过 → `uptodate`；喂 `1.0.0-RC7` 清单 → `available` |
| CI | run `49708363140` **7/7 全绿**：版本校验、三平台打包、清单签名、发布、匿名断言 |
| 门禁 | 静态门禁 6/6；`ctest` 15/15；安装→启动→卸载验证 `verdict=PASS`（窗口 506 ms、qml-check 24 文件） |
| 流程偏差（记录在案） | ① 清单首次误用 `--channel beta`，客户端判「通道与版本不一致」，已按 `stable` 重签；② 覆盖上传后 CDN 约 3 分钟才返回新字节，期间客户端读到旧清单报 `UPD-003`；③ `1.0.0-RC6` tag 重指两次（`951c713` → 补更新通道 `1d87f6c` → 补 CI 门禁 `53093c2`），最终 CI 以 `53093c2` 出包；④ main CI 曾因 `WCAG 1.4.11` 被版本号门禁误判为越界版本而红，已在 `check_version.py` 扫描前屏蔽 WCAG 条款号 |
| 未提供 | 生产签名（决策不做）、macOS / Linux 真机验证、Plex 真机全链路、宽屏机侧截图 |

## 11.7 1.0.0-RC7（2026-12-16）

设置页排版修复版，回应实机反馈（小屏窄窗下通用页首标题被裁、主题卡片被滚动条压住、默认程序列铺出原始 ProgID）。

| 项 | 结果 |
| --- | --- |
| 版本 | `VERSION` = `1.0.0-RC7`；提交 `0831b3a`，tag `1.0.0-RC7`（annotated） |
| 代码 | `eaa719d fix(settings): 窄窗排版与换页回顶`、`234f105 chore(qa): 走查临时产物不入库`、`0831b3a chore(release): 1.0.0-RC7` |
| CI | Release 工作流 7/7 全绿：版本号校验 / macOS / Linux / Windows 打包 / 清单与校验和 / 发布 / 匿名可访问断言 |
| CI 资产 | win exe 65,583,860 · win msi 87,707,018 · macos dmg 69,968,829 · AppImage 125,147,640 · deb 109,069,582 · rpm 133,138,369 · `latest.json` 3,691 B |
| 本机包 | `dist\Palune-1.0.0-RC7-win-x64.zip` 63,986,821 B，sha256 `495c584351d5ccbf985a52d0dbca3a8c7c433770e7302bd202d32fffcc15a502`；内含 exe 64,418,040 B，sha256 `e0b28074e02f47146bdd34e27fb6c995194f1b7b440a896b99cd8a0735ad83c3` |
| 验装 | `verify_windows_install.ps1` verdict PASS（安装 → 启动 → qml-check 24 文件 → 卸载三处清除） |
| 清单 | 签名校验通过（keyId `palune-test`，版本 1.0.0-RC7，channel `stable`）；`update-rc` 指针已覆盖为 3,691 B |
| 更新链路实测 | 官方源 404 → 预发布通道 200（3,691 B）→ 签名通过 → 本版报「已是最新」；RC6 客户端在同一链路上会报 `available` |
| 门禁 | 静态 6 项全 0，`ctest` 15/15 |

已知偏差：本机 CPack 未找到 WiX `candle.exe`，未出 MSI（CI 的 Windows 任务有 WiX，MSI 由 CI 补齐）；本机 zip 与 CI exe 大小不同属打包目标差异（CI 带 MSI 安装树附加文件），功能同源同提交。
## 11.8 1.0.0-RC8（2026-12-16）

设置页窄窗排版收口 + 走查覆盖断言。触发点：RC7 的「560 窄窗」证据宽度是假的（`PALUNE_SHOT_SETTINGS_WIDTH` 在 `reposition()` 被 `setGeometry()` 覆盖，实际拍的是 1020 宽），按真实 560 重拍后暴露页签叠字与关于页版本串两处新缺陷，同版本无法送达已装用户，故出 RC8。

| 项 | 结果 |
| --- | --- |
| 版本 | `VERSION` = `1.0.0-RC8`；提交 `ab94707`，tag `1.0.0-RC8`（annotated） |
| 代码 | `ab94707 fix(settings): 窄窗页签不再压内容，抓图宽度覆盖生效，关于页显示真实 Qt 版本` |
| CI | Release 工作流 7/7 全绿（版本号校验 / macOS / Linux / Windows / 清单与校验和 / 发布 / 匿名可访问断言），run `49744799161` |
| CI 资产 | win exe 65,584,514 · win msi 87,707,018 · macos dmg 69,969,335 · AppImage 125,147,640 · deb 109,064,684 · rpm 133,139,461 · `latest.json` 3,847 B |
| 本机包 | `dist\Palune-1.0.0-RC8-win-x64.zip` 63,987,334 B，sha256 `503ecf570ffbd7c14dd0f7089a1a089c5146d2c9ef5260827352f0fb29e66633`；内含 exe 64,418,413 B，sha256 `64aeb7ef60b91dca67237264279971c3010357cbae73fa0c66032aa53460ddca` |
| 本机包上传 | `https://aka.doubaocdn.com/s/UgVbWs71wY`，回拉字节与 sha256 双核对一致 |
| 验装 | `verify_windows_install.ps1` verdict PASS（安装 → 启动 → qml-check → 卸载三处清除） |
| 清单 | CI 生成并签名；`update-rc` 指针已覆盖为 3,847 B（sha256 `549b7f83f4431da3b17041b150217ee7c64b845df3fceda69217a1430f55c4b6`） |
| 更新链路实测 | 官方源 404 → 预发布通道 200（3,847 B）→ 签名通过 → `availableVersion=1.0.0-RC8`、本版 `uptodate`；已装 RC7 在同一链路上会判 `available` |
| 门禁 | 静态 6/6 全 0，`ctest` 15/15 |
| 证据 | `docs/evidence/ui-narrow-2026-12-16/chain-F/` 17 张（RC8 构建；标准 2040×1320、窄窗 1120×940 @200%） |

流程偏差（记录在案）：① `git push origin main` 首两次被连接重置，第三次成功（tag 已先行推上）；② `notes.md` 与台账编辑时在 PowerShell 双引号串里用了单反引号，`reposition` 被吃成 `eposition`、`` ``` `` 被截断，改为整文件重写并回读；③ `append_entry.ps1` 要求首行为 `## TAG-NN`，写成 `###` 直接抛错。

已知偏差同 RC7：本机 CPack 无 WiX，MSI 由 CI 出；本机 zip 与 CI exe 体积差异属打包目标不同（CI 带 MSI 安装树附加文件），功能同源同提交。

## 11.9 1.0.0-RC9（2026-12-16）

字幕与章节收口版。表层是字幕样式就地可调、章节按钮两态，实际挖出「启动期所有播放器设置从未下发」的启动缺陷（`Preferences::applyAll()` 早于 mpv 实例 2 ms，写入静默丢弃）。

| 项 | 结果 |
| --- | --- |
| 版本 | `VERSION` = `1.0.0-RC9`；提交 `8691395`，tag `1.0.0-RC9`（annotated） |
| 代码 | `3c82e83 fix(player): 字幕样式就地可调，并修掉启动期设置全体落空 (A6/A7)`、`8691395 chore(release): 1.0.0-RC9` |
| CI | Release 工作流 7/7 全绿，run `49836593872`（版本号校验 / macOS / Linux / Windows / 清单与校验和 / 发布 / 匿名可访问断言）；main CI run `49836554692` 成功 |
| CI 资产 | win exe 65,601,344 · win msi 87,727,498 · macos dmg 69,983,341 · AppImage 125,164,024 · deb 109,091,362 · rpm 133,162,082 · `latest.json` 3,691 B |
| 本机包 | `dist\Palune-1.0.0-RC9-win-x64.zip` 69,245,373 B，sha256 `f72f0556a1fc510959b32b9ce37cefaec5cfbd015f477e3b833fb3a61a30dcf8`；内含 exe 69,676,982 B，sha256 `be15dbab0da3f71d10b205777c61fbc30d9158160ab6c4eb4c2b5b61c7492041` |
| 本机包上传 | `https://aka.doubaocdn.com/s/TXHWC5CMKR`，回拉 200、字节 69,245,373 与 sha256 双核对一致 |
| 验装 | `verify_windows_install.ps1` verdict PASS：安装 → 首窗 542 ms → qml-check 24 文件退出码 0 → 卸载三处清除 |
| 清单 | CI 生成并签名（keyId `palune-test`）；`update-rc` 指针已覆盖为 3,691 B（sha256 `6e75b0107dbca0460a5afd6c7d21b9f81819dc4c09b822c94859167d92d7875a`），公开回拉一致 |
| 更新链路实测 | 官方源首个尝试 HTTP 404 → 预发布通道 200、签名校验通过（3,691 B，sha256 同上）→ 本版 `state=uptodate`；`availableVersion=1.0.0-RC9` |
| 门禁 | 静态 6/6 全 0，`ctest` 15/15 |
| 证据 | `docs/evidence/mainpath-a6a7-2026-12-16/chain-L/`（6 张应用内截图）、`.../substyle/`（默认 / 放大两帧原图） |

流程偏差与说明：

- `git push origin main` 前三次连接被重置（第三次报 `Failed to connect after 21086 ms`），第四次成功；tag 在 main 推送成功后才创建并推送。
- **本机包比 RC8 大 5.26 MB 已查实原因**：本次本机 `windeployqt`（Qt 6.8.3）额外部署 `bin\dxil.dll` 与 `bin\dxcompiler.dll`（D3D12 RHI 编译器）；用 7z 逐项比对 RC8/RC9 两包，文件清单仅新增这两项、同名文件体积零变化。默认渲染后端仍是 D3D11，D3D12 未启用；CI（Qt 6.9.3）产物未带这两个文件，故 CI exe 只比 RC8 大 16,830 B。
- 已知偏差同 RC7/RC8：本机 CPack 无 WiX，MSI 由 CI 出；本机 zip 与 CI exe 体积差异属打包目标不同，功能同源同提交。
- 无实机测试条件：验证为静默安装 + 命令行 `--update-check` 探针 + 应用内抓图，未做真机点击走查。

## 11.10 1.0.0-RC10（2026-12-17）

关掉媒体库之后的体验收口版。不加功能、不改结构，只补三处「关掉媒体库还像不像一个纯本地播放器」的毛刺，另修一条会污染证据的走查缺陷。

| 项 | 结果 |
| --- | --- |
| 版本 | `VERSION` = `1.0.0-RC10`；提交 `5389e42`，tag `1.0.0-RC10`（annotated） |
| 代码 | `a9c38e7 fix(ui): 空态补解释句、关库给 toast、关掉 mpv 自绘 OSD (UI-11/UI-14)`、`5389e42 chore(release): 1.0.0-RC10` |
| CI | Release 工作流 7/7 全绿，run `49939049725`；main CI run `49939039914` 成功（7m45s） |
| CI 资产 | win exe 65,602,412 · win msi 87,727,498 · macos dmg 69,985,024 · AppImage 125,164,024 · deb 109,090,696 · rpm 133,162,008 · `latest.json` 3,706 B |
| 本机包 | `dist\Palune-1.0.0-RC10-win-x64.zip` 69,240,381 B，sha256 `8e82350f3a4fdc0f8611b14a22c1a9a1a5bfdc55f7bee17a9201b9cfc653a723`；内含 exe 69,677,278 B，sha256 `43be491cf303f905072e11f7a21ee8e328fee1b74bb85c00408d3cca504612e8` |
| 本机包上传 | `https://aka.doubaocdn.com/s/xeRFTX0FCe`，回拉 200、字节 69,240,381 与 sha256 双核对一致 |
| 验装 | `verify_windows_install.ps1` verdict PASS：安装 → 首窗 777 ms → qml-check 24 文件退出码 0 → 卸载三处清除 |
| 清单 | CI 生成并签名（keyId `palune-test`）；`update-rc` 指针已覆盖为 3,706 B（sha256 `8f3f38643f6ba3ca7d9d39732651d978fe531dba73e8131894dd85eafb060d20`），`gh` 回拉与公开 URL 回拉各一次，字节与 sha256 均一致 |
| 更新链路实测 | 官方源首个尝试 HTTP 404 → 预发布通道 200、签名校验通过（3,706 B，sha256 同上）→ 远端 `1.0.0-RC10`、本地 `1.0.0-RC10`，`已是最新` |
| 门禁 | 静态 7/7 全 0（含 `check_version`），`ctest` 15/15（15.99 s） |
| 走查 | 全链 59 场景 exit 0、「0 个未拿到截图」；冷启动 interactive 767–1086 ms（阈 1500 ms） |
| 证据 | `docs/evidence/mainpath-rc10-2026-12-17/chain-H/`（4 张空态原图）、`.../full/`（全链截图）、`.../osd/osd-level.txt`（`mpv 选项 osd-level=0` 日志） |

流程偏差与说明：

- **本机包 vs CI exe 差 4.07 MB**：同 RC9 已查实的原因——本机 Qt 6.8.3 的 `windeployqt` 多部署 `bin\dxil.dll` + `bin\dxcompiler.dll`；CI（Qt 6.9.3）不带。
- **toast 无截图**：媒体库开关的两态提示是瞬态，走查只能拍稳态；本版按「代码级证据」记录（`SettingsPanel.qml` 的 `onToggled` 内联调用），台账已注明，不冒充「已验证」。
- 已知偏差同 RC7–RC9：本机 CPack 无 WiX，MSI 由 CI 出。
- 无实机测试条件：验证为静默安装 + 命令行 `--update-check` 探针 + 应用内抓图，未做真机点击走查。

## 11.11 1.0.0-RC11（2026-12-17）

服务器状态收口版。把「连不上」从一句聚合状态拆成每台自己的事实，并让「在线」有出处。不加功能、不改结构。

| 项 | 结果 |
| --- | --- |
| 版本 | `VERSION` = `1.0.0-RC11`；提交 `bcd2e74`（代码 `8588f04`），tag `1.0.0-RC11`（annotated） |
| 内容 | B4 逐台状态 + `refreshServerProfile(id)`「重试这台」；UI-08 5 分钟安静体检 + 「最后检查 HH:mm」 |
| CI | Release 工作流 7/7 全绿，run `49949061785`（01:16:07 → 01:28:42）；main CI run `49949054116` 成功 |
| CI 资产 | win exe 65,603,323 · win msi 87,727,498 · macos dmg 69,964,045 · AppImage 125,164,024 · deb 109,087,160 · rpm 133,162,061 · `latest.json` 3,706 B |
| 本机包 | `dist\Palune-1.0.0-RC11-win-x64.zip` 63,990,219 B，sha256 `9c07d82b7cea2ca607bc1a5a5f5b7d8f069413ba791ffcfd1198730502b0ed00`；内含 exe 64,437,295 B，sha256 `e225e49745a611f705e8c94814f07cf4c9cfc10b396840cc35dd26c397268fdf` |
| 本机包上传 | `https://aka.doubaocdn.com/s/lPi1TSr9Cv`，回拉 200、字节 63,990,219 与 sha256 双核对一致 |
| 验装 | `verify_windows_install.ps1` verdict PASS：安装 → 首窗 <800 ms → qml-check 24 文件退出码 0 → 卸载三处清除 |
| 清单 | CI 签名（keyId `palune-test`）；`update-rc` 指针覆盖为 3,706 B（sha256 `89e550615799ca5fac07442ba9541b96b380d80317f8f45edb3f63d5270e00be`），`gh` 回拉与公开 URL 回拉各一次，字节与 sha256 均一致，`payload.version` = `1.0.0-RC11` |
| 更新链路实测 | 用 `--update-url` 指向本地静态服务、喂**线上指针同一份** `latest.json`：`state=uptodate`、签名校验通过、`availableVersion` = `1.0.0-RC11`、sha256 与指针一致；反证——把版本改成 RC12 但不重签，客户端 `UPD-004 更新清单签名校验失败，已拒绝使用` |
| 门禁 | 静态 7/7 全 0（含 `check_version`），`ctest` 15/15（17.14 s） |
| 走查 | C 链 2 场景 exit 0、0 个未拿到截图 |
| 证据 | `docs/evidence/rc11-b4-2026-12-17/chain-C/`（C1 三台卡 + 两个「最后检查」+ 失败卡「重试这台」）、`.../update-chain/`（两条探针报告原文） |

流程偏差与说明：

- **本机包比 RC10 小 5.26 MB**：`windeployqt` 这次没带上 `bin\dxil.dll` + `bin\dxcompiler.dll`。`7z l` 逐文件 diff 确认两包只差这两个 DLL，其余 1,349 个文件一一对应；依赖递归校验、验装、qml-check 全过，带与不带都能跑（不带的场合 D3D12 RHI 会自动回退）。
- **线上真机探针这次跑不通，原因在网络不在产品**：本机系统代理当前是关的（`ProxyEnable=0`，`127.0.0.1:7897` 在听但没接管），直连 GitHub 被墙——同一时刻 `curl` 直连也 15s 超时、`curl -x 127.0.0.1:7897` 1.18s 拿到 302。客户端日志显示三个源各 15s 超时（`error=5 status=0`）后退出码 7。因此更新链路改用「同一份线上清单 + 本地静态服务」验证（见上表），GitHub 侧可达性由公开 URL 回拉 200 与 CI 的匿名可访问断言各自证明。副作用观察：三源串行各 15s 超时会让用户干等 45s，1.1 值得改成并发或缩短单源超时。
- **「正在检查…」无截图**：忙碌窗口只有几百毫秒，走查抓的是稳态；本项按代码级证据记录（台账批次 14 已注明）。
- **周期体检会完整拉一遍库**（不是轻量 ping），间隔固定 5 分钟不可配置；大库在局域网内可接受，接异地/中继服务器时会多几次请求。
- 已知偏差同前：本机 CPack 无 WiX，MSI 由 CI 出；生产签名按既定决策不做。
- 无实机测试条件：验证为静默安装 + 命令行探针 + 应用内抓图，未做真机点击走查。
## 11.12 1.0.0-RC12（2026-12-17）

预发布（`prerelease=true`），不接管 `releases/latest`。定位：**海报墙与扫描可见性收口版**（B2 + B5），不加功能、不改结构。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.0.0-RC12`，`tag` = `1.0.0-RC12`（annotated） |
| 代码提交 | `fix(library): 海报墙固定 2:3 瓦片与三态骨架、扫描进度与取消 (B2/B5)` |
| 发版提交 | `chore(release): 1.0.0-RC12` |
| CI | Release run `49977860730`（`Release 1.0.0-RC12`，04:42:57 起、12:53:35 完成）；7/7 job 全 success（版本校验 / Windows 打包 / Linux 打包 / macOS 打包 / 清单与校验和 / 发布 / 匿名可访问） |
| CI 资产 | win exe 65,605,487 / win msi 87,731,594 / macos dmg 69,959,964 / AppImage 125,168,120 / deb 109,096,376 / rpm 133,160,325 / `latest.json` 3,706 B |
| 本机产物 | `Palune-1.0.0-RC12-win-x64.exe` 64,439,531 B，sha256 `eb9637895fa324a710527054b85e5bbf5388c2e27c78188be0d95dc85d41c3d0`；zip 63,990,461 B，sha256 `14d85d0005b160cb8ed1110de5fdc035c0810bb1bed41aba29e82d38a57ae47a` |
| 验装 | `verify_windows_install.ps1` verdict **PASS**（安装树 / 快捷方式 / 启动 / 卸载四项全绿，QML 24 文件检查通过） |
| 清单 | `update-rc` 指针覆盖为 3,706 B（sha256 `4cc68a6600fdfcd560cb2699c01327c2c1973a5b9c4b7d02b655eff7e99a1c17`），`gh` 回拉与公开 URL 回拉各一次，字节与 sha256 均一致，`payload.version` = `1.0.0-RC12` |
| 更新链路实测 | `--update-url` 指向本地静态服务、喂**线上指针同一份** `latest.json`：`state=uptodate`、`manifestAttempts[0].detail` = 签名校验通过、`availableVersion` = `1.0.0-RC12`、`sha256` = `4cc68a66…` 与指针一致 |
| 门禁 | 静态 7/7 全 0（含 `check_version`、`check_i18n` 617 条 0 缺失），`ctest` 15/15 |
| 证据 | `docs/evidence/rc12-b2b5-2026-12-17/scan/`（S1 不确定态进度 + 取消、S2 缩略图确定态 32/2000、S3 海报墙 2:3 瓦片） |

流程偏差与说明：

- **门禁通过但 CPack 版本没跟着升**：`VERSION` 改完后直接跑 `package_windows.ps1`，`CPackConfig.cmake` 里仍是上一版文件名（`Palune-1.0.0-RC11-win-x64.exe`），打包脚本按新名找不到产物而抛错。处置：改 `VERSION` 后必须重跑一次 `cmake -S . -B build` 刷新 `CPackConfig.cmake`，再 build + package。已记入 WT 台账。
- **LNK1104 打不开 `Palune.exe`**：上一轮抓图留下的 `Palune.exe` 进程（PID 24092）仍占着输出文件。处置：打包前先 `Stop-Process -Name Palune`；脚本本身不负责杀进程。
- **安装器 exe 不能直接命令行跑探针**：NSIS 安装包要提权（`请求的操作需要提升`），`--update-check` 这类探针必须用 `build\Release\Palune.exe` 或已安装副本。
- **截图脚手架会打 `ReferenceError: player is not defined`**：`AppController` 的 `--ui-shot` 演示引擎只注入 `updater/themeRegistry/uiState/library/prefs`，没注入 `player/win`，而 `SettingsPanel.qml` 有 9 处绑定 `player.*`。真实设置窗（`SettingsWindow.cpp:59`）是注入了的，所以这是脚手架缺口、不是产品缺陷；但日志噪音会误导后续自检，排查时先看是否走的是 `--ui-shot` 路径。
- 已知偏差同前：本机 CPack 无 WiX，MSI 由 CI 出；生产签名按既定决策不做；无实机测试条件。
## 11.13 1.0.0（2026-12-17，首个正式版）

**正式版**（`prerelease=false`），已接管 `releases/latest`——更新主线从这一版起走 GitHub 的 latest 通道，`update-rc` 指针同步指向 1.0.0 作为回退通道。功能面与 `1.0.0-RC12` 同一条代码线，不含新功能、不改结构。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.0.0`，`tag` = `1.0.0`（annotated，commit `b873429`） |
| 上一版 | `1.0.0-RC12`（`3fc237c`） |
| CI | Release run `49992699417`，7/7 job 全 success（版本校验 / Windows / Linux / macOS / 清单与校验和 / 发布 / 匿名可访问） |
| 发布元数据 | `isPrerelease=false`、`isDraft=false`；`releases/latest` → `1.0.0`（RC 期一直是 404） |
| CI 资产 | win exe 65,605,344 / win msi 87,731,594 / macos dmg 69,948,853 / AppImage 125,168,120 / deb 109,096,070 / rpm 133,160,329 / `latest.json` 3,631 B / `SHA256SUMS` 1,003 B |
| `SHA256SUMS` 核对 | 6/6 与 Release asset `digest` 一致（AppImage `f3f6622b…`、deb `9530252e…`、rpm `00b7266b…`、dmg `58f6568b…`、exe `36b9262d…`、msi `8bc04c89…`） |
| 本机产物 | `Palune-1.0.0-win-x64.exe` 64,439,888 B，sha256 `ac16dd29e5d58c8a33746182c8eba22c1aabf203360e0ba5af90f38e06473969`；zip 63,990,808 B，sha256 `6a7306c7e0f4cf26a8f5cad5f1e1ec64bc82681220c0c51e1413f73d110ee4df` |
| 验装 | `verify_windows_install.ps1` verdict **PASS**（安装树 / 快捷方式 / 启动 / QML 24 文件 / 卸载），`--version` 回 `Palune 1.0.0` |
| 更新清单 | `releases/latest/download/latest.json` 200、3,631 B、sha256 `42da6d2d4bb7e36a065163af0b1747c94b200c3b80a98327db027a842e69ee66`、`payload.version=1.0.0`；`update-rc` 覆盖为同一份，回拉字节与 sha256 一致 |
| 更新链路实测 | `--update-check` 指向同一份清单（本地静态服务）：`state=uptodate`、`availableVersion=1.0.0`、签名校验通过、清单 sha256 与线上一致（`docs/evidence/rc100-release-2026-12-17/update-probe-1.0.0.json`） |
| 门禁 | 静态 7/7 全 0（含 `check_version`：`[OK] 版本号合规：1.0.0`），`ctest` 15/15（20.05 s） |
| 证据 | `docs/evidence/rc100-release-2026-12-17/`（线上清单副本 + 更新探针报告）、`docs/evidence/rc12-b2b5-2026-12-17/scan/`（B2/B5 抓图） |

流程偏差与说明：

- **打 tag 后才露出 Linux 单测红**：main CI run `49979426531` 在 RC12 文档提交上失败，`TestMedia::scanCancelStopsAndRescanStillWorks` 在 Linux 判 `service.scanning()` 为假。根因是测试在赌「扫描进行中」这个瞬态：启动首扫是 600 ms 后异步起跑，800 个空文件在 Linux 上几十毫秒扫完，`QTRY` 第一次轮询已经落在扫描结束之后。处置：改为「先等首扫完成 → 手动 `rescan()`（同步置位）→ cancel → 再 rescan 要求扫满」，并重做反证（注释掉 abort 复位 → 用例 231 s 超时失败）。**该修正只动测试文件，不影响 1.0.0 产物**，作为 tag 之后的 `1be650c` 提交进 main，未重指 tag（发版单 §7 口径）。
- **Release 工作流不跑全量单测**：它只跑 `-R "version|manifest"`，所以 Linux 单测红没有阻塞 1.0.0 发布——这一点要让读者知道：**「Release 绿」不等于「单测全绿」**，两者是不同 run。**2026-12-17 已改**：`release.yml` 三平台一律跑全量 `ctest`，与 `ci.yml` 同口径；后续任何版本红一条用例就发不出去。
- **正式版没有实机验证**：更新演练是「线上清单 + 本地静态服务 + `--update-check`」，不是真的在旧版本客户端里点「检查更新 → 下载 → 重启」。
- 生产签名按既定决策不做；macOS / Linux 无真机视觉验证；`docs/manual-acceptance.md` 11 项与媒体库门控的进程级取证仍待实机。
## 11.14 1.1.0（2026-12-17，首个功能版）

**正式版**（`prerelease=false`），`releases/latest` 已由 1.0.0 切到 1.1.0——1.0.0 用户在客户端点「检查更新」会拿到这一版。范围只有一批：播放队列改右侧浮窗 + 固定常驻 + 按文件夹分组 + 监控播放文件夹，界面按钮统一换 SVG 图标；另修两个 1.0.0 就存在的缺陷（Windows 本地路径被当 URL 转义、目录监控计数与判缺口径不一致）。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.1.0`，`tag` = `1.1.0`（annotated，commit `a1d1a3a`） |
| 上一版 | `1.0.0`（`b873429`） |
| CI（main） | run `50062631541`，success（10m59s） |
| Release run | `50062666522`，7/7 job 全 success（macOS 首跑队列饥饿被 cancelled，`gh run rerun --failed` 后 success，tag 未动） |
| 发布元数据 | `isPrerelease=false`、`isDraft=false`；`releases/latest` → `1.1.0` |
| CI 资产 | win exe 65,621,693 / win msi 87,752,074 / macos arm64 dmg 70,008,116 / AppImage 125,200,888 / deb 109,125,032 / rpm 133,182,864 / `latest.json` 3,631 B / `SHA256SUMS` 1,003 B |
| `SHA256SUMS` 核对 | 6/6 与 Release asset `digest` 一致（AppImage `b9be958b…`、deb `60e6abb3…`、rpm `67c988ba…`、dmg `dc8796b3…`、exe `818134a7…`、msi `0bcd1264…`） |
| 本机产物 | `Palune-1.1.0-win-x64.exe` 64,456,224 B，sha256 `07a3cb52ee343dc8faffa24271e8346d46176cb6e1bf49f866531b1a11fe5be4`；zip 64,006,960 B，sha256 `1f107d59bab5ebfa02ace1d896e52e4f64fc52ad491de8b87b42ee11e9091290`（内层即该 exe，扁平结构无 `dist\` 前缀；上传后回下 64,006,960 B、sha 一致、内层解压 sha 与 dist 一致） |
| 验装 | `verify_windows_install.ps1` verdict **PASS**（安装树 / 快捷方式 / 启动 / QML 25 文件 / 卸载），`--version` 回 `Palune 1.1.0` |
| 更新清单 | `releases/latest/download/latest.json` 200、3,631 B、sha256 `46a9e3d3f3ba2fdf23127c53b2f15b3f9aa081c7e3603c283aec0a407fc13212`、`payload.version=1.1.0`、`channel=stable` |
| 更新链路实测 | `--update-check` 指向同一份线上清单：`state=uptodate`、`availableVersion=1.1.0`、签名校验通过、`manifestAttempts[0].sha256` 与线上一致（`docs/evidence/release-1.1.0-2026-12-17/update-probe-1.1.0.json`） |
| 门禁 | `check_version` `[OK] 版本号合规：1.1.0`；layers / brand / hardcoded / i18n / tokens / action_parity / qml_imports 全 0；本机 `ctest` 16/16（20.40 s） |
| 证据 | `docs/evidence/release-1.1.0-2026-12-17/`（线上清单、更新探针、SHA256SUMS、Windows 验装 JSON）、`docs/evidence/queue-float-2026-12-17/`（队列浮窗与监控取证） |

流程记录：

- **macOS job 队列饥饿**：首跑 15 分钟拿不到 runner 被 `cancelled`，其余 6 个 job 全 success；按发版单 §5 `gh run rerun 50062666522 --failed`，重跑后 7/7 成功，**tag 未重指**。
- **本机 exe 与 CI exe 体积不同**（64,456,224 vs 65,621,693）：仍是 `windeployqt` 是否多部署 `dxil.dll`/`dxcompiler.dll` 的老差异，判完整性看文件清单不看体积（WT-572）。
- 无实机升级验证：更新链路是「线上清单 + `--update-check`」，没有真的在 1.0.0 客户端里点「下载 → 重启」。

## 11.15 1.2.0（2026-12-19，已发布）

**正式版**，范围三块：B 布局常驻层合并（134 → 88，U-01）、更新签名改多公钥、构建基线统一到 Qt 6.9.3（含覆盖率门槛 70 → 75）。不含播放内核改动，配置向后兼容。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.2.0`，`tag` 待打（必须与 `VERSION` 逐字一致） |
| 上一版 | `1.1.1`（`9102dd6`） |
| 收口提交 | `chore(release): 1.2.0 收口`（VERSION / CHANGELOG / 发布说明 / RELEASES / HANDOFF / DESIGN-SYSTEM，含 CMakeLists 的版本单源修正） |
| 门禁 | `check_version` `[OK] 版本号合规：1.2.0`；layers / brand / hardcoded / i18n / tokens / action_parity / qml_imports / exe_deps 全 0 |
| 单测 | 本机 `ctest` 22/22 |
| 界面证据 | `docs/evidence/u01-2026-12-19/`（B 皮肤 1440×900 / 900×900 / 660×500，2× DPR） |
| 本机出包 | `Palune-1.2.0-win-x64.exe` 58,923,374 B（sha256 `92ed323b…16f32d7`），zip 58,496,008 B（sha256 `3ecfa9c6…50e2071`），2026-12-19 12:00 由 `tools\release\package_windows.ps1` 从 `build-693` 产出 |
| 本机验装 | `verify_windows_install.ps1` verdict **PASS**：静默装 / 快捷方式 / 卸载全绿，`--qml-check` 30 文件通过，**A 主题与 B 主题各起一次窗、退出码均为 0**（证据 `dist\verify-120c\windows-install-evidence.json`） |
| CI / Release 资产 | tag `1.2.0`（annotated，指向 `533053d`）→ Release run `50442567466` 七个 job 全绿；`releases/latest` = 1.2.0，14 个资产：win exe 65,703,409 B / win msi 87,854,474 B / macOS dmg 70,081,410 B / linux AppImage 125,344,248 B · deb 109,222,586 B · rpm 133,351,957 B，另附 `latest.json`、`SHA256SUMS`、`qmllint.txt`、`build-record.json` 与三份验装证据 |

流程记录：

- **VERSION 改完 exe 仍报旧号**：`PALUNE_VERSION` 只在 configure 期从 `VERSION` 读，且原来没有 `CMAKE_CONFIGURE_DEPENDS`，增量构建会编出新包却带着旧版本串（`--version` 回 `Palune 1.1.1`）。已加依赖并顺手把写死的 `PALUNE_VERSION_NUMERIC_*`（1/0/0）改为从 `VERSION` 解析。
- **Qt 最小 SDK 缺 `qtsvg`**：图标全空白而门禁全绿，详见台账 DT-1024；安装清单已补 `qtsvg`。
- **验装门禁只跑过 A 主题**：`verify_windows_install.ps1` 一直用干净配置起窗，配置为空时主题回退到 A，B 布局的关窗崩溃（SIGABRT / 退出码 3）在 1.1.1 时代就已存在却从未被看见。本轮出包验装第一次用它自己的真实配置（`theme = "B"`）跑，判决 FAIL（`launch.exitCode = 3`），由此定位并修复，脚本改成「A + B 双主题各起一次窗，两者退出码都必须为 0」，`verdict` 也随之纳入 `themeB.ok`。详见台账 DT-1037。
- **本机包与 CI 包体积不同**：本机 NSIS 58,923,374 B、CI 产出的 win exe 65,703,409 B（另带 msi）。同源不同体积是老现象（DP-32），验收一律指向 Release 资产，不看本机包猜 CI 包。

## 11.16 1.2.1（2026-12-19，已发布）

**补丁版**，只收缺陷：慢启动提示（文件名 + 不确定进度条）恢复、媒体库面板叠字修复，另附宽屏非首屏取证补齐。不含播放内核改动，配置向后兼容。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.2.1`，tag `1.2.1`（annotated，指向 `13996c0`） |
| 上一版 | `1.2.0`（`4004b85` / tag `1.2.0`） |
| 收口提交 | `13996c0` `chore(release): 1.2.1 版本收口`（VERSION / CHANGELOG / 发布说明 / runbook §8 / HANDOFF §4） |
| 门禁 | `check_version` `[OK] 版本号合规：1.2.1`；layers / brand / hardcoded / i18n / tokens / action_parity / qml_imports / exe_deps 全 0 |
| 单测 | 本机 `ctest` 22/22（23.08s）；CI 覆盖率作业全绿 |
| 界面证据 | `docs/evidence/wide-states-2026-12-19/`（1440×900 共 9 张：A3/A4/D1/D2/E1/E2/E3/K1/K2） |
| 本机出包 | `Palune-1.2.1-win-x64.exe` 58,924,494 B（未压缩前验装用），2026-12-19 16:52 由 `tools\release\package_windows.ps1` 从 `build-693` 产出 |
| 本机验装 | `verify_windows_install.ps1` verdict **PASS**：A/B 双主题起窗退出码均 0、`crashFiles` 空、卸载干净、版本号读回 `1.2.1`（证据 `dist\verify-121\`） |
| CI / Release 资产 | CI run `50467906304` 六作业全绿 → tag `1.2.1` → Release run `50468902852` 七作业全绿；`releases/latest` = 1.2.1，17 个资产：win exe 65,703,717 B / win msi 87,858,570 B / macOS dmg 70,082,394 B / linux AppImage 125,348,344 B · deb 109,225,400 B · rpm 133,349,509 B，另附 `latest.json` 3,897 B、`SHA256SUMS` 1,351 B、`qmllint.txt`、`build-record.json` 与验装/双主题证据 |
| 对外交付 | Release 的 win exe 压 zip：65,270,360 B，sha256 `a01e560a…7361fb`；内层 exe sha256 `09d02c5f…65053a` |

流程记录：

- **体积口径定案（DP-32 收口）**：本机 NSIS 58,924,494 B 与 CI 的 65,703,717 B 仍差约 6.8 MB。对外只认 Release 资产体积，本机包只用于本地验装；口径写进 `docs/runbook-1.0.0.md` §8 第 4 条与 1.2.1 发布说明的已知限制。
- **交付物取自 Release 而非本机包**：按上条口径，本轮交付的 zip 是把 Release 资产 `Palune-1.2.1-win-x64.exe` 原样下载（体积与 sha256 与 Release 元数据逐字对上）后重新压缩，不再用本机包顶替。

## 11.17 1.3.0（2026-12-19，已发布）

**功能版**，五批功能：画面方向（旋转 + 镜像）、双字幕、音频体验（音频直通 + 响度处理）、系统集成（Windows SMTC 媒体控制）、音频增强（均衡器四档预设 + 声道白名单扩到 mono/2.1/7.1），另修两处缺陷（声道静默失效、面板收起后焦点留面板）。配置向后兼容，只新增键。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.3.0`，tag `1.3.0`（annotated，指向 `2cc6b3e`） |
| 上一版 | `1.2.1`（补丁版，2026-12-19） |
| 收口提交 | `2cc6b3e` `chore(release): 1.3.0 收口`（CHANGELOG 段转正、发布说明、RELEASES、README、HANDOFF；`VERSION` 本批未变） |
| 门禁 | `check_version` `[OK] 版本号合规：1.3.0`；layers / brand / hardcoded / i18n / tokens / action_parity / qml_imports / exe_deps 全 0 |
| 单测 | 本机 `ctest` 22/22（26.76s）；CI 覆盖率作业全绿 |
| 界面证据 | `docs/evidence/{orientation,secondary-sub,audio-spdif,audio-loudness,smtc,audio-eq}-2026-12-19/` 六套，另走查 M/N/O/P/Q/R 六链 18 场景 |
| CI / Release 资产 | CI run `50498961935` 六作业全绿（`2cc6b3e`）→ tag `1.3.0` → Release run `50499940435` 七作业全绿；`releases/latest` = 1.3.0，17 个资产：win exe 65,752,268 B / win msi 87,920,010 B / macOS dmg 70,129,236 B / linux AppImage 125,397,496 B · deb 109,279,934 B · rpm 133,397,688 B，另附 `latest.json` 3,981 B、`SHA256SUMS` 1,351 B、`qmllint.txt` 435,737 B、`build-record.json` 3,371 B 与四份验装/双主题证据 |
| 校验 | `latest.json` 的 `payload.version` = `1.3.0`；`SHA256SUMS` 六行包哈希与 GitHub `digest` 6/6 一致 |

流程记录：

- **五批一次收口**：1.3.0 从开工到收口都在同一天，`[未发布]` 段堆了五批才转正；每批仍各自带探针 + 走查 + 证据目录，收口只做版本口径（`VERSION` 本来就已是 1.3.0）。
- **打 tag 前先等收口提交的 CI 全绿**：`2cc6b3e` 的 CI `50498961935` 六作业 success 之后才打 tag（runbook §3.1 的硬前置）。

## 11.18 1.4.0（2026-12-20，已发布）

**功能版**：把 1.3.0 只在 Windows 有的「系统媒体控制」补齐到 macOS Now Playing 与 Linux MPRIS2，三平台同一开关、同一语义、同一份探针断言。配置向后兼容，未新增用户可见设置项（沿用 1.3.0 的「系统媒体控制」开关）。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.4.0`，tag `1.4.0`（annotated，指向 `6343109`） |
| 上一版 | `1.3.0`（功能版，2026-12-19，已发布） |
| 提交链 | `9fd802e`（CI 探针加 null 输出）← `bb9faea`（MPRIS 改 `QDBusVirtualObject`）← `9eac7b3` ← `da0a262` ← `8c90a76` ← `1b13c28` ← `e1dbf74`（三平台媒体控制，`VERSION`→1.4.0） |
| 门禁 | `check_version` `[OK] 版本号合规：1.4.0`；layers / brand / hardcoded / i18n / tokens / action_parity / qml_imports / exe_deps 全 0 |
| 单测 | 本机 `ctest` 22/22（约 24s）；CI 覆盖率作业 success |
| 探针 | Windows 本机 15/15（`backend=win-smtc`，dur=60，seek 30→30）；CI `50513550939` 的 macOS 15/15、Linux 16/16（`backend=linux-mpris`，含系统通道一次真实 `PlayPause`） |
| 证据 | `docs/evidence/media-controls-2026-12-19/`（README + 三份探针 JSON） |
| CI | run `50513550939`（`9fd802e`）六作业全 success；收口链 `12140af`（`50514750218`）与 `6343109`（`50526888580`）亦全绿 |

流程记录：

- **macOS / Linux 无本机可测环境**：两者全靠 CI runner 出结论，Windows 靠本机。三平台的证据都是 JSON 报告，**没有一张系统面板截图**——runner 是 headless，面板外观只能留给真人验收（`docs/manual-acceptance.md` §4 两项）。
- **六轮 CI 才绿**：真因不是业务逻辑，而是 D-Bus 接口没被导出（`QDBusAbstractAdaptor` 在 Qt 6.9 上对话见得到、总线看不到），改手写 `QDBusVirtualObject` 才通；另一条是 runner 无声卡无 GPU，mpv 的 `ao`/`vo` 初始化失败会把文件整体中止，`duration` 恒 0——探针步骤显式给 `PALUNE_MPV_AO=null`、`PALUNE_MPV_VO=null` 才对得上。
- **实机（真人）验收继续搁置**：本轮按用户明确要求不推进 §4 任何一项，硬件媒体键与系统面板外观都记为未取证面。
- **发布流水一次过**：tag `1.4.0` → Release run `50527700735` 七作业全 success；`releases/latest` 切到 1.4.0，17 个资产：win exe 65,754,488 B / win msi 87,924,106 B / macOS dmg 70,122,096 B / linux AppImage 125,422,072 B · deb 109,294,856 B · rpm 133,421,846 B，另附 `latest.json` 4,123 B、`SHA256SUMS` 1,351 B、`qmllint.txt` 435,737 B、`build-record.json` 3,371 B 与四份验装/双主题证据。
- **打 tag 前卡了一次版本门禁**：发布说明写「需要 macOS 10.12.2 及以上」，`check_version` 的越界字面量规则（minor>10 即红）把它当项目版本，`d26e15a` 的 CI 版本校验作业直接失败；补一条「平台系统版本」屏蔽规则（与既有 IPv4、WCAG 规则并列）后 `6343109` 全绿，才打 tag。

## 11.19 1.5.0（2026-12-20，已发布）

**功能版**：网络源分出直播与点播两条语义——直播态显示「直播」标签、禁用进度拖拽、断流自动重连两次；同批修掉网络地址播放入口与空态启动遮罩残留两个缺陷，并补 macOS 文档类型声明。配置向后兼容，无新增配置键。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.5.0`，tag `1.5.0`（annotated，指向 `ba91d0a`） |
| 上一版 | `1.4.0`（功能版，2026-12-20，已发布） |
| 提交链 | `ba91d0a` `chore(release): 1.5.0 收口` ← `680151b` `feat(player): 直播流语义与网络源入口修复` |
| 门禁 | `check_version` `[OK] 版本号合规：1.5.0`；layers / brand / hardcoded / i18n / tokens / action_parity / qml_imports / exe_deps 全 0 |
| 单测 | 本机 `ctest` 23/23（76.95s），新增 `live_detection`（9 例，含 `file://` 有时长一条） |
| 证据 | `docs/evidence/1.5.0/`（直播态、VOD 对照、空态三张实机图 + README） |
| 手工取证口径 | `Palune.exe --open <url|path> --ui-capture <png>`，延时 `PALUNE_SHOT_DELAY`；窗口 `grabWindow` 合成会留下遮罩残影，结论以 `PALUNE_SHOT_SCREEN_DELAY` 的整屏截图为证 |
| CI / Release | CI run `50537061418`（`ba91d0a`）六作业全绿 → tag `1.5.0` → Release run `50538066018` 七作业全绿；`releases/latest` = 1.5.0 |
| 资产 | 17 个：win exe 65,756,790 B / msi 87,928,202 B / macOS dmg 70,157,541 B / linux AppImage 125,430,264 B · deb 109,305,970 B · rpm 133,427,209 B；另附 `latest.json` 4,327 B、`SHA256SUMS` 15 行（6 个包 + 9 份证据/记录）、`qmllint.txt` 436,779 B、`build-record.json` 3,371 B 与四份验装/双主题证据 |
| 校验 | `latest.json` 的 `payload.version` = `1.5.0` |

流程记录：

- **两项「缺口」其实早已实现**：本轮先按 `docs/FEATURE-GAP.md` 逐条 grep 对账，原排期的「媒体库搜索/排序」与「视频文件关联」都在 1.0 之前落地（`LibraryPanel.qml` 的 `searchText`/`sortMode`/`typeFilter`/`displayItems`；`FileAssociations.cpp` 的 ProgID 注册），1.5.0 实际批次因此换成直播语义 + macOS 文档类型。
- **直播判据是被实测推翻重写的**：最初按 `seekable==0` 判，实测 HLS 直播报 `seekable=1`、`partially-seekable=0`、`duration` 从 49.88 持续增长；改成「时长在长」为主判据，`seekable` 只当快速通道，并用 `core-idle` 守住空态误判。
- **「真直播」在本机没有干净样本**：`av://lavfi:testsrc` 打不开（缺 libavdevice），`--ui-shot` 只拍设置页且本轮空跑，`--m2-actions` 的自动化已过时（注册表 63 个动作、断言 47，布局未挂载、抓图全黑）——所以直播态证据靠公开 HLS 源 + 断流源现场抓，`m2-actions` 的过时问题记进台账未修。
- **实机（真人）验收继续搁置**：按用户要求不推进 `docs/manual-acceptance.md` §4；新增的「直播态 / 断流重连」两项写进手工清单，等待真人执行。

## 11.20 1.5.1（2026-12-20，收口轮）

**补丁版**：修一个键盘可达性缺陷（图标按钮进不了 Tab 链），把直播断流处置抽成纯函数并加单测，重修 `--m2-actions` 自动化至全绿，另回填 FEATURE-GAP 两条已落地行与 HANDOFF 口径。无新增功能，无新增配置键。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.5.1` |
| 上一版 | `1.5.0`（功能版，2026-12-20，已发布） |
| 门禁 | `check_version` `[OK] 版本号合规：1.5.1`；layers / brand / hardcoded / i18n / tokens / action_parity / qml_imports / exe_deps 全 0 |
| 单测 | 本机 `ctest` 23/23（44.39s）；`live_detection` 11 例（新增 `vodErrorNeverRetries` / `eofIsNotADisconnect` / `retriesTwiceThenGivesUp`） |
| 自动化 | `--m2-actions` verdict **PASS**：动作 63/63 可分发，三主题焦点链各 13 项，三条键盘用例全过 |
| 证据 | `docs/evidence/1.5.0/reconnect-notice.png`（直播态 `00:35` + 断流提示条） |

流程记录：

- **键盘可达性是自动化逼出来的**：`--m2-actions` 的「Tab 到控件再回车」用例一直停在一个无动作的胶囊按钮上。查下去是 `IconButton.qml` 少了 `activeFocusOnTab`（`PillButton.qml` 有），十二个控制条按钮对键盘完全不可达；补上后单主题焦点链 1 → 13 项。
- **断流提示的证明力拆成两段**：排版与文案由 `--ui-actions "notice:…"` 抓的图证（同一条 QML 提示层、逐字同文案），触发时机由 `liveRetryDecision()` 的三例单测证。此前这条只能靠真人拔网线。
- **写死的断言比没有断言更糟**：`--m2-actions` 里 `registry.count() == 47` 在动作加到 63 之后常年 FAIL，因为没人看报告而无人发现；同时「有动作没默认键」被算成失败，那个数为 0 本来就不可能成立。现改为「有键的动作都能解析 + 每动作都能分发 + 三条键盘用例」，并把每次按键实际分发了哪些动作写进报告。

## 11.21 1.6.0（2026-12-20，已发布）

**功能版**：三项——循环播放三档入口、跳片头/片尾（手动跳 + 可配秒数）、迷你模式（同一对原生窗换壳 + 独立几何记忆）。动作表 63 → 67，新增配置键 `playback.loop` / `playback.introSkip` / `playback.outroSkip` / `ui.mini*`，缺省值等于 1.5.1 行为。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.6.0`；tag `1.6.0`（annotated）→ `6814bec` |
| 上一版 | `1.5.1`（补丁版，2026-12-20，未单独打 tag，修复已含在 1.6.0 内） |
| 发版 | Release run `50553889930` 七作业全绿；17 个资产；`releases/latest` = 1.6.0；`latest.json` 的 `payload.version` = `1.6.0` 已核 |
| 门禁 | `check_version` 合规；layers / brand / hardcoded / i18n（671 引用 / 779 条目，0 缺失）/ tokens / action_parity / qml_imports / exe_deps 全 0 |
| 单测 | 全量重建后 `ctest` 24/24；新增 `tst_playback_polish` 12 例（循环三档、`loop-file` 写入条件、`computeSkip` 四类失败原因与容差边界） |
| 自动化 | `--m2-actions` verdict **PASS**：动作 67/67 可分发，三主题焦点链各 15 项；`--qml-check` 30 个文件全过 |
| 证据 | `docs/evidence/1.6.0/mini-mode.png` + 同目录 README（图内视频区为黑的抓图限制已写明） |

流程记录：

- **迷你模式没有开第二个顶层窗**：mpv 只有一个渲染目标，真开第二窗要另起一路 vo 并同步音频/字幕，切换还会重建播放器。改为同一对原生窗换壳 + 小窗几何 + 临时置顶，换来「进出迷你不重开文件、字幕与音轨原地不动」；代价是内缩必须在迷你态按 0 生效，否则 B 主题左检查器会把 420 宽的窗挤成一条竖条。
- **循环档位只有该开的时候才写 `loop-file`**：三档都开 `loop-file` 会让「整个队列」卡在同一集上永远走不动；只有单文件档、或队列只剩一项时才写，其余由 `end-file` 回绕。这条判定进了纯函数与单测。
- **自检抓到两处只有跑起来才现形的缺陷**：`Main.qml` 缺 `QtQuick.Layouts`（`RowLayout is not a type`，`--qml-check` 直接红），以及 1 秒片头被「已过目标点」的容差在 position=0 时判掉。
- **本机全绿、CI 三作业红**：`tst_actions` 写死动作总数 63，增量构建没重链这个测试 exe（旧 exe 里带旧注册表），断言 63 对 63 自然过；CI 清构建后 67 ≠ 63 立刻红。断言改为与注册表自比对，重跑 CI 六作业全绿（run `50551851773`）。

## 11.22 1.7.0（2026-12-21，已发布，补记）

**功能版**：明暗两套配色（配色与布局正交），浅色经三次返工后按「舞台是内容面」定稿。新增 `ui.appearance`（auto / light / dark），缺省 auto 等于旧观感。本节为回填——发布当轮只更新了 HANDOFF，未在此留小节。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.7.0`；tag `1.7.0`（annotated）→ `89476af` |
| 上一版 | `1.6.0`（功能版，指向 `6814bec`） |
| 发版 | Release run `50786157803` 七作业全绿；17 个资产；`latest.json` 的 `payload.version` = `1.7.0`；tag 曾先打 `3e45b8d` 后重指（发布前重指、无资产流过） |
| 资产 | win exe 65,791,713 B / msi 87,969,162 B、macOS dmg 70,175,665 B、linux AppImage 125,463,032 B · deb 109,351,206 B · rpm 133,470,037 B |
| 门禁 | 八项 `tools/ci/` + `check_version` + `audit_contrast`（31 对 × 深浅）+ `--qml-check` + `ctest` 全 0 |

## 11.23 1.7.1（2026-12-21，已发布）

**补丁版**：1.7.0 之后的界面收口，五项缺陷一次修完，配置不变。明细见 `docs/release-notes/1.7.1.md`，取证见 `docs/evidence/ui-fix-2026-12-21/`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.7.1`；tag `1.7.1`（annotated）→ `345e9e2` |
| 上一版 | `1.7.0`（功能版，指向 `89476af`） |
| 发版 | Release run `50811158998` 七作业全绿；17 个资产；`latest.json` 的 `payload.version` = `1.7.1` 已核；main `CI` run `50811121969` 六作业全绿 |
| 资产 | win exe 65,792,722 B（sha256 `84b48f9b…6ec31e`）/ msi 87,973,258 B、macOS dmg 70,177,035 B、linux AppImage 125,463,032 B · deb 109,354,670 B · rpm 133,469,229 B |
| 本机包 | `dist\Palune-1.7.1-win-x64.exe` 59,013,150 B（sha256 `5501c0e7…6b3149`）、zip 58,577,833 B（`220aef4e…be9393c`）；与 CI exe 体积差异属打包目标不同（CI 带 MSI 安装树），功能同源 |
| 交付包 | Release exe 压 zip：65,359,410 B，sha256 `2ae90196…7b43688`；内层 exe sha256 `84b48f9b…6ec31e`（与 Release `SHA256SUMS` 一致） |
| 门禁 | 八项 `tools/ci/` + `check_version`（1.7.1 合规）+ `audit_contrast`（31 对）+ `--qml-check`（32 文件）+ `ctest` 25/25 全 0 |
| 走查 | 浅色链 Y1–Y25 一轮 25 张、0 缺失 |

流程记录：

- **`CPackConfig.cmake` 的版本不会自己跟着 `VERSION` 走**：改完 `VERSION` 必须重新配置（`cmake -S . -B build-693`）再打包，否则包里仍是上一版号。本轮先重配、再确认 `CPACK_PACKAGE_VERSION` 为 `1.7.1`、再用 `Palune.exe --version` 复核为 `Palune 1.7.1`，三步都过才出包。
- **本机 `lrelease` 不在 Qt 6.9.3 的 bin 里**：i18n 重编改用 6.8.3 的同名工具（`.qm` 格式稳定），产物由 `check_i18n.py` 复核 0 缺失。
- **交付物取自 Release 而非本机包**：交付的 zip 是把 Release 资产 `Palune-1.7.1-win-x64.exe` 压成的，内外双 sha256 与 Release `SHA256SUMS` 对得上，避免「本机包与 CI 包不是同一份」的口径混用。

## 11.24 1.8.0（2026-12-22，已发布）

**界面版**：矮窗形态落地——窗口高 < 520 时三套皮肤一起压 chrome，B 的技术信息条整条让位、控制条 52→44，A 双行条 86→64，C 胶囊 62→44；B 控制条不补媒体库/队列第二处入口（账本算死，定论入 `DESIGN-SYSTEM` §13.3 `P-01`）。配置不变。明细见 `docs/release-notes/1.8.0.md`，取证见 `docs/evidence/layout-short-2026-12-21/`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `1.8.0`；tag `1.8.0`（annotated）→ `7a1d70d` |
| 上一版 | `1.7.1`（补丁版，指向 `345e9e2`） |
| 发版 | Release run `50844877454` 七作业全绿；17 个资产；`latest.json` 的 `payload.version` = `1.8.0` 已核；main `CI` run `50844842987` 六作业全绿 |
| 资产 | win exe 65,792,309 B（sha256 `58c61e2c…05779b4`）/ msi 87,973,258 B、macOS dmg 70,196,630 B、linux AppImage 125,467,128 B · deb 109,356,450 B · rpm 133,467,767 B |
| 本机包 | `dist\Palune-1.8.0-win-x64.exe` 59,013,084 B（sha256 `6a3f2fa2…ecae8c46b`）；安装树自检 10 项运行时组件齐全，同目录 16 个二进制依赖完整 |
| 交付包 | Release exe + `SHA256SUMS` + `latest.json` 压 zip：65,361,605 B，sha256 `03746f48…b84c712`；内层 exe sha256 `58c61e2c…05779b4`（与 Release `SHA256SUMS` 一致）；`https://aka.doubaocdn.com/s/3eZ0SK8cfS`（GET 200 / 字节一致 / `application/zip`） |
| 门禁 | 八项 `tools/ci/` + `check_version`（1.8.0 合规）+ `audit_contrast`（31 对）+ `--qml-check`（32 文件）+ `ctest` 25/25 全 0 |
| 走查 | 新增 U 链 8 格（三主题 560/519 成对 + 420 + 悬浮媒体库）一轮 8 张、0 缺失；控制条亮带实测 A 84→62、B 52→44、C 60→42 |

流程记录：

- **`CPackConfig.cmake` 的版本不会自己跟着 `VERSION` 走**（同 1.7.1）：改完 `VERSION` 必须 `cmake -S . -B build-693` 重配，确认 `CPACK_PACKAGE_VERSION` 为 `1.8.0`、`Palune.exe --version` 输出 `Palune 1.8.0`，才出包。
- **QML 的 JS 子集不吃 `!!`**：`const isShort = !!(opts && opts.short)` 让整个 `Tokens.qml` 报 `Expected token identifier`，Tokens 类型不可用、应用起来不产图；改用显式 `opts !== undefined && opts !== null && opts.short === true`。凡是要在 QML 里写「强制布尔」，别用双否定。
- **抓图超时被杀会残留 Palune 进程**，残留实例占住单实例锁后，后续启动 0.3 秒就退出且不出图，而 `&` 调用的退出码仍是 0——看「有没有图」而不是看退出码。A 主题 660×560 冷启动实测 17s（settings 预热 5.8s + mpv GLSL→SPIR-V 3.7s），walker 预算 `15 + delay/1000`，`delay` 从 3000 提到 5000 后 8/8 拿齐。
- **`subtitle_autoselect` 的等待预算按「负载下最坏耗时」定**：机器同时跑门禁扫描（`check_version.py` 会 rglob 整个构建树）时 mpv 枚举内嵌字幕轨跨过 5s，于是「全量 `ctest` 稳定红、单跑稳定绿」。改成 15s/15s/10s 后 25/25 绿；仍是有界等待，自动选中真失灵照样红。
- **上一提交 `7c31706` 的 CI 是 macOS 作业被取消（cancelled）而非断言失败**：1.8.0 的 main CI 六作业全绿，无需回滚或重跑历史提交。

## 11.25 2.7.0（2026-12-23，已发布）

**七个版本一起发**：2.2.3–2.6.0 六版只有源码提交（无 tag、无资产），线上 `releases/latest` 停在 `2.2.2`。本轮只在 `6cec9a2` 打一个 `2.7.0`，一次发布 2.2.3–2.7.0 的全部内容；历史版本不补 tag。明细见 `docs/release-notes/2.7.0.md`（含「合并交付：2.2.3–2.6.0」一节）。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `2.7.0`；tag `2.7.0`（annotated，tag 对象 `289f14d`）→ `6cec9a2` |
| 上一版 | `2.2.2`（2026-12-22 23:49，`releases/latest` 在此停了七版） |
| 前置 | `6cec9a2` 的 main CI 五项全绿（Linux / Windows / 覆盖率 / 版本号 / 分层） |
| 发版 | Release run `51284538948` 六作业全绿；macOS 补发 run `51284538877` 全绿；发布页 17 个资产；发布时刻 2026-12-23T08:28:14Z |
| 资产 | win exe 65,855,717 B（`7d08fe22…9ae738d`）· msi 88,055,178 B · macOS dmg 70,291,850 B · AppImage 125,553,144 B · deb 109,424,386 B · rpm 133,571,443 B |
| 清单 | 首轮清单缺 `linux/appimage`（竞态，见下）；修复 run `51287665521` 重算重签后三平台齐全、`keyId=palune-test`，匿名 GET `releases/latest/download/latest.json` 200 |
| 交付包 | Release exe + `SHA256SUMS` + `latest.json` 压 zip：65,424,953 B，sha256 `f3933987…6bdbff`；内层 exe sha256 `7d08fe22…9ae738d`（与 Release `SHA256SUMS` 一致）；`https://aka.doubaocdn.com/s/7sDMkoi8mY`（GET 200 / 字节一致 / `application/zip`） |
| 门禁 | 发版链自带：`check_version`（tag 与 VERSION 一致、非裸后缀）+ ctest 26/26 + qmllint + 设计令牌 + 动作一致性 + QML 导入 + 许可 RTF + 安装/启动/卸载验证 + 双主题起窗 + 匿名断言，全绿 |

流程记录：

- **「发布页存在」不等于「资产传完」**：`gh release create` 先建页再逐个上传。`macos-backfill.yml` 原来只等发布页存在就取全量资产重算清单，2.7.0 拿到的是 15 个资产的中间态（125 MB AppImage 还在传），重算出的 `latest.json` 丢了 `linux/appimage` 并 `--clobber` 覆盖了发版 run 里正确的那份，`SHA256SUMS` 同时缺 AppImage——客户端后果是 Linux 用户收不到这次更新。现在补发流程等「exe 与 AppImage 同时在页上 + 15s 沉降」，重算后先断言三平台齐全再上传，拿不全就放弃补发。
- **重算清单要带完整性断言**：`gen_manifest.py` 只保证「识别到的产物」格式正确，不保证三平台都在。`release.yml` 的 `manifest` 断言只有签名，所以缺平台照样能发出去；`repair-manifest.yml` 与补发流程都补了「windows/nsis + macos/dmg + linux/appimage 缺一即失败」。
- **清单可以重算，产物不要重建**：修清单不能顺手重跑打包——新构建的 sha256 与发布页上已有的字节对不上，写进清单就是假校验。`repair-manifest.yml` 只从发布页下载资产、只覆盖 `latest.json` / `SHA256SUMS` 两项，幂等。
- **不给历史版本补 tag**：补 tag 会在「今天这棵树」上出包，版本号与内容对不上，还会让 `releases/latest` 来回跳。七个版本合并发一版，发布说明里逐版写清。
## 11.26 2.8.0（2026-12-23）

**曲线的出口**：设置 → 音频新增「导出曲线… / 导入曲线…」，一份只含 `name` + `bands` 的 JSON 就能把已存曲线搬到另一台机器或发给别人；音轨菜单的音色页给每条已存曲线加了 `×`，播放中发现某条不该留着就地删掉。导入同名覆盖、保持原位、总量仍守 16 条上限。明细见 `docs/release-notes/2.8.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `2.8.0`；tag `2.8.0`（annotated）→ `b26f35b` |
| 上一版 | `2.7.0`（2026-12-23） |
| 发版 | Release run `51312397061`（`version` → `linux`/`windows` → `manifest` → `publish` → `assert-public-feed` 全绿）；`macOS 产物补发` run `51312397041` 补上 dmg |
| 资产 | win exe `Palune-2.8.0-win-x64.exe` 65,862,421 B（`7cb7883018b55d175fc94c905b6b58241271ebe4310a100343d336175662584a`）· msi 88,059,274 B · dmg 70,292,780 B（`f8b57a1a…a4ffa6`）· AppImage 125,561,336 B · deb 109,441,932 B · rpm 133,566,995 B |
| 清单 | `latest.json` 三平台齐全（windows/nsis、macos/dmg、linux/appimage），这三条 `signature.value` 均有值，匿名 GET 200；`SHA256SUMS` 逐资产有行 |
| 交付包 | `Palune-2.8.0-windows.zip` 65,429,159 B（`48db852284f92fe353cb69c3d1c1ae69dfff29c9ac43d488fdca9822e335608f`，内含 exe 的 sha256 同上）；`https://aka.doubaocdn.com/s/K4QZrT4EIG`（GET 200 / 65,429,159 B / `application/zip`） |
| 门禁 | 八项 `tools/ci/` + `check_version` + `audit_contrast`（31 对）+ `ctest` 26/26 全绿；新增 `eqCurvesExportImport` 一例 |

流程记录：

- **导出/导入必须是「显式路径」两套入口**：原来只有 `choose*` 走 `QFileDialog`，无法单测（会碰真实用户配置）。这一版把「JSON → 库」与「路径 → JSON」拆成可调用的纯函数，`choose*` 只做「弹框 + 转调」，单测因此能覆盖同名覆盖、上限、坏 JSON 三种结局。
- **同名覆盖保持原位，不追加到末尾**：`saveAudioEqCurve` 的口径是「剔掉旧的、新的排最后」（它是新存一条，追加合理）；导入是「把别处的存档搬进来」，把用户排好的顺序洗一遍没有道理，于是导入走 `replace(index)`。
- **上限必须收口到一处**：`normalizeEqCurves`、`saveAudioEqCurve`、导入三处原本各写一个 `16`，这一版统一成 `Preferences::kMaxEqCurves`，并加 `Q_PROPERTY` 让 QML 也读同一个数（存满时按钮置灰，不再靠「点了没反应」表达）。
- **构建中途改源码会造出「时间戳更新的旧 obj」**：第一次构建时我改了 `Preferences.h/.cpp`，cl 已经读完源码、obj 写入时间却晚于 .cpp，增量构建据此判定「不需要重编」，链接直接报两个 Q_INVOKABLE 未解析。修法是给 `.cpp` / `.h` 重新打时间戳再编——**判定依据是符号缺失而不是 obj 不存在**，这种假绿/假红只看「编译过没有」看不出来。

## 11.27 2.9.0（2026-12-23）

**一页之内改完**：设置页 37 处「点一下跳到下一档」的循环器退场，换成两种控件——2–4 档短的平铺成芯片（**一次点击**，27 处），5 档以上或条目由后端给出的展开成清单（**两次点击**，10 处）；设置窗口摘掉 `WS_EX_TOOLWINDOW`、挂上 `WS_EX_APPWINDOW`，主窗挡住时可以直接从任务栏或 Alt-Tab 切回来。明细见 `docs/release-notes/2.9.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `2.9.0`；tag `2.9.0`（annotated，tag 对象 `6493e28`）→ `faefb04` |
| 上一版 | `2.8.0`（2026-12-23） |
| 前置 | `21b8b0f` 首次 CI 挂了 Linux 构建与覆盖率（`LONG_PTR` 未加 `Q_OS_WIN` 守卫），`faefb04` 修完后 main CI 五项全绿 |
| 发版 | Release run `51332060230`（`version` → `linux`/`windows` → `manifest` → `publish` → `assert-public-feed` 全绿）；`macOS 产物补发` run `51332059976` 全绿；发布页 17 个资产 |
| 资产 | win exe `Palune-2.9.0-win-x64.exe` 65,864,036 B（`c839c4ade8abb796b9b8751fced6b0b018219bc7b95d1bf98b6782ad8f342a7c`）· msi 88,063,370 B · dmg 70,295,452 B（`2d4aaeef…e57ebf732`）· AppImage 125,561,336 B · deb 109,442,946 B · rpm 133,569,906 B |
| 清单 | `latest.json` 三平台齐全（windows/nsis、macos/dmg、linux/appimage），三条 `signature.value` 均有值，匿名 GET 200；`SHA256SUMS` 六条逐资产有行 |
| 交付包 | `Palune-2.9.0-windows.zip` 65,433,258 B（`ab0e9394ff78fbb66eba015681fda620b845ce0fe38e5ad965cdbc79dc36135f`，内含 exe 的 sha256 同上）；`https://aka.doubaocdn.com/s/dpyDpzHdVP`（GET 200 / 65,433,258 B / `application/zip`） |
| 门禁 | 八项 `tools/ci/` + `check_version` + `audit_contrast`（31 对）+ `ctest` 26/26 + `--qml-check` 35 文件全绿；`--m0-selftest` altTab 段新增设置窗断言（`appWindowCount=2`、`settingsIsAppWindow=true`、`settingsOwnerless=true`） |

流程记录：

- **Positioner 的 `implicitHeight` 只读**：`SettingSegments` 是 `Row`，首版写了 `implicitHeight: tokens.ctrlH`，`--qml-check` 直接判 `SettingSegments unavailable`（连带 `SettingsPanel` / `SettingsWindow` 两个文件红）。`Row` / `Column` 的 implicit 尺寸由子项算出，只能给 `height`。**这一条单测与八门禁都抓不到，只有 qml-check 会红**。
- **压在面板上的浮层不能用「压在视频上」的那层色**：清单首版用 `layerPopover`（深色 `#10141a`，比面板 `#15171d` 还暗且带 6% 透明），展开后边界消失、下一行的「0%」从透明里透出来，看着像渲染坏了。新增 `layerFloating`（深色 `#1c2128`，不透明），并给当前项加左侧 accent 短竖条（声道 14 行只靠文字变色认不出当前值）。
- **清单取 7 行不取 8 行**：8 行时高度正好等于 `ctrlH × 8 + padding`，最后一行被圆角下沿切掉半截；7 行落在整行边界上。
- **任务栏条目只能按窗口样式判**：shell 的规则是「可见 + 无主 + 不带 `WS_EX_TOOLWINDOW`」，`WS_EX_APPWINDOW` 只是保险丝（两者同在当时按 TOOLWINDOW 处理）。取证以 `--m0-selftest` 的 altTab 段为准（开窗后枚举），见 `docs/evidence/taskbar-2026-12-23/`。

## 12. 发版节奏：每版收口即发一版

**规则（2026-12-23 定）**：一个版本的门禁跑完之后就打 tag 发一版，不要攒。桌面客户端的更新提示只认 `releases/latest` ——「本地改了 `VERSION`、提交了、推了」对用户等于什么都没发生。反例就是 2.2.3–2.7.0：七个版本连续提交了三天，线上一直停在 `2.2.2`，最后只能合并发一版（见 §11.25）。

**判别工具**：

```powershell
python tools\release\check_release_lag.py             # 严格：本地版本没发出去就 exit 1
python tools\release\check_release_lag.py --warn-only # 只提示（收口中途用）
```

判据只有一条：线上 `latest.json` 的 `payload.version` 必须等于本地 `VERSION`。取不到清单报 `SKIP`（网络问题既不能证明发了、也不能证明没发），不误判成失败。

**一版发版清单**（按顺序，前一步不绿不进下一步）：

1. 收口：门禁八项 + `ctest` + 对比度审计全绿，`VERSION` 改成新版本号，`docs/release-notes/<版本>.md` 写好（`manifest` job 取它第一段做更新说明，别写成空壳）。
2. 提交并推 main，等该提交的 CI 全绿（`git push` 后别急着打 tag）。
3. 打 annotated tag：`git tag -a <版本> -F <消息文件>` → `git -c http.sslBackend=openssl push origin refs/tags/<版本>`（先设 `HTTPS_PROXY`）。**不要**给历史版本补 tag（见 §11.25）。
4. 等 Release run：`version` → `windows` / `linux` → `manifest` → `publish` → `assert-public-feed` 全绿；`macOS 产物补发` 通常同时起跑，抢到 runner 就补上 dmg。
5. 复核：匿名 GET `releases/latest/download/latest.json`，`payload.version` 等于本版、`artifacts` 里 windows/nsis、macos/dmg、linux/appimage 三条都在、`signature` 有值；`SHA256SUMS` 里每个资产都有行。缺任何一条先跑 `repair-manifest.yml`（`workflow_dispatch`，入参 tag），不要重跑打包。
6. 回填：`RELEASES.md` 加 `§11.NN` 记录（tag / run / 资产字节 / 交付包哈希），`HANDOFF.md` 加一条 §3.4xx，`CHANGELOG`/发布页说明同步。
7. 交付：只用 Release 资产压 zip 交付（内层 exe sha256 必须与 `SHA256SUMS` 一致），本机包不对外。

**什么时候可以不发版**：只改文档、只改 CI、只改门禁脚本且不动 `VERSION` 的提交；以及预发布迭代（`-alphaN` / `-betaN` / `-RCn` 走 tag 定点清单，不接管 `releases/latest`，见 §11）。**只要 `VERSION` 动了，就必须发出去。**
## 11.28 2.10.0（2026-12-24）

**调的时候看得见**：调整提示（OSD）落地成一行三段——左图标 + 中细轨 + 右数值，形状跟主题走（A/B 圆角矩形、C 胶囊），位置与宽度进设置、默认顶部居中 320；顺带修掉「双击全屏顺手暂停一次」（单击延后到系统双击间隔之后再执行）、设置页新增「鼠标」页（单击 / 双击 / 滚轮 / 步长 / 侧键 / 右键菜单一次点击生效）、快捷键四档键位预设（Palune / mpv / VLC / 经典）。明细见 `docs/release-notes/2.10.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `2.10.0`；tag `2.10.0`（annotated，tag 对象 `768de05`）→ `9a7d0fb` |
| 上一版 | `2.9.0`（2026-12-23） |
| 前置 | ①`f70daf3` 的「单测覆盖率」红 73.6% < 75%：`f442eb0` 补 `tst_preferences` 两例（偏好九键 + 键位预设）并给 `doubleClickIntervalMs()` 加 `QGuiApplication` 守卫；②macOS 补发抓到真 BUG——预设表写 `Ctrl` 而覆盖层不换算，整套绑到 Control，`9a7d0fb` 把 `platformKeySpec` 提为公开静态并在写覆盖前换算；③`9a7d0fb` 的 Linux job 报 exit 124（`apt-get update` 超时）属基础设施抖动，`rerun-failed-jobs` 后转绿 |
| 发版 | 首轮 Release run `51381474559`（tag 指 `f442eb0`，带 macOS 键位 BUG）作废；tag 从 `1447b37` 重指到 `9a7d0fb` 后重跑 `51389859400`（version / windows / linux / manifest / publish / assert 全绿）；`macOS 产物补发` `51389859413` 全绿；清单被并发补发覆盖成只余两平台，用「重写发布清单」`51393569405` 重算后三平台齐全 |
| 资产 | win exe `Palune-2.10.0-win-x64.exe` 65,889,266 B（`ccc302c40d83b1978b2f1451df64cd6610f526e694b317ba38b6cf744bb7c53d`）· msi 88,104,331 B（`3a464ab6…cf4dfbab8`）· dmg 70,338,560 B（`73a8cd5dfe90bd348fbade58eb157fec07af60ccad3c7830d1fda89567e2582a`）· AppImage 125,602,296 B（`7852c255…bdb1ab`）· deb 109,458,172 B（`be378620…dc26fb`）· rpm 133,620,124 B（`7387ccbb…38654a0e`） |
| 清单 | `latest.json` 三平台齐全（windows/nsis 65,889,266、macos/dmg 70,338,560、linux/appimage 125,602,296），三条 `signature.value` 均 88 字符，匿名 GET 200；`SHA256SUMS` 六条逐资产有行 |
| 交付包 | `Palune-2.10.0-windows.zip` 65,455,994 B（`1c77562b40e1d08e314aa66c609f20273031b247395908f39aa7330feb359113`，内含 exe 的 sha256 同上）；`https://aka.doubaocdn.com/s/W2IOHGEZUh`（GET 200 / 65,455,994 B / `application/zip`） |
| 门禁 | 八项 `tools/ci/` + `check_version` + `audit_contrast` + `ctest` 26/26 + `--qml-check` 36 文件 + `--m0-selftest`（新增 osd 段 6 例）全绿；CI 覆盖率 76.4%（5402 / 7067） |

流程记录：

- **覆盖率门槛会吃掉「只写 C++ 的新功能」**：`gcovr --filter` 只统计 `src/settings|ui|media|core|diag`（外加 `ThemeRegistry`、`UpdateManifest/Version/UpdateCrypto`），QML 不进统计。本批新增的 `Preferences.cpp`(+243) / `Preferences.h`(+70) / `ActionRegistry.cpp`(+50) 全在 filter 内却无单测，375 行一进来就把 75% 压到 73.6%。补两例（默认值 / 白名单读回 / 脏值回落 / setter 夹取 / 落盘复核 / 同值不发信号、四档表 / 应用后反推 / 换档不残留 / 手改退出预设 / 未知 id 不动键位）后回到 76.4%。**新功能落在 filter 目录里就必须同时带单测，等 CI 红再补等于多一轮**。
- **`QTEST_GUILESS_MAIN` 下不能碰 `styleHints`**：`doubleClickIntervalMs()` 直接解引用 `QGuiApplication::styleHints()` 在无 GUI 测试里空指针崩，改成 `qobject_cast<QGuiApplication*>(QCoreApplication::instance())` 守卫 + 400ms 兜底。
- **覆盖层不做平台换算＝macOS 静默失效**：整套键位预设按 `Ctrl+…` 书写，`effectiveKeyFor` 对 `keys.*` 覆盖是**原样返回**（`platformKeySpec` 原本只在 `defaultKeyFor` 用于默认表），所以 macOS 上整套绑到 Control，按下去什么都不发生，且只有单测能抓到。已把 `platformKeySpec` 提为 `ActionRegistry` 公开静态方法，`applyKeyPreset` 写入前统一换算；`docs/MOUSE-INTERACTION.md` §4 补了口径。
- **tag 重指的成本要提前算**：2.10.0 先发过一版才在补发环节抓到 macOS BUG，macOS dmg 根本无法在该 tag 上产出，只能 `git tag -f -a` 重指 + 强推，首轮产物与 Release run 全部作废。**macOS 打包不是「发完补一下」，它必须和 windows/linux 同轮绿**。
- **两个 workflow 会同时改 `latest.json`**：macOS 补发与主发版 run 各自重写清单，最后一写的版本可能只含它自己那两平台（本次实测缺 macos/dmg 与 `SHA256SUMS` 对应行）。`repair-manifest.yml`（`workflow_dispatch`，入参 `tag`）是幂等的，按 SHA256SUMS 重算一次即可，runbook 第 5 步保留该兜底。
- **本机 D: 盘下的 git 锁删不掉**：`.git` 下 0 B 的 `index.lock` / `HEAD.lock` 等用 `[IO.File]::Delete` 与 `cmd /c del` 都返回成功但文件仍在（第二次踩），只有 `[IO.File]::Move` 改名有效（`zz2-*` / `zz3-*` / `zz4-*` 前缀累积）。台账见 WT-673 / WT-674。

## 11.29 3.0.0（2026-12-24）

**快捷键页从「扫」改「搜」，预设误点可撤回**：筛选项按词拆、忽略空格与 `+`（`ctrl shift m` 也命中 `Ctrl+Shift+M`），动作名 / 键位 / 分组 / 动作 ID 四条全参与；快捷键页 Ctrl+F 落进筛选框，Esc 先清筛选再关窗；键位预设加「撤销上次应用」——应用前存覆盖快照，一键回到上一整套（含显式解绑）。**版本号跳 3.0.0 的原因**：`check_version.py` 除首段外每段 ≤10，2.x 的 MINOR 已到顶。明细见 `docs/release-notes/3.0.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.0.0`；tag `3.0.0`（annotated，tag 对象 `428abe21`）→ `794915e` |
| 上一版 | `2.10.0`（2026-12-24） |
| 前置 | ①`81e4a7d` 的「版本号校验」红：docs 里写了被规则判为非法的版本字面量，`check_version.py` 扫 docs 时会连文档一起判越界，`794915e` 改写成「2.x 的 MINOR 已到顶」后转绿；②macOS 补发这次与主发版同轮自动触发，未出现 2.10.0 那种清单互相覆盖 |
| 发版 | Release run `51462700538`（version / windows / linux / manifest / publish / assert 全绿）；`macOS 产物补发` `51462700482`（macOS 打包 / 追加并重写清单）全绿，同轮完成，无 tag 重指 |
| 资产 | win exe `Palune-3.0.0-win-x64.exe` 65,891,176 B（`296c8daf5db813cc16e91763e83ddaf08ea082ee810262726ffecdbb0fc9f17d`）· msi 88,108,426 B（`27fba610…02cff7f2`）· dmg 70,357,840 B（`18613af12b619eacb2250024cc07b940cf5242e15cc63fbe726b0b29c586a080`）· AppImage 125,606,392 B（`8cb3f71a28135d228bc4146d63832fe76eb4e994053074c46e137c9a057cb9e2`）· deb 109,482,128 B（`bc5b843e…948a51ea0`）· rpm 133,612,849 B（`0c0c4f33…476c45b7`） |
| 清单 | `latest.json` 三平台齐全（windows/nsis 65,891,176、macos/dmg 70,357,840、linux/appimage 125,606,392），三条 `signature.value` 均 88 字符；`SHA256SUMS` 逐资产有行，win exe 行与本机落盘复核一致 |
| 交付包 | `Palune-3.0.0-windows.zip` 65,457,896 B（`82c3d2b0d9760e4a293c23c4e6ffa2352728cc20279c954988a3c269aab982ea`，内含 exe 的 sha256 与 `SHA256SUMS` 的 win 行一致）；`https://aka.doubaocdn.com/s/F6S1VlUNJ8`（GET 200 / 65,457,896 B / `application/zip`，下载后哈希复算相同） |
| 门禁 | 八项 `tools/ci/` + `check_version` + `audit_contrast` 31 对 + `ctest` 26/26 + `--qml-check` 36 文件全绿；CI 覆盖率 76.5%（5434 / 7101） |

流程记录：

- **本地绿≠远端绿：`check_version.py` 会把 docs 一起扫**。`2.11` 这种越界段写进 release-notes 或 HANDOFF 正文，本地跑门禁时文档还没写全，等写完再提交就红在 CI 上。写「为什么跳版本」时不要复述那个非法号，直接说规则与结论。
- **D: 盘 git 锁需要在命令之间留时间差**：改名挪走 `index.lock` 后立刻 `git add` 仍会报「File exists」（同一秒内目录项未失效），隔一次调用或 `Start-Sleep 2` 以上再执行就正常；`refs/remotes/origin/*.lock` 同理，会在 push 后残留。
- **macOS 与主发版同轮触发时，清单不再被覆盖**：这次 `macOS 产物补发` 由 tag push 自动同时起跑，两个 workflow 都改 `latest.json` 但最终三平台齐全，`repair-manifest.yml` 这次没用上——若下次清单缺平台，仍按 §12 第 5 步跑一次。

### 11.29b 机侧取证（补拍 2.10.0 / 3.0.0 的新界面，2026-12-24）

补齐「稿侧渲染 + 机侧截图」两张原图里长期缺的机侧原图（此前卡在桌面锁屏：`CopyFromScreen` 抛「句柄无效」）。链路：`Palune.exe --open <样例> --ui-panel settings --ui-capture <临时图>` + `PALUNE_SETTINGS_PAGE`（0 通用 / 1 播放 / 2 鼠标 / 3 字幕 / 4 音频 / 5 文件关联 / 6 快捷键 / 7 存储 / 8 关于）+ `PALUNE_SHOT_KEEP=1`，再对 HWND 走 `PrintWindow(hwnd, 2)` 抓窗口。**设置窗不是进程的 `MainWindowHandle`**，`tools/qa/screencap.ps1` 的 `-Proc` + `TitleLike` 只过滤 `MainWindowTitle`，抓不到它，要按标题枚举 HWND 再抓。

| 场景 | 结论 |
|---|---|
| 设置 · 快捷键页（71 项 + 预设行 + 筛选框） | 通过 |
| Ctrl+F → 筛 `ctrl shift` | 通过：命中 6 / 71（Ctrl+Shift+V/M/Q/O/S/C），按词拆、忽略空格与 `+` 的规则实机生效 |
| 应用 mpv 预设 | 通过：出现「撤销上次应用（回到「Palune 默认」）」与行内「默认」按钮；`Up` = 快进 60 秒、`0` = 音量 +5，与 mpv 一致 |
| 设置 · 鼠标页 | 通过：单击 / 双击 / 滚轮 / 滚轮步长 / 侧键 / 右键菜单六项齐全，点一下即生效 |
| OSD 实机 | **不通过**，见下 |

OSD 实机缺陷（3.0.0 带出，待修）：

- **左侧图标全缺**：`AdjustOsd` 的 `iconSource` 直接吃 `WindowController::showOsd()` 传进来的裸文件名（`seek-forward.svg` / `seek-back.svg` / …），QML 按组件所在目录解析成 `qrc:/qml/components/seek-forward.svg`；每次调节日志都打 `QML QQuickImage: Cannot open: qrc:/qml/components/seek-forward.svg`。图标位留白、没有图形，与「左图标 + 中细轨 + 右数值」的规格不符。
- **读数可越过时长**：8 秒样例上按 mpv 的 `Up`（+60 秒）时 OSD 显示 `01:08 / 00:08`——进度条比例夹到了 0–1，文字没按 `duration` 夹取。

## 11.30 3.0.1（2026-12-24）

**OSD 两条实机缺陷修复**：①左侧图标恢复——触发点只给裸文件名，界面按组件目录相对解析成 `qrc:/qml/components/*.svg`，那儿没有图；现在在 OSD 唯一出口补 `qrc:/resources/icons/` 前缀。②seek 读数按总长夹取——8 秒样例按 +10 秒曾显示 `00:18 / 00:08`，现在读数与轨同一套边界，停在片尾那一刻。明细见 `docs/release-notes/3.0.1.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.0.1`；tag `3.0.1`（annotated）→ `312bbbc` |
| 上一版 | `3.0.0`（2026-12-24） |
| 改动 | `src/window/WindowController.cpp`（`osdIconSource()` 统一补前缀 + `showSeekOsd()` 夹取）、`VERSION`、`docs/release-notes/3.0.1.md` |
| 发版 | Release run `51485632439`（version / windows / linux / manifest / publish / assert 全绿）；`macOS 产物补发` `51485632440`（macOS 打包 / 追加并重写清单）全绿 |
| 资产 | win exe `Palune-3.0.1-win-x64.exe` 65,891,434 B（`94af1bd8f55e3e1a30f66f682cfe4365aa36d54c09ba40018fd6c3af14c9dffe`）· msi 88,108,426 B（`bcb1e710…68be858d`）· dmg 70,358,073 B（`bf0eb2a0…d551e8d704`）· AppImage 125,606,392 B（`a41a6ca5…4b7bbc6e`）· deb 109,479,660 B（`24169e37…f85875674`）· rpm 133,614,323 B（`c6f98add…e4a234011`） |
| 清单 | `latest.json` 三平台齐全（windows/nsis 65,891,434、macos/dmg 70,358,073、linux/appimage 125,606,392）；`SHA256SUMS` win exe 行与本机落盘复核一致 |
| 交付包 | `Palune-3.0.1-windows.zip` 65,458,205 B（`c2bb2972fd2d32b985a86c0c9ca7cb07ad0b19b2874c5f0c17d6fc065b415e43`）；`https://aka.doubaocdn.com/s/FKQAuNYiNB`（GET 200 / 65,458,205 B / `application/zip`，远端哈希复算相同） |
| 门禁 | 七项 `tools/ci/` + `check_version` + `audit_contrast` 31 对 + `ctest` 26/26 全绿；CI 五项（含 Windows/Linux 构建）全绿 |
| 机侧验证 | 3.0.1 构建产物实机快进：图标位出现 ↻ 图形、读数 `00:08 / 00:08`、轨满格；日志不再出现 `qrc:/qml/components/*.svg` 的 `Cannot open` |

流程记录：

- **图标类缺陷靠日志坐实**：`QML QQuickImage: Cannot open: <解析后的路径>` 一行就把「相对解析到组件目录」写明了，比对着留白猜快得多；同类「资源不显示」先翻日志再看 QML。
- **push tag 会撞网络抖动**：一次 `Recv failure: Connection was reset` 之后 `ls-remote` 也连不上，重试循环里出现了误导性的 `Everything up-to-date`；判定必须以 GitHub API 的 `git/ref/tags/<tag>` 是否 200 为准，别信本地 push 的输出。

## 11.31 3.1.0（2026-12-24）

**设置页观感重构 + 鼠标页/OSD 设置项补全**：枚举项从「每档一个按钮」收成一块底槽多格（选中格填色），同页右边界钉死；「参数」链接并进「?」浮层；新增页内分组小标题，鼠标页重排成四段并补「滚轮方向 / 滚轮进度步长 / 唤出」三行，「控制条自动隐藏」从通用页搬来；OSD 加「边距」三档（`osdInset` 32/56/88）。明细见 `docs/release-notes/3.1.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.1.0`（MINOR，加功能） |
| 上一版 | `3.0.1`（2026-12-24） |
| 改动 | `qml/components/SettingSegments.qml`（底槽分格重写，`slotWidth`/`implicitWidth`）、`SettingRow.qml`（参数并入 ? 浮层）、新增 `SettingGroupHead.qml`、`qml/SettingsPanel.qml`（鼠标页四组 + OSD 边距行）、`qml/Main.qml`（滚轮方向/步长、唤出闸门、OSD 边距）、`qml/tokens/Tokens.qml`（`osdInset`）、`src/settings/Preferences.{h,cpp}`（四字段）、`tests/unit/tst_preferences.cpp`、`i18n/palune_en_US.ts|.qm`、`CMakeLists.txt`、`VERSION`、`docs/release-notes/3.1.0.md` |
| 门禁 | 七项 `tools/ci/` + `check_version` + `audit_contrast` 31 对 + `ctest` 26/26 全绿；i18n 994 条、`.ts ↔ .qm` 一致；`--qml-check` 0 错 0 警告 |
| 机侧验证 | 设置 · 鼠标页（深/浅）、设置 · 播放页（深）三张原图；播放页四块底槽宽度正常（此前塌成 4px 竖线） |
| 发版 | tag `3.1.0`（annotated → `f17042e`）；Release run `51515509155`（version / linux / windows / manifest / publish / assert 六 job 全绿）+ `macOS 产物补发` `51515509012`（打包 / 追加并重写清单）全绿 |
| 资产 | win exe `Palune-3.1.0-win-x64.exe` 65,895,714 B（`38dbc657fb69b0180d4b3b5d904a7ee5928e64505cc1ef8e7cbd377e1d63e319`）· msi 88,112,522 B（`88cbc1ae…d3812764`）· dmg 70,290,614 B（`f27a4774…98e72d43`）· AppImage 125,610,488 B（`88892f19…33863459`）· deb 109,473,466 B（`e975286c…3e2149d`）· rpm 133,620,198 B（`0d960f02…0c795a723`） |
| 清单 | `latest.json` 三平台齐全（windows/nsis 65,895,714、macos/dmg 70,290,614、linux/appimage 125,610,488）；`SHA256SUMS` win exe 行与本机落盘复算一致 |
| 交付包 | `Palune-3.1.0-windows.zip` 65,462,467 B（`8bca6911979919136f4ff2f50ae1f99a3ffe5593aa2da600595d0c39b1e7aff2`）；`https://aka.doubaocdn.com/s/4YVUdcv6sF`（GET 200 / 65,462,467 B / `application/zip`，远端哈希复算相同） |
## 11.32 3.2.0（2026-12-24）

**设置页统一控件列**：同页所有行共用一条 320 宽的控件列，底槽 / 下拉 / 滑杆满列（左右各一条线），步进器与开关在列内右对齐；`SettingRow.controlWidth` + `slotWidth` 契约实现，102 处调用点不改。顺带修页锚点注释编号错乱。明细见 `docs/release-notes/3.2.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.2.0`（MINOR，加功能） |
| 上一版 | `3.1.0`（2026-12-24） |
| 改动 | `qml/components/SettingRow.qml`（`controlWidth` + 控件槽改固定宽容器 + `applyControlColumn()`）、`SettingSelect.qml` / `SettingSlider.qml`（补 `slotWidth`）、`qml/tokens/Tokens.qml`（`settingControlW`）、`qml/SettingsPanel.qml`（页锚点编号）、`tools/qa/settings/rows320.qml`（稿侧渲染台）、`VERSION`、`docs/release-notes/3.2.0.md` |
| 门禁 | 七项 `tools/ci/` + `check_version` + `audit_contrast` 31 对 + `ctest` 26/26 全绿；i18n 994 条不变；`--qml-check` 37 文件 0 错 0 警告 |
| 机侧验证 | 设置 · 字幕页、设置 · 播放页（3.2.0 产物）：底槽左端统一、下拉满列、步进器右端对齐，无溢出 |
| 发版 | tag `3.2.0`（annotated → `480228c`）；Release run `51525372819` 六 job 全绿；macOS 补发首轮 `51525373086` 的打包 job `cancelled`，`rerun` 后同 id 全绿并重写清单 |
| 资产 | win exe `Palune-3.2.0-win-x64.exe` 65,896,512 B（`d4117681876d73baceadff8901f4d66c473f0749729d37dc0166d7d79d65f7c9`）· msi 88,112,522 B（`02b56ece…37bea792`）· dmg 70,355,350 B（`cf941852…d988b`）· AppImage 125,614,584 B（`4d859d1c…eade446`）· deb 109,474,502 B（`7c5cc625…1fa14`）· rpm 133,622,565 B（`01da6b74…85dcd`） |
| 清单 | `latest.json`（3,929 B）三平台齐全（windows/nsis 65,896,512、macos/dmg 70,355,350、linux/appimage 125,614,584）；`SHA256SUMS`（1,351 B）win exe 行与本机落盘复算一致 |
| 交付包 | `Palune-3.2.0-windows.zip` 65,463,164 B（`ada590dedd67f5ab9960bff0bdc22ca5f6698993a56b013f030ac62923e54857`）；`https://aka.doubaocdn.com/s/iAuLVyXE8B`（GET 200 / 65,463,164 B / `application/zip`，远端哈希复算相同） |

## 11.33 3.3.0（2026-12-24）

**设置页行内间距收口**：标签与控件之间那段空隙以前随窗口宽度长——1500 宽下字幕页到 526px，扫一行要横跳半个屏幕。现在内容列封顶 660（260 标签 + 80 空隙 + 320 控件）、标签列钉 260，且只在「真放得下」时才钉，窄窗与 3.2.0 完全一致。快捷键页与分组小标题两处经比稿后定为不改。明细见 `docs/release-notes/3.3.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.3.0`（MINOR，加功能） |
| 上一版 | `3.2.0`（2026-12-24） |
| 改动 | `qml/tokens/Tokens.qml`（`settingContentMaxW: 660`、`settingLabelW: 260` 含判据注释）、`qml/SettingsPanel.qml`（`contentColumn.width` 封顶）、`qml/components/SettingRow.qml`（`labelWidth` / `pinned` / `labelW` 三处绑定切换）、`tools/qa/settings/rows330.qml`（稿侧渲染台）、`VERSION`、`docs/release-notes/3.3.0.md` |
| 门禁 | 七项 `tools/ci/` + `check_version` + `audit_contrast` 31 对 + `ctest` 26/26 全绿；i18n 994 条不变；`--qml-check` 37 文件 0 错 0 警告 |
| 机侧验证 | 设置 · 字幕页 1500 宽（标签 / 问号 / 控件三列成三条竖线）、设置 · 播放页 1500 宽（`HDR 色调映射（BT.2390）` 完整不截断）、设置 · 字幕页 默认 1000 宽（零回归对照，与 3.2.0 排布一致） |
| 发版 | tag `3.3.0`（annotated → `f9e6b9e`）；Release run `51535885007` 六 job 全绿；`macOS 产物补发` `51535884941` 两 job 全绿并重写清单 |
| 资产 | win exe `Palune-3.3.0-win-x64.exe` 65,897,751 B（`1606fe0ee02f6bf9c7b0a9256dd81a05e2299d37e28adf868bf9c9852be7a9fd`）· msi 88,112,522 B（`b91b6cbd…a5b3b5d21`）· dmg 70,357,729 B（`9f37b70e…e06d37d603`）· AppImage 125,614,584 B（`b432a3a2…65f50dc3d`）· deb 109,484,674 B（`2e44364b…9c32c0c`）· rpm 133,625,458 B（`a3f97318…012c238d1377`） |
| 清单 | `latest.json`（3,818 B）三平台齐全（windows/nsis 65,897,751、macos/dmg 70,357,729、linux/appimage 125,614,584）；`SHA256SUMS`（1,351 B）win exe 行与本机落盘复算一致 |
| 交付包 | `Palune-3.3.0-windows.zip` 65,464,442 B（`a63a18ccf1ead3c8433a5d218d9eee268408154754b144430081dcb32300691d`）；`https://aka.doubaocdn.com/s/hHSOS0YlOf`（GET 200 / 65,464,442 B / `application/zip`，远端哈希复算相同） |

流程记录：

- **钉列宽会在三栏默认窗口踩空**：稿侧渲染台按 1500 宽出图看不出问题，落到机侧默认 1000 宽（内容列只有 492）时标签列被压到 124，`HDR 色调映射（BT.2390）` 截成「HDR 色调映…」。数值迭代到第三版才加了 `pinned` 门槛（标签列 + 控件列 + 16 真放得下才钉），稿侧看不见的窗口宽度约束要靠机侧取值暴露。
- **比稿要能得出「不改」**：快捷键页与分组小标题都出了比稿，结论是保持原样——比稿的价值不只在于选出新方案，也在于给「不动」一个可核对的依据，避免下轮重复讨论。
## 11.34 3.4.0（2026-12-24）

**设置页全局搜索**：十页 102 个设置项，以前只能按页找。搜索框常驻顶栏右侧、「关闭」之前（260 宽），按词拆「与」匹配，命中标签 / 配置键 / 说明 / 页名；结果按相关度排序（标签 > 页名 > 配置键 > 说明），点一下切页 + 滚到行 + 标签染强调色 1.6 秒复位。窄窗与胶囊弹窗形态不提供搜索框。明细见 `docs/release-notes/3.4.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.4.0`（MINOR，加功能） |
| 上一版 | `3.3.0`（2026-12-24） |
| 改动 | `qml/SettingsPanel.qml`（搜索索引 / 匹配加权 / 结果面板 / 顶栏 `searchField` / `searchPanel`）、`qml/SettingsWindow.qml`（Esc 三级 + `Ctrl+F` 双出口）、`qml/components/SettingRow.qml`（`isSettingRow` / `highlighted`）、`src/app/main.cpp`（`--settings-query` 进取值参数白名单）、`i18n/palune_en_US.ts`（+3 条）、`tools/qa/settings/search340.qml`（三版比稿渲染台）、`VERSION`、`docs/release-notes/3.4.0.md` |
| 门禁 | 七项 `tools/ci/` + `check_version` + `audit_contrast` 31 对 + `ctest` 26/26 全绿；i18n 997 条（+3）；`--qml-check` 37 文件 0 错 |
| 机侧验证 | 设置 · 搜索「字幕」21 项（相关度排序后字幕页在最前）、搜索「字幕 延迟」2 项（多词「与」匹配）、搜索「zzzz」空态、默认态（搜索框常驻、不挤压「关闭」） |
| 发版 | main CI `51554334974` 绿 → tag `3.4.0`（annotated → `7ff969f`）；Release run `51555635428` 六 job 全绿；`macOS 产物补发` `51555635524` 两 job 全绿并重写清单 |
| 资产 | win exe `Palune-3.4.0-win-x64.exe` 65,902,669 B（`08c542774fe12893b8ca14360fb1dd8de27f9fc8367c911d6bdd2f7f3f575151`）· msi 88,120,714 B（`f2d97fdb…affd98dbd`）· dmg 70,363,642 B（`7f4c015d…5b22d0c`）· AppImage 125,618,680 B（`c979193e…2226a5bb`）· deb 109,475,236 B（`b49831ef…ce0fd8f59`）· rpm 133,638,633 B（`44f9f954…13866d46`） |
| 清单 | `latest.json`（3,838 B）三平台齐全（windows/nsis 65,902,669、macos/dmg 70,363,642、linux/appimage 125,618,680）；`SHA256SUMS`（1,256 B）win exe 行与本机落盘复算一致 |
| 交付包 | `Palune-3.4.0-windows.zip` 65,469,347 B（`8abec18f64af0b7ab07cd0d822262f45f315d7440d59cbbd5ef783883b8cb500`）；`https://aka.doubaocdn.com/s/ixjPi1sWtE`（GET 200 / 65,469,347 B / `application/zip`，远端哈希复算相同） |

流程记录：

- **`lupdate` 不能拿来直接刷 `.ts`**：`lupdate qml src -ts` 报「123 new / 834 existing」，把 46 条本来有译文的串（媒体库空态、音轨/字幕提示等）判成 `unfinished`，等于静默让英文界面半残。本轮改为还原 `.ts`、只手工追加 3 条新串（`搜索设置项` / `「%1」· %2 项结果` / `没有匹配的设置项。清掉搜索可以看全部。`），`build_qm.py` 重编后 `check_i18n.py` 0 缺失 0 未完成。`清除` 早有条目，直接复用。
- **`Component.onCompleted` 一个对象只能有一处**：`SettingsPanel` 根对象原本已有 `Component.onCompleted: recomputeTabWidths()`，新加第二个之后整个面板变成 `Type SettingsPanel unavailable`（`Property value set multiple times`），设置窗直接打不开。`--qml-check` 才抓得到（单文件 `qmllint` 看不出跨属性重复）。改法是把建索引并进原有那一处。
- **`TextField.text` 的单向绑定会被用户输入打断**：`text: panelRoot.searchText` 在用户敲过字之后就不再跟随 `searchText`，`clearSearch()` 只清变量会让输入框留着旧词。清搜索必须连 `searchField.text` 一起抹掉。
- **相关度不加权就等于没排序**：按索引顺序出结果时搜「字幕」，播放页里仅在说明文字里提到字幕的「裁切下边 / 饱和度 / 锐化」会排在字幕页真正的「字号 / 颜色 / 字体」前面，看着像搜错。按「标签 4 · 页名 3 · 配置键 2 · 说明 1」加权、同分保持页序行序。
- **自绘优先于复用不听话的图标**：`chevron-down.svg` 描边写死 `#e8eaee`，浅色主题下当右向箭头用会看不见；结果行箭头改成两笔 45° 矩形自绘，跟搜索框放大镜同一套画法。
- **走查钩子要同步登记参数白名单**：`--settings-query <词>` 不进 `main.cpp` 的 `valueFlags` 时，词会被当成待打开文件，与 `--open` 抢 `openPath`。

## 11.35 3.5.0（2026-12-24）

**设置页搜索可达性收口**：3.4 留下的两个边界补完。① 窄窗（宽 < 720 或高 < 520）与 C 胶囊弹窗顶栏放不下 260 宽输入框，改在同一位置放放大镜，点开或 `Ctrl+F` 时顶栏整行换成输入条 + 「取消」，标题与关闭让位；拉宽窗口自动回到常驻框。② 结果行 44 → 56 两行：标签 + 说明摘要，解决同页近似标签（延迟 / 第二字幕延迟）分不清。③ 键盘 `↑↓` 选中项滚动跟随（最小滚动量），此前只改底色不滚动，选到第 12 条就看不见选中项。明细见 `docs/release-notes/3.5.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.5.0`（MINOR，加功能） |
| 上一版 | `3.4.0`（2026-12-24） |
| 改动 | `qml/SettingsPanel.qml`（`searchExpanded` / `searchExpandedNow` / `searchShown` / `searchRowH` / `collapseSearch` / `ensureSearchRowVisible` / 顶栏放大镜与取消 / 结果行两行）、`qml/SettingsWindow.qml`（Esc 四级 + `Ctrl+F` 单出口）、`src/app/main.cpp`（`--settings-search-select` 进取值参数白名单）、`tools/qa/settings/search350.qml`（三版窄窗入口 + 两种结果行比稿渲染台）、`VERSION`、`docs/release-notes/3.5.0.md` |
| 门禁 | 七项 `tools/ci/` + `check_version` + `audit_contrast` 31 对 + `ctest` 26/26 全绿；i18n 997 条（无新增，「取消」复用 SettingsPanel 既有条目）；`--qml-check` 37 文件 0 错 |
| 机侧验证 | 窄窗 560×470 常态（顶栏放大镜 + 关闭）、窄窗展开态（整行输入条 + 取消 + 两行结果 21 项）、宽窗 1020×660 搜索态（常驻 260 框不展开，两行结果）、选中项 `--settings-search-select 11` 滚动跟随（列表已滚至「字幕编码」起，选中「阴影」完整可见并高亮） |
| 发版 | main CI `51566913718` 绿 → tag `3.5.0`（annotated → `9fbaa95`）；Release run `51569312506` 六 job 全绿；`macOS 产物补发` `51569312525` 两 job 全绿并重写清单 |
| 资产 | win exe `Palune-3.5.0-win-x64.exe` 65,905,460 B（`2d8ecece7e521edefb9f9ce8a40e3cc212a8428c4fa41b8cf248026b51dc6893`）· msi 88,120,714 B · dmg 70,365,472 B · AppImage 125,618,680 B · deb 109,500,178 B · rpm 133,638,842 B |
| 清单 | `latest.json`（3,775 B）、`SHA256SUMS`（1,351 B）win exe 行与本机落盘复算一致 |
| 交付包 | `Palune-3.5.0-windows.zip` 65,472,189 B（`3a3a49c7f3304e9b609d411f2d5f5757f5be7cf708f6e009d78e9e79289a7ba4`）；`https://aka.doubaocdn.com/s/VfuQreU102`（GET 200 / 65,472,189 B / `application/zip`，远端哈希复算相同） |

流程记录：

- **`searchExpanded` 不能直接控顶栏可见性**：`Component.onCompleted` 里判 `!panelRoot.searchInline` 决定是否展开时，首帧 `narrow` 还没定型（宽度未应用），窄窗判断为真 → 宽窗 `--settings-query` 抓出来是一整行输入条、`关闭` 被藏起来。改为派生属性 `searchExpandedNow = !searchInline && (searchExpanded || searchActive)`：宽窗永远不展开，窄窗拖宽后残留的 `searchExpanded` 也不会误伤。
- **`Timer` 只赋 `value` 不会自己跑**：`--settings-search-select` 钩子写完设了 `value` 却忘了 `start()`，两次抓图字节数接近、画面一模一样，差点记成「滚动跟随没生效」。按键必须显式 `start()`。
- **钩子落地要等列表把高度算出来**：`Component.onCompleted` 那一帧 `searchFlick.height` 还是 0，`ensureSearchRowVisible` 算不出该滚到哪。改为 200ms `Timer` 落地 + 函数内 `height <= 0` 直接跳过。
- **行内垂直对齐不要逐项写 `topMargin`**：两行结果的页名、标签、摘要原按 12 / 10 / 3 手写偏移，既触发 `design_tokens` 的间距裸写判据，行长一变还要全部重算。改成 `Column`（页名 + 标签同一 `Row`，摘要缩进）+ 整列 `verticalCenter`，箭头用 `verticalCenter: resultLabel.verticalCenter` 跟标签走。
- **`PrintWindow` 抓 Qt Quick 窗口不全**：`PW_RENDERFULLCONTENT` 对 Palune 设置窗只能拿到左上局部、顶栏空白；`CopyFromScreen` 在本机会话报「句柄无效」。这条链路上唯一稳的是应用自身的 `--ui-capture`，所以键盘滚动跟随才需要 `--settings-search-select` 这类可预置状态的钩子来取证。

## 11.36 3.6.0（2026-12-24）

**键位预设扩到六档 + 预设入口改下拉**：用户提「快捷键加主流播放器预设，方便从别家换过来」。品牌门禁硬禁三个竞品名，所以按**键位习惯**命名做两档真增量。① `media` 档：播放/暂停、上一集、下一集、停止走四个系统媒体键——此前 `ActionRegistry` 的白名单压根不认 `Media*` token，媒体键**存不进也读不出**，这档是新能力不是新皮肤。② `jkl` 档：J 后退 10 秒 / K 播放暂停 / L 前进 10 秒，循环键解绑。③ 预设入口从单行底槽（4 格）改下拉 `SettingSelect`：六档塞一行每格只剩 79 宽、中文标签折行，两行三列被用户否掉，下拉牺牲一次点击换干净。④ 切完给差异摘要「共改 N 项 · 另外 M 项与出厂一致」，手改过的项被覆盖时给红字回执 + 撤销。明细见 `docs/release-notes/3.6.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.6.0`（MINOR，加功能） |
| 上一版 | `3.5.0`（2026-12-24） |
| 改动 | `src/ui/ActionRegistry.cpp`（`keyToken()`/`parseKeySpec()` 双向加七个媒体键、`presetTable()` 4 → 6 档、`platformKeySpec()` 换算）、`src/settings/Preferences.h/.cpp`（`keyPresetOverwritten()` + `m_presetOverwritten`、`keyPresets()` 行加 `total`、`applyKeyPreset()` 记快照并算被冲掉的手工键、`undoKeyPreset()` 清回执）、`qml/SettingsPanel.qml`（预设改 `SettingSelect`、差异摘要、红字回执、`hasCustomKeys`/`overwrittenKeys`/`canUndoPreset` 派生、键位列 92 → 124、撤销与全部恢复默认并入同一 `RowLayout`）、`src/app/main.cpp`（`--settings-preset` / `--settings-preset-dirty` 进取值参数白名单）、`i18n/palune_en_US.ts`/`.qm`、`tests/unit/tst_actions.cpp`、`tests/unit/tst_preferences.cpp`、`tools/qa/settings/keypresets360.qml`、`docs/release-notes/3.6.0.md`、`VERSION` |
| 门禁 | 七项 `tools/ci/` + `check_version` + `audit_contrast` 全绿；`check_i18n.py` 报 9 条缺失后手工补进 `.ts` 并重编 `.qm`（114,871 B / 1006 条）；`ctest` 26/26；`--qml-check` 0 错 |
| 机侧验证 | 四张：出厂态（无摘要无按钮）、应用 JKL（共改 4 项 + 撤销）、脏配置 + 媒体键（红字「覆盖了 1 项键位：快进 10 秒」、`MediaTogglePlayPause` 完整不截断、撤销与全部恢复默认并排）、下拉展开（六档一列、选中打勾） |
| 发版 | main CI `51582301577` 绿 → tag `3.6.0`（annotated → `b458fbf`，tag 对象 `a022355`）；Release run `51584374162` 六 job 全绿；`macOS 产物补发` `51584374146` 两 job 全绿 |
| 资产 | win exe `Palune-3.6.0-win-x64.exe` 65,910,440 B（`a87c7316b2a1120e350da408b81ab1da4217bb1462385e079d912a741cf6b6b6`）· msi 88,128,906 B（`8d6d52dbfa399ab5c70b9e70011bbf49dbe106e795709d35fcae25d2ade0d152`）· dmg 70,342,489 B · AppImage 125,626,872 B · deb 109,498,764 B · rpm 133,634,745 B |
| 清单 | `latest.json`（3,831 B）、`SHA256SUMS`（1,351 B）win exe 行与本机落盘复算一致 |
| 交付包 | `Palune-3.6.0-windows.zip` 65,477,203 B（`a864c4d784c05bdbbfc197e0d409933905bc1f91156f2943873f015f83ac70ae`）只含官方 exe；`https://aka.doubaocdn.com/s/AGwVMNILdZ`（GET 200 / 65,477,203 B / `application/zip`，远端哈希复算相同） |

流程记录：

- **媒体键要白名单两处同步**：`keyToken()` 管序列化、`parseKeySpec()` 管解析，只补一处会变成「设置存得进、启动读不出」，而且失败是静默的（该键位直接回到默认）。加键时两处一起改，`tst_actions` 的 roundTrip 要覆盖到。
- **覆盖回执不能用 `activeKeyPreset()` 反推「上一个预设」**：用户手改任意一项后它就返回 `custom`，于是全部差异都被算成手工改动（12 项 vs 期望 1 项）。改为按**匹配度取最像的一档**：遍历预设表，把「覆盖表里与该档期望一致的项数」计分，最高者胜出，全不匹配时胜出的是出厂档。
- **`prefs.keyRows().some(...)` 这种直接调 C++ 普通函数的绑定只求值一次**：点完预设说明行不出现，看起来像「note 逻辑写错」，实际是绑定没有可观察依赖。改成派生属性并在内部先读 `keyTick`，`keyTick` 由 `onPreferencesChanged` 递增。同族失效（`visible`/`text` 直接吃函数返回值）已扩写进台账 DT-1908。
- **写死的档数断言会变成发版阻力**：`tst_preferences` 里 `presets.size() == 4` 在加档后红了，这是本轮唯一一次全量红。数量断言改成与 `presetTable()` 的返回长度对比，或直接断具体 id 列表。
- **分发 zip 不要 `CreateFromDirectory` 压累积目录**：交付包第一次压出来 130,978,568 B，里面混进了上一次失败落盘的 `Palune-3.6.0-windows.zip`（65 MB）——而它「失败」的原因正是压包进程正在读目标文件本身。正确做法是先删源目录里的同名 zip，再按单文件 entry 写（`CreateEntryFromFile`），只打官方 exe。
## 11.37 3.7.0（2026-12-24）

**主界面最近播放重做 + 播放历史合成一份账**：用户一轮提五件——设置里清除历史主界面不跟着清、主界面只留最近几条且每条要能续播/删除、文字溢出、主界面两枚入口与整体设计不协调、设置历史项太多只该留「保存播放历史」+「排除文件夹」。用户选 H3（首条 72 高突出 + 后两条 40 行 + 两入口挪卡片右上角），选它的理由是「整个界面几乎全是文字，可视化太少」，因此真缩略图是硬要求。① 两套历史合账：`clearRecentFiles()` 一次清 `files.recent` + `resume.<sha1>` + `watch-history.json` 三份。② `historyAllowed()` 成唯一判定入口，开关与排除目录同时管住「进最近列表」与「留续播位」。③ 缩略图靠播放中抓帧落 `configDir/thumbs/`，不是缩略图库。④ 设置存储页拆「缓存与索引占用 / 播放历史 / 配置文件」三段，历史块只留开关 + 添加文件夹 + 排除项 + 清除。明细见 `docs/release-notes/3.7.0.md`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.7.0`（MINOR，加功能） |
| 上一版 | `3.6.0`（2026-12-24） |
| 改动 | `src/settings/Settings.h/.cpp`（`historyEnabled`/`historyExcludes`/`historyAllowed`/`clearResumePositions`）、`src/window/WindowController.h/.cpp`（`clearRecentFiles` 改返回 int 并三份同清、`historySaving`/`historyExcludes` 属性、`addHistoryExclude`/`removeHistoryExclude`、`tryCaptureThumbnail`/`thumbnailPathFor`、`recentFiles()` 补 `positionText`/`durationText`/`progress`/`finished`/`coverPath`）、`qml/components/EmptyState.qml`（全文重写）、`qml/SettingsPanel.qml`（存储页三段）、`qml/tokens/Tokens.qml`（`emptyRecentPrimaryH`/`emptyRecentRowH`）、`i18n/palune_en_US.ts`/`.qm`、`tests/unit/tst_settings.cpp`、`tools/qa/home/homehistory370.qml`、`docs/release-notes/3.7.0.md`、`VERSION` |
| 门禁 | 七项 `tools/ci/` + `check_version` + `audit_contrast` 全绿；`ctest` 26/26（`-j 1`，并行会随机红 `subtitle_autoselect`）；`check_qml.ps1` 37 文件 0 结构性错误；i18n 新增 16 条后重编 116,820 B / 1021 条 |
| 机侧验证 | 空态深色 2360×1400：三条真封面（三条来自真实视频抓帧）、三条均带 2px 进度轨、首条 104×59、右上两枚 28 图标；设置·存储 2000×1400：三段小标题 + 开关 + 添加文件夹 + 排除项行 + danger 清除 |
| 发版 | main CI `51603174218` 绿 → tag `3.7.0`；Release run `51604930920` 六 job 全绿；`macOS 产物补发` `51604930851` 两 job 全绿并重写清单 |
| 资产 | win exe `Palune-3.7.0-win-x64.exe` 65,919,247 B（`dad70b0d4a44602293763b05b9c321633375ea36c8f69e9081601ede18c13fb9`）· msi 88,137,098 B（`09a62714d16d6360990fb03a83050e9ca6cb49dfb2bf1e9ca1bd6dee38413ce8`）· dmg 70,348,664 B · AppImage 125,635,064 B · deb 109,507,432 B · rpm 133,659,726 B |
| 清单 | `latest.json`（3,785 B）、`SHA256SUMS`（1,351 B）win exe 行与本机落盘复算一致 |
| 装-启-卸 | 本机对官方 exe 跑 `tools/release/verify_windows_install.ps1`：静默装到 `C:\PaluneVerify`、15 项文件 + `bin\qml` 全在、开始菜单/桌面三项快捷方式指向正确、A/B 两主题各起一次窗（`qmlCheckExitCode` 0 / 37 文件）、卸载后目录与快捷方式全消失，`verdict` = `PASS` |
| 交付包 | `Palune-3.7.0-windows.zip` 65,485,952 B（`6c0aa11fc50640277ac5a351588eeef45c1e5040f869a94190697fcbaf0e7d5c`）只含官方 exe；`https://aka.doubaocdn.com/s/yx0rPUlvOG`（GET 200 / 65,485,952 B / `application/zip`，远端哈希复算相同） |

流程记录：

- **`QFileInfo("C:/…")` 在 Linux 上是相对路径**：`historyAllowed()` 里排除项只做了分隔符转换、没做绝对化，测试写的 `C:/media/...` 在 Linux 被拼到工作目录，两边两个坐标系，CI 单测红而本机（Windows）全绿。修法是排除项与目标都走 `QFileInfo(x).absoluteFilePath()` 再比；测试路径改用 `QTemporaryDir` 现场生成，一次消掉平台差异。
- **`HoverHandler` 没有 `containsMouse`**：那是 `MouseArea` 的属性，`HoverHandler` 用 `hovered`。写成 `containsMouse` 时 qmllint 报 `[missing-property]`，运行时不报错、悬停高亮静默失效——门禁红反而帮抓了一个真 bug。另：这条本地 `check_qml.ps1` 没报、只有 CI 的 Windows job 报，本地绿不能替远端绿。
- **QML 里给 delegate 属性取名 `item` 会被 `.item.` 文本判据误伤**：`check_qml.ps1` 用 `.item.` 正则扫 `Loader.item` 成员访问，13 处 `row.item.xxx` 全被当成可疑取值。改属性名 `record` 即消，判据本身不动。
- **`ctest` 并行会随机红**：`-j2` 或默认并行时 `subtitle_autoselect` 偶发失败（单跑 1.88s 通过），属测试资源配置冲突的 flaky，与本轮改动无关。发版前的全量回归固定 `-j 1`，26/26 稳定。
- **缩略图门槛是「愿意等」换来的**：只本地文件、过 `historyAllowed`、时长 ≥8s 且 position ≥5s、`m_thumbTriedKey` 保证一次播放只试一次。第四个取证素材播到 16 秒 position 仍未过 5 秒（解码卡住），记成不可用素材而不是代码问题——抓帧门槛低到 0 会让每部片开头都截一张黑场。

## 11.38 3.8.0（2026-12-24）

**播放封面进账 + 发行说明补英文**：不新增播放能力，把 3.7.0 留下的两处「看不见的账」补齐。① 封面缓存落在 `configDir/thumbs`，而 `storageUsage()` 只统计 `library/thumbs`，所以封面一路涨、设置页一直显示 0：`Settings` 新增 `coverCacheMaxBytes()`（200 MB 写死，不进设置页）/`pruneCoverCacheIn(dir,maxBytes)`（静态纯函数，只认 `*.jpg`，`QDir::Time|QDir::Reversed` 最旧优先）/`pruneCoverCache()`/`clearCoverCache()`；抓帧成功后自动淘汰，`clearRecentFiles()` 第四份连带清封面。② 设置·存储摘要行改六项（缩略图 · 播放封面 · 索引 · 日志 · 配置 · 合计），新增「播放封面缓存」行（占用读数 + 上限说明 + danger「清理」），回执走独立 `coverNotice`（写进 `historyNotice` 会挂在「清除播放历史」下面，读起来像清了历史）。③ 英文通道：`gen_manifest.py` 增 `--notes-en-file` 并自动查 `docs/release-notes/<ver>.en.md`，取法（跳标题/发布日期 → 正文首段 → 压一行 → 截 280 字）与 CI 里取中文的 awk 同口径；缺英文时回落 `Palune <ver>`，不再把中文塞进 `notes.en`。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.8.0`（MINOR，加功能） |
| 上一版 | `3.7.0`（2026-12-24） |
| 改动 | `src/settings/Settings.h/.cpp`（`coverCacheMaxBytes`/`pruneCoverCacheIn`/`pruneCoverCache`/`clearCoverCache`、`#include "diag/Log.h"`）、`src/settings/Preferences.cpp`（`storageUsage()` 增 `coversBytes`/`coversText`/`coversLimitText` 并计入合计）、`src/window/WindowController.h/.cpp`（`clearCoverCache` 回调、`clearRecentFiles` 四份、抓帧后 prune）、`qml/SettingsPanel.qml`（摘要六项 + 封面行 + `coverNotice`）、`tests/unit/tst_preferences.cpp`（`coverCachePrunesOldestFirst`）、`tools/release/gen_manifest.py`、`docs/release-notes/3.8.0.md`/`3.8.0.en.md`、`i18n/palune_en_US.ts`/`.qm`、`VERSION` |
| 门禁 | 七项 `tools/ci/` + `check_version` 全绿；`ctest` 26/26（`-j 1`）；`check_qml.ps1` 37 文件 0 结构性错误；i18n 补 6 条后重编 117,726 B / 1027 条 |
| 机侧验证 | 设置·存储 2000×1400 深色：摘要行六项（播放封面 31.3 KB 计入合计 123.9 KB）、「播放封面缓存」行带 danger「清理」、配置目录 `D:\palune-qa\cfg-380`；主界面 2000×1200：三条最近播放各带真实抓帧封面 + 进度轨 + 续播/×，右上「全部 ›」 |
| 发版 | main CI `51614617521` 绿 → tag `3.8.0`；Release run `51616255460` 五 job 全绿（win/linux 五平台资产 + 清单） |
| macOS | **dmg 本轮缺**：跟随 tag 的补发 `51616255341` 与手动补发 `51621571554` 都在 `macOS 打包` 上排队满 15 分钟被 cancel（`conclusion=cancelled`，`追加到 Release 并重写清单` 随之 skipped），是台账 DP-33 那条老毛病；已再 dispatch 一次继续排队，`latest.json` 与 `SHA256SUMS` 要等它成功后才含 dmg |
| 资产 | win exe `Palune-3.8.0-win-x64.exe` 65,920,864 B（`a4ca4f7cdcd8b3249c877aa9079c23838d7c0cc870ffeaf6ceb64d3778e25696`）· msi 88,141,194 B（`c88a7e34a0ca81723c01fff0bdc153c30e35bc2af8c7ce17a89e1c3bae053598`）· AppImage 125,635,064 B · deb 109,510,318 B · rpm 133,658,502 B |
| 清单 | `latest.json`（3,638 B）`notes.zh-CN` 与 `notes.en` 双通道都有内容，`notes.en` 为英文首段截断稿；`SHA256SUMS`（1,256 B） |
| 装-启-卸 | 本机对官方 exe 跑 `tools/release/verify_windows_install.ps1`：静默装、15 项文件 + `bin\qml` 全在、A/B 两主题各起一次窗（`qmlCheckExitCode` 0 / 37 文件）、卸载后目录与快捷方式全消失，`verdict` = `PASS` |
| 交付包 | `Palune-3.8.0-windows.zip` 65,487,608 B（`0b04fb1c348f774fc1ad66b478098849079f9cdbd4fb0530f6d60f8c1d98c6c2`）只含官方 exe；`https://aka.doubaocdn.com/s/vR39DQCdcv`（GET 200 / 65,487,608 B / `application/zip`，远端哈希复算相同；短链不支持 HEAD） |

流程记录：

- **Qt 没有静态的 `QFile::setFileTime(name, dt)`**：只有 `QFileDevice` 的实例方法，写 `QFile::setFileTime` 直接 `error C2039`。按路径改时间必须先 open 再设（台账 DT-1973）。
- **同一次 open 里 `write()` + `setFileTime()` 会被落盘写入时间盖掉**：本机 Windows 全绿、CI Linux 红在 `!QFileInfo::exists(a)`，而淘汰计数是对的——三个文件 mtime 都成了「刚刚」，`QDir::Time|QDir::Reversed` 退化成名字序（且被 Reversed 反转），淘汰的是 c 不是 a。改成写入单独一轮、关档后单独设时间，并在构造不出「最旧在前」时 `QSKIP`（台账 DT-1974）。
- **`cmake -E chdir build-693 ctest` 会报 no such file**：`ctest.exe` 与 `cmake.exe` 同在 VS 的 CMake bin 目录，但不一定在 PATH 里；本机串行回归固定用完整路径 `ctest.exe -C Release --test-dir build-693 -j 1`。
- **英文说明不能靠「中文取到了英文就取到了」**：CI 的 `release.yml` 用 awk 取中文首段、`gen_manifest.py` 用 Python 取英文首段，两套实现必须有同一套规则（跳 `#` 与「发布日期」、空行断段、压一行、截 280 字），否则只会在发布页上看出偏差。这次用 `docs/release-notes/3.7.0`（无 en 文件）与 `3.8.0`（有 en 文件）两种情形各验一遍。

## 11.39 3.9.0（2026-12-25）

**动效底座 + 四个高频交互 + 系统减动效**：不新增播放能力，把散落的时长收成 DPP 七档并让面板/队列/控制条/OSD 真正动起来。① 令牌层：`motionDur0…motionDur6`（0/80/120/160/200/260/320，乘 `motionScale`）+ `easingStandard/Enter/Exit` 三曲线（`Easing.Bezier` + `easingStandardCurve/EnterCurve/ExitCurve` = `.2,0,0,1` / `0,0,.2,1` / `.4,0,1,1`），旧名 `durationFast/Normal/Slow` 降为别名并全量改调用点（9 处）。② 系统闸：`Preferences::systemReduceMotion` 读 `SPI_GETCLIENTAREAANIMATION`（读失败按已关处理），`motionScale` 改为 `off || systemReduceMotion ? 0 : reduced ? 0.55 : 1`。③ `UiStateStore::chromeReveal`（0..1，`qBound` + `qFuzzyCompare` 去抖）只存值；`Main.qml` 用 `chromeFader` 一个 Behavior 驱动它，三套布局只读它算 `opacity` 与 `Translate`。④ 四处交互：设置/媒体库整页进 dur-5+enter+上浮 10px / 出 dur-4+exit+下沉 6px；队列侧栏进 dur-4+enter+x14 / 出 dur-3+exit；控制条进 dur-3+enter+y6 / 出 dur-4+exit+y6（顶栏反向 -6、B 检查器 x8、C 2px 进度条只淡不移）；OSD 进 dur-3+enter+`scale .97→1` / 出 dur-4+exit 不缩放。⑤ 控件态：`IconButton`/`PillButton` 底色/描边/字色 120ms 同批过渡 + 按压 `scale .985` 80ms。⑥ 门禁 D18：曲线令牌是 Bezier 却没给 `easing.bezierCurve` 一律红（静默退化成直线），带 5 条自测。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.9.0`（MINOR，加能力：动效体系） |
| 上一版 | `3.8.0`（2026-12-24） |
| 改动 | `qml/tokens/Tokens.qml`（七档 dur + 三曲线 + curve 数组 + 别名 + `motionScale` 接系统闸）、`src/settings/Preferences.h/.cpp`（`systemReduceMotion` + `SPI_GETCLIENTAREAANIMATION`）、`src/ui/UiStateStore.h/.cpp`（`chromeReveal`）、`qml/Main.qml`（`chromeFader`、OSD `reveal`、三个 Loader `reveal`）、`qml/layouts/LayoutA|B|C`（9 处 chrome 绑定改读 `chromeReveal`）、`qml/components/IconButton.qml`/`PillButton.qml`（color/border/scale 过渡）、`qml/components/{AdjustOsd,SeekBar,SettingSwitch}.qml` + `qml/{SettingsPanel,LibraryPanel}.qml`（令牌改名 + 动效行 hint）、`tools/ci/check_design_tokens.py`（D18 + 自测）、`i18n/palune_en_US.ts`/`.qm`、`docs/design/motion-3.9.0.html`、`docs/release-notes/3.9.0.md`/`.en.md`、`docs/RELEASES.md`、`docs/HANDOFF.md`、`VERSION` |
| 门禁 | 七项 `tools/ci/` 全绿（`check_design_tokens` 自测 36/36，D18 新增 5 条）；`ctest` 26/26（`-j 1`；`subtitle_autoselect` 首次红、单跑与整轮重跑均过，为既有 flaky）；`check_qml.ps1` 37 文件 0 结构性错误；i18n 1 条改写后重编 117,897 B / 1027 条 |
| 机侧验证 | 深色 2000×1250（1600×1000 @125%）五格：A 控制条终态（标题条 + 双行控制条，无位移/半透明残留）、C 胶囊终态、设置整页覆盖终态（左段导航 + 通用页完整）、队列侧栏终态（贴右、内容完整、无 x 偏移）、`motionTier=off` 档控制条终态（与 full 一致，证明零时长下 reveal 直接到位）；配置目录 `D:\palune-qa\s390\cfg` |
| 发版 | main CI `51660859453` 五 job 全绿 → tag `3.9.0`（annotated，指向 `211619e`）；Release run `51662352345` 六 job 全绿（版本号校验 · Linux 打包 · Windows 打包 · 生成 `latest.json` 与 `SHA256SUMS` · 发布到本仓 Release · 匿名可访问断言） |
| macOS | **dmg 最终补上**：跟随 tag 的补发 `51662352283` 在 `macOS 打包` 排队满 15 分钟被 cancel（`steps=0`，20:33→20:48 正好 15 分钟，台账 DP-33），手动 dispatch 的 `51665006770` 成功，`追加到 Release 并重写清单` 一并跑完，Release 资产从 14 增到 17：`Palune-3.9.0-macos-arm64.dmg` 70,360,681 B（`cfa4b1270682548cc1a818406d9a5b1dcd3fe36fb065d906ee0627d7f736b3c3`）|
| 资产 | win exe `Palune-3.9.0-win-x64.exe` 65,923,360 B（`cb3b3f9804f156740ced94aa3b1bcb3004c381df96206e7a441060dbf9be4a37`）· msi 88,145,290 B（`63148800ab261aae14471c5e4ae0be0792dbcba2be0f5ec936529ed8d5a441a3`）· AppImage 125,639,160 B（`07c07d65fbdefe3585de0165ff8c32ebcbc9601292316ed01ed187c03f16a768`）· deb 109,508,180 B（`c3ba1a85f2523f8bd42034cc53fdcfce94893407337975bbe5bcefc1a94a7cfa`）· rpm 133,659,857 B（`b3c776833bb6ad9bd9b86fedc8f6282aeb64bbade3536663562fa1f1164b1f43`） |
| 清单 | `latest.json`（4,057 B，补发后重写）`version` = `3.9.0`，`notes.zh-CN`（首段「这一版不新增播放能力…」）与 `notes.en` 双通道都有内容，`artifacts` 六条三平台齐全（windows 2 / macos 1 / linux 3）；`SHA256SUMS`（1,351 B，补发后重写）含 dmg 行，本机复算 exe 哈希一致 |
| 装-启-卸 | 本机对官方 exe 跑 `tools/release/verify_windows_install.ps1 -Installer D:\palune-qa\rel390\Palune-3.9.0-win-x64.exe`：`verdict` = `PASS`，报告 `version` = `3.9.0`、`windowReadyMs` = 1926、`qmlCheckExitCode` = 0 / 37 文件、`crashFiles` 空、卸载后 `installDirGone`/`startMenuGone`/`desktopGone` 全 true |
| 交付包 | `Palune-3.9.0-windows.zip` 65,490,853 B（外 `5a0275bc55eac90e5922f3588ec989004f939846e7b9ea3fdf64fd3fb171f6ef`，内 exe `cb3b3f98…` 与 Release 资产一致），只含官方 exe 与 `SHA256SUMS`；`https://aka.doubaocdn.com/s/SKhVNoMTsb`（GET 200 / 65,490,853 B / 远端哈希复算相同） |
| 未验证 | 系统「减少动效」实机开关未动（改系统设置需接管桌面）；按 `motionTier=off` 等价的零时长路径验证了同一段代码，系统闸本身只有代码路径与 `SPI_GETCLIENTAREAANIMATION` 读法 |

流程记录：

- **`Easing.Bezier` 只写 `easing.type` 不报错，动画照跑但退化成直线**：曲线收敛成令牌后「看不出过渡」，而时长改动生效、qmllint 不红。把「有 type 必须有 `easing.bezierCurve`」做成门禁 D18，并且「哪些令牌是 Bezier」从令牌源读、不按名字猜（`easingPulse`/`easingSweep` 也是 `easing*` 命名）。台账 DT-2011。
- **`grabWindow` 抓不到 mpv 的 GPU 合成层**：`--ui-capture` 拍播放中的窗口，控件层全对、视频区永远整块黑。控件层取证用 `grabWindow`，画面相关只能系统截屏；看到「截图全黑」先用同一时刻的系统截屏定性，别顺着解码链查。台账 DT-2012。
- **`& $exe` 调 GUI 子系统立即返回**：`--ui-capture` 秒回、退出码 0、PNG 却不存在（进程还在后台跑）。取证一律 `Start-Process -Wait -PassThru`，且 `-ArgumentList` 不给含空格路径自动加引号。台账 WT-713。
- **`motionTier` 与系统闸必须同一条换算链**：`motionScale` 是唯一入口（`off || systemReduceMotion ? 0 : reduced ? 0.55 : 1`），七档时长全部 `Math.round(*motionScale)` 派生；布局侧只读 `chromeReveal` 一个实数，不各自判「显不显示」，否则三套布局的位移量与时长会分叉。
- **不透明垫子不能跟 chrome 一起淡**：`LayoutB` 的 `sideBackdrop` 刻意保持硬切——它是不透明面，跟着淡会在后面露出一个半透的洞。这类「垫子」与「内容」在动效里必须分开处理。

## 11.40 3.10.0（2026-12-25）

**设置页图形化三件**：不加播放能力，把设置页里「必须读懂文字才知道什么情况」的三处改成图形。① 令牌层新增存储段色 `storageSeg1…5` + `storageSegRest`（缩略图/封面/索引/日志/配置，明暗各一套，色相固定琥珀/暖褐/冷蓝/松绿/中性灰，紫不进）+ 专用槽色 `segTrack`（深 `#1c1f26` / 浅 `#dfe3e9`，不能复用 `layerSunken`——深色支等于 `bg`，槽会消失）+ `segBarH 10` / `segGap 2` / `segMinW 2` / `railH 3` / `railKnob 9` + 明暗小样静态色板 `swatchLight*` / `swatchDark*`（值必须与 `bg`/`text`/`accentDefault` 对应分支逐字一致）。② 新组件 `StackBar.qml`：`segments` + `budget` 分母，最小段宽两轮分配兜底，底槽全宽、**余量不画段**（靠底槽露出），`bytes <= 0` 项不进条。③ 新组件 `RangeRail.qml`：只读刻度轨，轨 3px / 点 9px / 默认位 1px 竖线 / 两端刻字，无任何 MouseArea。④ `SettingSegments` 支持 `swatch`（1 色 / 2 色左右分半 / 3 色上中下三横带，14×14，`anySwatch` 让整槽等宽加宽）；`SettingRow.applyControlColumn()` 先扣同排定宽控件再平分余量；`SettingsPanel` 存储页一行六项文字整段换成 `StackBar` + 「合计 %1 · 上限 %2」+ 两列图例（色点/名称/数值/占比，余量格空心圈），新增 `buildUsageGraph()`（段序＝图例序＝实占按字节降序 → 上限余量殿后），缩略图上限与日志天数两处改 `RangeRail` + `SettingStepper` 同排，外观三档加小样（跟随系统＝左浅右深双色）。⑤ `Preferences::storageUsage()` 追加 `thumbsLimitBytes/coversLimitBytes/spareBytes/spareText/budgetBytes/budgetText`，余量 = `max(0, thumbLimit-thumbs) + max(0, coverLimit-covers)`。⑥ 门禁 D20（小样色值与真实令牌逐字比对）+ D21（存储页不得退回一行文字、必须有 StackBar 与「上限余量」、StackBar 必须有最小段宽兜底、RangeRail 必须有默认位且不得出现 MouseArea），自测 36→39 条。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `3.10.0`（MINOR，加能力：设置页图形化） |
| 上一版 | `3.9.0`（2026-12-25） |
| 改动 | `qml/tokens/Tokens.qml`（存储段色 + `segTrack` + 尺寸 + 明暗小样色板 + `bpLegendTwoCol`=620）、`qml/components/StackBar.qml`（新建）、`qml/components/RangeRail.qml`（新建）、`qml/components/SettingSegments.qml`（`swatch`）、`qml/components/SettingRow.qml`（控件列扣定宽）、`qml/SettingsPanel.qml`（存储页 `StackBar`+图例+`buildUsageGraph()`、两处 `RangeRail`、明暗小样、图例 `flow: TopToBottom` + `cellW` 等分）、`src/settings/Preferences.cpp`（`storageUsage()` 六字段 + `<algorithm>`）、`tools/ci/check_design_tokens.py`（D20/D21 + 自测 3 条 + `FIXED_COLORS` 放行 6 个 swatch）、`CMakeLists.txt`（资源登记两个新组件）、`i18n/palune_en_US.ts`（+7 条）/`.qm`/`.qm.stamp`、`docs/design/settings-graphics-3.10.0.html`、`docs/release-notes/3.10.0.md`/`.en.md`、`docs/RELEASES.md`、`docs/HANDOFF.md`、`VERSION` |
| 门禁 | 七项 `tools/ci/` 全绿（`check_design_tokens` 自测 39/39，扫 38 文件 284 令牌；`check_brand_terms` 1326 文件 0 命中；`check_hardcoded_text` 39 文件 0 命中；i18n 0 缺失 0 未完成，1034 条 / 118,388 B）；`check_qml.ps1` 39 文件 0 结构性错误；`ctest -C Release --test-dir build-693 -j 1` 26/26（`subtitle_autoselect` 本轮未复现 flaky） |
| 机侧验证 | 深色/浅色 2000×1250（1600×1000@125%）：存储页终态（条 + 两列图例 + 上限余量空心圈）、浅色存储页、通用页明暗三色小样、浅色通用页、980×860 窄窗存储页、字幕页、音频页、鼠标页；配置 `D:\palune-qa\g310\cfg`（含 60 个 5 MB 假缩略图共 314,572,800 B，专为让条有内容而造）。四轮迭代修掉三个真缺陷：余量段被最小段宽压扁、0 B 项各画 2px 色块、`widths` 第二轮按 `freeRatio` 归一化把实占拉满 88% |
| 发版 | main CI `51703528947` 五 job 全绿 → tag `3.10.0`（annotated `3cc5348`，指向 `80c4b23`）→ Release run `51704814003` 六 job 全绿（版本号校验 · Linux 打包 · Windows 打包 · 生成 `latest.json` 与 `SHA256SUMS` · 发布到本仓 Release · 匿名可访问断言），Release id `496826033` |
| macOS | 跟随 tag 的补发 `51704813892` 再次 failure（DP-33 连续第四版）；Release 绿后手动 dispatch `51706868386` 成功：dmg `Palune-3.10.0-macos-arm64.dmg` 70,356,415 B（`13aeebe0…`），Release 资产 16→17 |
| 资产 | win exe `Palune-3.10.0-win-x64.exe` 65,931,000 B（`a1dac7d3…`）· msi 88,153,483 B（`e98c6a4b…`）· AppImage 125,647,352 B（`b7c37aeb…`）· deb 109,519,540 B（`4844e13f…`）· rpm 133,663,125 B（`1745790122…`） |
| 清单 | `latest.json`（4,014 B）`notes.zh-CN` 与 `notes.en` 双通道都有内容（英文首段 235 字符 < 280 上限、补发后重写），`artifacts` 三条三平台（windows nsis / macos dmg / linux appimage，各带 url+size+sha256+minOsVersion+ed25519 签名）；`SHA256SUMS`（1,357 B）本机对 win exe 复算 `a1dac7d372ee05185a460b2047faf016a8b5f928a1eb08652fa4a10884f2974b` 一致 |
| 装-启-卸 | 本机对官方 exe 跑 `tools/release/verify_windows_install.ps1 -Installer D:\palune-qa\rel310\Palune-3.10.0-win-x64.exe`：`verdict` = `PASS`，`version` = `3.10.0`、`windowReadyMs` = 2066、`qmlCheckExitCode` = 0 / 39 文件、`crashFiles` 空、卸载后 `installDirGone`/`startMenuGone`/`desktopGone` 全 true |
| 交付包 | `Palune-3.10.0-windows.zip` 65,498,496 B（外 `706423f912cc669e1e6e9dd0cebff233ac0cc0f9d0bd0e1620593a75bf598b64`，内 exe `a1dac7d3…` 与 Release 资产一致），只含官方 exe 与 `SHA256SUMS`；`https://aka.doubaocdn.com/s/5or3vBHwV2`（GET 200 / 65,498,496 B / 远端哈希复算相同） |
| 未验证 | 系统「跟随系统」档在真实系统切浅色时的观感（改系统主题需接管桌面）；`SettingRow` 定宽扣减的副作用——`SettingSlider` 与文本同排时滑杆由 320 变 265（音频页机侧看过正常，未与用户单独确认该宽度变化） |

流程记录：

- **比例条的分母必须是预算，不是「各项之和」**：按已用切分时几段永远加起来 100%，条永远满的，余量读不出来；余量再参与归一化 + 最小段宽兜底，比例被两次篡改。修法是 `budget` 当唯一分母、余量靠底槽露出不画段，且只有 `freeRatio > freeAvail`（确实不够、必须压缩）时才归一化。台账 DT-2080。
- **给「空槽」找色不能按语义名挑**：`layerSunken` 深色支 = `#0b0c10` = `bg`，槽整个消失；`track`（`#33ffffff`）是「已填」语义，空条看着像填满。新增专用 `segTrack` 并在 D21 里断言。台账 DT-2081。
- **`GridLayout` 换 `flow: TopToBottom` 后 `fillWidth` 不再等分列宽**：右列停在内容列一半偏左、右侧留参差边；同一份 delegate 在默认 `LeftToRight` 下看起来是齐的，容易误判成取整问题。改为 GridLayout 上算 `cellW = (width - columnSpacing) / 2`、delegate 用 `Layout.preferredWidth: cellW`。台账 DT-2082。
- **设计稿要跟着实现回填**：稿面原先「跟随系统」画成三色（与「深色」完全相同）、浅色底用示意值、条上是「余量段占满 94%」、圆角写 5、图例断点写 700。实现定稿后逐条改写（跟随系统改左浅右深双色、浅色底改真值 `#eceef2`、余量改为底槽露出、圆角改 4、断点改 620 并新增 `bpLegendTwoCol` 令牌），再重渲染稿侧图。交付的稿与机侧两张原图必须是同一版形态，否则「按稿验收」这件事就失去意义。

## 11.41 4.0.0（2026-12-25）

**强调色降档 + 面线分离**：不改色相、不换默认主色——「难看」不是色值错，是面积错。① 数值降档：`accentDefault` 深 `#e7b27c`→`#cfa06a`（对 `bg` 10.29→8.27:1，原先过亮，冷灰底上成荧光金），浅 `#8a4a12`→`#7a3d0a`（5.89→7.23:1，压在 20% `accentSoft` 混合面上 4.39→5.27:1）；`accentSoft/Faint/Fill/Hover/Border`、`floatAccent` 与明暗小样同步。② 淡字回到 4.5 档：`textFaint` 深 `#6b7076`→`#7d8288`（对 `bg`/`bgElevated` 3.91/3.69→5.05/4.75），浅 `#767d89`→`#5f6673`（3.57/4.15→4.97/5.78）。③ 面线分离：新增中性选中面 `selFill`（深 `#2b3038` / 浅 `#dfe3e9`）+ `selMarkerW 2` / `selMarkerInset 8`；`chipActiveFill` 深色改中性面、浅色留白（底槽里的选中块要比槽亮，白块落在白面板上不可见，所以面板内的选中面走 `selFill` 而不是白），`chipActiveBorder` 收到 1px（`#72cfa06a` / `#807a3d0a`），`chipActiveInk` 回 `text`；开关「开」态不再整颗上色——轨道回中性（深 `#414348` / 浅 `#a06a3d`），只有滑块带强调色。④ 用点铺开：设置页左栏当前页与窄窗页签、`ViewModeToggle`、`PillButton`（highlighted）、`QueuePanel` 当前行、`TrackMenu` 章节与音色当前项全换 `selFill`；设置页左栏与章节当前项各加 2px 左缘竖条（`selMarkerW` 宽、`selMarkerInset` 内缩、全圆头）；`SettingSegments` 底槽 `layerSunken`→`segTrack`（深色支不再等于 `bg`）。⑤ 门禁 D25（`textFaint` 对 `bg`/`bgElevated` 两表面 × 两主题共 4 组 ≥4.5，缺令牌不得静默通过）+ D26（强调色压在混合面上 ≥4.5；结构断言 `chipActiveFill` 派生分支不得读 `accent`、`switchOnTrackDefault` 不得与 `accentDefault` 同值），各带 3 条自测，自测 39→45 条。⑥ 版本号进 MAJOR：MINOR 段上限 10（`tools/version/check_version.py` 硬约束），3.10.0 之后只能是 4.0.0。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `4.0.0`（MAJOR 进位；MINOR 段不得超过 10） |
| 上一版 | `3.10.0`（2026-12-25） |
| 改动 | `qml/tokens/Tokens.qml`（accent 家族降档 + `textFaint` 提亮 + `selFill`/`selMarkerW`/`selMarkerInset` + `chipActive*` 转中性面 + `switchOn*` 拆分 + `floatAccent`/`swatch*` 同步）、`qml/components/SettingSegments.qml`（底槽 `segTrack`）、`qml/components/ViewModeToggle.qml`、`qml/components/PillButton.qml`、`qml/SettingsPanel.qml`（左栏当前页 + 窄窗页签）、`qml/QueuePanel.qml`（当前行）、`qml/TrackMenu.qml`（章节 + 音色当前项）、`tools/ci/check_design_tokens.py`（D25/D26 + 自测 6 条，total 45）、`docs/design/accent-4.0.0.html`、`docs/release-notes/4.0.0.md`/`.en.md`、`docs/RELEASES.md`、`docs/HANDOFF.md`、`VERSION` |
| 门禁 | 八项 `tools/ci/` 全绿（`check_design_tokens` 自测 45/45、扫 38 文件 287 令牌；`check_layers` tokens=1 components=25 layouts=3 qml=39；`check_brand_terms` 1329 文件 0 命中；`check_hardcoded_text` 39 文件 0 命中；i18n 936 qsTr / 1034 条 / 0 缺失 0 未完成；`check_qml_imports` 39 文件；`check_action_parity` 三布局各 12 项）；`check_qml.ps1` 39 文件 0 结构性错误；`ctest -C Release --test-dir build-693 -j 1` 26/26（36.04 秒） |
| 机侧验证 | 深色/浅色 2000×1250（1600×1000@125%）：设置页通用页终态（左栏当前页中性面 + 2px 金条、底槽三档分隔、开关轨道中性），浅色同页（白面 + 2px 棕条、选中块白面棕边），媒体库面板分段选中态，队列侧栏当前行（左缘 2px 金条 + 中性面，与相邻行可辨）；配置 `D:\palune-qa\g311\cfg` |
| 发版 | main CI `51716866485` 五 job 全绿 → tag `4.0.0`（annotated `830d72f`，指向 `d49724c`）→ Release run `51718704062` 六 job 全绿（版本号校验 · Windows 打包 · Linux 打包 · 生成 `latest.json` 与 `SHA256SUMS` · 发布到本仓 Release · 匿名可访问断言），Release id `496905318`，资产 17；文档回填提交 `3965247` 的 `51721143235` 同样五 job 全绿 |
| macOS | 跟随 tag 的补发 `51718703827` **首次直接 success**（DP-33 连续四版 failure 后第一次不再需要手动 dispatch），dmg `Palune-4.0.0-macos-arm64.dmg` 70,352,648 B |
| 资产 | win exe `Palune-4.0.0-win-x64.exe` 65,931,968 B（`8bcee07a…`）· msi 88,153,482 B（`6b6ccf8e…`）· dmg 70,352,648 B（`9fdfc394…`）· AppImage 125,651,448 B（`b3ca9cac…`）· deb 109,523,978 B（`32483062…`）· rpm 133,665,578 B（`9cf70f9b…`） |
| 清单 | `latest.json`（4,166 B）`notes.zh-CN` 与 `notes.en` 双通道都有内容（英文段 280 字符，正好等于 280 上限），`artifacts` 三条三平台（windows nsis / macos dmg / linux appimage，各带 url+size+sha256+minOsVersion+ed25519 签名），`extraArtifacts` 三条（deb / rpm / msi）；`SHA256SUMS`（1,351 B）本机对 win exe 复算 `8bcee07ac9f35d316527c18b574a4e07c156a4771b9d693ef863f200cc5ab6b1` 一致 |
| 装-启-卸 | 本机对官方 exe 跑 `tools/release/verify_windows_install.ps1 -Installer D:\palune-qa\rel400\Palune-4.0.0-win-x64.exe -OutDir D:\palune-qa\rel400\verify`：`verdict` = `PASS`，`installExitCode` = 0，17 项文件/配置检查全 true（含 `bin\qml`、`libmpv-2.dll`、`libsodium.dll`、`installCheckLogAbsent`），快捷方式三条指向正确、start menu 无残留目录；`launch` theme A/B 均 `verdict` = `PASS`、`version` = `4.0.0`、`windowReadyMs` 2257 / 1710（均不在 800ms 内，本机冷启动）、`playerAvailable` = true、`crashFiles` 空；`qmlCheckExitCode` = 0 / 39 文件；卸载后 `installDirGone`/`startMenuGone`/`desktopGone` 全 true。CI 侧同一脚本产出的 `windows-install-evidence.json` 同样 `PASS` |
| 交付包 | `Palune-4.0.0-windows.zip` 65,499,504 B（外 `6d1d3626b4860debcc2e2107ebeb1c3f8e3d0fa2fa65c261ebfdfafcc0272506`，内 exe `8bcee07a…` 与 Release 资产一致），只含官方 exe 与 `SHA256SUMS`；`https://aka.doubaocdn.com/s/d1GANvPhKO`（GET 200 / `application/zip` / 65,499,504 B / 下载后哈希复算相同） |
| 未验证 | `TrackMenu` 章节菜单与 `PillButton` 高亮态的机侧截图（`--ui-capture` 不能自动开菜单，只有代码 + 门禁结构断言）；浅色 `textFaint` 压在 `bgElevated` 以外的第三表面（如 `layerSunken` 卡片内）未单独取值 |

流程记录：

- **「难看」先量面积，不要先调色值**：深色 `accent` 对 `bg` 已经 10.29:1（远超文字 4.5、大色块 3:1 两档要求），问题不在「不够深」而在「到处都是」——选中项同时用了淡底 + 描边 + 强调字三重，开关又是轨道与滑块同色两处，一屏看下来强调从「提示」变成「装饰」。先做面线分离（面回中性、只有 1px 边与 2px 竖条跟色相），再把强调色本身降一档，两步缺一不可；只调色值只会把「荧光金」换成「暗金」，难看照旧。台账 DT-2098。
- **淡字不是「自由档」**：`textFaint` 被当成「可以更淡」的语义用了很久（量程刻字、说明行），量下来深色 3.91 / 浅色 3.57，全在 4.5 以下。它在这些位置承载的是「读得懂就不需要强调」的信息，不是装饰。D25 把「对两个表面 × 两主题」四组一起卡，并要求缺令牌直接红——缺令牌静默通过是最容易复发的形态。台账 DT-2098。
- **面与面之间的可见性看 L\* 差，不看对比度**：浅色选中面第一版取 `#e6e9ee`，算对比度「够」，但它在 `#eceef2` 面板上 L\* 只差 2.1，肉眼等于没有选中态；改 `#dfe3e9` 后 L\* 差 4.2 才立住。白块落在白面板、深灰落在深灰底，都是同一类错误——这类「面贴面」不能用 WCAG 对比度判，要另立「面差 ≥4」的口径。台账 DT-2099。
- **门禁自测片段必须与真实令牌区分开**：D26 自测里浅色 `switchOnTrackDefault` 一度被写成 `#7a3d0a`（与浅色 `accentDefault` 同值），自测把真实代码判红；顺着查下去发现真实代码里浅色开关轨道本来就是 `accentFill`——自测写错反而撞出了一个真违规。自测用例要么取刻意偏离的值，要么就用真实令牌的拷贝，不能手写「差不多」的新色值（台账 DT-2100）。
- **版本号硬约束会在收口时才咬人**：本轮先按「MINOR 加一」写完了注释与稿源，`check_version.py` 才报 `MINOR 段不得超过 10`。3.10.0 之后只能是 4.0.0；改号时要连注释里的版本文档一起改（门禁会扫越界版本号字面量），稿源文件名也要随之重命名。

## 11.42 4.1.0（2026-12-25）

**音频页图形化（批 C）**：主线仍是「界面全是字、可视化太少」——音频页原先只有「声道 5.1」「下混归一化 开」这类字符串，看不出 5.1 与 5.1(side) 差在哪、也看不出归一化动了什么。① **俯视声场**（`ChannelField` + `ChannelLayouts.js` 真值表）：14 档布局 × 10 方位，实块 = 本布局真有、虚框 = 环绕族里「同名不同位」的另一边（最多两个），`auto` 不画喇叭、圆心写「跟随片源」；真值按 ffmpeg——`5.1` = FL FR FC LFE **BL BR**（±150°），`5.1(side)` 才是 SL SR（±110°），稿里画反的那一处按真值实现并固化成门禁回归。② **单图前后对比**（`DynamicsPreview`）：同一份柱形双层 Canvas，左中性灰半透明、右强调色满显，中间一条 `borderStrong` 实缝隔开，只过渡不透明度不改柱形；三档 mode = downmix（越 0 dBFS 削波折线）/ loudness（三段片源对齐同一目标线）/ night（动态范围收窄），0 dBFS 标签右对齐到中缝左侧避开红折线。③ **解码链两态**（`BypassChain`）：AC3 原码流 → 原样透传 → 功放解码 / 本机解码 → PCM → 声卡，当前档实线框 + 强调色、另一条虚线灰框，两态同屏。④ 音频页五处接线，图挂所属行之下、右缘对齐控件列、窄窗按可用宽度收缩；三条 hint 各追加「图左为…、右为开启后」。⑤ 新门禁 `tools/ci/check_audio_glyphs.py`（JS 真值表与下拉 `value` 双向比对 + 标称声道数 + 方位/几何完备性 + 两对同名不同位回归）；`check_qml.ps1` 增第三条判据「代码里出现 `Qt.application.font` 直接红」。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `4.1.0` |
| 上一版 | `4.0.0`（2026-12-25） |
| 改动 | 新建 `qml/components/ChannelLayouts.js`、`ChannelField.qml`、`DynamicsPreview.qml`、`BypassChain.qml`、`tools/ci/check_audio_glyphs.py`；`qml/SettingsPanel.qml`（音频页五处接线 + 三条 hint）、`qml/tokens/Tokens.qml`（`radiusChip` + 五个 `audio*`）、`src/window/SettingsWindow.cpp`（`shotSizePinned()`）、`tools/release/check_qml.ps1`（Qt.application.font 判据）、`i18n/palune_en_US.ts/.qm`、`CMakeLists.txt`、`.github/workflows/ci.yml`/`release.yml`、`docs/design/audio-graphics-4.1.0.html`、`docs/release-notes/4.1.0.md`/`.en.md`、`docs/RELEASES.md`、`docs/HANDOFF.md` |
| 门禁 | `check_design_tokens` 自测 45/45、41 文件 293 令牌；`check_audio_glyphs` 14/14/10/10；`check_layers` tokens=1 components=28 layouts=3 qml=42；`check_brand_terms` 1340 文件 0 命中；`check_hardcoded_text` 42 文件 0 命中；`check_i18n` 1040 条；`check_qml_imports` 42 文件；`check_action_parity` 三布局各 12 必备 + 7 可选；`check_version` OK；`check_qml.ps1` 42 文件 0 结构性错误；`ctest -C Release --test-dir build-693 -j 1` 26/26 |
| 机侧验证 | 1500×950 四张：深色 5.1、浅色 5.1、深色响度段（音量归一化 + 夜间模式）、深色 7.1(wide)；左上显示 `Palune 4.1.0`；配置 `D:\palune-qa\g411\cfg-d51` / `cfg-l51` / `cfg-d` / `cfg-d71` |
| 发版 | main CI `51740160337` 五 job 全绿 → tag `4.1.0`（annotated `40b83715`，指向 `67f99b6`）→ Release run `51741261603` 六 job 全绿（版本号校验 · Windows 打包 · Linux 打包 · 生成 `latest.json` 与 `SHA256SUMS` · 发布到本仓 Release · 匿名可访问断言），Release id `497033703`；首次 CI `51738613209` 红在 Windows job 的 QML 门禁（`Qt.application.font`），修完 `67f99b6` 才绿 |
| 资产 | win exe `Palune-4.1.0-win-x64.exe` 65,940,452 B（`882857f4…`）· msi 88,161,674 B（`45213677…`）· AppImage 125,659,640 B（`422f8aef…`）· deb 109,522,916 B（`add2c304…`）· rpm 133,683,105 B（`3ee19f7c…`）· dmg 70,389,185 B（`3f1cb4a2…`），共 17 资产 |
| 装-启-卸 | 本机对官方 exe 跑 `tools/release/verify_windows_install.ps1 -Installer D:\palune-qa\rel410\Palune-4.1.0-win-x64.exe -OutDir D:\palune-qa\rel410\verify`：`verdict` = `PASS`，`installExitCode` = 0，18 项文件/配置检查全 true（含 `bin\qml`、`libmpv-2.dll`、`libsodium.dll`、`installCheckLogAbsent`）；`launch` theme A/B 均 `PASS`、`version` = `4.1.0`、`windowReadyMs` 2628 / 1874（均不在 800ms 内，本机冷启动）、`playerAvailable` = true、`crashFiles` 空；`qmlCheckExitCode` = 0 / 42 文件；卸载后 `installDirGone`/`startMenuGone`/`desktopGone` 全 true。CI 侧同一脚本产出的 `windows-install-evidence.json` 同样 `PASS` |
| 交付包 | `Palune-4.1.0-windows.zip` 65,507,423 B（外 `b2f4339d…`，内 exe `882857f4…` 与 Release 资产一致），只含官方 exe 与 `SHA256SUMS.windows`；`https://aka.doubaocdn.com/s/hPU27iPvzc`（GET 核验 200 / `application/zip` / 65,507,423 B / 下载后哈希复算相同） |
| macOS | 跟随 tag 的补发 `51741261622` 两个 job 全绿（macOS 打包 · 追加到 Release 并重写清单），dmg `Palune-4.1.0-macos-arm64.dmg` 70,389,185 B；`latest.json` 重写后 4,301 B，三条 artifacts 各带 ed25519 签名 |
| 未验证 | `ChannelField` 的 `auto` 态与 4.0 / 6.1 等长尾布局的机侧单图；`BypassChain` 在窄窗（内容列 <300）下的压缩观感 |

流程记录：

- **稿子是示意，解码器才是事实**：设计稿把 5.1 画成 SL/SR 点亮、BL/BR 虚框，ffmpeg 的 `5.1` 恰恰是 BL/BR。图越像「技术示意」，越要先去查真值再画——否则实现照抄稿子，界面在说谎而门禁全绿。台账 DT-2145。
- **只在 CI 复现的 qmllint 结论要立刻变成门禁**：`Qt.application.font` 在本机 qmllint 6.9.3 静默通过、在 CI 同版本 job 判 `missing-property`，一次发版白跑一轮。这类「同版本不同结论」的历史解法一直是往 `check_qml.ps1` 加静态判据（DT-1002 的 `.item` 同源），而不是靠记住。台账 DT-2147。
- **Canvas 不继承 QML 字体**：`ctx.font` 不写族名就落到 `sans-serif`，与界面正文不同族；写 `Qt.application.font` 则在 Qt 6 不存在。正解是取一个隐藏 `Text` 的 `font.family`——它继承的正是同一条父链字体。台账 DT-2147。
- **示意元素要按「关系」裁剪，不能按「全集」**：空位第一版按环绕族全集推，5.1 一次点出五个虚框，糊成一片。虚框的语义是「同名不同位」，那就只画那一对；语义一换，数量自然收敛。台账 DT-2143。
- **门禁按名字抓裸值，命名要避开语义重叠**：`fieldRadius: 46` 被 D1 判成圆角裸写，改 `speakerRing` 即清零。台账 DT-2148。
- **无显示器机器上取窗口截图必须钉尺寸**：系统只报 640×480，`fitToScreen` 把 1500×950 压成 592×384；`grabWindow()` 取的是窗口自身渲染表面，尺寸钉住后超屏也能完整。台账 DT-2144。

## 11.43 4.1.1（2026-12-25）

**声场标签被画布裁切（长尾取证补跑）**：4.1.0 交付时点明两处未验证——`auto` 与 4.0 / 6.1 等长尾布局缺机侧单图、`BypassChain` 窄窗压缩观感。补跑第一处即抓到两个真缺陷：14 档里 12 档的「FC」被画布上缘切掉（只剩上半、读起来像「HL」）、4.0 与 6.1 的「BC」被下缘切掉。① **标签位收进真值表**：`ChannelLayouts.js` 新增 `LABEL_OFFSET`（dx / dy / align），`ChannelField.paintLabel` 与门禁读同一份，不再各写一套；FC 由 −14 改 −11、BC 由 +21 改 +13。② **门禁补第五条判据**：按圆心 66、画布高 128、字号 10 复算每个标签的文字框，越出画布红、同布局内两个文字框相交也红；把旧值改回去一次报出 12 处，反证成立。③ **窄窗结案**：`BypassChain` 从 900 收到 320（内容列约 300）逐档过图始终单行完整，压到 300 以下需窗口 320px 以下，产品不可达。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `4.1.1` |
| 上一版 | `4.1.0`（2026-12-25） |
| 改动 | `qml/components/ChannelLayouts.js`（新增 `LABEL_OFFSET` + `labelOf()`）、`qml/components/ChannelField.qml`（`paintLabel` 改读表）、`tools/ci/check_audio_glyphs.py`（第五条判据：标签越界 + 文字框相交）、`docs/release-notes/4.1.1.md` / `.en.md` |
| 门禁 | `check_audio_glyphs` 14/14/10/10 + 标签几何（圆心 66 / 画布高 128 / 字号 10 / 定值档 6 个）；`check_design_tokens` 41 文件 293 令牌；`check_layers` tokens=1 components=28 layouts=3 qml=42；`check_brand_terms` 1339 文件 0 命中；`check_hardcoded_text` 42 文件 0 命中；`check_i18n` 1040 条；`check_qml_imports` 42 文件；`check_action_parity` 各 12 + 7；`check_version` OK；`check_qml.ps1` 42 文件 0 结构性错误；`ctest -C Release --test-dir build-693 -j 1` 26/26（首跑 `subtitle_autoselect` flaky，单跑 Passed 后全量复跑 26/26） |
| 机侧验证 | 1500×950 深色四张 + 640 宽一张：5.1（FC 完整）、4.0（FC + BC）、6.1（FC + BC + SL/SR）、auto（跟随片源）、640 宽 5.1（解码链单行）；左上显示 `Palune 4.1.1`；配置 `D:\palune-qa\g411b\n-51` / `n-40` / `n-61` / `n-auto` / `n-640` |
| 发版 | main CI `51749117953` 五 job 全绿 → tag `4.1.1`（annotated，指向 `7bc240a`）→ Release run `51750226807` 六 job 全绿（版本号校验 · Windows 打包 · Linux 打包 · 生成清单 · 发布到本仓 Release · 匿名可访问断言），Release id `497084734` |
| 资产 | win exe `Palune-4.1.1-win-x64.exe` 65,940,871 B（`ac5ed2cb…`）· msi 88,165,770 B（`dbf5e9f1…`）· AppImage 125,659,640 B（`4706ce1a…`）· deb 109,523,226 B（`04c12a0f…`）· rpm 133,683,382 B（`e264b154…`）；`latest.json` 3,254 B、`SHA256SUMS` 1,256 B |
| 装-启-卸 | 本机对官方 exe 跑 `tools/release/verify_windows_install.ps1 -Installer D:\palune-qa\rel411\Palune-4.1.1-win-x64.exe -OutDir D:\palune-qa\rel411\verify`：`verdict` = `PASS`，`installExitCode` = 0，17 项文件/配置检查全 true（含 `bin\qml`、`libmpv-2.dll`、`libsodium.dll`、`installCheckLogAbsent`）；`launch` theme A/B 均 `PASS`、`version` = `4.1.1`、`windowReadyMs` 3260 / 2212（均不在 800ms 内，本机冷启动）、`playerAvailable` = true、`crashFiles` 空；卸载后 `installDirGone`/`startMenuGone`/`desktopGone` 全 true |
| 交付包 | `Palune-4.1.1-windows.zip` 65,507,912 B（外 `56c1a35d…`，内 exe `ac5ed2cb…` 与 Release 资产一致），只含官方 exe 与 `SHA256SUMS.windows`；`https://aka.doubaocdn.com/s/Wgs1MbGa71`（GET 核验 200 / `application/zip` / 65,507,912 B / 下载后哈希复算相同） |
| macOS | 首次补发 `51750226859` 的「macOS 打包」跑 15 分钟未出结果、job cancelled、后续 job skipped；重跑后补 dmg 并重写 `latest.json` |
| 未验证 | 320px 宽（内容列 300）下 `SettingRow` 标签被下拉盖住、滑杆贴边——既有布局在极端宽度的表现，不在本轮修复范围 |

流程记录：

- **判据分层：画不画得出来 ≠ 字还在不在**。4.1.0 的四条判据逐条都过、14 档也逐一过图，FC/BC 两处裁切照样漏出去——自绘图形（Canvas / SVG / 手搓排版）的验收要分两层写，「元素在不在」和「元素画出来还在不在可视区内」，后一层必须以几何复算兜底，不能靠肉眼看截图。台账 DT-2163。
- **标签位与门禁必须同源**：在门禁里复刻 `paintLabel` 的 if/else 等于养第二份真值，改了画忘了改判，裁切会一直挂着；偏移搬进 `LABEL_OFFSET` 后，画与判读同一张表。
- **反证要能点出问题**：把 FC/BC 旧值改回去重跑门禁，一次报出 12 处，判据才算真的覆盖到；只跑一次绿说明不了任何事。

## 11.44 4.3.3（2026-12-26）

**两处窗口级缺陷**，四个小版本里唯一的「运行时」批次（4.3.0–4.3.2 都是静态几何）。① **播放列表打开时最小化、从任务栏恢复只剩「播放器那一半」**：界面按钮最小化会把视频窗 `hide()`，而任务栏/Alt+Tab/托盘三条路径没有任何代码把它显示回来，`m_minimized` 一直停在 1，`syncVideoToOverlay()` 与 `enforceLayering()` 从此全部早退。最小化/恢复收敛成唯一入口 `applyMinimizedState(bool)`（先收视频窗再最小化覆盖窗；恢复时显示视频窗 + 对齐 + 层序 + 重绘 + 暂停态补帧），触发源改为 `visibilityChanged` 状态机，QML 侧 `restoredFromMinimize()` 主动亮一次 chrome（恢复瞬间光标在任务栏那侧，没有 hover 事件）。② **拖窗闪烁/撕裂/透出后面的窗口**：`dragProbe` 24 步实测**最大错位 144px = 全部位移**，即整个拖拽循环里视频窗一步没动，等循环结束才被 Qt 的 `xChanged/yChanged` 补上——覆盖窗走了、透明视频区下面是空位。改为给覆盖窗挂原生子类，在 `WM_WINDOWPOSCHANGING` 里按 `WINDOWPOS` 物理像素**同一条消息内**搬视频窗，`WM_ENTERSIZEMOVE`/`WM_EXITSIZEMOVE` 管循环期间的层序与收尾，`syncVideoToOverlay()` 在循环期间早退。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `4.3.3` |
| 上一版 | `4.3.2`（2026-12-26） |
| 改动 | `src/window/WindowController.{h,cpp}`（`applyMinimizedState` / `syncVideoToNativeRect` / `overlayNativeProc` 子类 / `visibilityChanged` 状态机 / 走查钩子 `taskbarMinimize`·`taskbarRestore`·`dumpWindowState`·`dragProbe:N`）、`qml/Main.qml`（`onRestoredFromMinimize`）、`docs/release-notes/4.3.3.md` / `.en.md` |
| 门禁 | 18 个 `check_*.py` 全绿 + `check_version` OK 4.3.3 + `check_qml.ps1` 42 文件 0 结构性错误；单测 26 个 exe 全 0 failed |
| 机侧验证 | A/B/C 三皮肤各两轮：`taskbarMinimize`→`taskbarRestore`、`minimizeWindow`→`taskbarRestore`，日志均为 `视频窗 vis=1 紧贴窗下=1 m_minimized=0 chromeVisible=1`；`dragProbe:24` 三皮肤**最大错位 0px**（修复前 144px） |
| 发版 | main CI `51900225899` 五 job 全绿 → tag `4.3.3`（annotated → `fc548e3`）→ Release run `51901379228` |
| 交付包 | 官方 `cmake --install` 产物打包 `Palune-4.3.3-win-x64.zip` 81,247,320 B（sha `CA699346C7BC982AB6427CB1724C7F079225D7EB52EFEA195BCAD011798980D3`，内 exe `1D875785…` 3,199,488 B） |

流程记录：

- **两个同级顶层窗口的每一个「不同步时刻」都是一条缺陷**：4.3.0 起两窗同步靠 Qt 几何信号，信号是「搬完之后」才发的，所以拖拽循环里必然滞后；最小化则根本没进同步路径。这类缺陷不会在静态截图里出现，只能靠走查钩子按副作用取证（`dumpWindowState` 把两窗可见性/原生矩形/层序/内缩压成一行）。
- **早退条件是最好的藏身点**：`m_minimized` 一处没清，`syncVideoToOverlay()` 与 `enforceLayering()` 就一起静默失效——界面看起来只是「少了一半」，实际是全部几何修正都停了。状态量必须只有一个写入点。
- **响应系统手势要走系统自己那条路**：把位置同步挂到 `WM_WINDOWPOSCHANGING` 里，比轮询、比信号、比定时器都直接；代价是必须自己管 `WM_ENTERSIZEMOVE`/`WM_EXITSIZEMOVE` 这两端，否则循环期间两条口径会互相踩。

## 11.45 4.3.4（2026-12-26）

**两处静态几何**，同一类错：**「让位」这个数被写死在某一层，而不是从面板真正的落点算出来**——一处算少了（chrome 让位），一处算封顶了（设置页内容列），表现都是「该铺满的地方没铺满」。① **设置弹窗变宽后内容列不跟随、右侧一大块空白**：`SettingsPanel` 内容列是 `Math.min(contentFlick.width - 16, tokens.settingContentMaxW)`，`settingContentMaxW` = 660，窗口比内容区宽出来的部分全成空白；窗口层又只设了最小宽与设计宽、没有 `setMaximumWidth`，处于半失控。改法：内容列 `Math.max(0, contentFlick.width - 16)`（16 = 滚动条 8 + 间隙 8），删除令牌 `settingContentMaxW`（宽度上限属窗口层语义），`SettingsWindow` 新增 `maxWidthForTheme`（A 1020 / B 1080 / C 560），构造函数与 `refreshForTheme()` 两处 `setMaximumWidth(qMax(maxWidthForTheme(theme), shotWidth))`——走查通道指定更宽时上限跟着放，否则「窗口被拖宽」在 QA 里复现不出来。② **A 队列卡片档 chrome 右缘比面板左缘少 8px，深色下读成「窗口被切掉一角」**：`Dock.chromeReserve()` 两档写死 `col + spaceM * 2`（卡片档）/ `col + spaceM`（挤压档），而面板落点只有两种——卡片距窗缘 `spaceM` → 面板左缘 = `width − col − spaceM`；通高列贴窗缘 → `width − col`。改为按档位分算 `col + (squeeze ? 0 : spaceM)`，其值即 `Main.dockInsetRight`，`Main.qml` 里「chrome 比 dockInsetRight 多一道 spaceM，别合并」的注释同步改写。**B 是同一根因**（挤压档多算一道），改在共用几何来源上，B 一并修好，没有 B 专属分支。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `4.3.4` |
| 上一版 | `4.3.3`（2026-12-26） |
| 改动 | `qml/components/Dock.js`（`chromeReserve` 按档位算面板左缘）、`qml/SettingsPanel.qml`（内容列去封顶）、`qml/tokens/Tokens.qml`（删 `settingContentMaxW`）、`src/window/SettingsWindow.{h,cpp}`（`maxWidthForTheme` + 两处 `setMaximumWidth`）、`qml/Main.qml`（注释同步）、`tools/qa/settings/search340.qml` / `keypresets360.qml`（改字面量 660 定格）、`tests/unit/tst_docklayout.cpp`、`docs/release-notes/4.3.4.md` / `.en.md` |
| 门禁 | 17 个 `check_*.py` 全绿 + `check_version` OK 4.3.4 + `check_qml.ps1` 42 文件 0 结构性错误；单测 25 个 exe 全 0 failed（`tst_docklayout` 期望值随判据 368/376 → 360/368 并补两条「`width − reserve` = 面板左缘」断言） |
| 机侧验证 | 设置窗 A 1020 浅/深内容列右缘 833 → **≈980**；A 1160 → **≈1120**；B 1080 / C 560 / A 660 铺满无回归。A 队列 1600 浅/深控制条 `9..1211` → 卡片描边 1212，**缝 0**（4.3.3 同条件 8px）；B 1600 顶栏 `0..1219` / 列左缘 1220，**缝 0**；C 1600 与 C 660 胶囊不接触列 |
| 发版 | main CI `51908387234` 五 job 全绿 → tag `4.3.4`（annotated → `0b24e06`）→ Release run `51909820472`（id `498126868`，16 资产，含 Win exe/msi 与 Linux AppImage/deb/rpm） |
| 交付包 | 官方 `cmake --install` 产物打包 `Palune-4.3.4-win-x64.zip` 81,247,922 B（sha `AE42C9642A19A6A50627E21E88D6368915E26368AB1884010101F7986585BFC7`，内 exe `B663334B…` 3,201,024 B） |
| 未做 | `barGap` 12 收不收、卡片四周 8px 露视频底、C 打开面板时三键隐不隐、设置宽上限取值 → T-11 / T-12 / T-13 / T-20 |

流程记录：

- **「让位」只有一个来源**：让位数必须由「面板落点」派生（`col + 缝`），不能由「chrome 想缩到哪」反推。两档写死两个常量时，任何一档的缝都会在改档位那天悄悄复活——4.3.3 只改了列宽，缝就跟着变了 8px。
- **把「两条线重合」写成断言，不写成截图对比**：`QCOMPARE(1440 - reserve, 1440 - col - spaceM)` 是能在 CI 里红的；「肉眼看缝没了」只能证明这一次拍对了。
- **设计板是快照，不是应用**：删令牌时 `tools/qa/settings/*` 会跟着 `undefined`，反例是给设计板留旧令牌（第二份真值）。正确做法是改成字面量并注明「按当时的 660 定格」，让历史比稿保持可复现。
- **`check_qml.ps1 -OutFile` 写出的报告可能是 0 行**：退出码 0 但文件空，只信 exit code；要读内容就不带 `-OutFile` 直接看 stdout（本轮输出「qmllint：42 个文件，未发现结构性错误」）。

## 11.46 4.3.5（2026-12-26）

**两处「让位之后交界处只交代了一侧」**：① **画面与队列列之间不连续**——右栏打开时接缝上下各一个亮缺口，亮的是桌面壁纸。两层原因叠在一起：画面侧 `WindowController::applyWindowRegion()` 对覆盖窗与视频窗都调同一个 `applySystemChrome(handle, logical)`，Win11 走 `DWMWCP_ROUND`（四角统一圆），让位后视频窗的右两角成了内部接缝、圆弧把画面切掉一块；面板侧队列卡片四角都圆，左缘两段弧正压在画面上；弧外 1~2px 处视频窗被切开、覆盖窗透明（`dockBand` 只铺让位带），桌面直接透出。改法两条账一起记：视频窗在 `m_insetRight > 0.5` 时改走原生 Region（先 `DWMWCP_DONOTROUND` 再 `SetWindowRgn`，两套掩码不许同时在；`CreateRoundRectRgn` + `CombineRgn(RGN_OR)` 右半幅矩形盖掉右两角弧 → 左圆右直；左角半径取 `kDwmCornerLogical` 8，不取主题令牌——DWM 圆角是固定值，令牌 12/8/18 到不了系统那层，取令牌会让窗角在开合侧栏时跳 4px；让位关闭时不设 Region）；`QueuePanel` 的 `dock` 拆成「容器 `Item` + 卡面 `Rectangle`」，卡面向左多画一个 `radius`、由容器 `clip` 裁掉左弧（左缘描边一起裁，否则接缝上多一条竖线）。② **A 的控制条让位后右端贴死在队列列上**：4.3.4 把缝收到 0 换「三线重合」，读起来是控制条与列粘在一起、右端没呼吸位。改为 `LayoutA.barRightReserve = dockReserve + spaceM`（缝 8 → 让位带 8 → 面板，与左端「窗缘 8 → 控制条」对称），顶栏 / 控制条 / 空态窗控三处共用；顺带把 `barWidth` 对上实际几何（以前右锚点 `dockReserve`、公式多扣一个 `spaceM`，`TransportCapacity.freeWidth` 一直按窄 8 的条算容量）。

| 项 | 值 |
|---|---|
| 版本 | `VERSION` = `4.3.5` |
| 上一版 | `4.3.4`（2026-12-26） |
| 改动 | `src/window/WindowController.cpp`（`applyWindowRegion` 加 `videoSquareRight` 分支 + Region 左圆右直）、`src/window/SystemChrome.h`（`kDwmCornerLogical`）、`qml/QueuePanel.qml`（`dock` 容器 + 卡面，左两角直角）、`qml/layouts/LayoutA/LayoutA.qml`（`barRightReserve` + 顶栏/控制条/空态窗控三处）、`qml/components/Dock.js`（让位口径注释同步）、`tools/ci/check_queue_dock.py`（新增 Q7）、`docs/DESIGN-SYSTEM.md`（§11.1f 让位口径订正 + 新增 §11.1j）、`docs/release-notes/4.3.5.md` / `.en.md` |
| 门禁 | 17 个 `check_*.py` 全绿（含新增 `check_queue_dock` Q7）+ `check_version` OK 4.3.5 + `check_qml.ps1` 42 文件 0 结构性错误；单测 25 个 exe 全 0 failed（`tst_subtitle_autoselect` 首轮 1 failed，重跑 12 passed，与 4.3.4 同款偶发） |
| 机侧验证 | A 1600×900 浅：控制条右缘 **1203**（1px 描边）→ 让位带 **1204..1211**（8）→ 卡片 **1212**，左端窗缘 8 → 控制条 9，两侧同值；卡片左缘各行起点恒为 1212（直角），右缘 y=8/9/11/12 依次 1590/1587/1589/1590（收弧 4）。Win32 形状取证：让位态视频窗 1212×900 `rgnType=3`（COMPLEXREGION）box `0,0..1213,901`，左上/左下在区外、右上/右下在区内；队列关闭态两窗 `rgnType=0`（形状仍归 DWM）。B 1600 浅、C 1600 浅、A 660×500 深三张无回归 |
| 发版 | main CI `51925095866` 五 job 全绿（版本号校验 · 分层静态检查 · 单测覆盖率 · Windows 构建 · Linux 构建）→ tag `4.3.5`（annotated → `ec0e7a0`）→ Release run `51926002274` 全绿（id `498237664`，16 资产，含 Win exe/msi 与 Linux AppImage/deb/rpm） |
| 交付包 | 官方 `cmake --install` 产物打包 `Palune-4.3.5-win-x64.zip` 81,225,656 B（sha `AEB3FF2CE6D5E72ABB261D51CCC19200E2F0B0340DF154130582D22678D61278`，内 exe `A16689176E51696827E3881BB1009230F1A46718E1F0086B3F4E5F3E555827FF` 3,204,096 B） |
| 未做 | `barGap` 12 收不收、卡片四周 8px 露视频底、C 打开面板时三键隐不隐、设置宽上限取值 → T-11 / T-12 / T-13 / T-20 |

流程记录：

- **接缝是「两侧都要交代」的事**：只改面板（卡片左角改直角）而画面那侧仍圆，缺口照旧；只改画面而面板仍圆，缺口也照旧。判据把两侧写成一条（Q7），因为它们属于同一个可见现象。
- **DWM 的圆角没有数值接口**：`DWMWA_WINDOW_CORNER_PREFERENCE` 只收档位（`ROUND` / `ROUNDSMALL` / `DONOTROUND`），实际半径是系统固定值（Win11 逻辑 8，随 DPI 缩放）。想和它对齐就必须拿这个常量，不能用主题令牌——令牌只适用于「自己画形状」的那条路（Win10 Region）。
- **`GetWindowRgn` 是 Region 分支唯一可外部核验的证据**：`PrintWindow` 不含形状裁切、本机虚拟屏又抓不到合成画面，直接查窗口 Region（`rgnType` + `PtInRegion` 打四个角）能一次问清「形状归谁、哪两个角是直角」。它同时也是「关闭态没设 Region」的反证手段。
- **截图要等面板滑入动画收敛**：`queueLoader` 有「右移 14px + 透明度」的入场动画，`PALUNE_SHOT_DELAY` 不足时抓到的是中间帧——本轮第一次取证读到的卡片左缘 1219、填色 13,15,20，正是 `reveal≈0.5`（偏移 7px、颜色被 50% 混到舞台色上）。判据不能建立在中间帧上，取数前先确认「卡片左缘 == 窗宽 − 让位数」这个不变量。
