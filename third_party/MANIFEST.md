# 第三方二进制清单

本目录下的 DLL 不入库（见根 `.gitignore`），只保留 mpv 头文件与这份清单。
任何人凭下表即可复现出与发布包**逐字节一致**的运行时依赖：

```powershell
# 下载并按表中 SHA256 校验，写入 third_party/libmpv 与 third_party/libsodium
pwsh tools/release/fetch_win_runtime.ps1
# 只校验、不落盘
pwsh tools/release/fetch_win_runtime.ps1 -VerifyOnly
```

## 运行时依赖（随安装包分发）

| 组件 | 上游仓库 | tag | 资产 | 资产 SHA256 | 归档大小 | 取出规则 | 文件 | 文件大小 | 文件 SHA256 | 文件内版本 |
|---|---|---|---|---|---|---|---|---|---|---|
| libmpv-2.dll | `shinchiro/mpv-winbuild-cmake` | `20261106` | `mpv-dev-x86_64-20261106-git-9028187538.7z` | `b5a3cc91b5dabf88ad5bb21d000834da4fd0bbda30f4584d39c082127bd62414` | 31,801,743 B | 递归取归档中唯一的 `libmpv-2.dll` | `third_party/libmpv/libmpv-2.dll` | 121,944,064 B | `ccfb18e0b96a58cd36aed0be74284f29d37532ee5a4403a97c0700084239bb97` | `v0.42.0-3-g902818753` |
| libsodium.dll | `jedisct1/libsodium` | `1.0.22-RELEASE` | `libsodium-1.0.22-msvc.zip` | `3e03a726fac4bc09cb61d8f29d658ef7a5eca0811de59082130414f7ca2e4279` | 17,690,194 B | 归档内含 Win32/ARM64/x64、Debug/Release、v142/v143 多份；**只取路径同时匹配 `\x64\` + `\Release\` + `\dynamic\` 的**，多版本时按完整路径降序取第一条（即 v143），绝不按遍历顺序取第一份 | `third_party/libsodium/libsodium.dll` | 462,848 B | `f656aeb789bfc3a2ac587fae1d7cfe278bbe8ce73f28da73b4d08282ea8f9fe3` | `1.0.22.0` |
| opengl32sw.dll | Qt 官方二进制包（Qt 在线安装器 `6.8.3/msvc2022_64/bin`） | `6.8.3` | 无独立归档，直接从已装 Qt 取 | — | — | `C:\Qt\6.8.3\msvc2022_64\bin\opengl32sw.dll` | `third_party/opengl-sw/opengl32sw.dll` | 20,639,888 B | `b04de4541863bc7d8879040a78889c4849c1b1da2784c4630f734c146c2998ce` | 无版本资源 |

`third_party/libmpv/include/` 下的头文件来自同一个 mpv-dev 归档（`include/mpv/`），
随仓入库以便 CI 直接编译；升级 libmpv 时头文件需与 DLL 同批更新。

历史说明：2026-11-08 之前本地包里的 `libsodium.dll` 是 1.0.20（349,184 B，
sha256 `f1b56eb5…`），来源未固定、且不在 1.0.22 上游归档中。已按上表刷新为
1.0.22，与 CI 取到同一个文件。

`opengl32sw.dll` 取自 Qt 6.8.3 安装包，而当前构建与出包都用 6.9.3——这两个版本
本机没有 6.9.3 的同名文件可选。它不是 Qt 的 C++ 库，而是导出 OpenGL 入口的
软件光栅器（Mesa llvmpipe），由 Qt 的平台插件在初始化时按需加载，不参与 Qt
的 ABI；2026-12-29 在 Qt 6.9.3 构建上用 `tools/qa/probe_software_gl.ps1` 实测
两种启动方式（强制 `QT_OPENGL=software` 与不设变量自动兜底）都能正常出画面。
本机将来装上带该文件的 6.9.3 包时，安装阶段会优先取 Qt `bin` 里的那一份。

## 未入库、随构建环境提供的依赖

这些不放在 `third_party/`，由构建机或 CI action 提供，**不属于可复现范围**；
下表记录当前实际来源，出现“同版本对不上”时先查这里。

| 组件 | 来源 | 本机实际 | CI 实际 | 一致性 |
|---|---|---|---|---|
| Qt 运行库 | 本机：Qt 在线安装器 `6.8.3/msvc2022_64`；CI：`jurplel/install-qt-action` 安装 `6.9.3` | `Qt6Core.dll` 6.8.3.0（sha256 `0cc62e84…`），由 `windeployqt` 部署 | 6.9.3（`win64_msvc2022_64`） | **不一致（小版本不同）**。CI 用 6.9.3 是因为 macOS 26 SDK 移除了 AGL.framework，Qt 6.8.3 在 macOS 上链接必失败；CMake 只要求 >= 6.8。本地包与 CI 包的 Qt DLL 因此不同，功能等价但不逐字节一致 |
| MSVC 运行库（vcruntime140 / msvcp140 等） | 构建机 VC Redist 目录（`VCINSTALLDIR/Redist/MSVC/*/x64/Microsoft.VC*.CRT`） | 14.51.36247.0（VS 18 Community）；`vcruntime140.dll` sha256 `d1f4225d…` | runner 自带 VS 的 Redist，版本随镜像滚动 | **不保证一致**，也不钉版本；ABI 兼容，属于“机器相关”输入 |
| NSIS / CPack | CMake 自带 CPack + 本机 NSIS | 只影响安装器封装字节，不影响运行文件 | runner 自带 | 不比较 |

`windeployqt` 只会从 Qt 安装目录额外带入 `D3Dcompiler_47.dll`（4,669,440 B，本机
Qt 6.9.3 部署读数），同属上表 Qt 行。

**`opengl32sw.dll`（20,639,888 B，Mesa llvmpipe 软件 OpenGL 兜底）不走 windeployqt**：
windeployqt 只在这个 exe 直接导入 `opengl32.dll` 时才部署它，Palune 走 Qt 自己的 GL
入口，于是被漏掉；本机 Qt 6.9.3 的 `bin` 里也没有这个文件。缺它的包装到没有硬件
OpenGL 的机器（远程桌面、虚拟显示适配器、太老的显卡）上只会弹
「Failed to initialize graphics backend for OpenGL」然后退出——4.9.0-beta8 及更早
的本机包就是这样。现在由 `CMakeLists.txt` 的安装阶段显式落位到 `bin`，来源列在
运行时依赖表里，`package_windows.ps1` 的白名单与 `tools/qa/probe_software_gl.ps1`
两道闸都盯着它。

安装树其余 DLL 均已归入表中某一行（本项目不额外分发 ffmpeg 等二进制）。

### Qt 版本分叉：已验证 / 未验证范围

本机出包用 6.8.3、CI 用 6.9.3，两套运行时**当前不统一**。在收敛之前，按下表
界定证据边界，避免把“CI 绿”误读成“发布包已被完整验证”：

| 验证项 | 本机 6.8.3 包 | CI 6.9.3 |
|---|---|---|
| 编译 + 全部单元测试（8 个 target） | 已验证 | 已验证 |
| headless 冒烟（20 个样本，`wid+d3d11+gpu-next`） | 已验证（20/20） | 已验证（20/20） |
| 分层 / 品牌 / 硬编码 / i18n / 版本静态检查 | 与 Qt 版本无关，均已通过 | 均已通过 |
| 安装器安装/卸载、GUI 交互、DPI/多屏、拖拽 | 已验证（人工，见 `docs/STATE.md`） | **未验证**（CI 只跑 headless，不装 GUI） |
| macOS 26 链接 | 不适用 | 已验证（6.9.3 用于规避 AGL.framework 被移除） |

结论：

- **发布给用户的 Windows 包 = 本机 6.8.3**，其编译、单测、冒烟、GUI/安装器行为都有证据；
- **CI 验证对象 = 6.9.3**，覆盖编译、单测、headless 冒烟，但**没有** GUI 与安装器证据；
- 两者“都绿”不等于同一套运行时被验证，升级/回滚 Qt 时要按上表重新确认覆盖面。

收敛方案（待办）：本机安装 Qt 6.9.3（`win64_msvc2022_64`）后用同一
`package_windows.ps1` 重新出包，使发布二进制与 CI 验证对象一致；收敛后本表
简化为单列。

## 复核方式

构建后可直接比对（安装树里的值应与上表一致）：

```powershell
Get-FileHash build/Release/libmpv-2.dll, build/Release/libsodium.dll -Algorithm SHA256
```

CI 每次 Windows 构建会把 `Palune.exe` / `libmpv-2.dll` / `libsodium.dll` 的
大小与 SHA256 写入 `build-fingerprint.txt` 并上传为 `windows-build-fingerprint`
工件，可直接与本机结果对照。
