# 媒体库门控 · 进程级取证（2026-12-17，Palune 1.0.0）

对应 `docs/MAINPATH-1.0.md` §2.5 的三条一直空着的断言，以及 §8 判定第 1 条「关库后能完整放完一部片」。

## 为什么要造一个假服务端

「关库之后没有出站请求」这句话，用「观察到 0 次请求」是证不出来的——探针瞎了、配置没读到、
凭据缺了、客户端根本没启动，都会得到 0。所以这里必须有一个**对照组**：同一份配置、同一条凭据、
同一个服务端，只把 `library.enabled` 翻一个布尔值，看请求数会不会变。

实验设计：

| 组 | `library.enabled` | 其他 | 期望 |
|---|---|---|---|
| `off` | `false` | 同一条 server profile + 同一条系统凭据 + 同一个假 Jellyfin | 0 请求、0 扫描 |
| `on` | `true` | 同上 | ≥1 请求 + 扫描日志（证明探针能看见） |
| `default` | 不写该键 | 同上 | 按规格「已有服务器配置 → 开」恢复连接 |

假服务端是 `scripts/fake_server.py`，只做一件事：把每个请求写进日志并回一段 JSON。
凭据用 `cmdkey /generic:Palune/media-server:probe01` 预置（`CredReadW` 的 target 名是 `service/account`），
跑完即删，不残留。

## 结果

| 观测项 | `off` | `on` | `default` |
|---|---|---|---|
| 假服务端收到的请求 | **0** | **2**（`GET /Users/probe-user/Views`、`GET /Users/probe-user/Items?...`） | **2** |
| 「媒体库索引已发布 / 扫描完成」日志 | **0 条** | 2 条（5 项） | 2 条（5 项） |
| 「媒体服务器媒体库」日志 | **0 条** | 1 条（0 项 Jellyfin） | 1 条 |
| 关库后 `settings.toml` 的 server profile | 原样保留（另存 `[media.server]` 镜像） | — | 读回成功 |
| 关库后是否建索引目录 | **不建** `library/` | 建 | 建 |

`default` 组同时说明了「关库不删配置」：`off` 跑完后 profile 仍在文件里，去掉 `enabled` 键重启即自动恢复连接。

## 关库后完整放完一部片

`playback/pq-1.0.0-library-off.json`：`--pq-probe --media qa/runtime/samples/03-h264-480p-aac.mp4 --pq-seconds 20`，
配置目录仍是 `off`。

- 片长 8 s，20 条采样中 `position` 从 0 → 8 并稳定停在 8（播到片尾，不是中途卡住）
- `verdict=PASS`、`decodeOk=true`、`hwdec=d3d11va`、`lastError` 空、`frameDrop` 无异常增长
- 这段运行（`off/palune.log`，含冷启动与播放两段）里「媒体库 / 服务器 / 扫描」相关日志 **0 条**

## 判据与反证

- 判据是「同配置、只翻开关，请求数 0 ↔ 2」这一对差，而不是单看 `off` 的 0。
- 反证做过两次：① 第一版 `settings.toml` 里 JSON 引号被 PowerShell 拼成 `""id""`，TOML 解析后 profile 为空，
  `on` 组也 0 请求——正好演示了「0 不能证明任何事」，随后改用 `scripts/make_cfg.py` 生成并自校验；
  ② `off` 组的索引目录确实不存在，`on` 组存在，二者可对照。

## 仍未取的

- **§2.5 第 4 条**（面板正打开时关库 → 面板收起、焦点回窗口）：`setLibraryEnabled(false)` 会发
  `uiActionRequested("closeLibrary")`（`WindowController.cpp:814-823`），但没有可用的无头入口去「点开关」，
  命令行也派发不到这个动作，需要真点一次。
- **§2.5 第 3 条的 UI 路径**：本实验用「改配置文件 → 重启」等价复现了「关 → 重启 → 开」，
  没有在设置页里点开关。
- `Get-NetTCPConnection` 对 1 秒内的短连接采不到样（本次 6 次采样全是 0），所以网络侧的证据一律以
  **服务端日志** 为准，不用 netstat。

## 复现

```powershell
cd C:\palune-gate
pwsh -NoProfile -File .\gate_probe.ps1 -Mode on       # 对照组
pwsh -NoProfile -File .\gate_probe.ps1 -Mode off      # 门控组
pwsh -NoProfile -File .\gate_probe.ps1 -Mode default  # 重开恢复
```

脚本每次会不可逆删除对应的 `run-<mode>` 配置目录（`cmd /c rd /s /q`），不碰本机真实配置。