# ARCHITECTURE 评估期全文（只读存档，2026-12-26）

> 本文件是 2026-12 设计期原文中的评估部分，已从现行 `docs/ARCHITECTURE.md` 移出。
> 只在追溯最初为什么没选别的方案时查阅；现行口径见 ARCHITECTURE / STRUCTURE-CATALOG / decisions。
## 2. 渲染嵌入方案（问题 1）

### 2.1 四种途径的机制

| 途径 | 机制 | 谁拥有窗口/交换链 | UI 叠加能力 | 输入 | 崩溃隔离 |
|---|---|---|---|---|---|
| A. 独立渲染窗口 + 输入转发 | mpv 自建窗口，应用把键鼠事件转发给它 | mpv | 几乎为零（只能另开覆盖窗） | 需转发，焦点/光标易失控 | 好（可独立进程） |
| B. `wid` 父化 | 传入原生句柄，mpv 创建子窗口并自管交换链 | mpv | 差（Windows 上外来子 HWND 有 airspace 问题；macOS 子视图会吞事件） | mpv 子窗口会抢焦点 | 中 |
| C. Render API（GPU 纹理 / FBO） | `mpv_render_context_create` + `mpv_render_context_render` 到应用提供的 FBO/纹理 | 应用 | 好（与 UI 同一合成链） | 应用完全掌控 | 差（同进程） |
| D. Render API（Software） | 出帧到内存（`MPV_RENDER_PARAM_SW_*`） | 应用 | 好 | 应用 | 差 |

关键补充：

- C 不等于“只支持 OpenGL”。当前有三个后端：`MPV_RENDER_API_TYPE_OPENGL`、`MPV_RENDER_API_TYPE_D3D11`（mpv 0.42+，`MPV_RENDER_PARAM_D3D11_FBO` 传 `ID3D11Texture2D`）、`MPV_RENDER_API_TYPE_SW`。
- C 的渲染必须在持有上下文的线程调用；OpenGL 要求上下文在该线程 current，且必须是创建 render context 的同一个上下文。渲染线程不应阻塞等待 mpv core，否则会触发 “`mpv_render_context_render() not being called or stuck`”，开 `MPV_RENDER_PARAM_ADVANCED_CONTROL` 时违规会真死锁。
- B 的句柄类型：X11 为 `Window`，Windows 为 `HWND`（按 `uint32_t` 传，0 有特殊含义），macOS 为 `NSView*`（`client.h` 明确支持，但 manpage 未列 macOS）；Wayland 不支持。

### 2.2 三平台可行性矩阵

| 途径 | Windows | macOS | Linux X11 | Linux Wayland |
|---|---|---|---|---|
| A 独立窗口 | 可行，但不可接受（无叠加、双窗口） | 可行，但不可接受 | 可行，但不可接受 | 可行（mpv 自建 surface），但不可接受 |
| B `wid` | **可行**（HWND；mpv.net 已生产验证） | **可行**（NSView*），但输入/叠加差 | **可行**（mpv 建子窗口盖满父窗口） | **不可行**（无外部窗口嵌入） |
| C OpenGL | 可行（WGL/ANGLE；`--gpu-context=win/angle`） | 可行（`NSOpenGLContext`/`CAOpenGLLayer`；GL 4.1 已弃用） | 可行（GLX/EGL） | 可行（EGL + 自建 `wl_surface`；要自己处理 frame callback/缩放/tearing） |
| C D3D11 | 可行（mpv 0.42+；应用自建 DXGI 交换链） | 不可用 | 不可用 | 不可用 |
| D Software | 可行（诊断/CI） | 可行（诊断） | 可行（诊断） | 可行（诊断） |

### 2.3 已知坑（按平台）

#### Windows

- **DWM / airspace**：`--wid` 下 mpv 的 video 是外来子 HWND，Qt/WPF 控件画在同一父窗口上永远被它盖住。所以控制层（A 的 OSC、B 的 dock、C 的胶囊）不能放在同一窗口，必须用**独立透明覆盖窗**（另见 §2.4）。覆盖窗只承载静态 UI，DWM 会缓存，不会每帧合成一层全屏 alpha。
- **高 DPI**：进程必须 `PER_MONITOR_AWARE_V2`；Qt 侧 `HighDpiScaleFactorRoundingPolicy=PassThrough`；跨屏拖动时处理 `WM_DPICHANGED`，交换链按物理像素重建。`--hidpi-window-scale` 只对 mpv 自建窗口有效，`wid` 模式下窗口尺寸由我们负责。
- **HDR**：Windows 需要 DXGI flip-model 交换链并 `SetColorSpace1`；mpv 只有在 **自管交换链** 时才能把颜色空间设对（`--d3d11-output-csp`、`--target-colorspace-hint` 在 D3D11/winvk 上下文可用）。`target-colorspace-hint` 官方支持范围是 **Wayland / D3D11 / winvk**，不含 macOS。`winvk` 虽在支持列表内，但实际 HDR 表现依驱动/显示器组合而定；无实测证据前不做默认。
- **MPO / 分层窗口**：视频面不要加 `WS_EX_LAYERED`；覆盖窗用 `WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW`，空区域用 `WM_NCHITTEST` 返回 `HTTRANSPARENT` 让点击穿透，避免“全屏透明窗吃事件”。某些驱动/多平面叠加下会出现闪烁或黑闪，需在 M0 用 Intel/NVIDIA/AMD 三卡复现。
- **混合显卡（Optimus/Hybrid）**：d3d11va 可能落在错误适配器上；用适配器 LUID 固定设备，并在启动时记录 GPU 厂商/驱动版本。
- **独占全屏/VRR**：不要在 1.0 做独占全屏；一律无边框窗口 + DWM。VRR 由系统控制，不做强制。
- `--wid` 传 0 会画在桌面壁纸上（有被系统销毁窗口的已知问题），绝不使用。

#### macOS

- **OpenGL 弃用**：libmpv 无 Metal 后端，render API 只能 GL。若 Qt Quick 用 Metal RHI，就无法与 GL 纹理合成；因此 macOS 构建必须强制 `QSG_RHI_BACKEND=opengl`，整个 UI 也跑在 GL 上。这不是优雅的选择，但比“Qt 渲染一层 + 视频另一层 + 事件转发”稳定。
- **`wid`（NSView）的问题**：mpv 会在给定 view 下自建子视图，键鼠事件先落到它；想在同一窗口叠 UI 需要再加一个覆盖子视图，而 layer-backed 视图叠在 `CAOpenGLLayer` 上的合成在部分 macOS 版本会出现闪烁/排序异常。故 macOS 默认不用 `wid`。
- **EDR / HDR**：`--target-colorspace-hint` 在 macOS 不可用；mpv 自己的 cocoa-cb 路径有 `--cocoa-cb-output-csp` 与 `--cocoa-cb-10bit-context`（可激活 EDR），但这套只对 mpv 自建窗口生效。走 render API 时是我们自己持有 layer，需要自行设置 `contentsFormat`、`wantsExtendedDynamicRangeContent` 与 PQ/HLG 色彩空间，并让 mpv 输出 PQ（`--target-trc=pq --target-prim=bt.2020`）到 FP16 FBO。**这是 M0 的必做 spike**，失败就降级为 SDR tone-mapping 或启用 `wid`+cocoa-cb 的 HDR 模式。
- **公证与沙盒**：直发版需 Hardened Runtime、Developer ID 签名所有内嵌 dylib/framework、公证与 stapling；沙盒版无法任意读文件、无法启动外部 helper（yt-dlp/ffmpeg），功能裁剪严重。`com.apple.security.cs.disable-library-validation` 只在确有第三方插件加载需求时开启，且需写进风险清单。
- **显示同步**：`CVDisplayLink` 在 macOS 14 起弃用，改 `CADisplayLink`（macOS 14+）或 `NSView.displayLink`；Apple Silicon 上不要假设固定 60Hz，按实际刷新率（含 ProMotion 自适应）计算帧间隔。
- **Apple Silicon GL**：可用且有硬件驱动，但性能调优空间小于 Metal；4K60 + 复杂着色器要单独压测。

#### Linux

- **Wayland 无 `wid`**：必须 render API + 自建 `wl_surface`/subsurface、EGL 上下文（`EGL_EXT_platform_wayland`）、处理 `wl_surface.frame` 回调、`buffer_scale`、分数缩放、以及 tearing-control（`wp_tearing_control_v1`，若需要关闭 vsync）。合成器差异大（Mutter/KWin/wlroots/sway），必须在 M0 覆盖至少 3 个合成器。
- **X11**：`wid` 可用，但 compositor 下 vsync 依赖 presentation 扩展；`_NET_WM_BYPASS_COMPOSITOR` 可减少一层合成，但会破坏叠加窗。1.0 保持合成器开启。
- **GPU 差异**：Intel/AMD 走 `vaapi`（无 dmabuf modifiers 时需要 EGL），NVIDIA 走 `nvdec`（专有驱动 + Wayland 的 EGL/dmabuf 组合历史上坑多）。`hwdec=auto-safe` 不够，必须做厂商级策略表。
- **HDR**：依赖 Wayland color-management 协议与合成器支持（KDE 6.x 较新版本可用，GNOME 尚不完整）；1.0 不承诺，统一 tone-map，P2 再开。
- **音频**：PipeWire 优先，Pulse 兼容；`--audio-exclusive` 在 PipeWire/WASAPI/CoreAudio/AudioUnit 有效，其他 AO 会静默忽略。
- **打包**：AppImage（直发）、Flatpak（沙盒、portal 文件访问、GPU 设备权限）、Snap（严格 confinement）。三种都要测，否则“Linux 支持”是空话。

### 2.4 推荐组合（最终决策）

**呈现抽象**：`IVideoPresenter` 四个实现，按平台与模式选择；上层 UI/播放逻辑不感知差异。

| 平台 | 主路径（默认） | 关键配置 | 备用路径 | 说明 |
|---|---|---|---|---|
| Windows | `wid` + D3D11 + 独立透明 UI 覆盖窗 | `--vo=gpu-next --gpu-context=d3d11 --hwdec=d3d11va --d3d11-flip=yes --target-colorspace-hint=auto --d3d11-output-csp=auto`（HDR 屏时 `pq`） | GL render API + Qt FBO（无 HDR） | 选它是因为 **HDR 与零拷贝只能在 mpv 自管交换链时成立**；代价是覆盖窗与双窗口同步 |
| macOS | OpenGL render API → Qt FBO | `--vo=libmpv --hwdec=videotoolbox`；EDR 时 `--target-trc=pq --target-prim=bt.2020` + 自建 layer 色彩空间 | `wid`(NSView) + cocoa-cb（HDR 兜底）；SW（诊断） | 选它是因为 macOS 上 `wid` 的输入/叠加问题无解，而 GL render API 是唯一能同窗口合成的路径 |
| Linux X11 | OpenGL render API → Qt FBO | `--vo=libmpv --hwdec=vaapi/nvdec` | `wid`（X11 调试用） | 统一与 Wayland 一致的路径，减少分支 |
| Linux Wayland | OpenGL render API + EGL | 同上；`--hwdec=vaapi`（dmabuf）| SW（诊断） | `wid` 不可用，别无选择 |

**为什么不把 Windows 也统一到 render API：** 因为 Qt 的 D3D11 场景合成不暴露交换链色彩空间，HDR 无法通过 Qt 的 swapchain 输出；而 D3D11 render API 要求我们自己建交换链，0.42 又太新。用 `wid` 让 mpv 管交换链，再把 UI 放在独立覆盖窗，是当前风险最低且 HDR 确定可用的组合。等 0.42 的 D3D11 render API 经过 2–3 个版本验证后，可在 M7 评估合并为单一路径（届时用 `QQuickRhiItem` + `QRhiTexture` → `MPV_RENDER_PARAM_D3D11_FBO`）。

**Windows 覆盖窗的工程约束（必须写进实现规格）：**

- 视频窗：无边框、任务栏隐藏（`WS_EX_TOOLWINDOW`）、不抢焦点、不接收输入（输入全由覆盖窗处理）。
- 覆盖窗：无边框、透明、`WS_EX_NOACTIVATE`、始终位于视频窗之上；仅在控件区域命中，其余 `HTTRANSPARENT`。
- 两窗同步：移动/缩放时先改视频窗再改覆盖窗，同一帧内完成；全屏用同一组窗口标志；多显示器 DPI 变化同时重算两窗。
- 任务栏/Alt-Tab 只显示覆盖窗（它是“应用窗口”），视频窗必须是工具窗。
- 截图/录屏工具看到的是两窗合成结果，正常。

### 2.5 色彩与 HDR 管线（三平台差异必须显式建模）

| 环节 | Windows（wid/D3D11） | macOS（GL render API） | Linux（GL render API） |
|---|---|---|---|
| 输出色彩空间设置 | mpv 自管交换链，`target-colorspace-hint` + `--d3d11-output-csp` | 应用设置 layer 的 CGColorSpace + EDR；mpv 只负责输出 PQ 值 | 依赖合成器；1.0 统一 tone-map 到 sRGB |
| HDR10/HLG 直通 | 支持（HDR10；Vulkan 路径不支持） | 实验性（EDR spike 决定） | P2（等 color-management 协议普及） |
| tone mapping | libplacebo（gpu-next） | libplacebo | libplacebo |
| 系统 ICC | `--icc-profile-auto` 可用 | 需要应用读 ColorSync 后经 `MPV_RENDER_PARAM_ICC_PROFILE` 传入 | X11 可用，Wayland 取决于合成器 |
| 截图 | `screenshot` 命令，HDR 保留色彩标记（`screenshot-tag-colorspace`） | 同左；`window` 模式需自行合成 UI | 同左 |

结论（§11.5 为正式约束）：

- **SDR 是 1.0 的质量基线**：Rec.709 / sRGB，tone mapping 后 ΔE2000 ≤ 3；任何平台、任何 GPU 都必须正确，HDR 不能成为牺牲 SDR 的理由。
- HDR **只有三态且必须可见**：`HDR 直通` / `HDR 已检测，映射到 SDR` / `SDR`。状态由实测能力探测决定，不由用户开关决定；设置页与播放信息面板同时展示。
- **禁止**用错误的 tone mapping、假 PQ 标记或“HDR 开关”冒充支持；探测失败一律落到映射态或 SDR 态，并明确告知用户当前不是 HDR。
- **8K 明确不承诺**：只做能力探测与提示，不进入验收与对外保证（§11.13）。

### 2.6 是否需要保留 mpv 子进程 + IPC 兜底

**保留，但不作为用户可见的播放兜底。** 具体划分：

| 用途 | 是否保留 | 理由 |
|---|---|---|
| CI / headless 回归（`--vo=null --ao=null`） | 保留 | 无需 GPU 与窗口，跑 60 文件矩阵最快 |
| 外部控制 / 调试（脚本、自动化测试、MPRIS 适配） | 保留 | `--input-ipc-server` + JSON IPC 成本低 |
| 解码异常隔离（某个文件崩溃） | 不保留为运行时兜底 | 子进程也必须用 `wid` 或独立窗口，UI 叠加/HDR 问题原样存在；且帧无法回传 |
| 用户可见的“兼容模式” | 不做 | 双状态同步、截图/字幕样式不一致，维护成本高于收益 |

IPC 规格（如果启用诊断模式）：Windows 命名管道 `\\.\pipe\<app>-<pid>`，macOS/Linux Unix socket（`$XDG_RUNTIME_DIR` 或 `~/Library/Application Support/<app>/ipc.sock`）；协议为逐行 JSON（`{"command":[...]}` / `{"event":...}`）；只允许 `loadfile/seek/pause/set_property` 等白名单命令；本机往返延迟目标 < 5ms。**它不参与正常播放路径。**

若 GPU 渲染彻底失败（驱动/上下文创建失败），真正的兜底是 **Presenter 降级链**：D3D11 → GL → SW → 独立窗口提示，而不是子进程。

---

## 3. UI 框架选型（问题 2）

### 3.1 评估维度与结果

评分 1–5，5 最好。“渲染配合度”指能否把 libmpv 的帧放进自己的合成链并叠加 UI。

| 维度 | Qt 6 + QML | Tauri + Web | Electron | 原生三套壳 |
|---|---|---|---|---|
| 渲染配合度 | 5（FBO/RHI 纹理可直接交给 mpv） | 2（WebView 不是可编程 GL 表面） | 1（只能拷贝帧或转码推流） | 5 |
| 包体积（trim 后） | 约 45–70 MB | 约 8–15 MB + 系统 WebView | 约 150–250 MB | 约 25–45 MB |
| 开发效率 | 4（QML 快，C++ 集成有学习曲线） | 4（Web 前端快，原生胶水慢） | 5（Web 最快） | 2（三套 UI 三套人力） |
| 跨平台一致性 | 4 | 4 | 5 | 2 |
| 原生质感（自绘 + 系统材质） | 4（需自绘 + 薄原生层） | 3（排版易，材质/窗口手感难） | 3 | 5 |
| 视频专用能力（HDR/色彩/多窗） | 5 | 2 | 1 | 5 |
| 许可与分发 | LGPLv3 动态链接可闭源 | MIT/Apache 宽松 | MIT 宽松 | 自有 |
| 长期维护成本 | 3 | 3（三平台 WebView 差异） | 4 | 2 |

### 3.2 逐项否决理由

- **Tauri + Web**：致命点在“视频表面”。macOS 的 WKWebView 是 layer-backed，无法把 libmpv 的 GL 帧作为可合成子层交给它；Windows WebView2 是子 HWND，透明背景与 z-order 组合脆弱；Linux WebKitGTK 同理。可行的只剩“每帧拷贝到 canvas/WebGL”或“转码成 WebRTC/MediaStream”，前者 4K60 的带宽与延迟不可接受、且 HDR/色彩管理直接丢失，后者引入编码延迟与画质损失。**否决，不是因为它慢，而是因为它拿不到帧。**
- **Electron**：同上，且更重。`BrowserWindow` 无法承载原生视频面；离屏渲染再上传的成本更高。**否决。**
- **原生三套壳（SwiftUI/AppKit + WinUI 3 + GTK4）**：质量上限最高，Windows 还能用 `--d3d11-output-mode=composition` 拿到 `display-swapchain` 并挂到 `SwapChainPanel`，HDR 与 XAML 叠加都很干净。但这是三套 UI、三套输入/无障碍/主题/更新/打包，1.0 不可能。**否决为 1.0 方案，保留为 macOS 应急路线**（见 §3.5）。
- **Qt + QML**：唯一同时满足“我们能拿到帧 + 一个 UI 栈 + 可接受的质感”的方案。代价明确写在 §3.4。

### 3.3 推荐：Qt 6.8 LTS + QML

- 版本：Qt 6.8 LTS（长期支持），Widgets 仅用于极少数对话框，主界面全部 QML。
- 集成方式：
  - macOS / Linux：`QQuickFramebufferObject` + `Renderer::render()` 内调用 `mpv_render_context_render`，FBO 由 Qt 提供，UI 在场景图上层合成。
  - Windows：`wid` 视频窗 + 独立 QML 覆盖窗；QML 侧可用 D3D11 RHI（Qt 默认），无需强制 GL。
  - 未来（M7）：Windows 切到 D3D11 render API + `QQuickRhiItem`，与 macOS/Linux 统一为“场景内合成”。
- 窗口层：Obj-C++（macOS 交通灯/vibrancy/EDR layer）、Win32（覆盖窗、DWM、DPI）、X11/Wayland（CSD、surface 回调）各一层薄封装，QML 不直接接触平台 API。
- 主题：采用 §7 的“令牌 + 组件 + 布局模式 + 装配”分层；QML 的 `Loader` 只切 `LayoutMode`，不切整棵 UI，也不使用 QSS 覆盖。

### 3.4 Qt 方案的代价（必须承认）

1. **macOS 全栈 GL**：为了与 libmpv 合成，Qt Quick 必须强制 OpenGL RHI；UI 无法用 Metal，功耗与未来兼容性都背着 Apple 的弃用风险。缓解：把 GL 相关代码收敛在 `Presenter`，M7 评估原生 macOS 壳或 mpv Metal 后端进展。
2. **原生质感要自己做**：QML 没有原生 vibrancy、没有 traffic lights、没有系统级毛玻璃。需要 Obj-C++ 注入 `NSVisualEffectView`、无边框窗拖拽、圆角裁剪，Linux 还要处理无服务端装饰。
3. **LGPLv3 合规**：Qt 必须动态链接，随包提供许可证与源码获取方式，允许用户替换 Qt 库；不能静态链接（除非买商业许可）。**libmpv 同理，动态链接是硬约束，禁止静态链接**（§11.7）。
4. **QML 性能纪律**：视频上方不要放全屏模糊/阴影；控制层素材缓存为位图；每帧只更新必要文本（时间码 4Hz，不是 60Hz）。
5. **Windows 双窗口**：覆盖窗的焦点、任务栏、全屏、DPI、Alt-Tab 都要专门处理，这是 Windows 独有的复杂度。

### 3.5 何时切换到“macOS 原生壳”

触发条件（任一成立即启动 B 方案评估）：

- Apple 在 WWDC 宣布移除/停止签署 OpenGL 应用，或实测目标 macOS 版本 GL 性能不达标。
- macOS EDR 自建 layer 的 spike 失败，且 `wid`+cocoa-cb 的双窗口方案也无法满足 HDR 验收。
- macOS 端 UI 质感评审连续两轮不达标。

B 方案形态：共享 C++ core（播放/状态/快捷键/持久化），macOS 用 AppKit + Metal 自绘 UI + libmpv GL render API（或未来的 Metal 后端）。代价：多一套 UI，约 +30% 前端工作量。

---

## 4. 功能清单与难度分级（问题 3）

难度：**低** = 接线与 UI 包装；**中** = 需自研状态机/平台适配；**高** = 渲染/驱动深水区；**极高** = 不建议在 1.x 做。
优先级：P0 = 1.0 必须有；P1 = 1.0 应有或 1.1；P2 = 后续/可选。

**优先级口径（评审采纳，§11.1）**：P0 收敛为十项——播放、字幕、音轨、硬解、变速、截图、快捷键、记忆位置、下一集、全屏。下表任何标 P0 但不在十项内的能力（章节、播放列表、崩溃恢复等）按 P1 处理；标 P1 但服务十项的（如字幕样式）按 P0 处理。完整对照见 §4.8。

### 4.1 播放核心

| 能力 | libmpv 支持 | 实现路径 / 关键选项 | 难度 | 优先级 |
|---|---|---|---|---|
| H.264/HEVC/VP9/AV1 硬解 | 原生 | `--hwdec=auto-safe`；Win `d3d11va`，mac `videotoolbox`，Linux `vaapi`/`nvdec` | 低 | P0 |
| 10/12-bit 与 HDR 源解码 | 原生 | 同上；AV1 用 dav1d/硬解 | 低 | P0 |
| 硬解失败自动回退 | 原生 | `--hwdec-software-fallback`；应用层再加失败计数与提示 | 低 | P0 |
| 零拷贝直出 | 部分 | `MPV_RENDER_PARAM_ADVANCED_CONTROL` + `--vd-lavc-dr`；依赖后端与驱动 | 中 | P1 |
| HDR10/HLG 直通 | 部分 | Win：wid+D3D11+`target-colorspace-hint`；mac：EDR layer；Linux：P2 | 高 | P1 |
| HDR→SDR tone mapping | 原生 | `--vo=gpu-next --tone-mapping=...`（libplacebo） | 低 | P0 |
| ICC / 3D LUT | 原生 | `--icc-profile`、`--icc-3dlut-size`、`--icc-profile-auto`；mac 自行传 `MPV_RENDER_PARAM_ICC_PROFILE` | 低 | P1 |
| 亮度/对比/饱和/色相/Gamma | 原生 | 对应 property 直通 | 低 | P1 |
| 色彩空间/码率/解码器信息 | 部分 | 读 `video-params`、`current-vo`、`decoder` 等属性，自绘面板 | 低 | P1 |
| Dolby Vision | 部分 | gpu-next 对 P5/P8 有支持，P7 不完整；不做 DV 元数据直通 | 中 | P2 |
| 8K / AV1 | 部分 | 解码原生，性能取决于 GPU；做能力探测与降级建议 | 中 | P2 |

### 4.2 音频

| 能力 | libmpv 支持 | 实现路径 / 关键选项 | 难度 | 优先级 |
|---|---|---|---|---|
| 输出设备选择 / 独占 | 原生 | `--audio-device`、`--audio-exclusive`（wasapi/coreaudio/pipewire/audiounit 有效） | 低 | P0 |
| 声道布局 / 下混 | 原生 | `--audio-channels=7.1,5.1,stereo`；HDMI 场景强制白名单 | 低 | P0 |
| 音量/增益/音频延迟 | 原生 | `volume`、`volume-gain`、`audio-delay` | 低 | P0 |
| 压缩音频直通（AC3/EAC3/DTS/TrueHD） | 原生但平台受限 | `--audio-spdif=ac3,eac3,dts,dts-hd,truehd`；macOS CoreAudio 直通受限，需自研 AudioUnit/HDMI 路径 | 中 | P1 |
| 变速不变调 | 原生 | `--speed` + `--audio-pitch-correction`（scaletempo2，可选 rubberband） | 低 | P0 |
| 音频滤镜 / 均衡器 | 部分 | `--af=lavfi`；EQ 预设需自建 UI | 中 | P2 |
| 音频可视化 | 极少 | 需自取 PCM（af 输出或 ao tap）再送 GPU；成本高 | 高 | P2 |

### 4.3 字幕

| 能力 | libmpv 支持 | 实现路径 / 关键选项 | 难度 | 优先级 |
|---|---|---|---|---|
| SRT/ASS/SSA/VobSub/PGS | 原生 | libass；`--sub-auto=fuzzy`、`--sub-file` | 低 | P0 |
| 字幕样式（字体/描边/阴影/边距） | 原生 | `--sub-font*`、`--sub-ass-override=strip/scale/force`、`--sub-margin-*`（render API 下字幕由 mpv 渲染进视频帧） | 低 | P0 |
| 双字幕 | 原生 | `--secondary-sid`（toptitle；格式化标签被禁用） | 低 | P1 |
| 编码识别 / 乱码修复 | 原生 | `--sub-codepage=auto`（uchardet） | 低 | P1 |
| 拖拽外挂字幕 / 字幕搜索 | 部分 | 拖拽自建；在线搜索需外部服务（合规/密钥） | 中 / 高 | P1 / P2 |
| 字幕编辑器 / 时间轴微调 | 极少 | 自建编辑器 + `sub-delay`；不能直接改 libass 渲染 | 中 | P2 |
| 在线翻译 | 无 | 外部 API；隐私与合规风险 | 高 | P2 |

#### 4.3.1 字幕双轨渲染（§11.4）

| 类别 | 归属 | 做什么 | 不做什么 |
|---|---|---|---|
| ASS / SSA | libass（mpv 内） | 传 `--sub-ass-override`、字体与边距；保留特效、定位、卡拉 OK、多图层 | 不解析脚本、不重排、不替换图层 |
| SRT | 应用侧自绘 | 解析、断行、双向文本、描边/阴影、安全区、字号档；以 `time-pos` 驱动 | 不经 libass 转 ASS，不烧进视频帧 |
| 共用 | 应用侧 | 字体发现与加载、样式令牌（字号/颜色/描边/安全区）、时序换算（`video-params` OSD 尺寸与像素比）、`sub-delay`、轨切换 | 两轨不得互相覆盖样式 |

混排规则：双字幕时 ASS 在下、SRT 在上。截图规则：`window` 模式必须合成自绘字幕，纯视频截图不得含字幕。**不做“全走 libass”**，理由见 §11.4。

### 4.4 播放控制与组织

| 能力 | libmpv 支持 | 实现路径 / 关键选项 | 难度 | 优先级 |
|---|---|---|---|---|
| 帧精确 seek / 逐帧 | 原生 | `--hr-seek=yes`、`frame-step`、`frame-back-step`（back-step 在部分 codec/hwdec 下慢或不可用，需降级提示） | 低–中 | P0 |
| 章节 | 原生 | `chapter-list`、`--chapters-file` | 低 | P1 |
| A-B 循环 | 原生 | `ab-loop-a/b` | 低 | P1 |
| 书签 | 无 | 自建（SQLite 持久化 + seek） | 中 | P2 |
| 播放列表 / 队列 / 续播 | 部分 | `playlist-*` 命令；队列、历史、续播自建 | 中 | P1（续播属 P0 记忆位置） |
| 记忆位置（位置/音量/字幕轨/窗口几何/倍速） | 应用侧 | `state.db` + `[ui.window]`；键规则见 §11.8；指标见 §11.2 | 中 | P0 |
| 下一集 / 自动连播 | 应用侧 | 最小队列 + `playlist-next`；剧集按 season/episode 排序，播完自动切 | 低–中 | P0 |
| 音轨/字幕轨切换、外挂音轨 | 原生 | `aid`/`sid`、`--audio-file-auto` | 低 | P0 |
| 全屏 / 无边框全屏 | 平台窗口 API | 见 §11.10 窗口状态；三平台各自实现，禁止独占全屏 | 低 | P0 |
| 反向播放 | 原生但实验性 | `--play-direction=backward`；`stream-record` 会失效、性能差 | 中 | P2 |
| 无缝衔接 / gapless | 部分 | 依赖格式与 demuxer | 中 | P2 |

### 4.5 画面与输出

| 能力 | libmpv 支持 | 实现路径 / 关键选项 | 难度 | 优先级 |
|---|---|---|---|---|
| 滤镜链（去隔行/降噪/锐化/裁剪/旋转） | 原生 | `--vf`/`--af` + lavfi；预设自建 | 中 | P1 |
| 自定义着色器（Anime4K 等） | 原生 | `--glsl-shaders`（gpu-next 下需验证 shader 兼容） | 低–中 | P1 |
| 截图（含字幕/HDR/16bit） | 原生 | `screenshot` 命令、`--screenshot-high-bit-depth`、`--screenshot-tag-colorspace`；render API 下 `window` 模式需自行合成 UI | 低–中 | P0 |
| 录制（流复制） | 原生 | `--stream-record`；seek 会断点，需在 UI 明示 | 中 | P1 |
| 分段录制 / 转码录制 | 无 | 外挂 ffmpeg 子进程（NVENC/QSV/AMF/VideoToolbox） | 中–高 | P1（Win 优先） |
| 3D（SBS/OU → 红蓝/交错） | 部分 | lavfi `stereo3d` 近似；mpv 原生 stereo 模式已移除 | 中 | P2 |
| 360/VR | 无 | 需自研 shader 与头显支持 | 高 | 砍掉 |
| 逐帧导出 / GIF | 无 | ffmpeg 子进程 + 任务队列 | 中 | P2 |

### 4.6 网络与外部内容

| 能力 | libmpv 支持 | 实现路径 / 关键选项 | 难度 | 优先级 |
|---|---|---|---|---|
| HTTP/HLS/DASH/RTSP/RTMP | 原生 | ffmpeg 协议栈；DRM 流不支持 | 低–中 | P0/P1 |
| SMB/FTP/WebDAV | 原生（编译期） | FFmpeg 协议；需在自建包里启用 | 低–中 | P1 |
| 代理 / UA / 自定义请求头 | 原生 | `--http-proxy`、`--user-agent`、`--http-header-fields` | 低 | P1 |
| yt-dlp 站点解析 | 原生 hook | `--ytdl=yes`；需打包 yt-dlp 并提供更新机制 | 低（工程外） | P1 |
| 直播源 / EPG | 无 | 自建订阅、解析、定时刷新 | 高 | P2 |
| 蓝光原盘 | 部分 | libbluray 可播主正片，无 BD-J 菜单 | 高 | P2 |
| DRM 流媒体（Netflix 等） | 不支持 | 明确不做 | — | 不做 |

### 4.7 应用层能力

| 能力 | 实现路径 | 难度 | 优先级 |
|---|---|---|---|
| 控制层（OSC / dock / 胶囊）与悬浮提示 | QML 共享组件，由布局决定形态 | 中 | P0 |
| 快捷键 / 全局热键 | 自建 dispatcher；按平台分列绑定表 + 启动冲突检测（§11.9） | 中 | P0 |
| A/B/C 三套布局主题 + 运行时切换 | 令牌/组件/布局模式/装配四层（§7） | 中–高 | P0 |
| 置顶 / 迷你窗 / 画中画 | 原生窗口 API + 状态机 | 低–中 | P1 |
| 单实例 / 文件关联 / 协议 | 平台 API + 本地 IPC | 低–中 | P1 |
| 缩略图 / 进度条预览 | ffmpeg 抽帧 + 雪碧图缓存 | 中 | P1 |
| 媒体服务器接入：海报墙 + 进度同步 | 内容源层 + 三适配器覆盖五家（§8） | 高 | P1 |
| 媒体服务器能力探测与降级 | 配对时 `probe()`，缺项隐藏或退化到文件通道（§8.2） | 中 | P1 |
| 自动更新 | WinSparkle / Sparkle / AppImage 自更新 | 中 | P1 |
| 崩溃恢复 / 断点续播 | 见 §5.8 | 中 | P1（记忆位置本身是 P0） |
| 诊断包导出 / 日志 | 自建 | 低 | P1 |
| i18n / 无障碍 | Qt Linguist + 焦点/读屏规范 | 中 | P1 |

**明确砍掉 / 降级（要在产品上写清）**：VR 头显、3D（SBS/OU 转红蓝）、私有二进制皮肤格式与位图皮肤、第三方皮肤系统、BD-J 菜单、DRM 流、Windows 电视卡、软解滤镜矩阵。理由见 §11.1、§11.3。

### 4.8 P0 十项对照与排除清单（§11.1）

| # | P0 项 | 对应能力（本表条目） | 1.0 验收口径 |
|---|---|---|---|
| 1 | 播放 | 打开/播放/暂停/停止、seek、逐帧、播放队列最小集 | 60 样本 × 3 OS 失败率 < 0.5% |
| 2 | 字幕 | ASS（libass）+ SRT（自绘）、轨切换、延迟、样式档（§4.3.1） | 复杂 ASS 与 SRT 各 10 例，位置/字号/安全区正确 |
| 3 | 音轨 | `aid` 切换、外挂音轨、音量/静音 | 多音轨样本全 PASS，切换无爆音 |
| 4 | 硬解 | `hwdec=auto-safe` + 失败回退 | 注入错误 hwdec 100% 回退且提示一次 |
| 5 | 变速 | `--speed` + pitch correction，0.25×–4× | 变速后音画同步 ≤ 50ms，无变调 |
| 6 | 截图 | 原画/含字幕/HDR 标记 | 纯视频不含自绘字幕；window 模式含；ΔE ≤ 3 |
| 7 | 快捷键 | 分平台绑定 + 冲突检测 | 40 个动作三平台可绑定，冲突项可定位（§11.9） |
| 8 | 记忆位置 | 位置/音量/字幕轨/倍速/窗口几何 | 强杀 100 次恢复 ±1s，成功率 100%（§11.2） |
| 9 | 下一集 | 剧集排序 + 播完自动切 | 连续 5 集自动播放，间隔 ≤ 2s，进度正确写入 |
| 10 | 全屏 | 无边框全屏 + 全屏隐藏鼠标 | 三平台切换 ≤ 1 帧偏移，退出恢复到窗口几何 |

**1.0 明确排除**（不排期、不验收、不对用户承诺）：3D/VR、位图皮肤与第三方皮肤、软解滤镜矩阵、BD-J、DRM 流、电视卡、在线字幕搜索/翻译、内置刮削建库。媒体服务器（§8）为 P1 独立阶段，不计入十项验收。

---

## 8. 媒体库接入：海报墙与播放进度同步

> 依据《媒体服务器接入可行性调研》（`MEDIA_SERVER_FEASIBILITY.md`）的实测与官方文档结论：五家服务端最终映射为**三套适配器**——Jellyfin / Emby 家族（覆盖 Jellyfin、Emby、极空间、飞牛）、Plex 独立适配器。调研中标注“未证实/待实测”的项目，在本方案里一律按“能力探测 + 降级”处理，不写成假设。

### 8.1 分层位置与边界

媒体库是**独立于播放内核的内容源层**，不是播放域的一部分，也不是 UI 的一部分：

| 层 | 负责 | 不负责 |
|---|---|---|
| UI（QML 组件） | 海报墙、详情页、筛选/排序、服务器配对向导、进度提示 | 不拼 URL、不解析服务器响应、不持 token、不做进度合并 |
| `MediaLibraryService`（应用服务层） | 会话与凭据、能力矩阵、库视图聚合、**进度回传调度与合并**、离线队列、缓存策略 | 不打开播放器、不决定解码方式 |
| `core` 播放域 | 播放状态机、队列、续播位置（本地）、书签 | 不知道媒体服务器存在，不 import 适配器 |
| `MpvClient` / `Presenter` | 解码与呈现；向服务层报告 `time-pos`/`duration`/暂停/seek | 不感知库语义，不构造服务器请求 |
| 适配器（内容源层） | 协议实现、字段映射、能力探测、直链拼装、上报端点 | 不做 UI、不缓存图片（交给缓存服务）、不持有全局状态 |

**“播放位置”归属（关键边界）**：

1. **播放期间**，位置的事实来源只有一个——mpv core（`time-pos`、`duration`、`pause`）。服务层订阅这些属性，不做二次推算。
2. **回传**由 `MediaLibraryService` 负责：按“10 秒节流 + 暂停/恢复/seek/切轨立即上报”的规则，把毫秒位置映射成该协议需要的单位（Jellyfin/Emby `PositionTicks` 100ns、Plex 毫秒），并管理 `PlaySessionId`、失败重试与合并（§8.6）。
3. **回读**发生在“打开条目之前”，用于决定续播起点；一旦进入播放，服务端的后续变化不再反向改写本地位置。
4. 本地 `state.db` 仍是**离线与冲突兜底**的权威副本：服务器不可写（国产兼容层未实现上报）时就地退化为本地进度，不阻塞播放。

**与主题系统的一致性**：海报墙、详情页、筛选栏都是**共享组件**（§7.2 的 L1），布局层只决定承载容器——A 用覆盖式抽屉、B 用检查器内 Tab、C 用全屏 overlay。三套主题不各自实现一份库视图，也不允许把“墙”写死在某个区域里。

**与渲染分流的一致性**：Direct Play 时 mpv 直接打开一个 HTTP(S) URL，`Presenter` 的分平台逻辑完全不变（Windows 仍是 `wid`+D3D11，mac/Linux 仍是 GL FBO）。转码流则不同——服务端把 HDR 转成 SDR、破坏帧精确 seek，这与 §2.5 的 HDR 承诺直接冲突，因此转码只能作为**末位回退**，且必须在 UI 明示。

### 8.2 统一适配器接口（草案）

```
MediaServerAdapter
├─ auth
│    login(Credential) -> Session { serverId, userId, token, expiresAt?, refreshable }
│    validate(Session) -> bool
│    refresh(Session) -> Session            // 仅 Plex 支持；其余返回 unsupported
│    logout(Session)
│
├─ catalog
│    listLibraries() -> Library[]
│    listItems(libraryId, kind, page, sort) -> ItemPage
│    searchItems(keyword, page) -> ItemPage
│    getItem(itemId) -> Item
│    getChildren(itemId, kind) -> Item[]
│    getPeople(itemId) -> Person[]
│    getImageRef(itemId, type, sizeTier) -> ImageRef   // 只给引用，不下载
│
├─ playback
│    getPlaybackInfo(itemId, CapabilityProfile) -> PlaybackInfo
│    getStreamTarget(itemId, sourceId, mode) -> StreamTarget  // direct | remux | transcode
│    getSubtitleTarget(itemId, sourceId, index) -> SubtitleTarget
│
├─ progress
│    reportStart(ctx) / reportProgress(ctx, positionMs) / reportStop(ctx, positionMs)
│    markPlayed(itemId) / markUnplayed(itemId)
│    getUserState(itemId) -> UserState { played, positionMs, playCount, lastPlayedAt }
│
└─ capability
     probe() -> Capability { serverKind, serverVersion, pathPrefix,
       supportsDirectFile, supportsRange, supportsProgressReport, supportsMarkPlayed,
       supportsBackdrop, supportsPeople, supportsSearch, imageResizeMode,
       idFormat, playMethodEnum, ratingScale }
```

规范化模型（上层只见这一套，不再出现各家字段）：

```
Item { sourceId, serverId, kind(movie|series|season|episode),
       title, originalTitle, year, overview, runtimeMs,
       rating, ratingSource, officialRating, genres[],
       posterRef, backdropRef, thumbRef,
       seriesId?, seasonId?, seasonNumber?, episodeNumber?,
       userState { played, positionMs, playCount, lastPlayedAt } }
```

**三套适配器覆盖五家**（极空间/飞牛复用适配器，但差异必须是**显式开关**，不是隐式假设）：

| 适配器 | 覆盖 | 关键开关 | 必须默认关闭的能力 |
|---|---|---|---|
| `EmbyFamilyAdapter`（Emby 变体） | Emby、**极空间** | `port`（Emby 8096 / 极空间 8021）、`pathPrefix`（`/emby` 优先，失败回落根路径）、`accountKind=mediaLibrary`（提示“用媒体库专用账号，不是极空间主账号”） | 自动发现（`autoDiscover=false`）、API Key 登录 |
| `EmbyFamilyAdapter`（Jellyfin 变体） | Jellyfin、**飞牛** | `port`（Jellyfin 8096 / 飞牛 8005）、`pathPrefix`（根路径优先，失败再试 `/emby`）、`accountKind=mediaAccount` | **SSDP/mDNS 自动发现强制禁用**（飞牛会广播自身为 Jellyfin，与真 Jellyfin 冲突，只能手填 `IP:8005`） |
| `PlexAdapter`（独立实现） | Plex | PIN 登录（`code` + 轮询）、`ratingKey`、`Part.key` 直链、`/:/timeline` 上报 | 不把 PIN 轮询放到 UI 线程；不假定 JWT 永久有效 |
| `FileEnumeratorAdapter`（兜底，P2） | 极空间/飞牛文件通道 | SMB / WebDAV / NFS 路径 + 本地 NFO | 不做文件名猜解式刮削默认路径 |

**无法统一、必须显式分支的字段**（降级方式写在最后一列）：

| 维度 | 差异 | 统一方式 | 降级 / 不可得时 |
|---|---|---|---|
| 条目 ID | GUID / 数字 `ratingKey` / 未知 | 只暴露不透明 `sourceId`，禁止跨服务器比较与拼接 | 无 |
| 时长与位置 | Ticks(100ns) vs 毫秒 | 适配器内统一为毫秒 | 无 |
| 媒体源 | `MediaSources[]` vs `Media/Part[]` | `PlaybackInfo.sources[{id,name,path,container,bitrate}]`，保留原始 id | 多版本时只暴露第一个可用源，其余进“更多版本”菜单 |
| 图片 | 动态 `maxWidth` vs 固定 `thumb/art` + 可选 transcode | `getImageRef(type, sizeTier)`，由适配器决定是否走转码端点 | 取图失败 → 占位图 + 标题首字母色块，不阻塞滚动 |
| 评分 | `CommunityRating/CriticRating` vs `rating/audienceRating`，量纲不一 | 保留值 + `ratingSource`，UI 标注来源，不强行归一 | 缺失则不显示评分 |
| 演职人员 | `People{Name,Role,Type}` vs `Role.tag`/`Role.role` | 统一 `{name, character, type}`，按服务器类型分支映射 | 缺失则只显示标题/简介 |
| 剧集层级 | `SeriesId/SeasonId` vs `parentRatingKey/grandparentRatingKey` | 统一 `seriesId/seasonNumber/episodeNumber` | 层级缺失时按“平铺条目”展示，不做播完自动跳集 |
| 播放方式 | 显式枚举 vs 无枚举 | 内部 `PlayMode`；Plex 由“是否走 transcode 端点”推断 | 推断失败按 `direct` 处理，失败再回退 |
| 已看语义 | 布尔 `Played` vs `viewCount` | `played` 由适配器判定（Plex `viewCount>0`） | 不可写时只读显式，标记按钮禁用并说明 |
| 分页 | `StartIndex/Limit` vs `X-Plex-Container-*` | 上层只传 `page/pageSize` | 不支持分页则一次性拉取并受条目上限约束 |
| 凭据有效期 | Plex 7 天可刷新；其余长期不可刷新；国产两家未知 | `expiresAt` 可空 + `refreshable` 标志 | 失效统一回登录页，不清空本地缓存 |

**能力探测**是配对流程的强制一步：用 6–10 个只读请求跑 `probe()`，把结果连同 `serverKind` 写进 `settings.toml` 的能力缓存。UI 只渲染能力允许的控件——不支持的排序项、已看按钮、进度条一律隐藏，而不是让用户点了再报错。

### 8.3 直链优先与转码回退

**Direct Play 是首选路径**，依据有三条：Emby 官方 Playback Guidelines 明确“客户端直接访问原文件、绕过服务器是最理想形态”；mpv 的容器/编码覆盖面远大于任何服务端转码链；只有原文件能保留 HDR、原始音轨与帧精确 seek，转码流必然降级（§2.5）。

判定顺序（**先判定，再请求**，不靠“播了失败再换”）：

| 判定项 | 依据 | 判定为“可直连”的条件 |
|---|---|---|
| 容器 | `MediaSources[].Container` / `Part.container` | MKV / MP4 / TS / M2TS / AVI / FLV 等 mpv 原生可解 |
| 视频编码 | `MediaStreams[].Codec` + profile/bit depth | H.264 / HEVC / VP9 / AV1 / MPEG-2，且 hwdec 或软解可覆盖 |
| 音频编码 | `MediaStreams[].Codec` + 声道数 | AAC / AC3 / EAC3 / DTS / TrueHD / FLAC；不支持时允许“只换音轨”的回退 |
| 字幕 | 内嵌 vs 外挂 | 内嵌 PGS/ASS 可直连；仅外挂字幕缺失时可单独取字幕端点 |
| 网络 | `supportsRange` + 实测吞吐 | 支持 206 且吞吐 ≥ 码率 1.5 倍 |

回退顺序（**严格递增，不允许跳级**）：

1. **Direct Play**：原文件字节流（Jellyfin/Emby `/Videos/{id}/stream?static=true`、Plex `Part.key`）。
2. **Direct Stream（remux）**：容器不兼容但编码都兼容时，只换封装；保留视频码流与 HDR。
3. **Transcode**：服务端 HLS；UI 明确提示“画质/HDR/seek 精度下降”，并在能力面板标记本次会话为转码。
4. **文件通道兜底**：`FileEnumeratorAdapter` 走 SMB/WebDAV/NFS 直接读路径，绕过服务端（P2）。

**Plex 的付费与权限限制必须写成能力检测**，不能等运行时 403：

| 检测项 | 请求 | 判定 | 不满足时的行为 |
|---|---|---|---|
| 本账号是否可远端播放 | `plex.tv` 账号信息 + PMS 可达性 | 服务器管理员有 Plex Pass / 本账号有 Plex Pass 或 Remote Watch Pass | 局域网内正常播放，外网播放项置灰并说明原因 |
| 是否允许下载/取原始字节 | 对 `Part.key` 发 `Range` 探测（含 `download=1`） | 200/206 即可直连 | 403 时回退 Transcode；仍失败则提示“需服务器管理员授权” |
| JWT 剩余有效期 | 本地 `expiresAt` | > 24h | 提前静默刷新（§8.4） |

同理，极空间/飞牛若 `supportsProgressReport=false`，进度条回传按钮与“已在其他设备续播”提示必须隐藏，只保留本地进度。

### 8.4 凭据与安全

- **存储位置**：所有 token / JWT / 密码只进**系统钥匙串**（Windows Credential Manager/DPAPI、macOS Keychain、Linux libsecret），键名 `palune/media/<serverId>/credential`。`settings.toml` 只存 `serverId`、地址、端口、`userId`、显示名等**非机密**字段。
- **内存与传递**：token 只存在于 `MediaLibraryService` 的会话对象；**不进入 QML**、不进日志、不进诊断包。日志对 `X-Emby-Token`、`X-Plex-Token`、`api_key` 查询参数做统一脱敏。
- **URL 里的凭据**：优先 header 鉴权；Plex 图片/直链只能走查询参数时，用**短期签名 URL**，且不写入历史记录、不进入截图/录屏外发的诊断信息。
- **7 天 JWT 的静默续期**：读取 `expiresAt`，剩余 **< 24h** 时后台刷新；刷新失败不弹窗，降级为只读（库可浏览、进度回传暂停），下一次打开应用时再试。彻底失效（401）→ 该服务器进入“需要重新登录”，其他服务器不受影响。
- **自签名证书**：默认**严格校验**，不做全局关闭。用户在配对页可对**单个服务器**选择“信任此证书”，做法是记录证书指纹（TOFU）并在该服务器的请求上放行；同时给 mpv 的 `loadfile` 传入该地址专用的 `tls-verify=no` 文件级选项，而不是改全局 `--tls-verify`。Jellyfin 10.12 起移除内置 TLS（官方推荐反代），错误页要能区分“证书不受信”“端口不通”“路径前缀错”三类。
- **多服务器隔离**：每台服务器独立 `serverId`、独立凭据、独立能力缓存、独立进度队列；适配器实例不共享可变状态；切换服务器不重登其他服务器。同一服务器多账号时按 `(serverId, userId)` 建键。

### 8.5 缓存与离线

**海报**：按档位取图，避免“下载 4K 原图当缩略图”。

| 档位 | 用途 | 请求宽 | 格式 |
|---|---|---|---|
| `thumb` | 列表/网格 | 160px | WebP 优先，JPEG 回退 |
| `poster` | 详情页 | 400px | 同上 |
| `backdrop` | 沉浸背景/详情头图 | 1280px | 同上 |

- 磁盘上限默认 **2GB**（可配 512MB–8GB），按服务器与档位分目录；LRU 淘汰，`cache/media/` 可一键清空。
- 内存位图上限 **64MB**，只保留可视区 + 预取 2 屏；滚动出屏即释放。
- 以服务器返回的 `ImageTags.Primary` / `tag` 作为版本号，tag 变化才重下，避免无效刷新。

**元数据**：`media.db` 存库列表、条目、演职人员与进度快照；失效策略按对象区分——库列表 15 分钟、条目 24 小时、`userState` 每次进入详情页实时拉取、进度上报成功后本地立即更新。支持 `ETag/If-None-Match` 的服务器走增量刷新，不支持则按 TTL 全量。

**离线/断网视图**：只渲染缓存内容，顶部横幅“离线模式，显示缓存”，隐藏依赖实时的控件（排序、搜索、刷新）。进度写入本地 `pending` 队列，网络恢复后按 §8.6 合并回传。断网**不得**阻塞启动，也不得打断正在播放的本地文件。

### 8.6 进度同步的冲突处理

| 情况 | 判定依据 | 行为 |
|---|---|---|
| 打开条目时，服务器位置与本地待回传位置不一致 | `pending.lastUpdatedAt` vs 服务器 `lastPlayedAt` / `viewOffset` | **先 flush 待回传，再读取服务器值**；flush 失败则取两者中更新的一方，绝不取较小值导致“倒退” |
| 播放中持续前进 | 本地 `time-pos` | 只上报，不读服务器；10 秒节流 + 事件立即上报 |
| 上报失败（401/403/超时/429） | 错误分类 | 401/403 → 暂停回传并标“需重新登录”；超时/429 → 指数退避（5s→30s→2min→10min，上限 24h），同一条目只保留最后一次，合并后重发 |
| 多设备同时播放同一条目 | 各设备独立 `PlaySessionId` | 服务器以最后写入为准；本地看到“另一设备正在 00:32:10 播放”这类提示**只做非阻断提示**，不暂停、不弹模态 |
| 已看判定 | 播放 ≥ 90% 或剩余 ≤ 3 分钟 | 自动 `markPlayed`；用户手动标记优先，同一账号内手动覆盖 3 次后停止自动标记 |
| 服务器不支持上报 | `Capability.supportsProgressReport=false` | 只写本地，UI 标注“该服务器不同步进度”，不产生失败重试 |
| 单位/时区/时基 | Ticks vs ms | 适配器内单点转换，规范模型只用毫秒；上报时统一取整到秒 |
| 幂等 | 重复 `reportStart` | 每次播放生成新 `PlaySessionId`；同一会话内重复上报不重复计 `PlayCount` |

原则：**服务器是跨设备共享的真值，本地是播放瞬间的真值**；两者冲突时以“时间上更新的一方”为准，且永远不做“位置倒退”的合并。媒体库条目的本地记忆键为 `(serverId, itemId)`，不得用播放 URL 或列表序号（§11.8）。

### 8.7 性能门槛（可判定）

| 指标 | 目标 | 测量方式 |
|---|---|---|
| 1000 条目库首屏 | 缓存命中 **≤ 300ms** 可交互；冷启动首次网络加载 **p50 ≤ 1.2s、p95 ≤ 2s** | 打点 + 截图，参考机 1080p |
| 海报墙滚动 | 1000 项快速滚动 **p95 UI 帧时间 ≤ 8ms**（60Hz 不掉帧），3 屏甩动丢帧 ≤ 1 | Qt frame stats + 录屏逐帧 |
| 首屏请求量 | 首屏只请求可视区 + 2 屏（≤ 60 张图）；单次列表 `pageSize ≤ 200`；只取必要 `Fields` | 网络日志计数 |
| 并发取图 | 每服务器 ≤ 6、全局 ≤ 12 并发；可视区优先，其次预取，最后是详情/背景图 | 抓包 + 线程池统计 |
| 内存 | 1000 项列表 RSS 增量 ≤ 120MB；解码位图 ≤ 64MB | RSS 采样 |
| 虚拟化约束 | 列表/网格必须用复用 delegate；只保留可视区 ± 2 屏的条目对象；图片在进入可视区前不发请求 | 代码审查 + 对象计数 |
| 断网恢复 | 恢复到可交互 ≤ 3s；离线横幅出现 ≤ 1s | 手动 + 脚本 |
| 进度上报开销 | 单次上报 p95 ≤ 80ms；1 小时播放 CPU 增量 ≤ 1% | 计时 + 采样 |

实现约束（写进代码评审清单）：取图**永远走异步队列**，禁止在 delegate 内同步 `QNetworkAccessManager`；禁止在滚动中触发 `forceLayout`；海报解码在**固定大小**的目标尺寸上做（避免滚动时重新分配）；`probe()` 与首批列表请求不得串行阻塞 UI。

### 8.8 成本增量

| 模块 | 一次性（三适配器共用） | 每家边际 |
|---|---|---|
| `MediaLibraryService`（会话、能力矩阵、进度调度、离线队列） | 8–10% | — |
| 规范化模型 + 契约测试夹具 | 4–5% | — |
| 海报墙/详情页共享组件（三主题复用，见 §7） | 10–12% | — |
| 海报缓存与虚拟化 | 5–6% | — |
| 配对向导 + 凭据/证书处理 | 4–5% | — |
| `EmbyFamilyAdapter` 首次实现 | 6–8% | +2–3%（每接一家兼容层：端口/前缀/账号类型 + 探针） |
| `PlexAdapter` | — | 6–8%（PIN、ratingKey、Part 直链、timeline、付费检测） |
| 真机验证与降级分支 | — | 2–4%/家 |

汇总：媒体库整体约为**全项目 +12–16%**，其中一次性约 **60%**、边际约 **40%**。若只做 Jellyfin + Emby（不做 Plex 与国产两家），可省约 **40%**；但“支持五家”的产品承诺与调研结论要求三套适配器一起交付。

---

## 9. 风险清单（问题 6）

| # | 风险 | 触发迹象 | 影响 | 概率 | 规避 / 缓解 | 关卡 |
|---|---|---|---|---|---|---|
| R1 | macOS OpenGL 被移除或性能不达标 | 新版系统 GL 上下文创建失败、UI 掉帧 | macOS 端整体不可用 | 中 | Presenter 收敛 GL；M0 压测；预留 AppKit/Metal B 方案；跟踪 mpv Metal 后端 | M0/M5 |
| R2 | macOS EDR 自建 layer 失败 | EDR 不激活、峰值亮度无提升、颜色发灰 | macOS HDR 缺失 | 中高 | M0 spike；失败则 `wid`+cocoa-cb 模式或只做 tone-map，并在 UI 明示 | M0 |
| R3 | macOS 公证/沙盒 | Gatekeeper 拦截、helper 无法启动、文件读取被拒 | 无法分发 / 功能缺失 | 中 | Developer ID + 公证流水线；不做 MAS 沙盒版；签名所有内嵌二进制；公证干跑 | M0/M5 |
| R4 | Wayland 合成器差异 | 黑屏、尺寸错、无 vsync、tearing | Linux 体验碎片化 | 高 | M0 覆盖 Mutter/KWin/wlroots；自建 surface 与 frame callback；保留 X11 路径 | M0/M5 |
| R5 | 硬件解码差异（厂商/驱动） | 花屏、绿屏、崩溃、seek 慢 | 播放失败率上升 | 高 | 厂商策略表 + 失败自动回退 + 本地诊断包（默认不上传，§11.11）；M3 四类 GPU 矩阵 | M3 |
| R6 | Windows DWM/覆盖窗不同步 | 拖动时 UI 与视频错位、闪烁、焦点丢失 | 体验硬伤 | 中高 | 两窗同帧更新；`HTTRANSPARENT` 命中；M2 专项测试；必要时退回 render API（无 HDR） | M2 |
| R7 | Windows HDR 管线不一致 | 灰屏、过曝、SDR 内容被当成 HDR | 画面错误 | 中 | 能力探测 + `--target-*` 显式设置；HDR 开关只对有能力的显示器出现；截图验证 | M4 |
| R8 | D3D11 render API 太新（0.42） | 崩溃、设备丢失、纹理共享失败 | 统一路径受阻 | 中 | 1.0 不用它做默认；仅 Windows `wid`；M7 再评估 | M0/M7 |
| R9 | 字幕渲染性能（复杂 ASS） | 4K 下 CPU 飙高、掉帧 | 播放不流畅 | 中 | libass 缓存与 `sub-ass-override` 策略；限制极端特效；性能预算测试 | M4 |
| R10 | mpv 版本/选项漂移 | 选项改名、行为变化 | 回归 | 高 | 锁定 0.42.x 自构建；`MpvCompat` 兼容表；启动自检；不用发行版包 | 全程 |
| R11 | 许可（GPL/LGPL/专利） | 分发被质疑、商店下架 | 法律与商业风险 | 中 | `-Dgpl=false` 构建；FFmpeg LGPL；Qt 动态链接 + 许可证；法务复核；HEVC/AV1 专利池评估 | M0/M5 |
| R12 | 崩溃隔离缺失（同进程） | 单文件导致整应用退出 | 口碑受损 | 中 | 看门狗 + 安全模式 + 自动回退；错误文件黑名单；面包屑恢复 | M2/M4 |
| R13 | 音频直通/独占平台差异 | 无声、声道错、爆音 | 影音体验受损 | 中 | 设备能力探测；失败回退 PCM；HDMI 声道白名单；mac 直通单独评估 | M3 |
| R14 | 网络流与 TLS/代理 | 加载失败、证书错误 | 功能不可用 | 中 | 统一错误映射；代理设置；超时与重试；明确“不支持 DRM” | M3 |
| R15 | 打包与自动更新 | 更新失败、签名失效、回滚困难 | 发布事故 | 中 | 分阶段灰度；签名校验；N→N+1 与回滚演练；离线安装包 | M5 |
| R16 | 性能预算失守（4K60 HDR） | 掉帧、风扇狂转、功耗高 | 达不到 1.0 性能门槛 | 中 | M0/M4 硬门槛；GPU 厂商矩阵；必要时限制 shader/降级缩放 | M0/M4 |
| R17 | 多显示器/DPI/热插拔 | 窗口错位、模糊、全屏跑到错误屏 | 常见投诉 | 高 | 物理像素布局；监听屏变更；全屏按 `screen` 绑定；三平台自动化用例 | M2/M5 |
| R18 | 插件/脚本安全 | 恶意脚本读文件、外联 | 安全事件 | 低–中 | 默认关闭 L1；L2 用 WASM 能力白名单；不暴露裸 handle | M7 |
| R19 | 三主题布局回归/状态丢失 | 切换后列表滚动/焦点/面板宽度丢失；B/C 布局错位 | 体验受损、维护成本失控 | 高 | 状态仓 + 区域契约 + 每主题截图基线；涉及组件的 PR 必须跑三主题冒烟 | M1/M2 |
| R20 | 切主题导致播放中断/黑帧 | 切换时出现 `loadfile`、render context 重建、帧空洞 | 严重体验事故 | 中 | `VideoHost` 置于布局树外，只重绑矩形；切换路径禁止调用播放器；自动化断言 §7.3 | M1/M2 |
| R21 | 极空间/飞牛兼容层端点不完整 | 认证通但列库/取图/直连/上报 4xx、字段缺失 | 国产两家“能登录不能用” | 高 | 配对强制 `probe()` 写能力矩阵；缺项隐藏控件并降级到 SMB/WebDAV 文件通道 | M6 |
| R22 | 国产两家 token 生命周期与 HTTPS 未公开 | 使用 24–72h 后突然 401；8021/8005 无 TLS | 长期会话中断、外网不可用 | 中高 | 自动重登 + 凭据本地持久化；外网只支持反代/端口转发并在配对页提示 | M6 |
| R23 | Plex 付费墙与共享用户下载权限 | 外网播放置灰、`Part.key` 返回 403 | 部分用户无法播放/无法续播 | 中高 | 配对期检测 Plex Pass / Remote Watch Pass / 下载权限；403 回退转码流 | M6 |
| R24 | 进度冲突导致位置倒退或多设备互踩 | 换设备续播回到更早位置、`PlayCount` 虚增 | 用户数据受损 | 中高 | 先 flush 待回传再读；只取更新的一方；`PlaySessionId` 幂等；上报队列合并 | M6 |
| R25 | 海报墙大数据量卡顿/内存失控 | 1000+ 条目滚动掉帧、RSS 飙升 | 核心体验崩坏 | 中高 | 复用 delegate + 可视区 ±2 屏 + 并发/位图上限 + 档位图（§8.7） | M6/M7 |
| R26 | 名称商标冲突 | 第 9 类检索尚未完成；发布后被异议或被迫改名 | 品牌资产与已发布标识作废 | 中高 | 1.0 前完成 CN/US/EU 专业检索；尽早注册 `palune.app`/`palune.dev` 与包名；标识在公测前冻结（§5.10） | M7 |

**Top 3 会翻车的点**：R4（Wayland 碎片化）、R6（Windows 覆盖窗同步）、R2（macOS HDR）。这三项都设为 M0/M2 的“不通过就不进入下一阶段”的硬门；R20（切换断播）作为 M1/M2 的额外红线，R24（进度倒退）作为媒体库阶段的红线。

---

## 10. 待拍板事项

1. macOS 最低系统版本：13 还是 14（影响 `CADisplayLink` 与 EDR 实现）。
2. Windows 是否接受“双窗口”形态（覆盖窗方案）；若不接受，则 1.0 放弃 HDR，统一 render API。
3. 是否购买 Qt 商业许可（换取静态链接与官方支持）；默认按 LGPL 动态链接推进。
4. 录制功能是否 1.0 就要（转码录制需要 ffmpeg 子进程与硬件编码器矩阵）。
5. 是否提供任何形式的使用统计/遥测（建议：**1.0 不提供**，只保留本地诊断与用户手动导出的诊断包，§11.11）。
6. 3D/VR 是否彻底砍掉（建议 1.x 不做，仅在关于页说明）。
7. 内置主题开放到什么程度的用户偏好（建议：只开放强调色、字号档、密度、面板宽度、紧凑断点这类令牌级覆盖；**不开放控件结构、不开放主题包格式**，§11.3）。
8. 媒体库是否 1.0 必须交付（建议：作为独立阶段 M6 交付；若延期，1.0 不得对外宣称“支持五家”）。
9. 是否要求用户提供服务器 API Key（建议：不要求，统一走用户登录；API Key 仅作为高级选项，且提示其等同管理员权限）。
10. 是否允许服务端转码（建议：允许，但只作末位回退，且在 UI 明示画质/ HDR / seek 精度下降）。
11. 是否为极空间/飞牛做 TMDB/TVDB 元数据兜底（建议 P2，与文件通道一起做，避免把识别率承诺写进 1.0）。

---

## 11. 评审结论与采纳条款

> 本节为**正式约束**，不是建议。每条均已回填到对应章节；与正文其他段落冲突时，以本节为准。偏离这些条款需要 ADR 与签字，不允许在实现阶段“先做了再说”。

### 11.1 范围收敛：不以“大而全功能清单”为验收基线

- **1.0 的 P0 只有十项**：播放、字幕、音轨、硬解、变速、截图、快捷键、记忆位置、下一集、全屏。验收矩阵按这十项组织，不按功能条数组织。
- 十项之外的能力（章节、书签、A-B 循环、滤镜链、自定义着色器、录制、缩略图预览、置顶/迷你窗、媒体服务器、自动更新等）一律降为 **P1/P2**，不得占用 P0 的验收与排期。
- **明确排除在 1.0 之外**：
  - 3D / VR（含 SBS/OU 转红蓝、头显）：mpv 原生 stereo 已移除，只剩 lavfi 近似，投入高、受众窄。
  - 位图皮肤 / 第三方皮肤 / 私有二进制皮肤格式：见 §11.3，跨平台无对应物。
  - 软解滤镜矩阵（多套去隔行/降噪/超分预设组合）：组合爆炸，回归成本高于收益。
  - BD-J 菜单、DRM 流、电视卡/DVB、在线字幕搜索与翻译、内置刮削建库。
- 回填：§4 功能表按此重新定级；§4.8 给出十项的对应能力与排除清单。

### 11.2 记忆与手感优先（P0 质量项）

以下五项与十项功能同等重要，**没有达标即视为 P0 未完成**：

| 质量项 | 指标（1.0 门槛） | 测量方式 |
|---|---|---|
| 记忆位置 | 正常关闭与强杀各 100 次，恢复到 ±1s 的成功率 **100%**；跨版本升级不丢 | 自动化脚本 + 强杀演练 |
| 记忆音量 / 字幕轨 / 倍速 | 重开后复原率 **100%**；单文件覆盖值优先于全局默认 | 状态快照对比 |
| 记忆窗口几何 | 位置/大小/最大化/全屏状态复原率 100%，且落在可用屏幕内 | 多显示器快照 |
| 拖动跟手 | 拖动进度条到画面更新 **p95 ≤ 50ms**；松手到画面稳定 **p95 ≤ 250ms** | 高速摄像机/帧时间戳 |
| 精确 seek | 目标帧命中率 **100%**（±0 帧）；1080p p95 ≤ 200ms、4K p95 ≤ 350ms | 帧号比对脚本 |

回填：§4.4 的 seek 行、§5.5 的播放状态与窗口状态、MILESTONES M3 验收。

### 11.3 不做皮肤系统

- 界面**只支持 A/B/C 三套内置主题**（§6/§7）。**不支持第三方皮肤、不支持位图皮肤、不支持 QSS/CSS 覆盖、不开放主题包格式**。
- 理由：位图皮肤依赖固定的窗口装饰与 DPI，Windows/macOS/Linux 没有对应物；三平台各自的窗口管理、缩放与无障碍要求会让皮肤在不同平台上失真，维护成本无上限。
- 允许的定制只有“内置主题内的用户偏好”（如强调色、字号档、面板宽度、紧凑断点），这些走设计令牌覆盖，**不改变控件结构**。
- 回填：§4.7 删除“用户自制主题包”条目；§10 拍板项相应移除；MILESTONES M7 的 P2 清单同步删除。

### 11.4 字幕双轨：ASS 走 libass，SRT 自行排版

- **边界**：
  - ASS/SSA（含特效、定位、卡拉 OK、多图层）→ **完全交给 libass**，应用不解析、不重排，只传样式覆盖选项。
  - SRT（纯文本 + 简单时序）→ **应用侧自行排版渲染**：解析、断行、双向文本、描边/阴影、安全区、字号缩放都由我们控制，以 mpv 的 `time-pos` 驱动。
  - 混排（双字幕）时层级固定：ASS 在下、SRT 在上；两者不得互相覆盖样式。
- **共用部分**：字体发现与加载（fontconfig / CoreText / DirectWrite 统一封装）、样式令牌（字号档、颜色、描边、安全区比例）、渲染时序（统一按 `video-params` 的 OSD 分辨率与像素比换算，提前一帧调度）、字幕延迟与轨切换逻辑。
- **为什么不全走 libass**：libass 会把 SRT 转成默认 ASS 样式，字号与安全区无法跟随设计令牌与窗口尺寸；render API 下字幕被烧进视频帧，改字号/位置就等于重编码一帧，主题切换后无法即时生效；libass 的 CJK 字体回退在各平台不一致，会直接破坏排版质量。
- **代价（必须接受）**：SRT 自绘需要自己做换行、双向文本、坐标缩放与截图合成；`window` 模式截图必须把自绘字幕一并合成，纯视频截图则不得含字幕。这条要在 M3 的截图验收里体现。
- 回填：§4.3 字幕表与新增 §4.3.1；MILESTONES M3 的字幕与截图条目。

### 11.5 HDR 立场：SDR 是基线，HDR 是“可检测、可直通、不可直通时明确降级”

- **SDR 是 1.0 的质量基线**：Rec.709 / sRGB 输出，tone mapping 后与参考帧 ΔE2000 ≤ 3。任何平台、任何 GPU，SDR 都必须正确。
- HDR 只有三种状态，且**必须在 UI 可见**（设置页与播放信息面板同时显示）：
  1. `HDR 直通`：原生 HDR10/HLG 输出，交换链/图层色彩空间已设置。
  2. `HDR 已检测，映射到 SDR`：源是 HDR，但链路不支持，走 libplacebo tone mapping，并明确标注。
  3. `SDR`：源与链路都是 SDR。
- **禁止**用错误的 tone mapping、假 PQ 标记或“设置里打开 HDR 开关”冒充支持。状态由**实测能力探测**决定，不由用户开关决定；探测失败一律落到第 2 或第 3 态。
- 回填：§2.5 管线表后的结论段；§4.1 HDR 行；MILESTONES M4 的 HDR 矩阵与状态显示验收。

### 11.6 Windows 双窗实测项（写进 M0 必测与判定标准）

Windows 的“视频窗 + 覆盖窗”不是设计假设，必须在 M0 用数据判定：

| 实测项 | 方法 | 判定标准 |
|---|---|---|
| 全屏切换 | 窗口态↔全屏连续切换 20 次，录屏逐帧 | 两窗偏移 ≤ 1 帧；无 > 100ms 黑帧；无闪烁；切换后控件命中率 100% |
| 多显示器不同 DPI 拖动 | 100%↔150%↔200% 显示器间拖动 10 次，含跨屏中途松手 | 偏移 ≤ 1 帧；无错位/模糊；`WM_DPICHANGED` 后交换链按物理像素重建；点击命中 100% |
| Alt-Tab / 任务栏 | 逐项检查 | 只出现一个应用窗口；恢复后两窗 z-order 正确 |
| Snap / 最小化恢复 | Windows  Snap 布局 4 种 + 最小化/恢复 10 次 | 视频与 UI 不错位；无黑帧 |

任一项 FAIL → 按 §2.4 的备用路径改写 ADR-001，不允许带病进入 M1。

### 11.7 libmpv 动态链接是硬约束

- libmpv **必须动态链接**：`-Dgpl=false`、`BUILD_SHARED_LIBS=ON`。**禁止静态链接**（`BUILD_SHARED_LIBS=OFF`）与 `-Dgpl=true` 构建。
- 理由：LGPLv2+ 要求允许用户替换库；静态链接会触发“提供目标文件/源码”的义务，闭源分发不可接受。Qt 同理，必须动态链接并随包提供许可证与源码获取方式。
- macOS 额外工序：每个内嵌 `.dylib`/`.framework` 单独签名，`install_name` 统一重写为 `@rpath`，签名顺序必须在主程序之前，公证与 stapling 在全部签名完成后执行。这一套从 M1 的第一份内测包就要跑通，不能等 M5。
- Windows/Linux：DLL/SO 与主程序同目录或受控 `rpath`；禁止 `LD_PRELOAD` 式替换破坏签名链。
- 回填：§3.4 许可条目、§5.8 发布流程、MILESTONES M1 的构建验收。

### 11.8 进度记忆键规则

- 本地文件：`contentKey = sha256(规范化绝对路径)`（Windows 统一小写盘符、正斜杠、去尾随分隔符），取前 128 位作为键。**禁止**使用播放列表序号、数组下标、显示标题或文件名（无扩展名）作为键。
- 文件被移动/重命名时以“同大小 + 同 mtime + 同前 64KB 哈希”做一次弱匹配迁移，命中才迁移，避免误合并。
- 网络源单列规则：
  - 直链（HTTP/HLS 等）：`sha256(规范化 URL)`，**剔除**签名参数与临时 token（`token`、`sig`、`expires`、`X-Plex-Token` 等），避免每次签名变化产生新键。
  - 媒体库条目：键为 `(serverId, itemId)`，**不使用播放 URL**——转码与直连的 URL 不同，但必须是同一条进度。
- 键不可用时（如无法规范化）→ 不写记忆并记诊断日志，不得退化为序号。
- 回填：§5.5 持久化章节、§8.6 进度同步。

### 11.9 快捷键分平台

- 绑定表**按平台分列**（Windows / macOS / Linux），不允许用“一套默认键位 + 运行时 if”糊过去；`Cmd` 与 `Ctrl`、`Option` 与 `Alt` 的语义差异必须体现在表里。
- 启动时必须做**冲突检测**：同一作用域内同一手势绑定两个以上动作 → 拒绝启动默认绑定，并输出具体冲突项（动作 ID、键位、平台、作用域）。
- 冲突信息必须可见：设置页“快捷键”页顶部列出冲突，可一键定位与解绑；日志同步记录。
- 媒体键与全局热键单独一个作用域，允许与普通快捷键重复（系统级优先），但要在冲突面板里标注“系统级”。
- 回填：§4.7 快捷键行、MILESTONES M2 第 3 条。

### 11.10 窗口状态

- 持久化：位置、大小、最大化/全屏状态、置顶开关、全屏时是否隐藏鼠标（延迟与阈值可配）。
- 显示器拓扑变化（拔插、分辨率/DPI 变化、主屏切换）后，恢复的窗口必须**回落到当前可用屏幕内**（完整可见，标题栏不被遮挡），并按该屏 DPI 重新计算几何。
- 若原显示器消失，窗口移动到主屏并居中，保持宽高比；不得出现窗口在屏幕外“不可找回”。
- 回填：§5.5 配置表（`[ui.window]`）、§6.4 平台差异、MILESTONES M2 第 8 条窗口行为清单。

### 11.11 崩溃 dump 本地留存、不上传

- 崩溃转储（minidump）、面包屑、日志**只存本地**，默认**不上传**、不建后台遥测通道。
- 本地保留最近 **5 份**转储（滚动覆盖），超过 30 天自动清理；路径在诊断页可见。
- 提供**手动发送入口**：用户主动勾选并导出诊断包（默认脱敏：媒体路径、标题、服务器地址、token 全部打码），由用户自行发送给支持渠道。
- 隐私政策必须写明“默认不上传任何崩溃或使用数据”；任何未来的遥测都必须 opt-in 且单独开关。
- 回填：§5.8 崩溃恢复、§9 风险 R5/R12 的遥测表述、MILESTONES M5 隐私项。

### 11.12 更新签名从第一阶段起建

- 签名与更新通道在 **M1 建立**，不是 M5 补：Windows EV/OV 证书与安装器签名、macOS Developer ID + Hardened Runtime、Linux 包签名与仓库元数据签名。命名与标识按 §5.10 固定（`app.palune.player`）；更新源设计标识为 `updates.palune.app`，**当前实际走源码仓 GitHub Release**（§5.10 已注明现状），域名落地前不得把两者混写。
- 更新包必须带签名校验，客户端**拒绝安装未签名或签名不匹配的更新**；更新通道分 stable/beta 两个 feed，公钥内置在客户端（禁止运行时下载公钥）。
- 从 M1 起，每一份内测包都必须可验签；未签名构建不得进入内测分发。
- 回填：MILESTONES M1 完成标志新增一条；§5.8 发布流程；§9 风险 R15。

### 11.13 性能基线

| 项 | 1.0 门槛 | 说明 |
|---|---|---|
| 4K60 HDR 硬解 | 掉帧 ≤ 0.01%，音频欠载 0 | Windows 参考机；HDR 直通或明确映射 |
| UI 帧率 | 播放中稳定 **60fps**（UI 帧时间 p95 ≤ 16.7ms），无掉帧 | 与主题无关；B 的常驻面板另测空闲 GPU ≤ 5% |
| 冷启动到出画 | **≤ 1.5s**（本地 1080p，参考机），内部目标 ≤ 800ms | 打点从进程启动到首帧呈现 |
| 8K | **明确不承诺**。只做能力探测与提示，不列入验收 | 写进支持矩阵，不写进保证 |

- 回填：§1.3 质量基线表；MILESTONES M4 第 1 条与 M0 的启动判定。

---
