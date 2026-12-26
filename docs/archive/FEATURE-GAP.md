# 功能面缺口清单（FEATURE-GAP）

- 盘点对象：Palune 1.5.0（Qt 6.8.3 构建、CI 6.9.3，C++ 内核 + QML 界面，播放后端为动态加载的 libmpv）。
- 对照基线：VLC、mpv 本体及其前端、MPC 系列、SMPlayer 这类主流桌面视频播放器的通用能力面。
- 取证口径：**有入口不等于可用**。每条给实现路径（文件 / 类 / 函数 / mpv 属性写入），或"全仓无该属性写入、无该 UI 链路"的反证。
- 本文引用以"文件 + 符号"为准，不写易漂移的行号。
- 标注说明：
  - 状态四态：`已有且可用` / `有但残缺` / `没有` / `不该做`。
  - 优先级：P0 影响日常使用、P1 进阶但常见、P2 小众。
  - 成本：`已有且可用` 记为"—（已实现）"。

> **2026-12-20 对账**：本文最初基于 1.0.0-RC1 写成，之后 1.1.0–1.4.0 陆续补齐了 P0 全部 8 条与多数 P1，但那几轮只改了被点到的行，表整体没有回填。本次逐条对照当前代码重判，**P0 缺口清零**；凡仍标"没有 / 有但残缺"的条目都做了全仓 grep 反证，判定依据里写的是当前实现位置。
>
> **2026-12-20 第二轮回填（1.5.0 发布后）**：上一轮回填只动到 §10 的排期段，§7.6 与 §9.2 两行仍写着"缺什么"，而两条其实已在 1.5.0 落地——照旧表排期会把同一件事再做一遍，故逐行重判后把状态与判定依据一起改掉，汇总数字同步重算为 48 / 4 / 6 / 3。

---

> **2026-12-20 第三轮回填（1.6.0 收口）**：§2.4 循环播放、§2.7 跳片头/片尾、§7.2 迷你模式三行随 1.6.0 落地改判为"已有且可用"。本轮汇总按表内实际行重算（旧表 §7 少算一行，行数与合计曾差 1）：50 / 3 / 4 / 3。

---

## 0. 汇总

| 功能域 | 已有且可用 | 有但残缺 | 没有 | 不该做 | 其中 P0 缺口 |
|---|---:|---:|---:|---:|---:|
| 1 播放核心 | 11 | 0 | 0 | 0 | 0 |
| 2 播放控制 | 8 | 0 | 0 | 0 | 0 |
| 3 字幕 | 9 | 0 | 0 | 0 | 0 |
| 4 音频 | 6 | 0 | 0 | 0 | 0 |
| 5 画面 | 4 | 0 | 0 | 1 | 0 |
| 6 媒体库与片单 | 5 | 0 | 0 | 0 | 0 |
| 7 窗口与交互 | 9 | 0 | 0 | 0 | 0 |
| 8 快捷键与遥控 | 3 | 0 | 0 | 1 | 0 |
| 9 网络播放 | 3 | 0 | 0 | 1 | 0 |
| **合计** | **58** | **0** | **0** | **3** | **0** |

P0 缺口 0 条；P1/P2 里「有但残缺」与「没有」两类**全部清零**。唯一还挂在表外的是 §4.5 逐声道测试音（需要独立音源，不能抢当前播放的 mpv 实例，且它本身就是"要听"的功能——实机验收搁置期间做出来也无从确认，故明确排到实机验收解禁之后）。

> **2026-12-22 第七轮回填（2.0.0）**：§2.5 书签、§5.1 ICC 配置文件、§5.2 锐化三条随 2.0.0 落地改判为"已有且可用"，汇总重算为 **57 / 0 / 0 / 3**。
>
> **2026-12-22 第八轮回填（2.1.0）**：§7 新增一行「界面外观自定义」——字号、动效、控制条自动隐藏、播放队列列宽四组档位与已有的明暗/布局合成六项，全部落在设置页且只存档名；§7 由 8 变 9，汇总重算为 **58 / 0 / 0 / 3**。同轮明确不做的两项写在 §12：强调色自定义与圆角档（前者要让 `check_design_tokens` 的 D14 双值判据失效，后者会让 D8 的圆角阶梯读不到数值，都得先改判据，属另一件事）。

> **2026-12-22 第四轮回填（1.9.0）**：§1.3 HDR 播放随 1.9.0 的直通与峰值控制改判为"已有且可用"（`target-colorspace-hint` + `hdr-compute-peak` 已落地并有 mpv 读回证据），汇总重算为 51 / 2 / 4 / 3。
>
> **2026-12-22 第五轮回填（1.9.1）**：§3.7 ASS 特效支持度随 1.9.1 的颜色换算四档 + 实拍证据改判为"已有且可用"，§3.2 双字幕补齐 `secondary-sub-delay`；§3 由 8 / 1 变 9 / 0，汇总重算为 52 / 1 / 4 / 3。同轮实测发现 `sub-ass-vsfilter-blur-compat` 已被 mpv 0.42 移除，判定依据里同步写明，避免下一轮再当缺口做。
>
> **2026-12-22 第六轮回填（1.10.0）**：§1 裁切（`video-crop` 四边百分比）、§4 声道映射（14 项布局 + `audio-normalize-downmix`）随 1.10.0 改判为"已有且可用"；§5 拆得更细——色彩管理从"没有"改为"有但残缺"（目标色域/传输曲线 + 亮度对比度饱和度伽马已落地，ICC 配置文件未做），锐化/降噪同样记"有但残缺"（去色带三档已落地，锐化未做）。汇总按表内实算为 **54 / 2 / 1 / 3**。同轮实测确认本版 mpv 对 Atmos 高度布局（`5.1.2` / `5.1.4` / `7.1.2` / `7.1.4` / `9.1.6`）一律 `rc=-9`，故"补 Atmos"从缺口里划掉而不是留作待办。

---

## 1. 播放核心（解码 / 硬解 / HDR / 音轨 / 比例 / 旋转裁切 / 直通 / 变速）

| 条目 | 状态 | 判定依据（文件 / 行为） | 优先级 | 成本 |
|---|---|---|---|---|
| 视频解码与容器覆盖 | 已有且可用 | `src/mpv/MpvClient.cpp` 的 `applyOptions` 以 `vo=gpu-next` 初始化，`openFile` 走 mpv `loadfile`；既有证据 `docs/evidence/m1-smoke.json` 20 样本 20/20。 | P0 | —（已实现） |
| 硬件解码 | 已有且可用 | `applyOptions` 在 Windows 默认写 `hwdec=d3d11va`；`MpvClient::setHwdecMode` 按设置写 `hwdec`；技术信息读 `hwdec-current`。 | P0 | —（已实现） |
| HDR 播放（检测 + 色调映射 + 直通） | 已有且可用 | `MpvClient::setToneMapping` 写 `tone-mapping=bt.2390` / `target-peak`；1.9.0 补 `setHdrPassthrough`（`target-colorspace-hint`）与 `setHdrComputePeak`（`hdr-compute-peak`），设置 → 播放页四行（开关 + 峰值档）；偏好探针从 mpv 读回 `target-colorspace-hint=yes` / `hdr-compute-peak=yes`，证据 `docs/evidence/hdr-passthrough-2026-12-22/`。边界：显示器真进 HDR 属真人验收；仍无手动色域 / primaries 覆盖。 | P1 | —（已实现） |
| 音轨切换 | 已有且可用 | `MpvClient` 解析 `track-list` 生成音轨列表，`setAudioTrack` 写 `aid`；`A` 走 `ActionRegistry`。 | P0 | —（已实现） |
| 画面比例（16:9 / 4:3 / 原始 / 填充 / 自定义） | 已有且可用 | `MpvClient` 写 `video-aspect-override`，入口在 `qml/components/AspectPopup.qml`；`AppController` 的 P0 探针回读 `video-aspect-override` 落证据。 | P0 | —（已实现） |
| 旋转（90° 步进 / 水平镜像） | 已有且可用 | `MpvClient::rotateVideo` 写 `video-rotate`（四档归一），`toggleVideoMirror` 写 `vf=hflip`，`resetVideoOrientation` 一起复位；证据 `docs/evidence/orientation-2026-12-19/`。 | P1 | —（已实现） |
| 裁切（黑边 / 自定义区域） | 已有且可用 | 1.10.0：`MpvClient::setVideoCrop` 把四边百分比换算成 mpv `video-crop` 的像素矩形（纯函数 `videoCropSpec` 由 `tst_playback_polish` 钉住换算与 16px 下限），设置 → 播放页四行（上/下/左/右，0–40%）；裁切是 per-file 选项，`MpvClient` 在 FILE_LOADED 后 150ms 按记忆重放。探针从 mpv 读回 `video-crop` 与清空回读。 | P2 | —（已实现） |
| 音频直通（AC3/DTS/TrueHD → HDMI） | 已有且可用 | `MpvClient::setAudioSpdif` 写 `audio-spdif`；设置页开关，键 `audio.spdif`；证据 `docs/evidence/audio-spdif-2026-12-19/`。边界：功放点灯属真人验收。 | P1 | —（已实现） |
| 变速不变调 | 已有且可用 | `MpvClient::setSpeed` 写 `speed`，mpv 默认 `audio-pitch-correction=yes` 未被关闭。 | P1 | —（已实现） |
| 去隔行 | 已有且可用 | `MpvClient::setDeinterlace` 写 `deinterlace=auto/yes/no`，设置页入口并落盘。 | P2 | —（已实现） |
| 网络缓存时长 | 已有且可用 | `MpvClient::setCacheSeconds` 写 `cache` 与 `cache-secs`，设置页预置档位。 | P2 | —（已实现） |

## 2. 播放控制（逐帧 / AB 循环 / 书签章节 / 精细 seek / 跳片头尾）

| 条目 | 状态 | 判定依据（文件 / 行为） | 优先级 | 成本 |
|---|---|---|---|---|
| 逐帧前进 / 后退 | 已有且可用 | `MpvClient::frameStep(bool)` 调 mpv `frame-step` / `frame-back-step`；`F` / `Shift+F`。 | P1 | —（已实现） |
| 精细 seek（±1s / ±10s / ±60s / 拖拽） | 已有且可用 | `MpvClient::seek` 用 `absolute+exact`；`qml/components/SeekBar.qml` 支持拖拽定位与章节刻度。 | P0 | —（已实现） |
| A-B 循环 | 已有且可用 | `MpvClient` 写 `ab-loop-a` / `ab-loop-b`（`no` 表示清空），动作 `abLoopCycle` / `abLoopClear` 在 `ActionRegistry`。 | P1 | —（已实现） |
| 循环播放（单文件 / 列表） | 已有且可用 | 1.6.0：`src/mpv/LoopMode.h` 定义 off / one / all 三档，`Preferences::setLoopMode` 落到 `playback.loop` 并即时写 mpv；`WindowController::applyLoopToPlayer` 是唯一写 `loop-file` 的地方（只有单文件档或队列只剩一项时才开，避免队列走不动），`all` 档在 `endFile` 里回到队列首项。入口：动作 `toggleLoop`（L）、右键菜单循环子菜单、设置页「循环播放」。 | P1 | —（已实现） |
| 书签 | 已有且可用 | 2.0.0：`src/media/Bookmarks`（`add` / `remove` / `items`，按「媒体路径 + 文件名 + 大小」记，搬目录靠同名同大小认回；同处 1.5 秒内去重、单片上限 40 条），落 `configDir/bookmarks.json`（`version:1` + `bookmarks` 数组，`QSaveFile` 原子写）。入口：动作 `addBookmark`（B，在当前位置加）、`showBookmarks`（Ctrl+B，打开 `TrackMenu` 的 `bookmarks` 形态，行内点击跳转、✕ 删除）；右键菜单「加书签 / 书签…」；音量条与章节之间不占位。`WindowController::bookmarks` 是 QML 唯一数据源，换片在 `playPath` 末尾 `emit bookmarksChanged()`。 | P2 | —（已实现） |
| 章节（列出 + 跳转） | 已有且可用 | `qml/components/TrackMenu.qml` 的 `menuKind === "chapters"` 整套列表 + `currentChapter` 高亮；`qml/components/SeekBar.qml` 有 `chapters` 属性与 `chapterAt(x)` 刻度；`AppController` 的 P0 探针读 `chapter-list` 落证据。 | P0 | —（已实现） |
| 跳片头 / 片尾 | 已有且可用 | 1.6.0：`src/mpv/SkipWindow.h::computeSkip` 判定「该不该跳」，四类失败原因（无时长 / 未配置 / 目标点太靠边 / 已过目标点）由 `tst_playback_polish` 钉住；`WindowController::skipTo` 据判定 seek 并提示。只做手动跳（不自动跳），片头/片尾秒数可配（0–600，键 `playback.introSkip` / `playback.outroSkip`）；入口：动作 `skipIntro`（I）/ `skipOutro`（Shift+I）、右键菜单两项、设置页两行。 | P1 | —（已实现） |
| 上一集 / 下一集 | 已有且可用 | `WindowController::playSibling(±1)` 按文件名排序取同目录相邻媒体（`N` / `P`），`endFile` 路径可自动续。 | P1 | —（已实现） |

## 3. 字幕（在线搜索 / 整体位移 / 双字幕 / 字体样式 / ASS）

| 条目 | 状态 | 判定依据（文件 / 行为） | 优先级 | 成本 |
|---|---|---|---|---|
| 外挂字幕加载 | 已有且可用 | `MpvClient::addSubtitleFile` 调 `sub-add <file> select`；拖入 `.srt/.ass` 走 `WindowController::handleDrop` 的 `expansion.subtitles`。 | P0 | —（已实现） |
| 字幕轨切换 / 关闭 | 已有且可用 | `MpvClient::setSubtitleTrack` 写 `sid`（-1 关闭）；`V` / `Shift+V`。 | P0 | —（已实现） |
| 在线字幕搜索 / 下载 | 已有且可用 | `src/subtitle/SubtitleFinder.cpp`（OpenSubtitles v1 + 本地同名匹配），API Key 键 `sub.openSubtitlesApiKey`；未配 Key 时界面明说只搜本地。 | P0 | —（已实现） |
| 时间轴整体位移 | 已有且可用 | `MpvClient::setSubtitleDelayAbsolute` 读写 `sub-delay`；`Shift+Z` / `Shift+X`。 | P0 | —（已实现） |
| 双字幕（主 / 次） | 已有且可用 | `setSecondarySubtitleTrack` 写 `secondary-sid`，`setSecondarySubtitlePos` 写 `secondary-sub-pos`，1.9.1 补 `setSecondarySubtitleDelay` 写 `secondary-sub-delay`（键 `sub.secondaryDelay`，设置页「第二字幕延迟」±10s）；`Shift+B` / `Ctrl+Shift+V`，键 `sub.secondaryPos`。探针写 1.5s 回读 1.5、归零回读 0。缺：第二字幕独立字体/颜色（mpv 无对应选项，只能靠 `secondary-sub-pos` + 主样式）。 | P1 | —（已实现） |
| 字体与样式 | 已有且可用 | `MpvClient::setSubtitleStyle` 写 `sub-font`（字体族）/ `sub-font-size` / `sub-color` / `sub-border-size` / `sub-pos` / `sub-bold` / `sub-spacing`；字体族持久化键 `sub.fontFamily`；`AppController` P0 探针逐项回读。 | P0 | —（已实现） |
| ASS 特效支持度 | 已有且可用 | 已写 `sub-ass-override`（四态贯通，`AppController` 探针校验）与 `sub-ass-vsfilter-color-compat`（1.9.1，四档 `no/basic/full/force-601`，键 `sub.assColorCompat`），ASS 由随包 libmpv 的 libass 渲染。实拍证据 `docs/evidence/ass-2026-12-22/`（`\pos`/`\c`/`\blur`/`\3c`/`\fad`/`\t` 三档对照）。边界：`sub-ass-vsfilter-blur-compat` 已被 mpv 0.42 移除，不再提供；颜色差异需真实广色域片源才能看出。 | P1 | —（已实现） |
| 字幕编码 | 已有且可用 | `MpvClient::setSubtitleEncoding` 写 `sub-codepage`（auto / utf-8 / gb18030）。 | P2 | —（已实现） |
| 同名字幕自动加载 | 已有且可用 | `MpvClient::setSubtitleAutoLoad` 写 `sub-auto=fuzzy/no`。 | P2 | —（已实现） |

## 4. 音频（均衡器 / 声道映射 / 音量归一化）

| 条目 | 状态 | 判定依据（文件 / 行为） | 优先级 | 成本 |
|---|---|---|---|---|
| 音量 / 静音 | 已有且可用 | `MpvClient` 读写 `volume` / `mute`；`M` 与方向键走动作表；退出写回配置。 | P0 | —（已实现） |
| 输出设备选择 | 已有且可用 | `setAudioDevice` 写 `audio-device`，列表来自 `audio-device-list`。 | P1 | —（已实现） |
| 音频延迟 | 已有且可用 | `setAudioDelay` 写 `audio-delay`。 | P1 | —（已实现） |
| 均衡器 | 已有且可用 | `MpvClient::equalizerChain` 拼 `equalizer=f=…` 四档曲线 + 关闭，挂在 `af` 链最前；键 `audio.eq`；证据 `docs/evidence/audio-eq-2026-12-19/`。 | P1 | —（已实现） |
| 声道映射 | 已有且可用 | 1.10.0：`MpvClient::setAudioChannels` 白名单扩到 14 项（`auto/mono/stereo/2.1/3.0/4.0/quad/5.0/5.1/5.1(side)/6.1/7.0/7.1/7.1(wide)`，逐项实测可写见 `qa/runtime/mpvopt_chlayouts.py`），白名单外回落 `auto`；新增 `setAudioNormalizeDownmix` 写 `audio-normalize-downmix`（键 `audio.normalizeDownmix`），设置 → 音频页两行。**边界（实测结论，别再当缺口做）**：mpv 0.42 对 Atmos 高度布局 `5.1.2` / `5.1.4` / `7.1.2` / `7.1.4` / `9.1.6` 一律 `rc=-9` 不接受，故不列、也不做假开关；逐声道测试音仍未做（需要独立音源，不与当前播放抢 mpv 实例，另批做）。 | P1 | —（已实现） |
| 音量归一化 / 夜间模式 | 已有且可用 | `setAudioFilters` 一条 `af` 链写 `dynaudnorm` + `acompressor`；键 `audio.normalize` / `audio.nightMode`；证据 `docs/evidence/audio-loudness-2026-12-19/`。 | P1 | —（已实现） |

## 5. 画面（色彩管理 / 锐化降噪 / 截图录像 / 旋转）

| 条目 | 状态 | 判定依据（文件 / 行为） | 优先级 | 成本 |
|---|---|---|---|---|
| 色彩管理（ICC / 色域 / gamma / 亮度对比度） | 已有且可用 | 1.10.0 已落：`MpvClient::setColorAdjust` 写 `brightness` / `contrast` / `saturation` / `gamma`（±100，0 为原样），`setTargetColor` 写 `target-prim`（auto/bt.709/bt.2020/dci-p3/display-p3）与 `target-trc`（auto/bt.1886/srgb/pq/hlg）。2.0.0 补齐 ICC：`MpvClient::setIcc` 写 `icc-profile`（路径，空 = 不指定）与 `icc-profile-auto`（只认 `yes`/`no`，实测写 `0`/`1` 报 `rc=-9`），键 `picture.iccProfile` / `picture.iccAuto`，设置 → 播放页「读取显示器配置」开关 + 「ICC 配置文件」选择/清除两键（`Preferences::chooseIccProfile` 只收 `.icc/.icm`）。探针回读 `icc-profile` 空串与 `icc-profile-auto=no`。HDR/广色域实际观感仍属真人验收。 | P2 | —（已实现） |
| 锐化 / 降噪 | 已有且可用 | 去色带：`MpvClient::setDebandStrength`（0 关 / 1 轻 / 2 中 / 3 强，三档固定 `deband-iterations|threshold|grain` 组合）；缩放算法 `scale` 早已在设置页。2.0.0 补锐化：`MpvClient::setSharpen` 写 mpv float 属性 `sharpen`（实测 -2…5 全收、默认 0，mpv 不夹取），界面四档 关 0 / 轻 0.3 / 中 0.6 / 强 1.0，键 `picture.sharpenLevel`，探针回读 0.6。降噪维持去色带一条路（不引 `hqdn3d`：它会把颗粒磨平，与「保留胶片感」相冲）。 | P2 | —（已实现） |
| 截图 | 已有且可用 | `ActionRegistry` 有 `screenshot` 与 `openScreenshotFolder`；`MpvClient` 调 `screenshot-to-file` 真写盘，P0 探针校验文件存在且非空。 | P0 | —（已实现） |
| 录像 / 片段导出 | 不该做 | libmpv 不提供封装/编码接口；要做需另起 FFmpeg 编码管线，与"只依赖随包 libmpv、内核只做播放"的约束冲突。 | P2 | 大 |
| 旋转 | 已有且可用 | 同 §1 旋转，不重复计数。 | P1 | —（已实现） |

## 6. 媒体库与片单

| 条目 | 状态 | 判定依据（文件 / 行为） | 优先级 | 成本 |
|---|---|---|---|---|
| 本地目录扫描 / 索引 / 缩略图 | 已有且可用 | `MediaLibraryService` 的 `addRootPath` / `rescan` / `rebuildLibraryIndex`，索引持久化；`ThumbnailProvider` 生成缩略图。 | P0 | —（已实现） |
| 媒体服务器（Jellyfin / Plex） | 已有且可用 | `MediaLibraryService::connectServer`（密码 / API Key 双路），`JellyfinAdapter` / `PlexAdapter`；播放进度回写。 | P1 | —（已实现） |
| 海报墙 / 列表双视图 | 已有且可用 | `library.viewMode` 持久化，`qml/LibraryPanel.qml` 两套 delegate 实际切换。 | P0 | —（已实现） |
| 搜索 / 排序 / 筛选 | 已有且可用 | `qml/LibraryPanel.qml` 的 `searchText` / `sortMode`（名称 / 大小 / 日期，可反向）/ `typeFilter`（全部 / 视频 / 音频）/ `sourceFilter` / `seasonFilter`，`displayItems` 完成过滤与排序；搜索框与排序按钮就在面板头部。 | P1 | —（已实现） |
| 播放列表 / 队列 | 已有且可用 | `src/ui/PlayQueue`：`setUrls` / `append` / `removeAt` / `moveUp` / `moveDown` / `sortByName` / `save` / `load` / `setPersistPath`（自动落盘）；`qml/QueuePanel.qml` 浮窗展示、按文件夹分组，`WindowController` 监控播放目录自动增删。 | P0 | —（已实现） |

## 7. 窗口与交互（置顶 / 迷你 / 全屏 / 多实例 / 拖放 / 外部调起）

| 条目 | 状态 | 判定依据（文件 / 行为） | 优先级 | 成本 |
|---|---|---|---|---|
| 窗口置顶 | 已有且可用 | `ActionRegistry` 的 `toggleAlwaysOnTop`（Ctrl+T）调 `WindowController::toggleAlwaysOnTop()` 设 `Qt::WindowStaysOnTopHint`。 | P1 | —（已实现） |
| 迷你模式 | 已有且可用（真机观感待验） | 1.6.0：不做第二个顶层原生窗（mpv 只有一个 vo 目标，另开一路要重新同步音频/字幕），改为同一对原生窗换壳——`WindowController::toggleMiniMode` 存主窗几何与置顶态、套 420×236 小窗几何、内缩按 0 生效；`Main.qml` 的 `miniShell` 只留 24px 拖拽带 + 播放/暂停 + 进度 + 退出。迷你几何单独记 `ui.mini*`，退出即还原主窗与内缩。入口：动作 `toggleMiniMode`（Ctrl+Shift+M）、右键菜单、Esc 退出。 | P1 | —（已实现） |
| 全屏控制 | 已有且可用 | `WindowController::toggleFullscreen`（F11 / 双击）；`Main.qml` 控制层自动隐藏 + 悬停恢复。 | P0 | —（已实现） |
| 多实例 | 已有且可用 | `src/app/main.cpp` 用 `SingleInstanceGuard`（`keyForConfigDir` + `forward`），二次启动把待打开文件转给主实例后退出。 | P1 | —（已实现） |
| 播放列表拖放 | 已有且可用 | `WindowController::handleDrop` → `expandDropUrls`：多文件、目录递归、外挂字幕分流；拖入追加到 `PlayQueue`，空态直接起播。 | P0 | —（已实现） |
| 外部程序 / 协议调起 | 已有且可用 | 位置参数 / `--open`、`palune://` 协议；Windows 由 `--register-associations` 写 HKCU `Software\Classes`（ProgID `Palune.Media`，NSIS 安装调用、卸载清理），设置页可逐格式开关；macOS `Info.plist.in` 在 `CFBundleURLTypes` 之外补了 `CFBundleDocumentTypes` + 四条 `UTImportedTypeDeclarations`（1.5.0），`LSHandlerRank=Alternate` 只进「打开方式」不抢默认。 | P1 | —（已实现） |
| 托盘 | 已有且可用 | `AppController` 创建 `QSystemTrayIcon`（显示 / 退出），关闭到托盘可配。 | P1 | —（已实现） |
| 无边框拖拽 / 四边缩放 | 已有且可用 | `WindowController` 的 `startSystemMove` / `startSystemResize`；Windows 保留 `WS_THICKFRAME` 支持 Snap；证据 `docs/evidence/window-drag-resize.json`。 | P0 | —（已实现） |
| 界面外观自定义 | 已有且可用 | 2.1.0：明暗（`ui.appearance`）、布局 A/B/C、界面字号（`ui.fontTier`）、界面动效（`ui.motionTier`）、控制条自动隐藏（`ui.chromeAutoHide`）、播放队列列宽（`ui.queueDockWidthTier`）六项都在设置页「通用 → 外观 / 界面自定义」；档位只存名字，像素值由 `qml/tokens/Tokens.qml` 换算，组件不各自乘系数。 | P1 | —（已实现） |

## 8. 快捷键与遥控

| 条目 | 状态 | 判定依据（文件 / 行为） | 优先级 | 成本 |
|---|---|---|---|---|
| 快捷键自定义 / 冲突检测 / 持久化 | 已有且可用 | `ActionRegistry` 动作表 + `conflicts()` 同 scope 冲突检测；设置页改键 / 解绑 / 重置，`Preferences` 写回。 | P0 | —（已实现） |
| 全局媒体键 | 已有且可用（硬件投递未验） | 三平台都走系统媒体会话，不抢全局热键：Windows SMTC、macOS `MPRemoteCommandCenter`、Linux MPRIS2；关开关即注销会话。硬件按键投递属真人验收。 | P1 | —（三平台已接入） |
| 系统媒体控制中心 | 已有且可用（外观待真人看） | Windows SMTC / macOS Now Playing / Linux MPRIS2 三者语义对齐（片名、副标题、播放态、时间轴、上下集置灰）。缺：无内嵌封面（系统显示默认占位）。 | P2 | —（三平台已实现） |
| 手机 / 网页遥控 | 不该做 | 需常驻 HTTP/WebSocket 服务、配对鉴权与新监听端口，与"本地播放器 + 媒体服务器客户端"架构冲突。 | P2 | 大 |

## 9. 网络播放（URL / HTTP / RTSP / 直播 / 投屏）

| 条目 | 状态 | 判定依据（文件 / 行为） | 优先级 | 成本 |
|---|---|---|---|---|
| HTTP / HTTPS 直链 | 已有且可用 | `MpvClient::openFile` 对含 `://` 的地址原样交给 mpv；`Main.qml`「打开路径或地址…」（Ctrl+U）同时收网络地址与本地路径，`--open` 与 `palune://` 同样进入。 | P0 | —（已实现） |
| RTSP / RTMP / HLS 等直播流 | 已有且可用 | 协议层由 mpv/FFmpeg 承担，代码不拦 scheme；直播语义见 `src/mpv/LiveDetection.h::isLiveSource`（本地文件恒 false，`seekable=0` / `partially-seekable=1` 快速通道，主判据是播放中 `duration` 增长），`MpvClient` 出 `live` 属性，`qml/components/SeekBar.qml` 显示强调色「直播」并禁用拖拽，`WindowController` 在非 eof 结束且为网络源时断流重连两次（`m_liveRetryAttempts` + 两条提示），证据 `docs/evidence/1.5.0/`。已知限制：时移窗口型源（`duration` 恒定、可回看）会被判成点播。 | P1 | —（已实现） |
| 媒体服务器串流播放 | 已有且可用 | `JellyfinAdapter` / `PlexAdapter` 返回可播放地址交给同一个 `openFile`；进度回写。 | P1 | —（已实现） |
| 投屏（DLNA / Chromecast / AirPlay） | 不该做 | 全仓无 SSDP/UPnP、Cast、AirPlay 实现；用户已明确不做。 | P2 | 大 |

---

## 10. 排期（P0 已清零）

**1.5.0（已完成，2026-12-20）**

1. **直播流语义**（§9.2）：识别直播 / 不可 seek，进度条显示「直播」、禁用拖拽、断线自动重连两次（`docs/release-notes/1.5.0.md`）。
2. **macOS 文档类型声明**（§7.6）：`Info.plist.in` 补 `CFBundleDocumentTypes` + UTI，`LSHandlerRank=Alternate` 只进「打开方式」（Windows 侧此前已完成）。

**1.6.0（已完成，2026-12-20）**

3. **迷你模式独立小窗**（§7.2）：同一对原生窗换壳 + 小窗几何 + 临时置顶 + 独立几何记忆（不做第二路 vo）。
4. **循环播放入口**（§2.4）：off / one / all 三档进动作表、右键菜单与设置页，`loop-file` 收敛到唯一写入口。
5. **跳片头 / 片尾**（§2.7）：手动跳转 + 可配秒数，判定抽 `computeSkip` 单测。

**1.10.0（已完成，2026-12-22）**

- **裁切**（§1.7）：四边百分比 → `video-crop` 像素矩形，per-file 重放，单测钉住换算。
- **声道映射**（§4.5）：14 项实测可写布局 + `audio-normalize-downmix`；Atmos 高度布局实测不可用，已划掉。
- **色彩管理**（§5.1，部分）：`target-prim` / `target-trc` + 亮度 / 对比度 / 饱和度 / 伽马。
- **去色带**（§5.2，部分）：`deband` 三档固定组合。

**更后**

6. **系统面板封面**（§8.3）：需引内嵌封面解码路径（mpv 无内嵌封面字节属性）。
7. ~~**HDR 直通与峰值控制**（§1.3）~~ —— 1.9.0 已完成（`target-colorspace-hint` + `hdr-compute-peak` + 设置四行，证据见 `docs/evidence/hdr-passthrough-2026-12-22/`）。
8. ~~**ASS 细项与实拍证据**（§3.7）~~ —— 1.9.1 已完成（颜色换算四档 + 三档对照实拍 `docs/evidence/ass-2026-12-22/`；`blur-compat` 已被 mpv 0.42 移除）。
9. ~~**下一批候选**：书签（§2.5）、ICC 配置文件（§5.1 残项）、锐化（§5.2 残项）~~ —— 2.0.0 已完成。余下只有 **逐声道测试音**（§4.5 残项）：需要独立音源不抢播放实例，且功能本身就是「要听」，与当前实机验收搁置冲突，排到实机解禁之后。

## 11. "不该做"（3 条）

录像 / 片段导出（libmpv-only 约束）、手机 / 网页遥控（需常驻服务与鉴权）、投屏（超出本地播放器定位，用户已明确不做）。

---

## 12. 说明

- 表只回答"有没有、缺什么、值不值得做"；P0/P1/P2 是实现顺序建议，不是承诺。
- "已有且可用"的判定基于实际执行链路（动作 → 函数 → mpv 属性/命令）；"有但残缺"写清了缺的属性或 UI 链路。
- 对账口径：本轮对每条"没有 / 有但残缺"做了全仓 grep 反证，命中的一律改判并在依据里写出位置。
- 明确不做的两条界面自定义（2.1.0 判）：**强调色自定义** 会让 `check_design_tokens` 的 D14「每个颜色令牌必须深/浅两套字面量」失效——动态生成的色值没有字面量可比，判据得先改成「同一色相族按对比度校验」才谈得上；**圆角档** 会让 D8「窗口圆角只能取令牌阶梯里的值」读不到数值（令牌变成表达式后阶梯为空，判据静默失效）。两项都要先改判据再动界面，属另一件任务，不在本轮夹带。