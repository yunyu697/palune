# Palune 结构目录（L1：一件东西只有一个家）

> 本文件是**唯一**回答「这个产品由哪些结构组成、每个结构的唯一实现点在哪、哪些地方在复用它」的地方。
> 与 `docs/PRODUCT.md`（L0 产品定义）配套：L0 定任务，本文件定结构，门禁守一致性。
> 铁律：**同一结构只有一个实现点**。改结构 = 改那一处，复用点自动受益；出现第二份实现就是缺陷，不是风格。

## 1. 槽位模型（窗口长什么样，先定格子再放东西）

```
┌───────────────────────────────────────────────┐
│ TopBar（品牌 / 标题 / 窗控）        ← chrome 区 │
├───────────────────────────────┬───────────────┤
│                               │               │
│  Stage（画面 / 空态）          │ DockBand      │
│                               │ （队列列）     │
│                               │  ↑ 让位带     │
├───────────────────────────────┴───────────────┤
│ TransportBar（进度 / 传输 / 状态 / 入口）      │
└───────────────────────────────────────────────┘
覆盖层：Overlay = 媒体库面板 / 设置窗 / 菜单 / OSD（盖在 Stage 上，不改格子）
```

四条几何恒定关系（唯一真值，见 §4）：

1. chrome 与窗缘的缝 = `spaceM`；内层圆角 = `concentric(窗口圆角, 该缝)`。
2. 让位带宽度 = `dockColumnWidth + spaceM`；Stage 与 TransportBar 同时让位，左右两侧间距同值。
3. 舞台与让位带交界处**连续无弧**：两侧同时交代（画面侧直角 + 面板侧直角）。
4. Overlay 打开时：常驻 chrome 按 `docs/DESIGN-SYSTEM.md` 的层级与常驻清单 的常驻清单整条退出，面板贴死窗缘。

**皮肤参数上限（2026-12-26 定）**：三皮肤共用同一套让位、接缝与条宽公式（`LayoutMetrics.js` 一处算），差异只允许落在三个参数——**列宽上限、圆角/描边、材质与内距档位**。任何"某一皮肤单独一套让位关系"的写法都算第二份实现，门禁判红。

## 2. 结构表（实测，2026-12-26）

图例：✅ 已单点｜⚠️ 多份实现｜❌ 缺失｜🗑 无引用

| 结构 | 唯一实现点 | 状态 | 复用点 | 归属 |
| --- | --- | --- | --- | --- |
| 图标按钮 IconButton | `qml/components/IconButton.qml` | ✅ | 59 处 | Tune/Play |
| 胶囊按钮 PillButton | `qml/components/PillButton.qml` | ✅ | 112 处 | 全站 |
| 设置行 SettingRow | `qml/components/SettingRow.qml` | ✅ | 109 处 | 设置 |
| 设置分组头 / 分段 / 步进 / 开关 / 下拉 | `qml/components/Setting*.qml` | ✅ | 3 / 39 / 26 / 27 / 11 | 设置 |
| 窗控三键 WindowButtons | `qml/components/WindowButtons.qml` | ⚠️ 组件在，几何在各布局 | 4 处引用 | 可见 |
| 进度条 SeekBar | `qml/components/SeekBar.qml` | ✅ | 4 处 | Play |
| 音量条 VolumeBar / 传输容量 TransportCapacity | `qml/components/*.qml` | ✅ | 4 / 4 | Play |
| 空态 EmptyState | `qml/components/EmptyState.qml` | ✅ | 2 处 | Find |
| **顶栏 TopBar** | ❌ 无组件；`LayoutA.qml:1-329`、`LayoutB.qml`、`LayoutC.qml` 各写一份 | 多份 | A/B/C 三套 | **搬迁 T-43** |
| **控制条 TransportBar** | ❌ 无组件；A 329 行 / B 740 行 / C 264 行里各有一套几何与排布 | 多份 | A/B/C 三套 | **搬迁 T-43** |
| **让位带宽 / 条宽 / 右缝（LayoutMetrics）** | `qml/components/LayoutMetrics.js`：`yieldWidth` / `chromeRightGap` / `barWidth` / `videoInsetRight` | ✅ 单点（4.4.0） | `Main.dockInsetRight`、`LayoutA.barRightReserve`+`barWidth`、`LayoutB/C.columnReserve` | T-38 已收敛；壳层搬迁见 T-43 |
| **贴边形状 SurfaceShape** | ⚠️ 双份：Win32 `SetWindowRgn`（`WindowController.cpp`）+ QML 各表面 `radius` 自写 | 多份 | 视频窗 / 队列卡 | **搬迁 T-38** |
| 队列面板 QueuePanel | `qml/QueuePanel.qml`（585 行） | ✅ 单点 | Main 内一处 Loader | Play |
| 媒体库面板 LibraryPanel | `qml/LibraryPanel.qml`（1480 行） | ✅ 单点 | Main 内一处 | Find |
| 设置面板 SettingsPanel | `qml/SettingsPanel.qml`（5543 行） | ⚠️ 单点但过大，页内结构无子组件 | 10 页共用一套行组件 | Tune |
| 轨道菜单 TrackMenu / 倍速 SpeedMenu / 画幅 AspectPopup | `qml/TrackMenu.qml` 等 | ✅ | 4 / 4 / 3 | Tune |
| OSD（音量/亮度浮条） | `qml/components/AdjustOsd.qml` | ⚠️ 已存在但 **0 引用**（实际 OSD 在各布局内自绘） | 无 | **待收编** |
| 堆叠条 StackBar | `qml/components/StackBar.qml` | 🗑 0 引用 | 无 | **删除或登记用途** |

**结论（这就是 bug 无法一次修的物理原因）**：控件层（按钮/行/开关）已经单点复用，**壳层（顶栏、控制条、让位、形状）全部没有单点**。壳层的每个 bug 都要在 3 套布局 + `WindowController` 里各改一遍，漏一处就是下一批的"新 bug"。

## 3. 复用规则（新功能入口，四步，缺一步就算违规）

1. **查**：在 §2 找能承载它的结构；同时查该结构的「变体」列。
2. **用**：能复用就复用；只是形态不同 → 加**变体**（在 §2 里同一行加一条），不给它开第二份实现。
3. **登记**：确实是新结构 → 先在 §2 增加一行（用途 / 唯一实现点 / 复用点），再写代码。
4. **回写**：实现完成后把实际路径与复用点填回该行；引用点数变化也要更新。

> 判定句：**「这个能力有没有创造第二个同类几何或第二套同名公式？」** 有，就停下来先搬迁（T-43/T-38/T-39），再加功能。

## 4. 几何真值归属（谁算，谁只读）

| 量 | 唯一算法处 | 允许的消费方式 |
| --- | --- | --- |
| `spaceXS/S/M/L/XL/3XL`、`radius*`、`topBarHeight`、`transportHeight`、`compactBarH`、`bpShort` | `qml/tokens`（`Theme.qml` / `Tokens.qml`） | 只读引用 |
| `dockColumnWidth`、`dockReserve`、`dockInsetRight`、`barWidth`、`barRightReserve`、`concentric()` | **`qml/components/LayoutMetrics.js`**（4.4.0 已建） | 布局与 `WindowController` 只读派生值，禁止就地重算 |
| 每条边的直角/半径 | **`SurfaceShape` 声明（待建，T-39）** | QML `radius` 与 Win32 `SetWindowRgn` 各自消费同一份声明 |
| 窗口圆角档位 | `SystemChrome.h`（`kDwmCornerLogical`） | DWM 只有档位没有半径，常量只留一处 |

## 5. 门禁（守一致性，不只守像素）

`tools/ci/check_catalog.py`（T-42）必须能判红以下七类；`tools/ci/check_chrome_seam.py` 守第 8 条（S1–S3）：

1. **第二份壳层几何**：布局文件里出现 `barWidth` / `dockReserve` / `barRightReserve` 的就地算式（应改为读 `LayoutMetrics`）。
2. **新开让位 token**：出现第五个与让位相关的标识符。
3. **裸按钮**：`Rectangle` + `MouseArea` 组合在 `qml/` 里充当按钮（应改用 `IconButton` / `PillButton`）。
4. **手写配色**：`palette.*` 直接取色（当前 9 处，应走主题令牌）。
5. **目录漂移**：`qml/components/*.qml` 里有文件未被 §2 登记，或 §2 登记的文件不存在。
6. **文件级覆盖（C6）**：`qml/**` 下每个 `.qml` / `.js` 都必须在 §8 文件表出现一次；新增文件先登记再写代码，未登记即判红。
7. **形状落笔点（C7）**：窗口形状（`CreateRoundRectRgn` / `SetWindowRgn` / `CombineRgn` / `CreateRectRgn`）只允许出现在 `src/window/SurfaceShape.h`；其他文件出现即判红（应改调 `surface::applySurfaceShape`）。`src/**` 不在 §8 表内，由 C7 按调用点守。
8. **chrome 接缝（S1–S3）**：判据按条的**类型**分三型，不按「三皮肤共用一个 `barWidth`」——那条判据是错的（A 横跨全窗只右侧让位、B 顶栏通栏而控制条是浮起卡片、C 是居中胶囊，结构不同几何必然不同，硬塞进一个函数只会做出一堆 `if`）。三型是：①浮起条左右缝同值；②通栏条左端贴窗缘、右端贴面板左缘；③居中条中心 = 画面区中心。S1 只能读运行期（`PALUNE_SHOT_GEOM`，见 §4）。静态可判两条：**S2** 三皮肤 chrome 条必须有 `objectName`（`chromeTopA/BottomA/TopB/BottomB/BottomC`），否则探针读不到、S1 退化成猜；**S3** 面板 `reveal` 不得用 `property real reveal: want ? 1 : 0` 驱动 `Behavior`——binding 每次重算都把目标重赋一遍，动画永远差几像素收不了尾（实测队列面板入场 20 s 后仍差 3.7 px，读数 0.7 / 2.6 / 3.7 无收敛趋势）。

## 6. 变更流程（改结构的正确顺序）

1. 改 §2 那一行的**定义**（先改目录，再改代码）。
2. 改唯一实现点。
3. 逐个核对 §2 的复用点清单（这是"改一次修全部"的实际动作）。
4. 跑 `check_catalog.py` + 像素断言（T-40），三皮肤 × 两明暗 × 三档宽取证。
5. 目录里的复用点数、变体数随实现更新。
## 7. 组件清单（28 项，引用数为实测，2026-12-26）

规则：**新增组件必须在本表登记**，否则 `check_catalog.py` 的 C5 判红。引用数为 0 的组件要么删掉，要么写明"为哪条任务预留"。

| 组件文件 | 用途 | 引用数 | 处置 |
| --- | --- | --- | --- |
| `IconButton.qml` | 图标按钮（三皮肤统一命中区与状态） | 59 | 保留，全站唯一按钮形态 |
| `PillButton.qml` | 胶囊按钮（文字/图标混排） | 112 | 保留 |
| `LinkButton.qml` | 文字链式操作 | 1 | 保留，入口类文案用 |
| `WindowButtons.qml` | 窗控三键 | 4 | 保留；几何待搬进 shell |
| `SeekBar.qml` | 进度条（含缩略图预览） | 4 | 保留 |
| `VolumeBar.qml` | 音量条 | 4 | 保留 |
| `TransportCapacity.qml` | 传输区容量指示 | 4 | 保留 |
| `RangeRail.qml` | 区间滑轨（A-B / 片段） | 1 | 保留 |
| `StackBar.qml` | 堆叠条 | 0 | **零引用：删除或登记预留任务** |
| `AdjustOsd.qml` | 音量/亮度浮条 OSD | 0 | **零引用：OSD 实际在各布局自绘，待收编** |
| `EmptyState.qml` | 空态（无片/无结果） | 2 | 保留 |
| `OutlinedText.qml` | 描边文字（字幕叠加用） | 1 | 保留 |
| `TintedIcon.qml` | 着色图标 | 6 | 保留 |
| `ChromeSheen.qml` | chrome 受光渐变 | 5 | 保留 |
| `ViewModeToggle.qml` | 视图模式切换 | 1 | 保留 |
| `AspectPopup.qml` | 画面比例弹层 | 3 | 保留 |
| `SpeedMenu.qml` | 倍速菜单 | 4 | 保留 |
| `SeasonMenu.qml` | 季/集选择 | 3 | 保留 |
| `BypassChain.qml` | 直通链路示意（音频页） | 1 | 保留 |
| `ChannelField.qml` | 声场图 | 1 | 保留 |
| `DynamicsPreview.qml` | 动态范围示意 | 2 | 保留 |
| `SettingRow.qml` | 设置行（统一行制度） | 109 | 保留 |
| `SettingGroupHead.qml` | 设置分组头 | 3 | 保留 |
| `SettingSegments.qml` | 分段选择 | 39 | 保留 |
| `SettingSelect.qml` | 下拉选择 | 11 | 保留 |
| `SettingSlider.qml` | 滑块 | 3 | 保留 |
| `SettingStepper.qml` | 步进器 | 26 | 保留 |
| `SettingSwitch.qml` | 开关 | 27 | 保留 |

**壳层缺口（本表之外，正是因为它们还不是组件）**：顶栏、控制条、让位带、贴边形状。见 §2 的结构表与 T-43 / T-38 / T-39。

## 8. 文件级归属（50 个文件全量，2026-12-26）

口径：`qml/` 下每个 `.qml` / `.js` 必须在本表出现**一次**，没有"结构外"这个免检口。C6 判据按全量文件核对，缺一个就红——所以新增文件的正确顺序是**先在本表加一行、再写代码**。

层别：L0 令牌 / L1 组件 / L2 布局 / L3 面板 / shell 承载。状态：✅ 单点｜⚠️ 待搬或待拆｜🗑 零引用｜🧩 数据或算法单源。

| 文件 | 层 | 角色 | 变体 | 状态 |
| --- | --- | --- | --- | --- |
| `qml/components/AdjustOsd.qml` | L1 | OSD 调整浮条 | 无 | 🗑 0 引用；OSD 仍在各布局自绘（收编见 §2） |
| `qml/components/AspectPopup.qml` | L1 | 画面比例弹层 | 无 | ✅ 3 |
| `qml/components/BypassChain.qml` | L1 | 直通链示意（音频页） | 无 | ✅ 1 |
| `qml/components/ChannelField.qml` | L1 | 声道俯视声场 | 无 | ✅ 1 |
| `qml/components/ChannelLayouts.js` | L1 | 声道 → 喇叭方位表 | 无 | 🧩 表单源 1 |
| `qml/components/ChromeSheen.qml` | L1 | chrome 顶接受光 | 皮肤材质档 | ✅ 5 |
| `qml/components/Dock.js` | L1 | 队列形态判定 + 让位宽 | 无 | 🧩 单源（形态判定） |
| `qml/components/DynamicsPreview.qml` | L1 | 动态处理前后对比 | 无 | ✅ 2 |
| `qml/components/EmptyState.qml` | L1 | 空态卡片 | 无 | ✅ 2 |
| `qml/components/IconButton.qml` | L1 | 图标按钮 | 无 | ✅ 59 |
| `qml/components/LayoutMetrics.js` | L1 | 壳层几何唯一算处 | 无 | 🧩 单源（§4） |
| `qml/components/LinkButton.qml` | L1 | 文字链式入口 | 无 | ✅ 1 |
| `qml/components/ListColumns.js` | L1 | 媒体库列表列预算 | 无 | 🧩 单源（表头与行共用） |
| `qml/components/NameText.js` | L1 | 文件名显示口径 | 无 | 🧩 单源 |
| `qml/components/OutlinedText.qml` | L1 | 可调描边文字 | 无 | ✅ 1 |
| `qml/components/PillButton.qml` | L1 | 胶囊按钮 | 无 | ✅ 112 |
| `qml/components/PosterGrid.js` | L1 | 海报墙列预算 | 无 | 🧩 单源 |
| `qml/components/RangeRail.qml` | L1 | 只读刻度轨 | 无 | ✅ 1 |
| `qml/components/SeasonMenu.qml` | L1 | 季/集选择 | 无 | ✅ 3 |
| `qml/components/SeekBar.qml` | L1 | 进度条 | 无 | ✅ 4 |
| `qml/components/SettingGroupHead.qml` | L1 | 设置分组头 | 无 | ✅ 3 |
| `qml/components/SettingRow.qml` | L1 | 设置行（统一行制度） | 无 | ✅ 109 |
| `qml/components/SettingSegments.qml` | L1 | 分段选择（一块底槽） | 无 | ✅ 39 |
| `qml/components/SettingSelect.qml` | L1 | 下拉选择 | 无 | ✅ 11 |
| `qml/components/SettingSlider.qml` | L1 | 比例滑杆 | 无 | ✅ 3 |
| `qml/components/SettingStepper.qml` | L1 | 数值步进 | 无 | ✅ 26 |
| `qml/components/SettingSwitch.qml` | L1 | 开关 | 无 | ✅ 27 |
| `qml/components/SpeedMenu.qml` | L1 | 倍速菜单 | 无 | ✅ 4 |
| `qml/components/StackBar.qml` | L1 | 占用堆叠条 | 无 | 🗑 0 引用（删除或登记预留任务） |
| `qml/components/TimeText.js` | L1 | 秒 → 时长文本 | 无 | 🧩 单源 |
| `qml/components/TintedIcon.qml` | L1 | 单色图标（描边着色） | 无 | ✅ 6 |
| `qml/components/TransportCapacity.qml` | L1 | 传输区容量账本 | 无 | ✅ 4 |
| `qml/components/ViewModeToggle.qml` | L1 | 海报 / 列表切换 | 无 | ✅ 1 |
| `qml/components/VolumeBar.qml` | L1 | 音量条 | 无 | ✅ 4 |
| `qml/components/WheelAction.js` | L1 | 滚轮语义唯一份 | 无 | 🧩 单源 |
| `qml/components/WindowButtons.qml` | L1 | 窗控三键 | 无 | ⚠️ 组件单点、几何仍在各布局（T-43） |
| `qml/layouts/LayoutA/LayoutA.qml` | L2 | 布局 A：经典播放器 | 皮肤 A | ⚠️ 条几何待搬（T-43） |
| `qml/layouts/LayoutB/LayoutB.qml` | L2 | 布局 B：专业工作台 | 皮肤 B | ⚠️ 条几何待搬（T-43） |
| `qml/layouts/LayoutC/LayoutC.qml` | L2 | 布局 C：紧凑影院 | 皮肤 C | ⚠️ 条几何待搬（T-43） |
| `qml/library/MediaLibraryEmpty.qml` | L2 | 媒体库空状态 | 无 | ✅ |
| `qml/LibraryPanel.qml` | L3 | 媒体库覆盖面板 | 三皮肤同形（形态按皮肤参数） | ✅ |
| `qml/Main.qml` | shell | 视频承载 + 布局槽位 + 覆盖层 | 无 | ✅ |
| `qml/QueuePanel.qml` | L3 | 播放队列列 | 卡片 / 通高列两档材料 | ✅ |
| `qml/SettingsPanel.qml` | L3 | 设置面板（6 页） | 无 | ⚠️ 单文件过大，页内无子组件 |
| `qml/SettingsWindow.qml` | L3 | 设置独立顶层窗 | 无 | ✅ |
| `qml/SubtitleSearch.qml` | L3 | 字幕在线搜索弹层 | 无 | ✅ |
| `qml/TrackMenu.qml` | L3 | 音轨 / 字幕 / 章节菜单 | 无 | ✅ |
| `qml/UpdateSection.qml` | L3 | 设置页更新区块 | 无 | ✅ |
| `qml/shell/VideoHost.qml` | shell | 视频承载占位（原生窗） | 无 | ✅ 仅 shell 持有，布局树禁止出现 |
| `qml/tokens/Tokens.qml` | L0 | 设计令牌单例 | 无 | ✅ 单源（§4） |

**仍待收口的三件**（不在"归位"范围，属于结构改造）：顶栏 / 控制条 / 贴边形状各自还没有唯一实现点（T-43 / T-39）；`SettingsPanel` 页内结构未拆（单文件 5543 行）；`AdjustOsd`、`StackBar` 两个零引用组件要"删掉或用起来"，不许长期挂着。
