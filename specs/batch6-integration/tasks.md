# Batch 6：桌面集成（默认播放器入口 / 格式勾选 / 文件图标 / 前台复测）

## T1 设为默认播放器入口（获批实现，不伪造 UserChoice）

- [x] 写全自家 ProgID `Palune.<ext>`、`RegisteredApplications\Palune` 与 `Software\Palune\Capabilities`。
- [x] 只写「打开方式」级别：`OpenWithProgids` / `Applications` / `Capabilities`；**不写 `.ext` 默认值、不碰 UserChoice**。
- [x] 设置页「系统集成」提供「设为默认播放器…」按钮：点按后 `ShellExecuteW("ms-settings:defaultapps?registeredAppUser=Palune")` 打开系统默认应用页并定位，由用户确认；打开失败退回 `ms-settings:defaultapps` 并 toast。
- [x] 卸载清理：逐个删除各格式 ProgID、`Applications\Palune.exe`、`RegisteredApplications\Palune`、`Software\Palune` 子树与 Capabilities 键值，不留孤儿 ProgID。
- [x] 回归：`tst_file_associations`（写入、保留既有默认、选择性格式、DefaultIcon 多尺寸、卸载清零）。

## T2 关联格式用户自选（视频/音频分开，仍只是「打开方式」）

- [x] 设置页按「关联格式（视频）」「关联格式（音频）」两组列出，逐项显示「当前默认：<handler>」或「未设置」。
- [x] 只对勾选格式写关联；取消勾选撤销已写键（`removeSuffix`），不动任何默认程序。
- [x] 空列表 = 全部撤销；卸载全清。
- [x] `Preferences` 新增 `integration.formats`（默认全部支持格式）。

## T3 文件图标家族（纸张形态 + 上一版识别度，合并方案）

- [x] 演进：首版「深色圆角方块 + 三条斜置竖条 + 扩展名」被反馈像应用图标；纸张版（折角 + 底部色条 + 分类标识）被反馈丢了识别度。本轮按用户要求合并且不重做。
- [x] 交付方案：竖版纸张轮廓 + 右上折角（文件本体形态）+ 三条斜置圆角竖条 + 同位置大号扩展名（上一版构图与字号层级）；视频暖色（红→橙→琥珀）/音频冷色（青→蓝紫）保留。
- [x] 字号不收小：`legacy`（上一版复刻）与 `merged` 共用 `_fit_font`、同一文本盒（宽 0.80S、y 0.58–0.92S）与同一组竖条参数；16px 实测字号 4.9–6.1px、文本盒 12×4~6px、笔画游程中位 1px，两版一致。
- [x] 逐尺寸原生绘制（16/24/32/48/64/128/256，各自超采样系数），自写多尺寸 ICO 每档存独立 PNG，不是用单张大图缩放。
- [x] 证据：`qa/evidence/icons-preview.png`（18 格式 128px 总览）、`qa/evidence/file-icons-sizes.png`（合并版 16/24/32/48/256 整数放大）、`qa/evidence/icons-compare-3way.png`（上一版/纸张版/合并版同尺寸并排）、`qa/evidence/icon-stroke-metrics.txt`（16px 笔画实测）。
- [x] 说明：上一版脚本与旧预览在重做时已被覆盖且未入 git，对照图里的「上一版」是按原描述与同一套字号算法复刻。
- [x] Windows：ProgID `DefaultIcon` 指向 `<exe目录>/icons/<ext>.ico`（缺失退回 exe）。构建期拷 `assets/icons/formats → <exe>/icons`，安装期 `install(DIRECTORY assets/icons/formats/ DESTINATION <runtimedir>/icons)`。
- [x] 卸载清理：ProgID 随 `unregisterFileAssociations` 删除，图标目录随安装目录移除。
- [x] 回归：`defaultIconPointsToMultiSizeIco()` 断言 DefaultIcon 指向真实 ico 且 ICO 头 ≥7 档尺寸。

### 图标缓存刷新方式（改 DefaultIcon 后系统可能仍显示旧图标）

1. 轻量：`ie4uinit.exe -show`（Win10/11 重建图标缓存）。
2. 或删除 `%LocalAppData%\IconCache.db` 与 `%LocalAppData%\Microsoft\Windows\Explorer\iconcache_*.db` 后重启 `explorer.exe`。
3. 变更扩展名默认程序后，必要时注销/重启资源管理器。

### macOS / Linux（说明，不在本机验证）

- macOS：`.app` 的 `Info.plist` 用 `CFBundleDocumentTypes` 声明可打开类型、`UTImportedTypeDeclarations` 声明自定义 UTI，图标走 `CFBundleTypeIconFile`/`.icns`。默认程序按系统策略由 `LSSetDefaultRoleHandlerForContentType`（或用户用 `duti -s <bundleid> <uti> all`）设置，不静默抢占。
- Linux：安装 `.desktop` 的 `MimeType=` 声明可处理类型，图标放 `hicolor/<size>/apps` 主题目录；默认程序用 `xdg-mime default <desktop> <mime>`，同样不静默覆盖用户选择。

## T4 前台窗口复测（真实前台窗口，逐项结论）

- [x] 被其它窗口完全覆盖后切回：**PASS**。浏览器窗口完整覆盖 Palune 矩形（`fg-05-covered-by-browser.png` 全为 Edge 空白页），切回后为 Palune 彩条（`fg-06-browser-back.png`），无下层内容/残影。
- [x] Alt+Tab 来回：**PASS**。切回后 `fg-04-alttab-back.png` 正常出画，无残影。
- [x] 浏览器（Chromium 合成窗）遮挡：**PASS**（`fg-05` / `fg-06`）。
- [ ] 视频会议软件遮挡：**未验证**（本机无视频会议客户端）。
- [x] 四角与暗色边框：**PASS**（视觉，`fg-07-corner.png` 右下角可见圆角与暗色边框）。
- [ ] 运行中 DPI 切换 125%/150%/200%：**未验证**（需系统显示设置交互，脚本不伪造）。本机单屏为 200% DPI，已在该 DPI 下验证画面与几何正确（`devicePixelRatio=2`）。
- [x] 双窗分层是否被系统每几秒打乱：**PASS**。20 次采样（每 500ms，共 10s）`GW_HWNDNEXT` 始终为视频窗，`ZORDER_STABLE_10S=True`。
- [x] 测完关窗：进程在 force-kill 后复核 `Get-Process Palune` 计数为 0，无残留。

> 说明：本机存在一个常驻置顶的终端窗口，普通 `SetForegroundWindow` 会被其压住，故截图采用「双窗同时置顶」隔离后按窗口矩形裁切；不影响渲染/重绘结论，但已如实标注方法。

## T5 播放黑边（letterbox）调查

- [x] 源：1920×1080，aspect 1.777778，PAR 1.0（DAR 16:9）。
- [x] 窗口客户区：逻辑 1180×700（比值 1.686），物理 2360×1400，`devicePixelRatio=2`（200% DPI）。
- [x] mpv：`osd-dimensions` 2360×1400；`keepaspect=yes`、`keepaspect-window=yes`、`panscan=0`、`window-scale=1`、`video-aspect-override=-2`（自动）、`scale=lanczos`。
- [x] 实测黑边（截屏逐行扫描，中间 80% 宽度）：上 36px、下 37px（物理），视频行 1327。
- [x] 理论 letterbox：`(1400 − 2360/1.7778)/2 = 36.25`，视频高 1327.5。实测与理论差 ≤1px。
- [x] 结论：**正常 letterbox**，不是比例算错。根因是默认窗口 1180×700（1.686）与 16:9（1.778）不匹配。
- [x] 方案（已由 Batch 7 T7 落地）：设置项 `ui.fitWindowToVideo` 打开文件后按视频 DAR 调窗口高、「裁掉黑边/zoom」复用 `cycleAspect` 的 `fill`（`panscan=1.0`）。见下方 T7。
- [ ] 多屏 / 125%/150% DPI：未逐一实测（本机单屏 200%）。几何以逻辑像素计算、原生提交时按窗口 DPR 换算（`applyGeometry` 已 `qRound(rect*dpr)`），因此换 DPI 不改变比例结论。

## Batch 7（本轮追加：贴合视频比例 / 首帧闪烁 / 清理）

### T7 贴合视频比例（已实现）
- [x] 设置项 `ui.fitWindowToVideo`（默认开），设置页「通用」可关；`Preferences` 提供读写。
- [x] 纯函数 `src/window/WindowFit.h::fitWindowHeight`：宽度不变、按 `video-params/dw,dh` 算高度、夹到可用区域；单测 `tst_preferences::fitWindowHeightCases` 覆盖 4:3/16:9/21:9/1:1、越界夹取、连续打开不累加。
- [x] 打开文件后延迟重试读取 video-params（新文件参数未就绪时继续重试），非最大化/非全屏才生效。
- [x] 实测（200% DPI，物理 2940×1750 可用）：4:3 → 逻辑 1180×788（被可用高度夹取）；随后同实例经单实例转发打开 21:9 → 逻辑 1180×506，宽度始终 1180 不变、窗口在屏内、无越调越大；`fit-219.png` 画面 21:9 铺满无黑边。
- [x] 多屏：本机单屏，未验证多屏切换；几何按逻辑像素+窗口 DPR 换算，跨屏 DPI 由 `devicePixelRatio` 决定。

### T8 首帧前瞬态闪烁（已修复）
- [x] 启动时先按目标逻辑几何 `setGeometry` 两窗再 `show()`，消除 QQuickView 默认 320×320 小窗闪现。
- [x] `m_video->show()` 后 `processEvents` 让不透明黑底视频窗先绘制，覆盖窗随后显示时透明区下方已是黑底。
- [x] QML 顶层不透明底色覆盖层：视频首帧就绪（fileLoaded 后短延迟 / 1.5s 超时）或 350ms 无文件后淡出；截图 `backdrop` 模式不启用。
- [x] 对照截图：改前 `fg-00-firstframe-transparent.png`（透出下层 Trae）；改后 `fg-08-startup-first-frame-black.png`（纯黑视频底）、`fg-09-startup-cover-opaque.png`（不透明主题底色）、`fg-10-startup-playing.png`（首帧后彩条）。连拍 40 帧无任何桌面/其它窗口透出。

### T9 清理（已永久删除，不经回收站）
- [x] 更早轮次中间产物：`qa/runtime` 下探针脚本与 10MB 级截图/视频（`real-A-*.png`、`screentest.png`、`theme-1080p-30s.mp4`、`resid-*.png`、`probe-*.png`、`pw-*.png` 等）共 93 项 ≈ 76.3 MB。
- [x] 本轮临时：`_scratch/{fit_probe.ps1,flash_probe.ps1}`、`build_*2*.log`、`ctest_*2*.log` 共 9 个 33,330 B；`%TEMP%` 下 `palune-fit` / `palune-fitcfg` / `palune-flash` 共 3 目录 ≈ 36.1 MB。
- [x] `qa/evidence/**`、`assets/icons/**`、`qa/runtime/samples/**`、`build/Release/icons/**` 保留。

## T6 回归与清理

- [x] 重编：`BUILD_EXIT=0`。`ctest`：15/15 通过（含 `file_associations`、`qml_check`），`CTEST_EXIT=0`。
- [x] 8 项门禁全部退出码 0：`check_layers` / `check_hardcoded_text` / `check_i18n` / `check_design_tokens` / `check_brand_terms` / `check_version` / `check_qml`（qmllint 写入 `qa/runtime/qmllint.txt`）/ `check_exe_deps --root build\Release`。
- [x] 图标部署复核：`build\Release\icons` 下 18 个 `<ext>.ico`。
- [x] 本轮临时文件已永久删除（Remove-Item，不经回收站），共 79 项 ≈ 772.5 KB：
  - 仓库内：`_scratch/{fg_verify.ps1,pixel_probe.ps1,analyze_bars.py}`、`build_final.log`、`ctest_final.log`、`qa/runtime/{letterbox-report.json,build.log,build2.log,build3.log}`（共 9 项 56,382 B）。
  - `%TEMP%`：69 个 `palune-*` 配置/测试目录 + `lb-direct.json`（≈735 KB）。
  - 保留：`qa/evidence/**`（含 `letterbox/window.png`、`letterbox/report.json`、`icons-preview.png`）、`assets/icons/**`、`qa/runtime/samples/**`、发布产物 `build/Release/icons/**`。

## T10 `subtitle_autoselect` 偶发超时根因修复（RC3 前置）

- [x] 超时机制：QTest 未设置 per-test 超时；15s 来自用例自身的 `waitUntil([anySubtitleSelected], 15000)`，等待「轨表里出现 selected=true」。失败时用例耗时 15.3–15.9s，与 15s 上限吻合。
- [x] 基线复现：目标用例连跑 10 次，**6 次失败**（15.3–15.9s），4 次通过（1.3–2.0s）。改为分阶段有界等待后再跑 10 次，**5 次失败**，均停在「字幕轨存在但 5s 内未被自动选中」（总耗时 ≈5.5s）。
- [x] 日志证据（`PALUNE_TEST_LOG=1` 时写 `build/Release/tst_subtitle_autoselect.log`）：
  - 失败：`START_FILE` → 读到 `字幕状态=1:0` → 自动选择并 `set sid 1` → 下一次轮询仍 `1:0` → `FILE_LOADED` → 之后不再刷新，`selected` 永远停在 0。
  - 通过：`set sid 1` 后 24ms 的轮询读到 `1:1`，随后用例关闭字幕。
- [x] 根因（非负载、非并行）：`refreshTrackList()` 只在 `track-list/count` 变化时重读；`sid` 是异步生效，设置后的下一次轮询常早于 mpv 应用选中状态，缓存到 `selected=0`；轨道数不变 → 永久早退，界面/用例拿到陈旧轨表。是否踩中取决于 `set sid` 与下一次 5ms 轮询的先后，因此是偶发。
- [x] 修复：
  - 自动选择推迟到 `FILE_LOADED` 之后（`m_pendingFile` 在 `openFile`/`START_FILE` 置真，`FILE_LOADED`/`END_FILE`/`stop` 置假），避免加载期写入的 sid 被文件默认值覆盖；`FILE_LOADED` 时强制 `m_trackCount=-1` 重读。
  - 新增 `m_trackRefreshUntilMs`：`setAudioTrack`/`setSubtitleTrack` 成功后 300ms 内强制重读轨表（count 不变也读），确保拿到真实 selected。
  - `track-list` 读取失败时不再缓存 count；自动选择最多 3 次，失败/放弃都有日志。
  - 用例改为三段有界等待（加载 20s / 轨表 5s / 选中 5s / 关闭 3s），失败信息带阶段、累计耗时与轨道状态；日志仅在 `PALUNE_TEST_LOG` 设置时落盘。
- [x] 修复后稳定性：目标用例连跑 10 次 **10/10 通过**（1.28–2.38s）；全套 `ctest` 连跑 **10 轮 10/10 通过**，字幕用例 1.36–2.07s，失败 0。
- [x] 门禁：8 项全部退出码 0；`file_associations` 随全套通过。

