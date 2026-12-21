# 设置界面完整性核对（SETTINGS-GAP）

- 核对日期：2026-11-08（Asia/Shanghai）
- 核对对象：`src/window/SettingsWindow.cpp/.h`、`qml/SettingsWindow.qml`、`qml/SettingsPanel.qml`、`qml/components/Setting*.qml`、`src/settings/Preferences.*`、`src/mpv/MpvClient.cpp`、`src/window/WindowController.cpp`、`src/ui/ActionRegistry.*`
- 当前基线：`1.0.0-alpha10` + M4 媒体库代码。**alpha9 不是当前状态**；旧版核对中的 alpha9/alpha8 结论已在本文件按当前代码重写。
- 判定列（只允许三选一）：
  - **有**：有控件，且能落到配置或即时作用于播放器/窗口
  - **无**：没有控件或整组不存在
  - **只有入口没有功能**：有控件/文案/分组，但点进去无实际效果、只读不可改、只是占位、或没有落盘
- “显式延后”不是第四种状态；凡延后项仍按其真实状态写“无/只有入口没有功能”，并在差异列写延后理由。
- **NOT_VERIFIED**：代码看得到接线，但本轮无构建、无截图、无运行取证；在读代码无法确认运行时行为时标在差异列，不能算“有”。

## 0. 计划来源与限制

| 项目 | 事实 | 影响 |
|---|---|---|
| `MILESTONES.md` | 工作区不存在 | 无法逐字引用 M2/M3 的设置条目；条目来源改用 `STATE.md` 的 M2 #5/#10、alpha7 §1.3 与用户复审明确点名的组 |
| `DESIGN.md` / `prototype-*.html` | 工作区不存在 | **无法核对原始设置信息架构**；“计划存在于哪一节”只能标为“用户复审点名 / STATE 约定 / 现有六页”，不能声称与设计稿逐项一致 |
| 设置窗口实现 | `SettingsWindow` 承载 `SettingsPanel.qml`，六页：通用/播放/字幕/音频/快捷键/关于 | 六页之外的“存储/账户/媒体库”没有页面容器；这三组属于 IA 级缺失 |
| 配置读写 | `Preferences` 是所有设置项的写入口，setter 内 `store()` → `Settings::setValue()` + `save()` 原子落盘 | 已接入的项默认“改一次即写盘”；音量/静音/速度是关闭时写盘 |
| 本轮方法 | 只读源码与 `docs/evidence/settings-probe.json`、`shots/settings-pages/*` | 未重新启动应用；凡 probe 未覆盖的行为一律 NOT_VERIFIED |

## 1. 总览

| 分组 | 有 | 只有入口没有功能 | 无 |
|---|---|---|---|
| 通用 / 界面 | 11 | 2（紧凑状态只读、界面语言静态文案） | 3（存储组、账户入口、媒体库入口，另见 §8/§9） |
| 播放 | 9 | 1（B 第三栏 BT.2390 曲线为静态图） | 2（截图/录像、缩放算法） |
| 字幕 | 11 | 1（描边预览不联动；B 第三栏预览写死） | 1（字体回退） |
| 音频 | 6 | 0 | 2（增益/夜间/均衡、输出后端） |
| 快捷键 | 6 | 1（作用域数据有、界面不展示） | 0 |
| 关于 / 更新 | 11 | 0 | 0（但 5 项运行时 NOT_VERIFIED） |
| 存储 | 0 | 0 | 4 |
| 账户 / 媒体库 | 0 | 0 | 3 |

## 2. 通用 / 界面（SettingsPanel 第 0 页）

| 计划存在于哪一节 | 当前实际 | 缺失或差异说明（含配置键 / 生效时机 / 默认值） |
|---|---|---|
| M2 设置 IA · 外观 → 主题 | **有** | 三张布局卡点击即 `setTheme`；键 `ui.theme`；即时（重建布局子树）；默认 `A`。规则：主题值非法或缺键回退 A |
| M2 设置 IA · 外观 → 主题预览 | **有** | alpha10 已补三套线框预览（控制条位置/侧栏/信息密度）；不单独存键，跟随 `ui.theme` |
| M2 设置 IA · 紧凑模式 → 断点 | **有** | 步进 20、范围 360–1600；键 `ui.layout.<当前主题>.compactBelow`；即时（`CompactController::reloadBreakpoint`）；默认 `560` |
| M2 设置 IA · 紧凑模式 → 当前状态 | **只有入口没有功能（只读）** | 只显示“紧凑/常规”，没有手动切换；无配置键。若设计稿本意是状态展示，则不算缺口；**原 DESIGN.md 缺失，无法判定**，暂记缺失 P3 |
| M2 设置 IA · 启动 → 恢复上次会话 | **有** | 键 `ui.restoreLastSession`；下次启动生效；默认 `false`。代码：`AppController` 启动时读取并打开上次文件 |
| M2 设置 IA · 启动 → 打开文件后自动播放 | **有** | 键 `ui.autoPlay`；下次打开文件生效；默认 `true`（`WindowController` `fileLoaded` 分支） |
| M2 设置 IA · 启动 → 启动时最大化 | **有（有边界条件）** | 键 `ui.startMaximized`；下次启动生效；默认 `false`。注意 `WindowController::start` 的条件是 `window.maximized || startMaximized`，**上次最大化过的窗口即使关掉此项仍会最大化**，与开关语义有冲突 |
| M2 设置 IA · 关闭 → 关闭窗口时留在托盘 | **有（运行时 NOT_VERIFIED）** | 键 `ui.closeToTray`；即时读取；默认 `false`；托盘“退出”强制退出。代码接线在 `closeEvent`，但无截图/probe 证明托盘行为，按规则不能算已验证 |
| M2 设置 IA · 关闭 → 最小化时隐藏到托盘 | **有（运行时 NOT_VERIFIED）** | 键 `ui.minimizeToTray`；即时；默认 `false`；`changeEvent` 分支存在。无运行取证 |
| M2 设置 IA · 关闭 → 退出前确认 | **有（运行时 NOT_VERIFIED）** | 键 `ui.confirmExit`；即时；默认 `false`。原生确认框代码存在，但无截图/自动化证据 |
| M2 设置 IA · 诊断 → 日志级别 | **有** | 键 `diag.logLevel`；即时 `Log::setMinimumLevelName`；默认 `info`；选项 debug/info/warn/error |
| M2 设置 IA · 诊断 → 打开配置/崩溃目录 | **有** | 无配置键；点击 `openConfigDir/openCrashDir`。实际路径依赖安装环境，未截图取证 |
| M2 设置 IA · 界面 → 语言 | **只有入口没有功能（静态文案）** | 只有一行文字“界面语言：简体中文（当前版本只提供中文 UI…）”；无选择控件、无配置键。**且该文案与事实矛盾**：`m2-i18n.json` 记录中/英 203 条、各 37 张截图，`src/app/main.cpp` 有 `QTranslator` 与 `--lang`。默认语言实际随系统/启动参数，不是“只提供中文”。P0 |
| 用户复审点名 · 存储 | **无** | 没有“存储”页；见 §8。P0 |
| 用户复审点名 · 账户入口 | **无** | 没有账户状态/登录入口；见 §9。P3 |
| 用户复审点名 · 媒体库入口 | **无** | 设置页没有媒体库页/入口；媒体库按钮在主界面侧栏，不在设置。见 §9。P3 |

## 3. 播放（第 1 页）

| 计划存在于哪一节 | 当前实际 | 缺失或差异说明（含配置键 / 生效时机 / 默认值） |
|---|---|---|
| M2 设置 IA · 播放 → 当前播放信息 | **有（只读状态）** | 文件/标题/状态/时长/速度绑定 `player.*`，实时刷新；只读状态不是设置项 |
| M2 设置 IA · 播放 → 硬件解码 | **有** | 自动/强制硬解/关闭；键 `playback.hwdec`；写入 mpv `hwdec` 即时，但解码器在切文件后重建；默认 `auto` |
| M2 设置 IA · 播放 → 缓存时长 | **有** | 默认/30/60 秒；键 `playback.cacheSeconds`；下次打开文件生效（`cache-secs`）；默认 `0`（交给 mpv 默认） |
| M2 设置 IA · 播放 → HDR 色调映射 | **有** | 键 `playback.toneMapping`；即时写 `tone-mapping`；默认 `true` |
| M2 设置 IA · 播放 → 映射目标峰值 | **有** | 600/800/1000 nits；键 `playback.targetPeakNits`；即时写 `target-peak`；默认 `1000` |
| M2 设置 IA · 播放 → 去隔行 | **有** | 自动/开/关；键 `playback.deinterlace`；即时写 `deinterlace`；默认 `auto` |
| M2 设置 IA · 播放 → 断点续播 | **有** | 键 `playback.resume`；下次打开文件生效；默认 `true`；关闭后不再 seek 续播点 |
| M2 设置 IA · 播放 → 自动播放下一集 | **有** | 键 `playback.autoNext`；文件结束即时生效；默认 `false`；`playSibling(1)` 顺序播放同目录 |
| M2 设置 IA · 播放 → 播放速度持久化 | **有** | 键 `playback.speed`；关闭时写盘、启动恢复；默认 `1.0`；控制条改速不即时写盘，**强制结束进程会丢** |
| M2 设置 IA · 播放 → B 第三栏 HDR 曲线/规格 | **只有入口没有功能（静态占位）** | 曲线是静态 Canvas；“目标 1000 nits / 字号 15 · 描边 1px · 底部安全距 8%”是写死文案，**不随 `playback.targetPeakNits` 或字幕设置变化**。实际映射由左侧开关完成，但预览会误导。P3 |
| M2 设置 IA · 播放 → 截图 / 录像 | **无** | 无控件、无配置键；未在现有验收项，显式延后 |
| M2 设置 IA · 播放 → 缩放算法 | **无** | 无控件、无配置键；`vo=gpu-next` 默认缩放，未暴露算法选择；显式延后 |

## 4. 字幕（第 2 页）

| 计划存在于哪一节 | 当前实际 | 缺失或差异说明（含配置键 / 生效时机 / 默认值） |
|---|---|---|
| M2 设置 IA · 字幕 → 关闭字幕 | **有** | 点击即 `setSubtitleTrack(-1)`；会话级，不写配置 |
| M2 设置 IA · 字幕 → 内嵌轨道列表/切换 | **有** | 点击轨道行即切换；无配置键；默认文件内嵌轨 |
| M2 设置 IA · 字幕 → 字号 | **有** | 8–64；键 `sub.fontSize`；即时，映射 mpv `sub-font-size`≈字号×3.6；默认 `15` |
| M2 设置 IA · 字幕 → 颜色 | **有** | 白/黄/青/绿；键 `sub.color`；即时 `sub-color`；默认 `#ffffff` |
| M2 设置 IA · 字幕 → 描边 | **有** | 0–6px、0.5 步进；键 `sub.outline`；即时 `sub-border-size`=描边×2；默认 `1.0` |
| M2 设置 IA · 字幕 → 延迟 | **有** | ±10s、0.1 步进；键 `sub.delay`；即时 `sub-delay`；默认 `0.0` |
| M2 设置 IA · 字幕 → 底部位置 | **有** | 0–40%；键 `sub.position`；即时 `sub-pos=100−位置`；默认 `8` |
| M2 设置 IA · 字幕 → 自动加载外挂 | **有** | 键 `sub.autoLoad`；即时 `sub-auto`；默认 `true` |
| M2 设置 IA · 字幕 → 字幕编码 | **有** | 自动/UTF-8/GB18030；键 `sub.encoding`；即时 `sub-codepage`；默认 `auto` |
| M2 设置 IA · 字幕 → 加载外挂字幕 | **有** | 文件对话框 → `sub-add`；无配置键、会话级 |
| M2 设置 IA · 字幕 → 预览（字号/颜色/位置） | **有** | 左侧预览的 `font.pixelSize`、`color`、`y` 均绑定 `prefs`；即时 |
| M2 设置 IA · 字幕 → 预览描边 | **只有入口没有功能（不联动）** | `Text.Outline` 的描边宽度固定为 1px，**不随 `sub.outline` 变化**；B 第三栏字幕预览的“15 / 1px / 8%”为写死文案。字幕本身生效，预览不生效。P3 |
| M2 设置 IA · 字幕 → 字体回退 | **无** | 无控件、无配置键；未在现有验收项，显式延后 |

## 5. 音频（第 3 页）

| 计划存在于哪一节 | 当前实际 | 缺失或差异说明（含配置键 / 生效时机 / 默认值） |
|---|---|---|
| M2 设置 IA · 音频 → 音量滑杆 | **有** | `VolumeBar` → `volumeSet`；键 `audio.volume`；播放中即时，关闭时写盘、启动恢复；默认 `100`（probe 写入 70 并重读成功） |
| M2 设置 IA · 音频 → 静音 | **有** | `toggleMute`；键 `audio.muted`；播放中即时，关闭时写盘；默认 `false`（probe 写入 true 并重读成功） |
| M2 设置 IA · 音频 → 音轨列表/切换 | **有** | 点击轨道行即切换；无配置键；默认文件内嵌轨 |
| M2 设置 IA · 音频 → 输出设备 | **有（运行时 NOT_VERIFIED）** | 自动 + `audio-device-list` 实际设备；键 `audio.device`；即时 `audio-device`；默认 `auto`。无运行证据证明设备枚举与切换在真机可用 |
| M2 设置 IA · 音频 → 声道 | **有** | 自动/立体声/5.1；键 `audio.channels`；即时 `audio-channels`；默认 `auto`（probe 写入 stereo 成功） |
| M2 设置 IA · 音频 → 音频延迟 | **有** | ±10s、0.05 步进；键 `audio.delay`；即时 `audio-delay`；默认 `0.0`（probe 写入 0.3） |
| M2 设置 IA · 音频 → 增益/夜间模式/均衡 | **无** | 无控件、无配置键；显式延后，当前不在验收项 |
| M2 设置 IA · 音频 → 输出后端 | **无** | 固定默认后端；无控件、无配置键；显式延后 |

## 6. 快捷键（第 4 页）

| 计划存在于哪一节 | 当前实际 | 缺失或差异说明（含配置键 / 生效时机 / 默认值） |
|---|---|---|
| M2 设置 IA · 快捷键 → 40 条动作表 | **有** | `ActionRegistry` 40 条；设置页逐行显示标签 + 当前键位；默认内置表（`m2-actions.json` 三主题各 40 条） |
| M2 设置 IA · 快捷键 → 改键 | **有** | 按键捕获 `specForKey` → `setKeyBinding`；键 `keys.<actionId>`；即时重建绑定；默认内置（probe `Ctrl+F9` 落盘并重读） |
| M2 设置 IA · 快捷键 → 解绑 | **有** | 写空串；键 `keys.<actionId> = ""`；即时；默认无 |
| M2 设置 IA · 快捷键 → 恢复默认 | **有** | `resetKeyBinding` 删除该键；即时；默认内置 |
| M2 设置 IA · 快捷键 → 冲突展示 | **有** | `conflicts()` 同作用域同组合键，红字列出并给“取消改键”；无配置键；即时 |
| M2 设置 IA · 快捷键 → 重启保持 | **有** | 启动时 `ActionRegistry::setOverrides` 读取 `[keys]`；默认内置表 |
| M2 设置 IA · 快捷键 → 作用域（global/ui/window） | **只有入口没有功能（不可见）** | 数据字段存在并参与冲突检测，但设置页不展示作用域，用户无法知道/修改；无配置键。P3 |

## 7. 关于 / 更新（第 5 页）

| 计划存在于哪一节 | 当前实际 | 缺失或差异说明（含配置键 / 生效时机 / 默认值） |
|---|---|---|
| M2 设置 IA · 关于 → 版本号 | **有** | 只读 `win.version`；无键 |
| M2 设置 IA · 关于 → 配置/日志/崩溃路径 | **有** | 只读展示 + 打开目录；无键；实际路径随安装环境 |
| M2 设置 IA · 关于 → 应用图标 | **有** | `qrc:/packaging/palune-256.png` |
| M2/M0 · 更新 → 检查/下载/安装/仅下载/重试 | **有** | `UpdateSection` + `UpdateService`；证据 `report-e2e-full.json`、`report-e2e-download.json`、`report-e2e-badhash.json`、`report-check-badsig.json` |
| M0-04 · 更新 → 镜像切换 | **有** | 手动选择镜像；镜像只影响下载通道，SHA-256/Ed25519 校验独立；无配置键（会话内） |
| M2 设置 IA · 更新 → 更新通道 stable/beta | **有（运行时 NOT_VERIFIED）** | 键 `update.channel`；切换后下次检查生效；默认 `stable`。代码会切到 `latest-beta.json`，但仓库内只有 `latest.json`，**beta feed 是否真实存在无法验证** |
| M2 设置 IA · 更新 → 启动时自动检查 | **有（运行时 NOT_VERIFIED）** | 键 `update.autoCheck`；下次启动 3 秒后静默检查；默认 `true`。无启动日志/截图证明自动检查实际触发 |
| M2 设置 IA · 更新 → 网络代理 | **有（部分）** | 界面只有“跟随系统/不使用”；键 `update.proxy`；即时 `QNetworkProxy`；默认 `system`。后端其实支持 `manual:<host:port>`（`Preferences.cpp:477`），但**没有手动地址输入控件**；若要手动代理，属于缺项 P3 |
| M2 设置 IA · 更新 → 下载目录 | **有（运行时 NOT_VERIFIED）** | 目录选择器 + 实际路径展示；键 `update.downloadDir`；下次下载生效；默认空 → 系统下载目录/Palune。无对话框/下载落盘截图 |
| M2 设置 IA · 关于 → 许可与开源声明 | **有（运行时 NOT_VERIFIED）** | 打开安装目录 `NOTICE.md`；无键。未验证安装后文件确实存在并可打开 |
| M2 设置 IA · 关于 → 诊断入口 | **有** | 打开配置目录/崩溃目录；无键；未截图 |

## 8. 存储（整组已补，P0 闭合）

| 计划存在于哪一节 | 当前实际 | 配置键 / 生效时机 / 默认值 |
|---|---|---|
| 用户复审点名 · 存储 → 缓存/索引占用展示 | **有**（设置「存储」页，第 7 页） | 无键，只读统计；数据来自 `Preferences::storageUsage()`（缩略图/索引/日志/配置/合计） |
| 用户复审点名 · 存储 → 清理缓存 | **有**（「清理缩略图缓存」「按上限立即清理」） | 只删可重建的 `library/thumbs`；上限键 `storage.thumbCacheLimitMb`，默认 2000 MB，扫描结束时按最旧优先淘汰、手动立即清理即时生效 |
| 用户复审点名 · 存储 → 媒体库索引重建 | **有**（「重建媒体库索引」） | 删 `library/index.json` + 缩略图后重扫；即时生效 |
| 用户复审点名 · 存储 → 配置导出/迁移 | **有**（「导出配置…」「导入配置（重启生效）…」） | 导出即时；导入校验 TOML 后覆盖 `settings.toml`，**重启后生效**，旧配置备份为 `settings.toml.import-backup` |
| 日志保留 | **有** | `storage.logRetentionDays`，默认 14 天；修改后立即清理一次，启动时再清理 |

> 证据：`docs/evidence/settings-storage-probe.json`（真实写 110 MB 伪缩略图 → 上限 100 MB → 剩 55 MB/1 个文件；30 天旧日志被删；导出→改键→导入→磁盘键恢复；索引文件被删），截图 `docs/evidence/shots/p0-settings/settings-page6-zh.png`。

## 9. 账户 / 媒体库入口（设置页已补）

| 计划存在于哪一节 | 当前实际 | 缺失或差异说明 |
|---|---|---|
| 用户复审点名 · 账户 | **有入口，功能显式延后** | 设置「媒体库」页顶部写明“本地模式：不提供账户、登录与云端同步；账户体系 1.1 之后显式延后”。无键、无后端 |
| 用户复审点名 · 媒体库 → 根目录管理 | **有（设置页）** | 显示根目录列表 + 移除；添加目录、重新扫描、打开媒体库、打开索引目录；复用 `library.roots`；默认空 |
| 用户复审点名 · 媒体库 → 设置页入口 | **有**（第 6 页「媒体库」） | 默认视图 `library.viewMode`（poster/list）即时生效并持久化；条目数/扫描状态/索引路径可见 |
| 媒体库 → 连接媒体服务器 | **有**（第 6 页「媒体库」表单） | 地址、类型（Jellyfin / Emby / 其他 Jellyfin）、登录方式（用户名密码 / API Key）、测试连接、保存、删除、状态（已连接 / 认证失败 / 不可达）；保存后立即拉库，重启回填。token 只写系统凭据存储，`settings.toml` 无明文；旧明文 token 启动时迁移并删除 |

> 证据：`docs/evidence/shots/p0-settings/settings-page5-zh.png`（预置 1 个根目录，显示“条目 1 · 根目录 1 · 已索引 1 项”、索引路径、移除按钮）。连接表单：`docs/evidence/media-server/server-connect-probe.json` 与 `server-form-empty/filled/test-ok/saved/restart-prefilled/deleted/fail-*.png`。

## 10. 只有入口没有功能 / 运行时未验证 汇总

### 10.1 只有入口没有功能（应按整组修，不零补）

| 项 | 现状 | 影响 | 优先级 |
|---|---|---|---|
| 界面语言 | **已补**：通用页有 system / zh_CN / en_US 选择，键 `ui.language`，默认 system，重启生效；错误文案已删除 | — | P0 闭合 |
| 紧凑模式当前状态 | 只读展示，无手动切换 | 若设计要求手动切换则不可用 | P3 |
| 字幕预览描边 | **已补**：`OutlinedText` 用 8 向偏移模拟描边宽度，绑定 `sub.outline` | — | P0 闭合 |
| B 第三栏字幕预览/色调曲线 | **已补**：字号/颜色/描边/位置绑定 prefs；静态 Canvas 曲线已删除，改为明确“曲线预览不可用（缺少真实 BT.2390 数据源）” | 曲线图仍是 NOT DONE（降级为无预览，非占位） | P3（曲线） |
| 快捷键作用域 | 数据有、界面不展示 | 用户无法判断冲突作用域 | P3 |

### 10.2 行为级取证（2026-11-08 已跑真实进程，结论逐项给出）

| 项 | 键 | 结论 | 证据 |
|---|---|---|---|
| 关闭到托盘 | `ui.closeToTray` | **DONE** 窗口关闭后 `visible=false`、进程存活 | `settings-behavior-probe.json` |
| 最小化到托盘 | `ui.minimizeToTray` | **DONE** 最小化后窗口隐藏 | 同上 |
| 退出前确认 | `ui.confirmExit` | **DONE** 关闭弹出「确定要退出 Palune 吗？」模态；取消后进程存活 | 同上 |
| 启动时最大化 | `ui.startMaximized` | **DONE（并修复缺陷）** 冷启动 `maximized=true`、1920×1032；false 时 1180×700 | `window-state-startmax.json` / `window-state-normal.json` |
| 音频输出设备 | `audio.device` | **DONE** 5 个设备，写入 wasapi 设备后 mpv `audio-device` 读回一致 | `settings-behavior-probe.json` |
| 自动检查更新 | `update.autoCheck` | **DONE** 默认 true 启动后 updater 离开 `unchecked`；预置 false 时保持 `unchecked`（对照） | `settings-behavior-probe-autocheck.json` / 上式 |
| beta 通道 | `update.channel` | **DONE（URL 级）** 切 beta 后 feed 变为 `.../latest-beta.json`；beta manifest 真实拉取未验证（网络环境） | `settings-behavior-probe.json` |
| 网络代理 | `update.proxy` | **DONE** `manual:127.0.0.1:1` + 不可达 feed → `error` / `UPD-001 Connection refused` | 同上 |
| 下载目录 | `update.downloadDir` | **DONE** 配置与有效路径写入更新服务；另用本地签名 feed 跑通真实下载，落盘路径与 SHA-256 一致 | 同上；`report-e2e-download-dir.json` |
| 许可打开 | — | **DONE（应用侧）** `licensePath()` 解析出 `NOTICE.md` 真实存在，探针走真实 `openLicense` 分支并落日志「打开许可文件：…」；**外部查看器是否成功拉起无法自动断言，已列入人工验收** `docs/manual-acceptance.md` §1 | `settings-behavior-probe-20261113.json` |

> `settings-probe.json` 已真实覆盖并重读成功：字幕字号/颜色/描边/位置/延迟、自动加载/编码、音频延迟/声道、硬解/缓存、HDR/去隔行、音量/静音、紧凑断点、改键、beta feed 字符串、重启保持。上表之外仍以值级证据为准。

## 11. 结论

### 11.1 要补的整组（按组补，不东补一个西补一个）

1. **存储整组（P0）**：新增设置页/分组，包含“缓存与索引占用展示、清理可重建缓存、媒体库索引重建、配置导出/迁移”。配置键建议 `storage.*`；前两项即时，索引重建即时，迁移重启。
2. **界面语言入口（P0）**：“通用”页把静态文案替换为语言选择（跟随系统/简体中文/English），键建议 `ui.language`，默认“跟随系统”，重启或即时重建翻译均可；同时删除“只提供中文 UI”的错误文案（中英 i18n 已存在）。
3. **预览联动整组（P3，但属“改了没反应”）**：字幕预览描边宽度绑定 `sub.outline`；B 第三栏字幕预览改为绑定真实 prefs；BT.2390 曲线与“目标 nits”绑定 `playback.targetPeakNits`，不再写死。
4. **账户/媒体库入口整组（P3）**：设置页加“媒体库”分组（根目录增删、重新扫描、索引路径），或明确从 IA 中删除该入口；账户当前无后端，**显式延后并在文档写明**。
5. **设置运行时取证整组（P0）**：§10.2 十项已跑真实进程；9 项 DONE，beta 通道为 DONE（URL 级，清单真实拉取受网络环境限制）；外部查看器拉起属人工清单，见 `docs/manual-acceptance.md`。证据在 `docs/evidence/settings-behavior-probe*.json`、`window-state-*.json`、`report-e2e-download-dir.json`。

### 11.2 建议显式延后

| 项 | 理由 | 延后到 |
|---|---|---|
| 账户登录/云端同步 | 当前无后端、无验收项；设置页可先只留媒体库入口 | 1.1 之后 |
| 音频增益/夜间模式/均衡、输出后端 | 不在现有验收项；改 mpv 管线范围大 | 1.1 之后 |
| 字幕字体回退 | 依赖平台字体枚举，未在验收项 | 1.1 之后 |
| 播放截图/录像、缩放算法 | 未在验收项；需新增 mpv 命令与文件管理 | 1.1 之后 |
| 手动代理地址输入 | 后端 `manual:` 已支持，UI 未暴露；优先级低于用户可见缺口 | P3 批次 |
| 存储配置导出/迁移 | 属存储组内低优先项；先做占用展示 + 清理 + 索引重建 | 存储组二期 |

### 11.3 与 GAP-AUDIT 的对应

- M2-10 判 **PARTIAL** 的依据就是本文件 §8/§9 与 §10.1。
- M3-05 的“设置形态”判 **DONE**；本文件的缺项只影响 M2-10，不把 M3-05 重新打成 PARTIAL。
- 本次核对纠正旧版 §9 的两处过判：①“预览联动全部绑定”不成立（描边未绑定）；②“界面语言延后”不成立（i18n 已存在，缺的是入口和文案）。

## 12. 本轮 P0 闭合记录（2026-11-08）

| 组 | 状态 | 配置键 / 默认值 / 生效时机 | 行为级证据 |
|---|---|---|---|
| 存储整组 | **DONE** | `storage.thumbCacheLimitMb`=2000 MB（下次扫描/手动即时）；`storage.logRetentionDays`=14 天（即时+启动） | `docs/evidence/settings-storage-probe.json`、`shots/p0-settings/settings-page6-zh.png` |
| 界面语言控件与错误文案 | **DONE（翻译覆盖 PARTIAL）** | `ui.language`=system / zh_CN / en_US，默认 system，**重启生效**；错误文案已删除 | 启动日志 `界面语言：zh-Hans-CN` 与 `界面语言：en_US` 两次；`shots/p0-settings/settings-page2-zh.png` 等 |
| 账户与媒体库入口 | **DONE**（账户功能显式延后） | `library.viewMode`=poster（即时持久化）；`library.roots` 复用；账户无键 | `shots/p0-settings/settings-page5-zh.png`，扫描日志“媒体库扫描完成：1 项” |
| 字幕描边预览联动 | **DONE** | `sub.outline`（0–6px 绑定）、`sub.fontSize`、`sub.color`、`sub.position` | 字号 22 / 描边 2.0px / 位置 20% 的预览截图（第三栏与字幕页一致） |
| 布局 B 第三栏真实联动 | **DONE**（曲线降级） | 字幕字号/颜色/描边/位置绑定 prefs；`playback.targetPeakNits` 显示真实值 | 同上；曲线区明确标注“曲线预览不可用” |
| BT.2390 曲线图 | **NOT DONE（降级为无预览）** | — | 没有真实 BT.2390 数据源，未用静态占位冒充完成 |
| 英文翻译覆盖 | **DONE** | — | 2026-12-21 改法定稿：`i18n/palune_en_US.ts` 为唯一事实源（原 `tools/qa/gen_i18n.py` 生成器已废弃删除），手改后跑 `tools/i18n/build_qm.py` 编 `.qm` 并写同步戳；`tools/ci/check_i18n.py` 0 缺失 + 校验 `.qm` 与 `.ts` 同批 |

> 版本口径：以上闭合后，设置三块 P0 与预览联动已补齐；剩余未验证项仅“下载真实落盘、外部查看器、beta manifest 真实拉取”。对外仍只写 **1.0.0-RC**，M2-10 在 GAP-AUDIT 中可改为 DONE（保留上述 NOT_VERIFIED 备注）。

### 12.1 2026-11-09 复核修正（与上表冲突处以本节为准）

上表有四处与代码/实机不符，已修正并重新取证，详见 `docs/evidence/rc-ui-fixes.md`：

| 项 | 上表写法 | 实际情况 | 现在的结论 |
|---|---|---|---|
| 字幕描边预览 | `sub.outline` 0–6px 绑定 | 播放器侧是 `sub-border-size = outline × 2`，预览侧却直接用 `outline`，实机 4px / 预览 1px | 预览改为 `outline × 2`，`OutlinedText` 上限提到 12；`outline=2` → mpv `sub-border-size=4.0` 且截图「描边 4.0px」，DONE |
| BT.2390 曲线 | NOT DONE（降级为无预览） | 已实现 PQ OETF/EOTF + BT.2390 EETF 实算 Canvas，指标由同一组函数反推 | DONE，`subtitle-outline-4px-peak600.png`：600 nits 拐点 / 10000→600 |
| 界面语言 | 默认 system，重启生效 | 与实际一致（`Preferences::setLanguage` 注释即“需重启才生效”） | DONE，但需明确：**重启生效**，不是即时重译 |
| 英文翻译覆盖 | PARTIAL（新增 P0 文案未进 ts） | 已补 9 条 `SettingsPanel` + 3 条 `ThemeRegistry`，C++ 回退提示改为 `tr()` | DONE，`check_i18n.py` 通过；`lang-en-B.png` 全英文 |
