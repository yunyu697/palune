# 人工验收清单（无法自动断言 / 必须真人确认的项）

日期：建立 2026-11-13；**2026-12-19 随 1.2.1 复核一次（口径未变；「库面板开着时关库」已改为自动探针，移出本清单）**
适用版本：`1.2.1`（当前发布版）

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

## 5. 安装包与失败态

- [ ] **真实安装目录缺 `platforms/qwindows.dll` 的提示**：装完后人为把 `bin\platforms` 改名/删除再启动，确认是中文提示（含“安全软件信任安装目录”），且 `palune.log` 有 `[ERROR] 启动自检失败`；自动化已在等价部署树上验证，见 `docs/evidence/dialogs/`。
- [ ] **安全软件拦截安装**：在开启安全软件（360/火绒/Defender 受控文件夹访问等）的干净机器上安装，确认安装结束时若关键文件缺失会弹中文提示并生成 `install-check.log`，补信任后重装可恢复。自动化无法安全制造隔离，故列为人工验收。
- [ ] **安装 → 启动 → 卸载**：在干净 Windows 用户环境复演（已有自动化记录，但属机器相关）。
- [x] **构建树直接运行**：2026-12-17 在 MS-7B54 直接跑 `build\Release\Palune.exe`（进程 PATH 未注入 Qt），启动到首帧正常、mpv 与 libsodium 均从同目录动态加载（日志可证）。**注**：这仍是本机（已装 Qt 6.8.3 的机器），「另一台没装 Qt 的开发机」这一条仍未复演。
- [ ] **构建树直接运行（异机复演）**：在没装 Qt 的开发机上双击 `build\Release\Palune.exe`。
