# Palune — 跨平台播放器技术方案

> 4.4.0 起本文只保留现状：内部怎么分层、怎么跑、主题机制怎么落地。
> 评估期的方案对照与逐项否决（四种嵌入途径、UI 框架选型、平台矩阵、媒体库草案、风险与待拍板、评审结论）已移出仓库（原 ARCHITECTURE-design-phase.md），索引与取回方式见 `docs/HISTORY.md`。
> 长期约定进 `decisions/ADR-*.md`，出问题进台账。

> 产品名：**Palune** · 类型：技术方案（评审稿） · 版本 v1.0 · 日期 2026-11-06
> 目标平台：Windows 10 1809+ / macOS 13+ / Linux（X11 与 Wayland）
> 关联文档：[MILESTONES.md](./MILESTONES.md)
> 本文只做决策、规格与风险说明，不包含代码，不建仓。

> **归属与维护（2026-11-08 起）**
> 本文是 Palune 的设计基线文档，现随源码仓维护于 `docs/ARCHITECTURE.md`。
> 此前它只存在于工作区外的设计目录（`temp_20261106_03/docs/`），导致 §5.10
> 标识与更新地址的修订无法随 commit 交付；自本次起，任何架构/标识变更都必须在
> 本仓内改本文并随代码提交。文中的决策编号（D1–D12）与章节号（§0–§12）作为
> 外部引用契约保持稳定，不随实现进度重排。

---

## 0. 结论摘要

| 编号 | 决策 | 选 | 不选 | 一句话理由 |
|---|---|---|---|---|
| D1 | 播放内核 | 进程内 libmpv（render context 出帧） | mpv 子进程 + IPC 作为默认路径 | 进程内才能做像素级 UI 合成、GPU 直出与 HDR 元数据控制；IPC 无法交付帧 |
| D2 | Windows 呈现 | `--wid` + `--vo=gpu-next --gpu-context=d3d11`（mpv 自管交换链）+ 独立透明 UI 覆盖窗 | 只用 Qt 场景内合成 | 这是 1.0 唯一能稳定拿到 HDR10 直通与 `d3d11va` 零拷贝的路径 |
| D3 | macOS / Linux 呈现 | libmpv OpenGL render API 出帧到 Qt 的 FBO | `--wid` 嵌入 / 独立窗口 | macOS 的 `wid`（NSView）会吞输入且叠加层脆弱；Wayland 根本没有 `wid` |
| D4 | UI 框架 | Qt 6.8 LTS + QML（单一栈）+ 薄原生层 | Tauri / Electron / 原生三套壳 | 唯一能同时满足“帧由我们合成 + 三平台一致 + 自绘原生质感”的选项；代价见 §3.4 |
| D5 | 兜底路径 | 保留 IPC **仅**用于 CI、诊断、外部控制；渲染兜底用“独立窗口模式” | 把子进程播放作为用户可见兜底 | 子进程同样解决不了 UI 叠加与 HDR；反而多一层状态同步 |
| D6 | 功能边界 | 3D/VR、在线字幕、蓝光菜单降为 P2 或明确砍掉 | 以“覆盖所有桌面功能”为字面承诺 | 这些能力的投入产出比极低，且部分在现代生态已不可行；媒体库不在砍掉名单内，见 D10 |
| D7 | 许可 | 自建 `-Dgpl=false` 的 libmpv（LGPLv2+）+ Qt 动态链接（LGPLv3） | 发行版预编译包 / 静态链接 Qt | 闭源分发必须可控；预编译包通常带 GPL 或版本漂移 |
| D8 | macOS 分发 | Developer ID + 公证（Hardened Runtime）直发 | 1.0 上 Mac App Store 沙盒版 | 沙盒会阻断任意路径读取与脚本/子进程，功能对齐全毁；先直发，沙盒版另立 |
| D9 | 界面主题 | A/C 两套**布局级**主题（B 于 4.9.0-beta21 移除），默认 A；令牌 / 组件 / 布局模式 / 装配四层分离 | 三套 QSS/CSS 覆盖，或最后补一层皮 | 主题差异改变控件结构与视频可用面积，样式覆盖无法表达；分层同时保证切主题不触碰播放层（§7） |
| D10 | 媒体库接入 | 独立“内容源层” + 三适配器覆盖五家（Jellyfin/Emby 家族、极空间/飞牛复用、Plex 独立），海报墙与进度双向同步 | 内置刮削自建媒体库，或只做 DLNA/UPnP 浏览 | 五家都有可用的服务端接口；自刮削识别率不可控且要自维护元数据源；内容源层与播放内核解耦，换适配器不动播放代码（§8） |
| D11 | 范围与质量基线 | P0 收敛为十项 + 五项手感指标；SDR 为基线、HDR 三态可见；不做皮肤系统；字幕 ASS/SRT 双轨 | 以“大而全功能清单”为验收基线；字幕全走 libass；用 HDR 开关冒充支持 | 范围不收敛就交不了期；手感必须可测；跨平台没有位图皮肤的对应物；SRT 需要跟随主题令牌（§11） |
| D12 | 产品命名与标识 | **Palune**；三平台标识统一 `app.palune.player`，公测前冻结；目录/安装包/更新源同源命名 | 先占位后改名，或三平台各用一套标识 | 标识与钥匙串、TCC、公证票据、更新链绑定，对外发布后不可逆（§5.10） |

**四条必须先接受的硬事实**（决定了上面的分平台方案与媒体库策略）：

1. libmpv 的 render API 只有 **OpenGL / D3D11 / Software** 三种后端；D3D11 后端是 mpv 0.42 才加入的新 API（`render_d3d11.h`，client API 2.6），尚缺生产验证。
2. macOS 上 libmpv **没有 Metal 后端**；render API 只能 OpenGL。OpenGL 自 macOS 10.14 起被标记弃用但仍以 4.1 兼容形态存在。
3. **Wayland 不支持 `--wid` 外部窗口嵌入**（`client.h` 明确 `wid` 仅 X11 / win32 / macOS）；Wayland 必须走 render API 并由我们提供 EGL 上下文与 surface。
4. 极空间与飞牛只被证实“对外提供 Emby / Jellyfin 兼容服务”，其内部实现与端点覆盖率**未被证实**。工程上必须按“兼容层”处理：配对时做能力探测，缺项即降级，绝不能假设与官方 Jellyfin/Emby 100% 一致（§8）。

因此本方案不是“一条渲染路径通吃”，而是 **一个呈现抽象 + 分平台最优实现**。这会在 §2.4 展开。

---

## 1. 目标、边界与验收基线

### 1.1 功能范围的定义：以播放任务为中心

我们覆盖的是**我们自己的播放能力集合**，不追求逐项复刻任何商业产品的私有实现：

- 播放核心：硬解、HDR、色彩管理、声道/直通、变速、字幕、章节、书签、播放列表、截图、录制、逐帧、滤镜、网络流。
- 内容源：Jellyfin / Emby / Plex 协议接入（含极空间、飞牛的兼容层），海报墙与跨设备播放进度同步（见 §8）。
- 交互能力：可改键、全局热键、置顶/迷你窗、单实例、拖拽、右键菜单、播放历史与续播。
- **不做**：私有的二进制皮肤格式、闭源解码器私有路径、电视卡/DVB 驱动栈、DRM 流媒体。

### 1.2 界面语言与两主题的定义

共同视觉语言是**单窗口、内容优先、无边框 chrome、克制动效**，它不是唯一布局。1.0 同时提供两套**布局级**主题（4.9.0-beta21 起 A/C），默认 A；差异见 §6.2，机制见 §7：

- **共同语言**：单窗口、内容优先、无边框 chrome、克制动效（180ms）、键盘优先、所有 P0 操作在两套主题下都可达。
- **A（默认，浮层式）**：浮层 chrome，视频区占满窗口；底部 OSC 自动隐藏；播放列表按需滑出，滑出不改变视频布局。
- **B（停靠式）**：右侧检查器常驻、底部 dock 不覆盖视频；播放/跳转/音量/速度合并为一个 transport 组件；视频可用面积 = 窗口 − 顶 − 底 − 右。
- **C（沉浸式）**：顶部细进度条 + 悬浮胶囊控件，几乎不占画面；播放列表以全屏 overlay 呈现，视频可用面积最大。

两者的差异不止颜色与圆角，而是**组件结构、控件分组、进度条形态、画面可用面积**。因此“主题”在本方案里是一等公民，不是换皮；本文其余章节（快捷键、平台差异、性能纪律）都按两主题并存的前提书写。

### 1.3 质量基线（后续里程碑的验收锚点）

| 指标 | 1.0 目标 | 测量方式 |
|---|---|---|
| 4K60 HEVC HDR10 播放 | 掉帧 ≤ 0.01%，音频 glitch 0 | `frame-drop-count` + 音频欠载日志，2h |
| 启动到首帧（本地 1080p） | ≤ 1.5s（1.0 门槛）；内部目标 ≤ 800ms | 打点日志（进程启动 → 首帧呈现） |
| 本地 seek 精度 | 帧精确；p95 延迟 ≤ 200ms（1080p） | 自动化 seek 脚本 |
| 8h 连续播放内存漂移 | ≤ ±10%，无崩溃 | 进程 RSS 采样 |
| UI 帧率 | 播放中稳定 60fps，UI 帧时间 p95 ≤ 16.7ms | Qt frame stats |
| 崩溃恢复 | 异常退出后重启恢复到 ±1s 位置 | 强杀进程测试 |
| 8K | **不承诺**，仅能力探测与提示 | 支持矩阵记录，不作为保证 |
| 支持媒体矩阵 | 60 个样本 × 3 OS，失败率 < 0.5% 且有据可查 | 见 MILESTONES M3 |

---

## 5. 工程结构（问题 4）

### 5.1 分层

```
┌──────────────────────────────────────────────┐
│ UI 层（QML）：A/C  布局 / 共享组件 / 设置 / 对话框  │
├──────────────────────────────────────────────┤
│ 应用服务层：PlayerFacade / Shortcut / Theme /  │  ← 只依赖 core，不依赖 Qt 细节
│            MediaLibraryService（§8）          │
├──────────────────────────────────────────────┤
│ 播放域（core）：状态机 / 队列 / 历史 / 书签    │  ← 可单元测试，无 UI
├───────────────┬──────────────┬───────────────┤
│ libmpv 适配层  │ 呈现抽象层    │ 持久化层       │
│ (MpvClient)   │ (Presenter)  │ (Config/DB)   │
├───────────────┴──────────────┴───────────────┤
│ 内容源层：库视图 / 进度合并 / Jellyfin·Emby·Plex 适配器（§8） │
├──────────────────────────────────────────────┤
│ 平台层：窗口 / HDR / 音频设备 / 热键 / 媒体键   │
└──────────────────────────────────────────────┘
```

约束：`core` 不包含任何 mpv 头文件与 Qt Widgets；`Presenter` 不感知播放逻辑；平台层不向 UI 暴露裸句柄（只给封装后的能力）。内容源层**不 import mpv/QML**，只产出规范化模型与可播放 URL；播放域与 UI 都**不 import 具体适配器**，只依赖 `MediaLibraryService` 的接口。反向依赖（适配器回调 UI、适配器直接调 `MpvClient`）一律禁止。

### 5.2 进程与线程模型

**单进程**（决策 D1），线程如下：

| 线程 | 职责 | 禁止事项 |
|---|---|---|
| 主线程 | QML、窗口、输入、设置 | 不做阻塞 IO；不直接等待 mpv 命令返回 |
| 渲染线程 | Qt 渲染线程或专用 GL 线程；调用 `mpv_render_context_render` | 不调用非 render 的 libmpv API；不阻塞等待 core |
| 事件泵线程 | 阻塞 `mpv_wait_event`，转成 UI 事件 | 不碰 UI 对象，只投递队列 |
| 命令线程（可选） | `mpv_command_async` 与超时管理 | 不共享 mpv 属性缓存 |
| mpv 内部线程 | demux / 视频解码 / 音频解码与 AO | — |
| 看门狗线程 | 心跳、GPU 设备丢失检测、崩溃面包屑落盘 | 不做重活 |

线程规则（来自 `render.h` 的硬约束）：

- 同时只能有一个 `mpv_render_*` 调用在飞（同一 core）；不同 core 可并行。
- **绝不能在 `mpv_set_wakeup_callback` 或 `mpv_render_context_set_update_callback` 内调用 render 函数**。
- OpenGL 后端：调用线程必须 current 同一上下文；`mpv_render_context_create` 与 render 必须在同一上下文。
- 开 `MPV_RENDER_PARAM_ADVANCED_CONTROL` 就承诺渲染线程绝不等待 core；否则会真死锁。1.0 只在 M0 验证通过后开启。
- 更新回调只做一件事：置原子标志 + `QMetaObject::invokeMethod(window, update, Qt::QueuedConnection)`；合并多次通知，避免每帧多次合成。

### 5.3 libmpv 适配层（MpvClient）

职责边界：

- 生命周期：create → 设置属性（渲染上下文必须早于 VO 创建）→ 加载 → 关闭。
- 命令：统一命令队列，`loadfile`/`seek` 等长耗时命令走 async 并带请求 ID，UI 可取消/去重；连续 seek 合并为最后一次。
- 属性：只观察需要的属性（`time-pos`、`duration`、`pause`、`core-idle`、`eof-reached`、`track-list`、`chapter-list`、`video-params`、`current-vo`、`decoder`、`demuxer-cache-state`、`frame-drop-count`、`mistimed-frame-count`），按频率分档（时间码 4Hz、状态事件驱动、统计 1Hz）。
- 属性账本：`specs/mpv-props.tsv` 是 `MpvClient` 暴露属性的唯一清单，一行一项（`id / qml / type / mpv / format / group / mode / note`）。`mode=simple` 是「mpv 有同名属性、动作只有赋值 + 发信号」的纯镜像标量，由 `tools/gen/gen_mpv_props.py` 生成 `build/generated/MpvProps.inc`（X-macro 清单 + 从 100 起的观察 id），`.h` 用五个展开器接声明/访问器/信号/成员/枚举位，`.cpp` 用三个展开器接 setter/observe/switch 分支——新增一个画面调参属性只改表里一行。`mode=manual` 是必须手写的属性（`duration` 还要跑直播判定、`track-list` 要刷轨表、`live`/`available` 是计算值），在表里留账而不是留空，避免「下一个改的人不知道它存在」。C11 守「每个手写 Q_PROPERTY 都有账 / 每条 manual 行都有实现者 / 生成项不与手写项或手写 `observe()` 撞车 / 三处消费都接线」。
- 错误映射：mpv 的错误码/日志统一映射为 `PlayerError{code, file, stage, recoverable}`，驱动 UI 的错误页与自动回退。
- 选项策略：内置一组“安全基线”选项；用户可覆盖白名单；`--script`、`--input-ipc-server`、`--config` 等危险项不允许从 UI 直接写入。
- 版本适配：所有选项名/命令名集中在 `MpvCompat` 表，启动时自检，缺失即降级并记录。

### 5.4 IPC 边界（仅诊断/控制模式）

| 项 | 规格 |
|---|---|
| 传输 | Windows 命名管道；macOS/Linux Unix socket |
| 协议 | 逐行 JSON；命令带 `request_id`，事件无 ID |
| 鉴权 | 仅本用户可访问（socket 权限 0600；管道 ACL 当前用户）；不监听 TCP |
| 命令白名单 | loadfile/seek/pause/set_property/get_property/screenshot；禁止 `run`/`subprocess`/`script` |
| 超时 | 命令 2s；事件泵 1s 心跳 |
| 用途 | CI、自动化测试、外部控制适配；**不用于正常播放** |

### 5.5 配置与状态存储

| 类型 | 载体 | 内容 | 规则 |
|---|---|---|---|
| 用户设置 | `settings.toml`（带 `schema_version`） | 外观、快捷键、音频设备、HDR 策略、网络、日志级别 | 原子写（临时文件 + rename）；启动时迁移；未知键保留 |
| 主题选择与布局状态 | `settings.toml` 的 `[ui]` / `[ui.layout.<theme>]` | `theme`（A/C）、检查器宽度与可见性、紧凑断点覆盖值 | 缺键默认 A；非法/缺失主题回退 A；按主题分区保存，互不覆盖 |
| 播放状态 | `state.db`（SQLite，WAL） | 历史、续播位置（每 2s 去抖写）、书签、播放列表、最近文件 | 键规则见下；崩溃后可恢复；定期 VACUUM |
| 窗口状态 | `settings.toml` 的 `[ui.window]` | 位置、大小、最大化/全屏、置顶、全屏隐藏鼠标（延迟/阈值） | 显示器拓扑变化后回落到可用屏幕内（§11.10） |
| 缓存 | `cache/` | 缩略图雪碧图、**海报档位图**、字幕缓存、shader 缓存 | 可清理，设上限 LRU |
| 机密 | 系统钥匙串 | SMB/WebDAV 凭据、媒体服务器 token/JWT、PIN 设备标识 | 绝不落盘明文，也不进日志 |
| 媒体服务器配置 | `settings.toml` 的 `[media.servers.<id>]` | 类型、地址、端口、pathPrefix、userId、显示名、能力缓存、自动发现开关 | 此处**只放非机密**；缺键即未配对 |
| 媒体库缓存 | `media.db`（SQLite）+ `cache/media/` | 库条目、进度合并记录、海报引用 | 元数据带 TTL/ETag；海报按档位 LRU（§8.5） |
| mpv 覆盖 | `mpv-extra.conf`（受限） | 高级用户选项 | 白名单/黑名单校验后注入 |

不直接把 mpv 的 `mpv.conf` 当应用配置：mpv 选项会随版本漂移，应用配置必须是我们自己的稳定 schema。

**唯一例外（仅测试）**：`CredentialStore` 认环境变量 `PALUNE_CREDENTIAL_DIR`，设了就把读/写/删改到该目录下的文件后端，用于在没有 Secret Service 的 CI 里跑通「认证→落会话」链路。**未设该变量时不存在任何明文落盘路径**；产品运行时不得设置它，单测也只指向 `QTemporaryDir`。

**进度记忆键（§11.8 硬约束）**：

| 来源 | 键 | 说明 |
|---|---|---|
| 本地文件 | `sha256(规范化绝对路径)` 取前 128 位 | Windows 统一小写盘符、正斜杠、去尾随分隔符 |
| 移动/重命名 | 同大小 + 同 mtime + 同前 64KB 哈希弱匹配 | 命中才迁移，避免误合并 |
| 网络直链 | `sha256(规范化 URL，剔除 token/sig/expires)` | 临时签名参数不得进入键 |
| 媒体库条目 | `(serverId, itemId)` | 不用播放 URL（直连与转码 URL 不同） |

**禁止**用播放列表序号、数组下标、显示标题或无扩展名文件名作键；无法规范化时不写记忆并记诊断日志。

版本与迁移：`settings.toml` 使用 `schema_version`，SQLite 使用 `PRAGMA user_version`，两者独立演进、互不替代。两类变更要区别对待：

- **主题（§7.5）是内容级扩展，不提升版本**：加载器遇到缺键直接取默认 `"A"`，非法值同样回退 `"A"` 并记一条诊断日志；布局持久参数按主题分区，新增主题不需要迁移旧配置。只有主题 ID 语义变更（例如 `A` 改名为 `classic`）才需要一次映射迁移（`schema_version` +1）；主题 ID 从 1.0 起冻结。
- **媒体库（§8）是结构性变更，必须提升版本**：新增 `media.db` 的服务器表、条目缓存表、进度合并表与索引，`PRAGMA user_version` +1；`settings.toml` 新增 `[media.*]` 分区，`schema_version` 同步 +1。迁移只建表/建索引，不回填历史数据；回滚（down）删表即可，不影响 `state.db` 的播放历史与续播。缺少 `media.db` 时以空库启动，不阻塞播放。

原则：**播放路径不依赖媒体库**。媒体库迁移失败、数据库损坏或未登录时，应用必须仍能以“本地文件播放器”形态完整启动。

### 5.6 快捷键系统

- 动作模型：`ActionId + scope + 默认键 + 平台修饰键映射`；作用域：全局、播放器、全屏、文本输入、对话框。
- **唯一声明源**：`specs/capabilities.tsv`。一行一条，`kind=command` 是可绑键、进指令面板的用户动作，`kind=internal` 是不该被搜到的带参内核动作、界面内部入口与取证探针。构建期由 `tools/gen/gen_capabilities.py` 生成 `build/generated/ActionTable.inc`，`ActionRegistry::actionTable()` 只 `#include` 它——源码里不留第二份。新增/改键位/改分区都是改这张表，不是改三处。
- 该表同时是门禁的判据来源：C10 守「唯一源 / 声明有实现者 / 无野生 id / 表合法」，动作数与主题映射表两个门禁也从这里取数（不再各自解析 cpp）。
- 解析顺序：文本输入 > 对话框 > 全屏 > 播放器 > 全局；同作用域内“完全匹配优先”，冲突在保存时阻断并提示。
- 用户覆盖存 `settings.toml` 的 `[shortcuts]`，支持导入/导出；显示时转成平台符号（⌘⌥⌃ / Ctrl/Alt/Win）。
- 媒体键：Windows SMTC、macOS MPRemoteCommandCenter、Linux MPRIS（D-Bus）；不走 libmpv 的键盘处理。
- 全局热键：Windows `RegisterHotKey`；macOS `NSEvent` 全局监听（需要辅助功能权限时明确提示）；Linux X11 grab / Wayland `GlobalShortcuts` portal（每次授权）。
- mpv 自身的 `input.conf` 只用于内置脚本，不与应用快捷键争抢。

### 5.7 插件与脚本扩展点

| 层级 | 形态 | 能力 | 隔离 |
|---|---|---|---|
| L1 | mpv Lua/JS 脚本（`--script`） | 自动加载、字幕/章节处理、着色器切换等播放行为 | 同进程，脚本异常可能拖垮 core；仅允许用户显式安装，默认关闭 |
| L2 | 应用插件（P2，WASM） | 菜单项、设置页、字幕源、URL resolver、控制层按钮 | WASM 沙盒 + 能力声明（文件/网络/命令白名单），独立线程池与超时 |
| L3 | 伴随进程（yt-dlp/ffmpeg） | 站点解析、转码录制、缩略图批量生成 | 严格参数、无 shell、超时与退出码检查 |

原则：不向插件暴露 `mpv_handle` 裸指针；所有能力经 `PlayerFacade` 的白名单方法。L2 是 1.x 的扩展方向，1.0 只做 L1 + L3。

### 5.8 崩溃恢复

1. **面包屑**：看门狗每 2s 写 `{file, pos, playlist, backend, gpu, driver, hwdec, settings_hash}` 到 WAL。
2. **异常捕获**：Crashpad/Breakpad 生成 minidump，**只存本地、默认不上传**；保留最近 5 份，30 天自动清理；诊断页可见路径并提供**手动导出诊断包**入口（默认脱敏，§11.11）。
3. **安全模式**：10 分钟内两次异常启动 → 以 `--no-config`、`hwdec=no`、禁用 shader、GL 后端、甚至 SW 呈现启动；UI 明示“安全模式”。
4. **设备丢失**：D3D11 捕获 `DXGI_ERROR_DEVICE_REMOVED`，GL 捕获上下文丢失；销毁并重建 Presenter，重新 loadfile 到原位置（目标 10s 内恢复）。
5. **解码看门狗**：N 秒无帧前进或 hwdec 初始化连续失败 → 自动切 `*-copy` 或软解，提示一次。
6. **会话恢复**：重启后恢复播放列表与位置；不自动播放，等用户确认（避免惊吓）。

注意：libmpv 官方声明“内存耗尽时会杀掉进程”，且会改动信号处理/`timeBeginPeriod` 等全局状态——这就是为什么**不能**把崩溃隔离寄托在“同进程多 core”，也不要幻想 IPC 能解决。

### 5.9 规划中的目录结构（仅示意，不建仓）

```
src/
  app/            # 启动、窗口、QML 注册、路由
  ui/             # QML：tokens / components / layouts / shell / 设置页 / 媒体库视图
  core/           # 播放域：状态机、队列、历史、书签
  mpv/            # MpvClient、事件泵、属性映射、兼容表
  render/         # IVideoPresenter + 平台实现
  media/          # 内容源层（§8）：MediaLibraryService、规范模型、适配器、进度合并、海报缓存
  platform/       # win / mac / linux 原生薄层
  persist/        # settings、SQLite、迁移
  plugins/        # L1 脚本管理、L3 进程管理
  diagnostics/    # 日志、crash、指标
tests/
  unit/           # core/persist/快捷键/进度合并
  contract/       # 适配器契约测试（同一组用例跑三套适配器，含录制回放夹具）
  integration/    # 媒体矩阵、headless mpv、媒体服务器联调
  ui/             # QML 冒烟与截图基线
```

---

### 5.10 产品命名与标识（Palune）

产品名为 **Palune**（英文正写、首字母大写）。用户可见文本、安装包、日志、崩溃目录、更新源统一使用该名；仅在标识符、Linux 命令与路径中使用小写 `palune`。

**应用标识（发布后不可回退）**

| 平台 | 标识 | 用途 | 可改性 |
|---|---|---|---|
| macOS | `app.palune.player` | `CFBundleIdentifier`：钥匙串 ACL、TCC 授权、公证票据、更新签名、崩溃符号 | **发布后不可改** |
| Windows | `app.palune.player`（AppUserModelID）；若上 Microsoft Store 另用 `Palune.Player`（Package Identity） | 任务栏分组、通知、文件关联、协议注册 | 商店身份发布后不可改；AppUserModelID 改动会重置通知与关联 |
| Linux | `app.palune.player`（Flatpak app-id、`app.palune.player.desktop`） | Flatpak 发布身份、MIME、DBus | Flathub 发布后不可改 |

选择理由：三平台统一反向 DNS，唯一且可注册，与域名同源；不采用 `com.palune.player`，避免与 iOS/Android 生态的 bundle id 习惯混淆；也不用品牌无关的 `player` 前缀（会与系统组件重名）。

自定义协议统一为 `palune://`：Windows 注册到 `HKEY_CLASSES_ROOT\palune`，macOS 写 `CFBundleURLSchemes`，Linux 用 `x-scheme-handler/palune`。协议名与标识一并冻结。

**硬约束**：`app.palune.player` 在**任何外部分发（公证、真实账号登录、公测）之前冻结**。改名会导致钥匙串凭据全部失效、TCC 需重新授权、公证票据与更新链重建，因此不得把“先随便用一个，之后改”写进任何排期。

**可执行文件名与安装包**

| 项 | 规则 |
|---|---|
| Windows | `Palune.exe`；默认安装目录 `%ProgramFiles%\Palune`，每用户安装为 `%LOCALAPPDATA%\Programs\Palune` |
| macOS | `Palune.app`（可执行文件 `Contents/MacOS/Palune`）；`CFBundleName` / `CFBundleDisplayName` 均为 `Palune` |
| Linux | `palune`（小写，遵循发行版惯例）；桌面项 `Name=Palune` |
| 安装包 | `Palune-<version>-win-x64.exe`、`Palune-<version>-win-arm64.exe`、`Palune-<version>-mac-universal.dmg`（或分架构 `-mac-arm64.dmg` / `-mac-x64.dmg`）、`Palune-<version>-linux-x86_64.AppImage`；便携版 `Palune-<version>-win-x64-portable.zip` |
| 版本 | SemVer `MAJOR.MINOR.PATCH`，预发布 `-beta.N`；文件名、清单与关于页版本号必须逐字一致 |

**配置与数据目录**

| 平台 | 配置（settings.toml / state.db） | 缓存与媒体库 | 日志与崩溃 |
|---|---|---|---|
| Windows | `%APPDATA%\Palune\` | `%LOCALAPPDATA%\Palune\cache\`、`%LOCALAPPDATA%\Palune\media.db` | `%LOCALAPPDATA%\Palune\logs\palune.log`、`%LOCALAPPDATA%\Palune\crashes\` |
| macOS | `~/Library/Application Support/Palune/` | `~/Library/Caches/app.palune.player/` | `~/Library/Logs/Palune/palune.log`、系统 `~/Library/Logs/DiagnosticReports/` |
| Linux | `$XDG_CONFIG_HOME/palune/`（默认 `~/.config/palune/`） | `$XDG_CACHE_HOME/palune/`（默认 `~/.cache/palune/`） | `$XDG_STATE_HOME/palune/logs/`（默认 `~/.local/state/palune/logs/`） |

路径大小写规则：Windows/macOS 目录用 `Palune`，Linux 与所有标识符用 `palune`；日志前缀固定 `palune`。

**首次启动的代号迁移**

- 仅针对“曾用代号跑过测试版”的环境；全新安装不触发迁移。
- 迁移内容：`settings.toml`、`state.db`（历史/书签/续播）、`[ui.window]`、快捷键绑定、`media.db` 与 `cache/media/`。
- 流程：读旧目录 → 复制到新目录（**不删除源**）→ 写 `migration.done` 标记 → 校验条目数与键可读 → 失败则回滚为“空配置 + 一次性提示”。
- 凭据：钥匙串服务名由旧名改为 `palune`。若因标识变更导致 ACL 失效，**要求用户重新登录**，不静默复制密码、不导出 token。
- 迁移不得覆盖已存在的新目录；完成后仅一条非模态提示（“已从旧版本迁移设置”），不阻塞播放。

**更新通道**

设计冻结的标识为 `updates.palune.app`（stable/beta 两个 feed），但**当前实现并未使用该域名**：域名未注册/未受控，1.0.0-RC 起实际更新源是源码仓自身的 GitHub Release。以下"实际实现"为准，避免文档里出现两套说法。

| 项 | 设计冻结值 | 实际实现（2026-11-08 起） |
|---|---|---|
| stable | `https://updates.palune.app/stable/latest.json` | `https://github.com/yunyu697/palune/releases/latest/download/latest.json` |
| beta | `https://updates.palune.app/beta/latest.json` | `https://github.com/yunyu697/palune/releases/download/update-rc/latest.json`（固定指针 release；预发布不接管 `releases/latest`，不能挂 `latest-beta.json`） |
| 产物 | `https://updates.palune.app/<channel>/<version>/<安装包文件名>`，版本目录只增不改 | `https://github.com/yunyu697/palune/releases/download/<tag>/<安装包文件名>`；Release 只增不改 |
| 清单字段 | `version`、`minOs`、`arch`、`url`、`sha256`、`signature`、`notesUrl`、`publishedAt` | 信封 `payload` + `signature`；payload 含 `schemaVersion`、`channel`、`version`、`publishedAt`、`notes`、`artifacts[]`（`platform`/`arch`/`url`/`size`/`sha256`/`installer`/`minOsVersion`/`signature`），非主格式在 `extraArtifacts` |
| 预发布 | — | alpha / beta / RC 一律 GitHub `prerelease`，不接管 `releases/latest`；只用 tag 定点清单 |
| 签名校验 | Ed25519 签名清单；公钥编译期内置于 `resources/trust/update.pub`，**禁止运行时下载公钥** | 同左（已实现）；清单与每个产物各一份签名，客户端逐源验签 |
| 托管 | 对象存储 + CDN，`latest.json` 与产物同源；保留上一版本用于回滚；可选国内镜像作为备用源 | GitHub Release（匿名）；备用源为内置 `ghfast.top` 前缀镜像与 `PALUNE_UPDATE_MANIFEST_MIRRORS`；旧仓 `palune-releases` 已归档，不再是源 |

后续若启用 `updates.palune.app`，属于**更新源迁移**：需同时改客户端默认地址、重新签发清单，并评估已安装客户端的可达性；不得只改 DNS 而让旧地址断链。

**命名约束（备案）**

- **商标检索尚未完成**：第 9 类（软件）官方检索被验证码阻断。1.0 公开发布前必须完成专业检索（至少 CN / US / EU），未通过则不得商用发布与开设商店页；内部与测试版本可继续使用 Palune。
- `palune.app`（更新源与官网）与 `palune.dev`（文档/开发者）需**尽早注册**，`updates` 作为子域；备用域 `getpalune.com`、`paluneplayer.com` 一并占位。
- 同步占位：GitHub org、Homebrew cask（`palune`）、winget（`Palune.Player`）、Flatpak app-id、Snap（`palune`）、商店与社交账号。
- 商标未清前，关于页与安装包说明保留“名称可能变更”；1.0 发布后 `app.palune.player`、包名与域名不得再改。

---

## 6. 界面与布局主题（A/C 两套并存）

### 6.1 视觉令牌（主题无关的共享层）

以下为两套主题共享的默认值；主题只能通过令牌覆盖颜色、字体、圆角、密度与动效，**不能用令牌去表达结构差异**（结构差异属于 §7.2 的布局模式层）。

| 项 | 规格 |
|---|---|
| 基准窗口 | 1280×720，最小 480×270，16:9 优先，自由比例 |
| 圆角 | macOS 10 / Windows 8 / Linux 12（无边框 CSD） |
| 标题区高度 | A/B 为 44px；C 为 36px（见 §6.2） |
| 控制区高度 | A 为 64px 浮层；B 为 72px dock；C 为悬浮胶囊（见 §6.2） |
| 主色 | 近黑 `#0E0E12`；面板 `#16161C`；强调色取系统强调色（可由设置覆盖） |
| 字体 | macOS `SF Pro`，Win `Segoe UI Variable`，Linux `Inter/Noto Sans`；标题 13/600，时间码 12/500 等宽数字 |
| 间距 | 8pt 网格（8/16/24/32）；紧凑密度下 4pt 网格 |
| 动效 | 180ms，`cubic-bezier(.2,.8,.2,1)`；控制层淡入淡出；抽屉 220ms |
| 焦点 | 2px 强调色描边 + 1px 内阴影，键盘可见 |

### 6.2 A / C 两套布局

**A（默认，浮层式）**：控制层覆盖在视频上，滑出播放列表不改变视频布局。

```
┌────────────────────────────────────────────────────────────┐
│ ● ● ●   Interstellar (2014).mkv             ⤢   ⛶   ⋯     │ 44px 浮层
├────────────────────────────────────────────────────────────┤
│                                                            │
│                                                            │
│                  视频 / 字幕（可用面积 100%）                │
│                                                            │
│     ┌──────────────────────────────┐                       │
│     │ 2.0x · 音轨 2/3 · 字幕 中文   │  轻提示（1.8s 消失）   │
│     └──────────────────────────────┘                       │
│                                                            │
├────────────────────────────────────────────────────────────┤
│  ▶   00:12:34  ━━━━━━━●──────────────  01:48:20   🔊  ⛶   │ 64px OSC 浮层
└────────────────────────────────────────────────────────────┘
```

**B（停靠式）**：右侧检查器常驻，底部 dock 不覆盖视频；播放/跳转/音量/速度合并为 transport。

```
┌──────────────────────────────────────────┬─────────────────┐
│ ● ● ●  Interstellar (2014).mkv     ⛶ ⋯  │ 检查器（常驻）   │
├──────────────────────────────────────────┤ 340px，可折叠   │
│                                          │                 │
│                                          │ 播放信息        │
│        视频（可用面积 = 窗口 − 顶 − 底 − 右）│ 音轨 / 字幕     │
│                                          │ 章节            │
│                                          │ 快捷键提示      │
├──────────────────────────────────────────┴─────────────────┤
│ ▶ ⏮ ⏭ │ 00:12:34 ━━━●━━━━━ 01:48:20 │ 🔊 2.0x │ 列表 │     │ 72px dock
└────────────────────────────────────────────────────────────┘
```

**C（沉浸式）**：顶部细进度条 + 悬浮胶囊，控制层几乎不占画面；播放列表为全屏 overlay。

```
┌────────────────────────────────────────────────────────────┐
│ ● ● ●  Interstellar    ━━━━━━●──────────────         ⋯     │ 36px 顶栏 + 细进度
├────────────────────────────────────────────────────────────┤
│                                                            │
│                                                            │
│                   视频（可用面积最大）                       │
│                                                            │
│                                                            │
│              ┌──────────────────────────┐                  │
│              │  ▶   00:12:34    🔊     │  悬浮胶囊（自动隐藏）│
│              └──────────────────────────┘                  │
└────────────────────────────────────────────────────────────┘
```

| 维度 | A（默认） | B | C |
|---|---|---|---|
| 视频可用面积 | 100%（控制层浮在画面上） | 窗口 − 标题 − dock − 检查器 | 约 100%（仅 36px 顶栏覆盖） |
| 控制层 | 底部 OSC 64px，自动隐藏 | 底部 dock 72px，常驻 | 悬浮胶囊，自动隐藏 |
| 控件分组 | 不合并，单行排列 | 播放/跳转/音量/速度合并为 transport | 仅保留播放/时间/音量，其余进“更多” |
| 进度条形态 | 底部横向条 | dock 内横向条 | 顶部细线，悬停展开为大热区 |
| 检查器 | 右侧抽屉 320px，覆盖式 | 常驻 340px，可折叠 | 全屏 overlay，按需打开 |
| 播放列表 | 右侧抽屉，覆盖式 | 检查器内 Tab（与章节并列） | 全屏 overlay（居中卡片） |
| 紧凑形态（见 §7.4） | OSC 精简为两行内 | 检查器折叠为底部 sheet | 胶囊缩为单个播放按钮 |
| 适合场景 | 默认、单文件观看 | 调字幕/音轨、信息密集 | 沉浸、小窗、投影 |

两套主题共享：设置页、错误页、空状态、轻提示、上下文菜单、快捷键系统、所有业务动作。它们属于组件层，不随布局变化重写。

### 6.3 交互状态机（可判定的行为）

| 状态 | 触发 | UI 行为 |
|---|---|---|
| 未加载 | 启动 | 空状态，不显示控制层 |
| 加载中 | 打开文件 | 半透明骨架（最多 800ms），可取消 |
| 播放中 | 首帧 | 控制层（OSC / dock / 胶囊）按各自规则自动隐藏，光标 2s 后隐藏 |
| 暂停 | 空格/点击 | 控制层常驻，标题显示暂停图标，**不改变画面颜色** |
| Seek | 拖动进度条 | 显示目标时间 + 缩略图；松手才提交精确 seek |
| 缓冲 | `paused-for-cache` | 小型 spinner + “缓冲中”，不弹模态 |
| 出错 | 加载失败 | 错误页；自动回退按钮可用 |
| 全屏 | 双击/⛶ | 隐藏标题区；控制层按各自热区唤出 |
| 迷你 | ⤢ 长按/菜单 | 320×180 无边框置顶，仅保留悬停控制 |

### 6.4 平台差异

- macOS：交通灯、`NSVisualEffectView` 毛玻璃、窗口拖动区、全屏空间；EDR 模式下 UI 仍为 SDR 合成（系统负责）。
- Windows：自绘最小化/最大化/关闭；覆盖窗与视频窗同步；Snap Layouts 支持；Mica 可选但不得影响视频合成。
- Linux：客户端装饰，圆角与阴影自绘；Wayland 下不做“始终置顶”的强保证；模糊效果可选（无合成器支持时退化为纯色半透明）。
- 窗口状态（三平台一致，§11.10）：恢复时校验几何是否落在当前可用屏幕内，显示器拓扑变化（拔插、DPI/分辨率变化、主屏切换）后回落到主屏居中并保持宽高比；全屏隐藏鼠标的延迟与阈值可配，退出全屏恢复原几何。

### 6.5 UI 性能纪律

- 视频帧只由 Presenter 更新，QML 不参与每帧重绘；控制层时间码 4Hz 更新，与主题无关。
- 视频上方禁止全屏 `MultiEffect`/模糊；B 的常驻检查器与抽屉的模糊只作用于静态区域并缓存。
- 所有覆盖层默认 `visible: false`，按需实例化；列表用 `ListView` 复用委托。
- 动画只改 `opacity/transform`，不改布局属性；切换主题的淡入淡出不触发视频重绘。

---

## 7. 主题机制（A/C 布局级主题）

### 7.1 性质：结构差异，不是令牌替换

A/C 在以下**结构维度**上不同，这些差异无法用 QSS/CSS 变量表达：

| 结构维度 | A | B | C |
|---|---|---|---|
| 区域树 | 视频 + 浮层控制 + 覆盖抽屉 | 视频 + 常驻右栏 + 常驻底栏 | 视频 + 顶栏 + 浮层胶囊 + 全屏 overlay |
| 视频布局约束 | 占满窗口，控件覆盖 | 按剩余矩形收缩 | 占满窗口，顶栏覆盖 |
| 控件组合方式 | 单行原子控件 | 合并为 transport 复合组件 | 只留核心控件，其余进菜单 |
| 进度条组件 | 底部横向条 | dock 内横向条 | 顶部细线 + 悬停展开 |
| 焦点顺序 | 底栏 → 抽屉 | 视频 → 右栏 → 底栏 | 顶栏 → 胶囊 → overlay |
| 紧凑形态 | 底栏精简 | 检查器折叠为 sheet | 胶囊缩为单按钮 |

**因此不采用“逐主题 QSS/CSS 覆盖”**：

1. 样式表只能改变已有控件的外观，不能改变**控件树**、控件分组与视频可用面积；B 的常驻检查器与 C 的顶部进度条需要不同的组件树。
2. 覆盖式主题是“对基础样式的 diff”，选择器特异性会随主题数量失控；基础组件任何改动都要在每个主题的覆盖里重新验证。
3. 焦点顺序、无障碍路径、截图基线都是结构相关的，样式层无法统一表达。
4. 组件会被迫知道“我属于底部控制条”，一旦换布局就要复制组件，最终退化成每主题一套独立 UI。

结论：**令牌只用于同一布局下的配色/密度变体；A/C 走结构分层。**

### 7.2 四层划分与禁止跨层依赖

| 层 | 职责 | 允许依赖 | 禁止 |
|---|---|---|---|
| L0 设计令牌层 | 颜色、字体、间距、圆角、阴影、密度、动效曲线；只读数据 | 无 | 引用任何组件/布局；包含位置或尺寸语义（如“底栏高度”）；包含主题 ID |
| L1 组件层 | 原子与复合组件：按钮、滑块、时间码、音量、轨道菜单、`TransportCluster`、`InspectorPanel`、`PlaylistView`、`LibraryGrid`、`ItemDetail`、`Toast` | L0 | 知道“底部/右侧/顶部”等位置；读取窗口尺寸或主题 ID；直接调用 `MpvClient`；把业务命令写进组件 |
| L2 布局模式层 | `LayoutA` / `LayoutC`：区域划分、几何、可见性、z-order、紧凑变体；提供 `VideoSlot` 等区域契约 | L0 + L1 | 包含业务逻辑（只发 ActionId）；直接操作播放器或文件；感知主题名称常量 |
| L3 主题装配层 | `ThemeRegistry` + `LayoutHost`：主题 ID → 令牌集 + 布局组件 + 平台覆盖 + 降级策略；切换流程的唯一入口 | L0/L1/L2 + 平台能力查询 | 包含具体布局细节；包含业务逻辑；被其他层反向引用 |

依赖方向严格单向：**L3 → L2 → L1 → L0**。反向 import、L1 读取 `themeId`、L2 直接 seek、L0 出现布局常量，都在代码评审中直接拒绝。

补充两个主题无关但必需的支撑：

- **`VideoHost`**：拥有原生视频 surface 的对象，位于布局树之外；L2 只提供 `VideoSlot` 矩形，L3 负责把 `VideoHost` 绑定到当前槽位。
- **`UiStateStore`**：保存语义化 UI 状态（列表滚动索引、当前选中项、焦点 ActionId、检查器宽度）；L2 读写它，L1 不直接持久化任何东西。

组件层的硬性契约：

- 必须暴露 `implicitWidth/implicitHeight`、`minimumWidth/minimumHeight`，由布局决定最终几何。
- 复合组件只能在自己的**内部**做局部排列（例如 transport 内部的按钮顺序），不得引用窗口边缘或外部区域。
- 所有动作通过 `ActionId` 发出，不直接调用播放器；这样同一组件在 A/C 两处行为一致。
- 不读取 `themeId`；需要差异化时由 L2 传入显式参数或令牌。

### 7.3 QML 落地：共享树 + 只切布局模式

| 方案 | 做法 | 优点 | 代价 | 结论 |
|---|---|---|---|---|
| 1. Loader 切整棵 UI | 每套主题一个根组件，切换即替换整树 | 各主题互不干扰，起步快 | 播放列表滚动、焦点、抽屉/检查器状态全部丢失；组件重复实现；切换闪烁；每主题一套视觉逐渐分叉 | 不采用 |
| 2. 同一组件树 + 布局策略对象 | 单一布局组件读取 strategy（区域位置/可见性） | 分支集中 | 无法表达 B 的常驻区、C 的顶部进度条等结构差异，最终变成大量 `if theme` | 不作为主方案 |
| 3. 共享外壳 + Loader 只切 `LayoutMode`（**推荐**） | `VideoHost`、`PlayerFacade`、`UiStateStore`、`ToastHost` 在布局树外；`Loader` 仅加载 `LayoutA` / `LayoutC`；布局组合共享组件 | 状态保留、结构自由、组件复用高、新增主题不动播放层 | 需要区域契约与状态仓；主题作者必须遵守组件契约 | 采用 |

推荐结构（概念层，不写代码）：

```
WindowShell（常驻）
├── VideoHost（原生 surface，永不重建）
├── UiStateStore / Actions / ToastHost（常驻）
├── LayoutHost
│   └── Loader → LayoutA | LayoutC
│        ├── VideoSlot（只提供矩形）
│        ├── 控制区（组合共享组件）
│        └── 检查器 / 抽屉 / overlay（组合共享组件）
└── 平台 chrome（交通灯 / 覆盖窗 / CSD）
```

**切换流程（顺序固定，且全程不触碰播放层）**：

1. 关闭当前打开的菜单/拖动状态；控制层淡出 120ms。
2. 记录 `UiStateStore` 快照（滚动索引、选中项、焦点 ActionId、各面板宽度）。
3. `Loader` 卸载旧 `LayoutMode`（只销毁 UI 对象），`VideoHost` 保持存活。
4. 加载新 `LayoutMode`；`VideoSlot` 布局完成后，L3 把 `VideoHost` 更新到新矩形（Windows 是 `SetWindowPos`，mac/Linux 是几何/z-order 更新）。
5. 恢复滚动位置（`positionViewAtIndex`）、焦点（按 ActionId 映射）与面板宽度；控制层淡入。
6. 写入 `settings.toml` 的 `[ui] theme`；失败则回退 A 并提示一次。

**播放不中断的证据（架构不变量 + 可执行断言）**：

- `PlayerFacade` / `MpvClient` / 渲染上下文生命周期属于应用，不属于 `LayoutHost`；切换路径禁止调用 `loadfile`/`stop`/`quit`，禁止重建 render context。
- 视频 surface 不随布局销毁；只更新几何（必要时更新 z-order），**不改变父级**。mac/Linux 的 FBO item 始终挂在 `WindowShell` 根节点，Windows 的 `wid` 视频窗只做 `SetWindowPos`。
- 自动化断言：4K60 播放中执行 A→B→C→A 共 20 次，要求 `time-pos` 单调、无 `end-file`/`loadfile` 事件、音频无 > 20ms 断点、每次切换黑帧 ≤ 100ms、`frame-drop-count` 增量 ≤ 2/次、20 次后 RSS 增量 ≤ 10MB。

**状态保持清单**：

| 状态 | 存放位置 | 切换主题时 |
|---|---|---|
| 播放位置/暂停/速度/音轨/字幕轨 | mpv core + `PlayerFacade` | 不受影响（UI 只重新绑定显示） |
| 播放列表内容与当前项 | core 模型 | 不变 |
| 列表滚动位置、选中项 | `UiStateStore`（会话态） | 恢复；越界时夹取到最近项 |
| 检查器宽度/可见性/Tab | `settings.toml` 按主题分区 | 每个主题使用自己的值，互不覆盖 |
| 键盘焦点 | `UiStateStore` 的 ActionId 映射 | 恢复；新布局无此控件时聚焦最近的等价控件（如播放按钮） |
| 打开的菜单/拖拽 | 组件临时态 | 切换前关闭/取消（不恢复） |
| 轻提示/OSD | `ToastHost`（布局树外） | 保留，不重建 |
| 窗口几何/全屏/迷你 | 窗口控制器 | 不变 |

代价（必须承认）：区域契约、状态仓、焦点映射都是额外设计；主题作者不能“想放哪就放哪”，必须把控件放到布局层提供的槽位里。换来的收益是：新增第 4 套主题只需写一个 `LayoutMode` + 令牌覆盖，不复制组件、不动播放代码。

### 7.4 自动降级（紧凑模式）

- **归属层**：判定与形态在 **L2 布局模式层**；L3 只提供窗口逻辑尺寸、全屏/迷你状态与断点配置；L1 只接受 `density=compact/normal` 令牌，不做判定。
- **两级降级**：每个布局有独立的紧凑变体（A 精简底栏、B 检查器折叠为底部 sheet、C 胶囊缩为单按钮）；同时公共组件按 `density` 缩小间距与字号，避免只改结构不改密度。
- **防抖**：窗口尺寸变化做 150ms 尾部防抖；连续两帧尺寸稳定后才评估一次，避免拖动过程中反复重排。
- **滞回**：进入与退出使用不同阈值，默认宽 `< 720` 进入、`> 800` 退出（80px 回差）；高 `< 560` 进入、`> 620` 退出。阈值比较使用**逻辑像素**，不受 DPI 影响。
- **状态机**：`normal ↔ compact` 每个轴独立；只在跨越“进入阈值 + 退出阈值”时改变，阈值区间内保持原状态；切换主题时重新评估一次但沿用当前窗口尺寸。
- **全屏/迷你**：全屏沿用同一套阈值（大屏通常不触发）；迷你窗强制 compact；切换过程中（全屏动画/窗口拖动）挂起评估。
- **可配置**：`[ui.compact] enterWidth=720, exitWidth=800, enterHeight=560, exitHeight=620, debounceMs=150`；校验规则 `exit ≥ enter + 40`、范围 320–2560，非法回退默认值并在设置页提示。
- **验收**：在阈值附近以 1px 步进、10Hz 来回拖动 50 次，稳定后模式切换 ≤ 1 次；重排后截图基线稳定，无闪烁；紧凑切换的 UI 帧时间 < 16.7ms。

### 7.5 配置与持久化

| 项 | 键 | 默认 | 规则 |
|---|---|---|---|
| 主题选择 | `[ui] theme` | `"A"` | 枚举 A/C；缺失或非法 → A；`B` 为已移除的旧值，静默迁移到 A 并写回；用户切换后立即写盘（1s 去抖） |
| 布局持久参数 | `[ui.layout.B] inspectorWidth/inspectorVisible/inspectorTab` 等 | 各主题内置默认 | 按主题分区，互不覆盖；新增主题不需要迁移旧键 |
| 紧凑断点 | `[ui.compact] enterWidth/exitWidth/enterHeight/exitHeight/debounceMs` | 见 §7.4 | 校验失败回退默认；写入前归一化 |
| 恢复默认 | 设置页“恢复默认主题” | — | 删除 `[ui.layout.*]` 覆盖并写回 `theme="A"`，不要求重启 |

迁移策略：沿用既有版本机制但不强行升级——`settings.toml` 的 `schema_version` 与 SQLite 的 `PRAGMA user_version` 独立；新增 `ui.theme` 是内容级扩展，**两个版本号都不递增**（没有表结构变化）。只有主题 ID 语义改名时才写一条迁移（旧值 → 新值，`schema_version` +1）；主题 ID 自 1.0 冻结。配置损坏/主题资源缺失时，启动流程必须仍能进入 A，不允许因主题问题阻塞播放。

### 7.6 成本增量

以“只做 A”的 UI 层工作量为 100% 作为基准：

| 模块 | 一次性（两主题共用） | 每套主题边际 | 说明 |
|---|---|---|---|
| 令牌层与主题注册表 | 5–7% | — | A 也需要令牌；增量在于主题覆盖与注册表 |
| 组件库“布局无关”改造 | 18–22% | — | 最大的一次性成本：去掉“底栏/右侧”假设，补槽位与契约 |
| 区域契约 + `LayoutHost` + 切换流程 | 12–15% | — | 含 `VideoHost` 重绑、切换时序、失败回退 |
| `UiStateStore` + 焦点/滚动恢复 | 8–10% | — | 保证切换不丢状态，必须单独设计与测试 |
| 紧凑模式与滞回 | 4–5% | — | 断点状态机、防抖、配置校验 |
| 配置/迁移/损坏回退 | 2–3% | — | 键设计、默认值、回退路径 |
| 布局 A | 0（基线） | — | 已计入 100% |
| 布局 B / 布局 C | — | 各 12–16% | 结构重写 + 视觉适配，不只是改颜色 |
| 每主题视觉设计与评审 | — | 4–6% | 两套都要过设计评审 |
| 每主题截图基线与回归 | 8%（框架） | 3–4% | 框架一次性，基线随主题增长 |

汇总：

- **UI 层**相对“只做 A”增加 **85–105%**（接近翻倍）；折算到全项目约 **+20–26%**（UI 约占总工程量的四分之一）。
- 其中约 **55%** 是**一次性**成本（组件契约、装配、状态恢复、降级、配置）；约 **45%** 是 B/C 的边际成本。
- 新增第 4 套主题的边际成本约 **12–16%**（UI 基线），不含设计评审与截图回归时更低。
- 若跳过分层、直接写三套覆盖：短期看似省 10–15%，但基础组件每次改动要在每套覆盖里分别回归，M3 之后开始倒亏；这正是不采用 QSS/CSS 覆盖的经济原因。

---

## 12. 依据

- libmpv `render.h` / `render_d3d11.h` / `client.h`（渲染后端、线程约束、`wid` 平台范围、GPL 构建说明）。
- mpv 手册：`--hwdec`、`--wid`、`--target-colorspace-hint`、`--d3d11-output-csp`、`--d3d11-output-mode`、`--audio-exclusive`、`--audio-spdif`、`--secondary-sid`、`--sub-codepage`、`--stream-record`、`--screenshot-*`、`--gpu-context`。
- 媒体服务器可行性调研：《媒体服务器接入可行性调研》（`MEDIA_SERVER_FEASIBILITY.md`，与本文档并行的调研产出，含各家官方端点、账号类型、端口、直连与进度上报证据，以及必须真机实测的探针清单）。
- 里程碑与验收：[MILESTONES.md](./MILESTONES.md)。