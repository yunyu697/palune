# Palune 界面规范（Design System）

本文件是 Palune QML 界面的唯一规范来源。所有间距、字号、行高、圆角、描边、控件高度、图标尺寸、动效时长、断点
都必须来自 `qml/tokens/Tokens.qml`，组件与布局里不允许写裸数值——由 `tools/ci/check_design_tokens.py` 强制。

- 令牌位置：`qml/tokens/Tokens.qml`（L0，零依赖单例）
- 分层：L0 令牌 → L1 组件（`qml/components`，不得 import 布局）→ L2 布局（`qml/layouts`，不得调播放器后端）
- 三套主题：A / B / C。**结构规则完全相同，差异只允许出现在令牌取值与布局模块选择上**；
  组件内不得出现 `themeId === "B" ? 12 : 8` 这类以主题切换尺寸/字号的写法（历史残留已清零，见 §11）。

参考基准：A/B 窗口 1180×700，C 1100×680（设计稿 §5.2）。

---

## 1. 间距标尺（4 基）

| 令牌 | 值 | 用途 |
| --- | --- | --- |
| `spaceHair` | 2 | 图标与文字之间的微间距、2px 轨道间隙 |
| `spaceXS` | 4 | 标签/徽标内边距、缩略图内元素间距 |
| `spaceS` | 6 | 紧凑行内间距、图标按钮内边距 |
| `spaceM` | 8 | 控件之间的默认间距、列表行左右内边距 |
| `spaceL` | 12 | 表单行之间、内容区内边距 |
| `spaceXL` | 16 | 区块之间的间距、卡片内边距 |
| `spaceXXL` | 20 | 面板外边距、大块之间 |
| `space3XL` | 24 | 页面级内边距、设置卡片外边距 |

写法：

```qml
ColumnLayout { spacing: tokens.spaceL }
Rectangle { anchors { left: parent.left; leftMargin: tokens.spaceM } }
Item { anchors.margins: tokens.space3XL }
```

禁止：`spacing: 10`、`anchors.leftMargin: 18`、`spacing: narrow ? 12 : 24`（三元分支同样是裸值）。
额外的一次性距离（如 110/112）一律提升为语义令牌（`toastInset`、`windowButtonsReserve`）；会随主题/档位变化的让位距离只准来自令牌函数或 `qml/components/Dock.js`，不要在页面里再存一份常量（`libraryDockReserve`、`dockSqueezeReserveAt` 已按此原则删除）。

---

## 2. 字号阶梯

| 令牌 | 字号 | 行高令牌 | 字重 | 用途 |
| --- | --- | --- | --- | --- |
| `fontCaption` | 10 | `lineCaption`(14) | Normal / Medium | 标签、字段说明、徽标数字 |
| `fontSmall`（别名 `fontS`） | 11 | `lineCaption`(14) | Normal | 次要文本、时间码、页脚 |
| `fontBody`（别名 `fontM`） | 12 | `lineBody`(18) | Normal | 正文、按钮文字、表单值 |
| `fontBodyL` | 13 | `lineBody`(18) | Normal / DemiBold | 页签、强调正文、列表主标题 |
| `fontSubtitle` | 14 | `lineBody`(18) | DemiBold | 小标题、标题条（A 顶部） |
| `fontTitle` | 16 | `lineTitle`(22) | DemiBold | 面板标题、区块标题 |
| `fontDisplay`（别名 `fontL`） | 20 | `lineTitle`(22) | DemiBold | 页面主标题、空状态主文案 |

规则：

1. 阶梯外的字号一律不允许（9 / 15 已归一化为 10 / 14）。
2. 中英文混排：不设单独字号，统一用上表；中文行高按比例 1.4（`lineRatioBody`），标题 1.25（`lineRatioTitle`），
   多行文本用 `lineHeight: tokens.lineRatioBody; lineHeightMode: Text.ProportionalHeight`。
3. 等宽数字（时间码、码率、帧号）：`font.family: tokens.fontMono`（Consolas），字号固定 `fontM`，
   不随主题变化，避免播放时数字跳动导致进度条抖动。
4. 字距：`trackingS`(2) / `trackingM`(3) / `trackingL`(4)，用于全大写英文标签与空状态标题；
   中文字距保持 0。

---

## 3. 控件高度与命中区

| 令牌 | 值 | 用途 | 命中区 |
| --- | --- | --- | --- |
| `minHit` | 32 | 最小命中区（桌面下限，DPP §7.4 SP5） | 32 |
| `hitPad` | 6 | 视觉小于 32 时向外扩的差值（22 + 2×6 = 34，20 + 2×6 = 32） | — |
| `ctrlHS` | 22 | 图标徽标、极小按钮 | 22 + `hitPad`×2 = 34 |
| `ctrlH` | 32 | 紧凑按钮、页签、步进器单键 | 32 |
| `ctrlHL` | 32 | 标准按钮（PillButton 默认）、窗口按钮 | 32 |
| `ctrlHXL` | 32 | 次级动作按钮（更新页） | 32 |
| `ctrlHXXL` | 36 | 主行动按钮 | 36 |
| `rowH` | 30 | 设置行、列表行 | 30 |
| `rowHL` | 34 | 设置页签、列表行（含说明） | 34 |
| `rowHXL` | 56 | 双行列表行、媒体条目 | 56 |
| `switchW` / `switchH` / `switchKnob` | 38 / 20 / 14 | 开关 | 视觉 20，`anchors.margins: -tokens.hitPad` → 28 |
| `stepperW` / `stepperBtnW` | 112 / 26 | 步进器 | 26 |
| `trackHitH` | 22 | 滑杆轨道命中高度（整行都算数） | 由所在 `seekH` 容器承载；18 时贴轨道点击经常差几像素落空 |
| `seekH` | 24 | 进度条组件高度 | 24（滚轮/拖动在整条上生效） |
| `knobSize` / `trackThickness` | 13 / 4 | 滑杆圆点与轨道 | 2.2.3 起加粗：进度条独占一整行，没必要留成 2px 发丝线；悬停/拖动时圆点再放大 3 |
| `seekLabelW` / `volumeW` | 52 / 120 | 时间码与音量条宽度 | — |
| `transportVolumeW` | 110 | 控制条内音量条宽度（三皮肤共用） | 容量账本按同一个值算，否则同窗切皮肤按钮会进出 |
| `seekTrackMin` | 120 | 进度条轨道最小可读长度 | 单行控制条里低于它就别再挤按钮，收按钮而不是压进度条 |

判定标准（CI 的 D7）：`qml/components` 内控件的 `implicitHeight` 必须是令牌；令牌值 < `minHit` 时，
文件里必须出现 `anchors.margins: -tokens.hitPad` 作为命中区补偿，否则判红。

---

## 4. 图标

| 令牌 | 值 | 用途 |
| --- | --- | --- |
| `iconXS` | 6 | 状态点、指示符 |
| `iconS` | 10 | 窗口按钮线条、行内小图标 |
| `iconM` | 14 | 控件图标、列表图标 |
| `iconL` | 20 | 工具按钮、页签图标 |
| `iconXL` | 24 | 空状态、播放/暂停主按钮 |

对齐：图标与文字同行时垂直居中，图标外沿与文字基线区域的间距为 `spaceHair`/`spaceXS`；
线条图标描边宽度取 `stroke`，确保在 100%/125%/150% DPI 下都清晰。

---

## 5. 圆角、描边、阴影、分隔线、遮罩

| 令牌 | 值 | 用途 |
| --- | --- | --- |
| `radiusXS` | 4 | 徽标、缩略图内部元素、2px 轨道 |
| `radiusS` | 8 | 按钮、页签、列表行、输入框 |
| `radiusM` | 12 | 卡片、菜单、气泡 |
| `radiusL` | 18 | 设置卡片、对话框、播放错误卡 |
| `stroke` | 1 | 常规描边、分隔线宽度 |
| `strokeFocus` | 2 | 键盘焦点环 |

- 分隔线：`Rectangle { height: tokens.stroke; color: tokens.border }`；结构性分隔用 `tokens.border`，
  强调分隔用 `tokens.borderStrong`。
- 阴影/层次：不引入 DropShadow，用「半透明层 + 1px 亮边」模拟。
  `layerCard`(0xf2) 卡片底、`layerSolid`(0xff) 独立窗口底、`layerPopover`(0xf2) 菜单/提示条、
  `layerFloating`(0xff) 压在面板上的浮层（设置页下拉清单）、`layerOverlay` 覆盖层底、`layerDanger` 错误卡底。
- **浮层压的不是画面而是面板时，用 `layerFloating`**（2026-12-23 起）。`layerPopover` 是给「压在视频上」
  的菜单用的（深色 `#10141a`），放到设置页里比面板 `#15171d` 还暗，边界直接消失；它那 6% 透明
  还会让下一行的文字透出来，看着像渲染坏了。`layerFloating` 比面板亮一档且完全不透明。
- **例外：承载正文的浮窗面板必须不透明**（2026-12-19 起）。队列浮窗、媒体库面板这类
  「里面要读字、外面是亮画面」的面板走 `layerPopover`（抽屉态走 `layerSolid`），
  `layerCard` 只用于底下没有亮画面、也不承载长列表的卡片。理由：95% 透明在视频亮部与启动遮罩
  下会让字后面透出影子/叠字，2026-12-19 宽屏取证里 E3、D1 两次复现。
- 遮罩：模态/抽屉背后用 `tokens.scrim`（60% 黑），不用裸写 `#99000000`。
- 圆形元素：用 `radius: height / 2` / `radius: width / 2`，不写死 11/4.5 这类半高值。
- 窗口圆角只有一个来源：`ThemeRegistry::windowRadius`，取值必须落在上面的阶梯内
  （A 12=radiusM / B 8=radiusS / C 18=radiusL）。设置窗不再维护第二张表。
  该值只用于 **Windows 10 的 Region 回退**；Windows 11 由系统圆角决定实际半径。
  QML 不读这个值去自绘窗口外框，只用于需要与原生裁切对齐的面。

### 5.1 窗口外框：交给系统，QML 不自绘

| 平台 | 圆角 | 边框 | 说明 |
| --- | --- | --- | --- |
| Windows 11 | `DWMWA_WINDOW_CORNER_PREFERENCE = DWMWCP_ROUND` | `DWMWA_BORDER_COLOR` = 主题 `layerSolid` | 三个 DWM 属性必须一起下发：圆角偏好 + `DWMWA_USE_IMMERSIVE_DARK_MODE` + 边框色。**DWM 调用成功后必须清掉 Region**，形状只能有一套掩码；两套半径不同的圆角会在四角内侧留下 1px 透明缝（浅色桌面上就是白边） |
| Windows 10 | 无系统圆角 | 无 | 回退：`CreateRoundRectRgn` 原生裁切（硬边、无抗锯齿），半径取 `windowRadius`，此时不要再设 DWM 圆角/边框 |
| macOS | 跟随系统窗口圆角 | 系统 | 不做 Region 裁切；无边框窗口没有系统圆角时保持直角，这是平台限制，不自绘补 |
| Linux | 无系统圆角 | 无 | 回退同上：不做自绘圆角描边，窗口直角 |

约束：

- QML 里**不允许**出现窗口级 `border` / `radius: win.windowRadius ± n`。窗口外框只有系统一层，
  应用内面板、按钮、输入框保留自己的圆角。
- 透明覆盖窗与视频窗的分工：视频窗负责画面，覆盖窗负责内容；窗口形状两窗共用同一个来源
  （Win11 = DWM 圆角，Win10 = 原生 Region），覆盖窗不另画窗口底、不画窗口描边。
  两边都画就会出现「两圈边」；两套掩码叠加就会出现四角白边。
- 静态检查 D8–D13（`tools/ci/check_design_tokens.py`）拦住：窗口圆角越档、设置窗另起一张表、
  同一组件并存两档圆角、窗口圆角做偏移、动效时长与曲线裸写、字体族裸写。

---

## 6. 动效

时长按语义分两组：**状态组**（一次到位就停）和**循环组**（来回跑到用户看不见为止）。
两组不可互换——把 900ms 当「慢」用会让面板开合像卡住，把 220ms 用在骨架上会让脉冲变成闪烁。

| 令牌 | 值 | 用途 |
| --- | --- | --- |
| `durationFast` | 120ms | 状态组·微反馈：悬停/按下、开关滑块、图标与海报淡入、遮罩淡出 |
| `durationNormal` | 220ms | 状态组·内容过渡：条状进度填充、轨道展开 |
| `durationSlow` | 320ms | 状态组·大面展开：布局切换、媒体库抽屉 |
| `durationPulse` | 900ms | 循环组·脉冲：骨架条、未知进度条来回一趟 |
| `durationSweep` | 1100ms | 循环组·横扫：启动遮罩不确定进度条跑一趟 |
| `easingStandard` | `Easing.OutCubic` | 状态组默认曲线：减速收尾 |
| `easingPulse` | `Easing.InOutQuad` | 循环组脉冲：两端都慢，首尾接得上不跳变 |
| `easingSweep` | `Easing.Linear` | 循环组横扫：速度恒定才像在跑 |
| `chromeHideDelay` | 2500ms（档位 0 / 5000 / 10000） | 控制栏自动隐藏延迟（时长令牌，不是动画时长）；2.1 起由「控制条自动隐藏」档位派生，`0` = 常显 |
| `toastDuration` | 2600ms | 提示条停留（同上） |

规则：

1. `duration` 只取上表令牌，缓动只取 `easing*`，且一律显式写 `easing.type: tokens.easingXxx`
   （不写 `easing:` 对象赋值，不依赖控件默认值）。门禁 D11/D12 判红。
2. `duration: player.duration`、`property real duration: 0` 这类是**媒体时长**不是动效，D11 只抓数字字面量。
3. 循环动画必须 `loops: Animation.Infinite` 且 `running` 绑定可见性，不让隐藏元素在后台空转。
4. 控制栏显隐用「声明式 `running` 绑定 + 延迟令牌」，不用鼠标事件临时 restart。

### 6.1 界面自定义档位（2.1 起）

设置 → 通用 → 界面自定义 四行只写**档名**进配置（`ui.fontTier` / `ui.motionTier` / `ui.chromeAutoHide` / `ui.queueDockWidthTier`），像素换算全在 `Tokens.qml` 顶部一处派生。理由是同一件事不能有两套换算：C++ 侧若也存像素，改倍率就得写配置迁移。

| 档位 | 取值 | 派生 |
| --- | --- | --- |
| `uiFontTier` | `small` 0.92 / `standard` 1.0 / `large` 1.10 | `Math.round(基准 * fontScale)`，只乘字号与行高（`lineCaption/Body/Title`），**不动间距与控件高度** |
| `uiMotionTier` | `full` 1.0 / `reduced` 0.55 / `off` 0.0 | `durationFast/Normal/Slow` 乘 `motionScale`；`durationPulse/Sweep` 加下限 `Math.max(300,…)` / `Math.max(400,…)`——压到 0 会让无限循环动画变成满核空转 |
| `ui.chromeAutoHide` | 2.5s / 5s / 10s / `never` | `chromeHideDelay` 取 2500 / 5000 / 10000 / 0，`0` 时 `chromeHideTimer.running` 直接为假 |
| `ui.queueDockWidthTier` | `narrow` / `standard` / `wide` | `queueDockWidth` 300 / 360 / 420、`queueDockWidthCompact` 220 / 240 / 280，仍受 `queueDockMaxRatio`(0.3) 与 `queueDockMinVideo`(420) 两道夹取 |

口径两条：

1. **`prefs` 不可用时（`--qml-check`、单测、纯 JS 求值）一律取标准档**，保证无宿主环境下的观感和 2.0.0 一致，不因缺 `prefs` 掉成 0。
2. **不做强调色档与圆角档**：D14 要求每个颜色令牌写 `dark ? 深 : 浅` 两个字面量，令牌变成表达式后没有字面量可判；D8 要求窗口圆角取阶梯值，令牌变表达式后阶梯为空、判据静默失效。要做得先改判据，属另一件事（见 `docs/FEATURE-GAP.md` §12）。

---

## 7. 状态表达（A / B / C 三主题取值来源）

| 状态 | 令牌 | 值 | A | B | C |
| --- | --- | --- | --- | --- | --- |
| 静止（透明填充） | `stateRest` | `#14ffffff` | 玻璃条上 8% 白 | 扁平栏上 8% 白 | 胶囊上 8% 白 |
| 悬停 | `stateHover` | `#26ffffff` | 同上叠加 | 同上叠加 | 同上叠加 |
| 按下 | `statePressed` | `#33ffffff` | 同上叠加 | 同上叠加 | 同上叠加 |
| 列表行悬停 | `stateRow` | `#22ffffff` | — | 检查器行 | — |
| 斑马纹 | `stateZebra` | `#08ffffff` | 媒体库 | 媒体库 | 媒体库 |
| 表头/分组 | `stateHeader` | `#0affffff` | 列表表头 | 列表表头 | 列表表头 |
| 选中 | `accentSoft` / `accentFaint` | `#33e7b27c` / `#22e7b27c` | 页签底 | 页签底 | 页签底 |
| 焦点 | `strokeFocus` + `accent` | 2px | 键盘 Tab | 键盘 Tab | 键盘 Tab |

### 7.1 浮在画面上的控件底板（`floatPlate*`）

`state*` 这一组是「深色底 + 浅色高光」，画面一旦变白（文档、PPT、高调素材）白高光就等于消失。直接压在视频画面上的控件（窗控三键等）改用深色底板：

| 令牌 | 值 | 合成到白底后 | 图标 `#e8eaee` 对比度 |
| --- | --- | --- | --- |
| `floatPlate` | `#8c000000` | `#737373` | 3.94:1 |
| `floatPlateHover` | `#a6000000` | `#595959` | 5.82:1 |

下限取 WCAG 1.4.11 的非文本 3:1：改前用 `stateRest` 叠在白底上等效 **1.20:1**，按钮边界与图标都看不见，判不达标。深色顶栏（主题 B）上 `floatPlate` 与栏色接近，不额外产生色块。
| 禁用 | `opacity: 0.45` | — | 全主题 | 全主题 | 全主题 |
| 危险 | `danger` / `dangerStrong` / `dangerHover` | — | 关闭按钮悬停、错误文案 | 同 | 同 |

**主题差异的边界**：三套主题只改底色与强调色（`bg`、`layerCard`、`accent` 等取值），
状态叠加值（`state*`）与结构规则一致：按钮在 A/B/C 下都是 30px 高、8px 圆角，只是底色不同。
若要给某主题换主色，改 `Tokens.qml` 的对应取值（或在主题层注入 palette），
**不要在组件里写 `themeId === "C" ? colorX : colorY`**。

### 7.2 明暗两套配色（1.7 起）

「主题」= 布局（A/B/C，`ThemeRegistry` 只切布局 qrc 路径）；「明暗」= 配色（`[ui] appearance`，
`auto` / `light` / `dark`，`auto` 读系统 `QStyleHints::colorScheme`）。两者正交：三套布局都能跑两套配色。

规则：

1. **颜色只有一个来源**：`Tokens.qml` 里每个语义色写成 `dark ? "#深" : "#浅"`，组件不许自己判明暗。
2. **压在画面上的文字/图标一律走 `float*` 固定色**：`floatOn` / `floatOnMuted` / `floatAccent` /
   `floatBorder` / `floatPlate*`（以及封面徽标 `badgeBg` + `floatOn*` 组合）。这些值两套配色下**相同**——
   视频画面永远是深底，画面上的东西不该跟着界面变。已经踩过的坑：主题 A 顶栏是透明的，
   第 1 版浅色把它的标题写成 `tokens.text`（浅色为 `#16181d`），实测与画面 **1.3:1**，肉眼只剩影子；
   启动遮罩（`正在准备…`）、缓存胶囊同理。
   **但「压画面」指的是底下真的有画面**：空态、无文件、B 的顶栏、C 的无文件首屏都不算，
   那几处要按规则 3 走主题色（`WindowButtons.overVideo`、`Main.qml` 的启动遮罩都按这个判）。
3. **舞台底色跟随明暗，有画面时是黑场**（2026-12-21 补，浅色第二次返工的根因）：
   舞台 = `VideoWindow`（视频承载面）。没有画面时它必须与界面同明暗（`stageIdle`：深 `#0b0c10` /
   浅 `#eceef2`），有画面时永远是黑场（`stageVideo` = `#0b0c10`，固定色）。
   第 2 版浅色只把面板与设置页改浅了，主窗口仍是一整块黑——白卡片浮在黑窗口上、
   窗控三键是三个黑点压白页，用户一句「怪是因为主窗口是深色的」直接点中。
   舞台色由 C++ 给（`WindowController::updateStageColor`，跟 `appearanceChanged` 与 `filePathChanged`），
   QML 侧同名令牌只用于启动遮罩；**两边同值，改一处要改两处**（门禁扫不到原生窗口）。
4. **自带底板的容器跟随明暗**：控制条 / 顶栏 B / C 胶囊 / 面板 / 弹层都用 `glass` 或 `layer*`，
   里面的文字用 `text*`、图标用 `text` 即可——底板已经变浅，字自然要变深。
5. **图标着色走 `TintedIcon`**：`resources/icons/*.svg` 统一是 `#e8eaee` 描边，浅色下等于隐形。
   `TintedIcon` 把 Image 当遮罩、用 `MultiEffect` 按 `color`（默认 `tokens.text`）着色；
   深色主题取到的正是 `#e8eaee`，观感与改动前一致。**新增图标一律通过 `IconButton` / `TintedIcon`，
   不要再写裸 `Image { source: .../icons/x.svg }`**（CI 的 D16 会拦）。
6. **强调色分工，不许三件套叠加**（2026-12-21 二次调色）：同一块控件上不要同时出现「强调色描边 +
   强调色淡底 + 强调色文字」。第 1 版浅色就是这么做的（`#a45f1c` 描边 + `#f1e7dd` 底 + 棕字），
   白底上整片变成米黄 + 焦糖，用户第一眼就说「配色看着有点怪」。现在分三层：
   - **墨**：`accent`（浅色 `#8a4a12`，白底 6.8:1）——写字、画图标、填进度，只出现在小面积。
   - **砂**：`accentSoft` / `accentFaint` / `accentBorder`（浅色从**琥珀** `#e6a253` 取 alpha，不是从墨色取）——
     底色一律暖砂，不许发灰发土。
   - **实心**：`chipActiveFill` / `chipActiveInk` / `chipActiveBorder`——选中项（筛选 chip、视图切换、
     设置左栏当前页）浅色下是「实心墨棕 + 白字」，深色下保持原来的「淡金底 + 金字」，观感不变。
   开关同理：`switchOnTrack` / `switchOnKnob` / `switchOffTrack`——浅色开态是实心墨棕轨 + 白钮，
   关态是浅灰轨 + 白钮（靠形状与轨道边界辨识，所以 `switchOffKnob / switchOffTrack` 那一对按装饰档 1.25 判，
   不按 3.0 判；开态那一对必须过 3.0）。

对比度判据（`tools/qa/audit_contrast.py`，31 对 × 两套配色，进 CI）：文字 4.5:1，识别控件所必需的
非文本 3:1（开关滑块压轨道、指针型图标），**装饰层 1.25:1**（卡片描边、分隔线、进度空轨）。
装饰层不按 3:1：深色主题现状就是 1.49 / 1.79，按 3:1 会把既有设计整片判红，判据就失去「抓新增回归」的作用。
脚本按 Qt 的 `#AARRGGBB`（alpha 在前）解析，半透明前景/底色都先合成再算；
`switchOffKnob / switchOffTrack` 这类对的底色本身也半透明，`VIA` 表里先垫 `layerSolid` 再算——
不垫底会算成「白滑块压白轨道」得出 1.11。

---

## 8. 响应式断点

两套断点体系，职责不同：

| 类别 | 令牌 / 来源 | 值 | 改变什么 |
| --- | --- | --- | --- |
| 窗口紧凑（可配） | `ui.layout.<主题>.compactBelow`（`CompactController::kDefaultBreakpoint`） | 默认 560，允许 320–2400 | 低于阈值切紧凑：控制栏高度 `transportHeight/controlBarB/capsuleHeight` → `compactBarH`/`compactCapsuleH`，按钮文字隐藏只留图标，按钮由 `ctrlHL` 降为 `ctrlH` |
| 滞回 | `CompactController::kDefaultHysteresis` | 24 | 阈值上下各 24px 内不反复切换，防止拖拽边缘抖动 |
| 防抖 | `kDefaultDebounceMs` | 60ms | 连续 resize 合并判定 |
| 面板窄/矮 | `bpCompact` / `bpShort` | 720 / 520 | 设置面板：页签从左侧竖排改为顶部横排，内容区改 Flickable 可滚动，卡片圆角降为 `radiusS`，内边距降为 `spaceL` |
| 面板极矮 | `bpTiny` | 320 | 隐藏版本号副标题 |
| 面板极窄 | `bpNarrow` | 360 | 媒体库/检查器切单列，缩略图列数按 `Math.max(2, width / cell)` 计算 |
| 窗口矮（1.8.0） | `bpShort` 复用于**窗口高度** | 520 | 三皮肤常驻 chrome 统一压一档：B 技术信息条整条让位、控制条 `controlBarB`(52)→`controlBarBCompact`(44)；A 双行控制条 `transportHeight`(86)→`compactBarH`(64)、主动作按钮降 `ctrlH`；C 胶囊 `capsuleHeight`→`compactCapsuleH`(44)、底距 `space3XL`(24)→`spaceL`(12)。宽度行为不变，只压高度档位 |
| 宽屏 | `bpWide` | 900 | 布局 A 的媒体库由抽屉改为右侧常驻栏（让位距离由 `Dock.js` 现算） |

所有断点比较必须写 `tokens.bp*`，禁止 `width < 720` 这类裸写（CI 的 D6）。矮窗判定读 `height`、面板窄矮判定读面板自身 `height`，两处共用 `bpShort` 的数值但语义不同：窗口矮管**常驻 chrome 的档位**，面板矮管**面板内部的排版**（单列/可滚）。

---

## 9. 静态检查（接入 CI）

脚本：`tools/ci/check_design_tokens.py`（Python 3，无第三方依赖）

| 规则 | 内容 |
| --- | --- |
| D1 | 间距/内边距/外边距/字号/字距/行高/圆角/描边不得裸写数值，三元分支同样禁止；以 `*Radius` 命名的属性默认值也不得写数字（`0` 除外） |
| D2 | `qml/components` 内 `width/height/implicitWidth/implicitHeight` 不得裸写 |
| D3 | 交互状态色（`#14ffffff`/`#26ffffff`/`#99000000` 等）不得裸写 |
| D4 | 字号必须在 §2 阶梯内 |
| D5 | 用到的 `tokens.X` 必须在 `Tokens.qml` 中声明（防拼错导致运行期静默失效） |
| D6 | 断点不得裸写 |
| D7 | 组件高度令牌值 ≥ `minHit`，否则必须用 `hitPad` 扩命中区 |
| D8 | 窗口圆角只有一个来源：`ThemeRegistry::windowRadius` 的返回值必须在圆角阶梯内；`SettingsWindow` 不得另起一张表 |
| D9 | 同一组件文件内不得并存两档以上圆角（同一控件在不同状态跳档） |
| D10 | 窗口圆角不得做偏移（`win.windowRadius ± n`），窗口外框不自绘 |
| D11 | 动效时长不得裸写：`duration: 150` 判红，只能取 `duration*` 令牌（`duration: player.duration`、`property real duration: 0` 属于媒体时长/数据字段，不判） |
| D12 | 动效曲线只能来自 `Tokens.qml`：调用点出现 `Easing.Xxx` 判红，取 `easing.type: tokens.easingXxx` |
| D13 | 字体族不得裸写字符串：`font.family: "Consolas"` 判红，族名的平台差异只写在 `Tokens.qml`（`tokens.fontMono` 按 os 取 Consolas / Menlo / DejaVu Sans Mono）。`font.family: <表达式>` 不判 |

实际输出（2026-12-20，方向 4 字体族归一后，本机 Release 构建）：

```
check_design_tokens: self-test 11/11 通过（D11/D12/D13 命中与豁免口径）
check_design_tokens: scanned 30 QML files, 169 tokens
check_design_tokens: OK
```

`--self-test` 单独跑只验证行级判据的命中与豁免口径（11 条：单行写法、`}` 收尾、
`duration: player.duration`、`property real duration: 0`、`interval:`、字体族字符串 vs 属性引用）；
常规运行会先自证再扫盘，判据被改坏时不会出现「扫完还是 OK」的假绿。

接入位置：`.github/workflows/ci.yml` 的 `layers` job（与 `check_layers.py`、`check_i18n.py` 同组），
`.github/workflows/release.yml` 出包前同一组检查。违规即退出码 1。

豁免写法：极少数需要按用户设置动态取值的属性（如字幕预览字号）用行尾注释
`// token-exempt: 字幕字号来自用户设置 prefs.subtitleSize`，并在评审中说明理由。

---

## 10. 变更流程

新增界面 / 组件：

1. 先在 §1–§8 找现成令牌；找不到再看是否应新增语义令牌（而不是就近凑一个数值）。
2. 新令牌写进 `Tokens.qml` 的对应分组，并在本文件表格补一行（名称/值/用途）。
3. 组件放 `qml/components`（L1），只允许 import `tokens` 与 QtQuick；不得 import `layouts`。
4. 交互控件必须满足 §3 高度与命中区；滑块/开关用 `hitPad` 扩命中区。
5. 在 `Main.qml`/布局里使用前，跑 `--qml-check`；提交前跑 `check_design_tokens.py`。
6. 新组件如果需要主题差异，只允许读令牌，不允许读 `themeId` 改尺寸。

改规范时需同步的位置（四处在同一次提交内改完，否则视为规范与实现分叉）：

| 改动 | 必须同步 |
| --- | --- |
| 增删标尺/字号/圆角令牌 | `Tokens.qml` + 本文档表格 + `check_design_tokens.py` 的阶梯集合（`FONT_TOKENS`/`RADIUS_TOKENS`） |
| 改命中区下限 | `Tokens.qml: minHit` + 本文档 §3 + 检查脚本 D7 说明 |
| 改断点 | `Tokens.qml: bp*` + 本文档 §8 + `CompactController` 默认值（若涉及窗口紧凑） |
| 改主题取值 | 只改 `Tokens.qml`（或主题注入层），本文档 §7 表格同步；不改组件 |

---

## 11. 本次归一化偏差清单

首轮全量扫描 20 个 QML（`Tokens.qml` 除外），共替换 **439 处**裸字面量
（尺寸/形状 340 处 + 颜色 101 处），其中 **61 处取值被归一化到标尺**，其余为同值改引用。

### 11.1 取值归一化（实际值 → 应为值）

| 属性 | 实际值 | 应为值 | 处数 | 说明 |
| --- | --- | --- | --- | --- |
| `spacing` | 10 | `spaceM`(8) | 16 | 控制栏按钮间距收紧 2px，整条更紧凑 |
| `spacing` | 18 | `spaceXL`(16) | 2 | 区块间距对齐 4 基 |
| `spacing` | 3 | `spaceXS`(4) | 1 | 图标与文字微间距 |
| 外边距 | 10 / 3 / 5 | `spaceM` / `spaceXS` | 10 | 缩略图内元素与行内边距 |
| 外边距 | 18 | `spaceXL`(16) | 3 | 媒体库与检查器内边距 |
| `font.pixelSize` | 9 | `fontCaption`(10) | 2 | 小于 10px 在高 DPI 下发虚 |
| `font.pixelSize` | 15 | `fontSubtitle`(14) | 2 | 阶梯外字号 |
| `radius` | 1 / 2 / 3 | `radiusXS`(4) | 7 | 微圆角统一 |
| `radius` | 6 / 7 / 9 | `radiusS`(8) | 8 | 按钮/行圆角统一 |
| `radius` | 10 | `radiusM`(12) | 2 | 菜单/气泡圆角统一 |
| `radius` | 16 | `radiusL`(18) | 2 | 卡片圆角统一 |
| `radius` | 11 / 4.5 / 3.5 / 2.5 | `height / 2`、`width / 2` | 5 | 胶囊/圆点改为几何推导，随尺寸自适应 |
| 断点 | 360 / 520 / 720 / 320 / 900 | `tokens.bp*` | 6 | 消除魔法数字 |

### 11.1a 层级偏离登记（DPP §7.4，2026-12-16 自检后新增）

| 编号 | 条款 | 偏离内容 | 放行理由 | 复查触发 |
| --- | --- | --- | --- | --- |
| `U-01` | SP2 常驻预算 | ~~皮肤 B 顶栏 52 + 控制条 82 = 134，超 900 高窗口的 90 预算 44~~ → **已关闭（1.2）**：B 只留一条常驻控制条，顶栏收到 36（品牌 / 面板入口 / 窗控），页签搬进检查器头部，设置与全屏搬到控制条右端，常驻 36 + 52 = **88**，进预算（余 2） | 1.0.0 期间靠 §8 放行；1.2 按「导航归顶、播放归底、页签归面板」重新分层，两层都压到按钮与内距的硬下限 | 再给 B 加第二条常驻行时重判 |
| `U-02` | SP7 层归属一致 | ~~媒体库在 A（≥900）与 B 是 P0 常驻栏，在 A（窄窗）与 C 是 P1 浮层~~ → **已关闭：原描述与实现不符**。三皮肤都是 P1 覆盖层（`LibraryPanel.qml` 是 shell 层，不属于任何布局），差异只在形态：A 右侧 352 滑出栏 / B 居中宽面板 / C 右侧 76% 抽屉，形态由 §1.3 指定 | 同一 P1 内的形态差异，不是层归属跳变 | 新增皮肤或引入「常驻栏」形态时重判 |
| `U-03` | SP7 层归属一致 | ~~队列在 A/C 是 P1 浮层，在 B 是常驻检查器页签（P0）~~ → **已关闭（1.1.1）**：B 的队列改由壳层开同一枚 P1 右侧浮窗，检查器在原页签位改放「最近打开」 | 浮窗打开时把 `uiState.overlayName` 记为 `queue`，B 的检查器随 `overlayAny` 让位，不产生叠层 | 队列再出现第二种承载形态时重判 |
| `U-04` | SP3 单视图折叠 | A/C 的导航并入控制条（86 / 62 高），B 的导航行 36 高（1.2 合并后，原 84），均超过 32px 折叠行 | 播放器主任务在控制条上，压到 32px 会低于 `ctrlHL` 32 与内距的可点下限；B 的 36 里有 32 是窗控按钮，再压就要缩按钮本身 | **1.2 判定：接受偏离（2026-12-19）**。1.2 没引入独立导航行，三条常驻带的高度都由控制条内实控件（播放键 40 / 窗控 32）加内距决定，压到 32 只会把按钮或命中区做小，代价大于收益；数字写进 §13.2 预算表，按「接受偏离」长期保留 | 引入独立导航行、或窗控按钮改尺寸时按 SP3 重做 |
| `U-05` | SP2 宽度预算 | ~~B 的检查器在 660 宽下仍取 320，占窗宽 48%~~ → **已关闭（1.1.1 批次 18）**：窗口 < `bpWide`(900) 时宽度按 36% 夹取、下限 224（660 → 238），宽窗仍用用户拖出来的持久值；拖动上限与夹取同源，松手清临时值，且窄窗不落盘 | 夹取只影响显示，不放宽任何层归属；窄窗仍是同一个 P0 常驻检查器 | 再引入「可折叠检查器」或改 `bpWide` 时重判 |

### 11.1b 空态与重复信息（2026-12-18 复查新增）

- **空字段不占位**：信息条（技术条等）里某一栏没有值时，这一栏整块不渲染，而不是渲染 — 或 - 占着位置；一条信息条的所有栏都为空时，整条不出现（含它占的 34px 高度）。
- **一处信息只印一次**：文件名、时长这类已在常驻检查器 / 控制条上出现的字段，不在顶栏或信息条里再印一遍；两个「时长」、两个文件名属于信息层级错误，不是冗余装饰。
- **占位横线只用于独占字段**：带标签的单行字段（检查器里的「解码 —」）可以保留 — 表示未知；一排并列字段不允许整排 —。

### 11.1c 剧集钻取层（2026-12-18，B3 新增）

媒体库进到「某一部剧」这一层之后，屏幕上只保留这一层需要的东西。下面是这一层的硬规则：

- **只留本层相关控件**：类型页签（全部/视频/音频）、服务器状态行（已连接 + 刷新）、本地目录动作行（添加目录 / 粘贴路径 / 重新扫描）在这一层都**不出现**——剧集只可能是视频、刷新属于服务器列表那一层、三个目录动作与远端剧集无关。它们各占 34–40px，在 660×500 的窗口里足以把集列表挤成一条缝（实测只剩 30px）。
- **入口不能因为让位而消失**：工具行让位后，海报/列表的视图切换挪进钻取行右端，同一个 ViewModeToggle 组件（高度取 chipH），不在别处补第二个样式。
- **季用下拉，不摊标签**：季只有几个档，且 A 布局的媒体库是 352px 侧栏——一排季标签会被 Flow 折成两三行（实测「全部季」独占一行、第 1/2 季各占一行），标题也被挤没。统一用 SeasonMenu：一枚药丸显示当前季，点开是竖排列表，当前项用主色。
- **续播入口一枚就够**：钻取行下方一行，左边一句话说明「为什么是这一集」（上次看到 15:00 / 上一集已看完 / 这部还没开始看），右边一枚主色药丸（继续 S1E3 / 从第 1 集开始）。挑集规则在 MediaLibraryService::pickSeriesResume，QML 只负责文案与显隐，全看完时按钮不出现。
- **连播按整部剧排队**：在钻取层点任何一集（含续播按钮），都把整部剧按季 + 集排进播放队列并从该集开始；一集演完自动接下一集，不依赖设置里的「自动播放下一集」（那条默认关，是给散装文件用的）。
- **「已看完」以本机为准**（2026-12-18 补）：这一行显示什么，先看本机观看历史（`configDir/watch-history.json`），再看服务器回报的 `played`。服务器说没看过、本机刚把这一集演完，就以本机为准——媒体库可以关掉，关掉之后这个播放器仍然是本地播放器，不能把「看到哪儿、看完没有」全押在 NAS 上。已看完的条目再点开从片头开始，不往片尾扔。

### 11.1d 浮层与常驻 chrome 的关系（2026-12-18，设置页修复后新增）

标题栏（A 84 / B 52）与控制条（A 86 / B 82）是压在浮层上面的两层常驻 chrome，不是浮层的一部分。设置浮层在小窗口里几乎填满高度时，卡片自己的「设置 / 关闭」整行会钻到标题栏底下、下半页落进控制条底下——两处都表现为「内容被裁掉一截」，而内容区其实是能滚的。

- 浮层的卡片高度按「窗口高 − 标题栏 − 控制条 − 一个 gutter」算，并在剩下的这段里居中；不要用整个窗口高度去算居中。
- C 的右下弹出卡不受这条约束（它不在全窗浮层里）。
- 底边被 chrome 盖住时，先怀疑「算高度时把 chrome 当成内容区了」，不要先去调内容区 padding——那样只是在被裁的视口里挪内容。
- 截图取证要连 chrome 一起拍：只拍卡片本身会漏掉这类遮挡。

### 11.1e 空态层级与列表行（2026-12-20 UI 打磨新增）

**空态只允许两级入口。** 第一屏要回答的是「下一步做什么」，不是「这里能去哪」：

- 一级（`PillButton`，最多两个）：真正开始播放的动作——打开文件（唯一带主色描边）/ 打开文件夹。
- 二级（`LinkButton`，无底板无描边）：不是开播的动作——媒体库 / 设置。命中区取 `rowHL` 34（≥ `minHit` 32），层级靠去掉底板与描边来体现，**不靠缩小可点区**。
- 四个等权胶囊并排属于违反本条（1.6.0 及以前的主窗空态），改前证据见 `docs/evidence/ui-polish-2026-12-20/baseline/`。
- 二级入口只有一枚时（媒体库总开关关掉）仍居中，不另造左/右对齐的第二套排版。
- 空态的说明句与「继续上次」元信息一律 ≥ `fontS` 11：10px 在 1440 宽屏上读不出来，降级不能降到看不清。

**列表行把状态放进图形，不放进文字。** 队列行是这条的样板：

- 当前项 = 左侧 2px 主色标记条（`spaceHair`）+ 主色标题 + 播放图标；**不得**用「▶ 」拼进标题——前缀会让当前行整行右移，扫列表时行首参差。
- 播放态图标占一个常驻槽位（`iconM` 14），非当前项也占位，标题左缘因此对齐。
- 行高只取令牌：条目 `rowHL` 34、组头 / 次级列表 `rowH` 30。同一列表里出现裸字面量行高（旧值 44）属于违反本条。
- 列表类界面显示的文件名统一走 `qml/components/NameText.js` 的 `displayName()`：按白名单剥视频后缀（`S01E01.1080p` 里的点保留）。同一屏里「继续上次 base.mkv」与队列里的「第 01 集-开场」两种口径属于违反本条。

### 11.1f 面板与 chrome 的占位关系：覆盖式面板 + 队列两档（2026-12-25，4.3.0 改写）

面板按**任务**分形态，不按一个「侧栏」概念套到底：

- **媒体库 = 覆盖式大面板**：任务是「从一大堆电影剧集里找」，要的是面积。三皮肤统一 9/10 窗宽、吃满窗高，皮肤差异只留在材料与边缘上。4.3.0 之前「媒体库也能挤压成 352 列」的决定已推翻——352 的列里一屏只放得下 4 个海报格（2 列 × 1.5 行），而 1600 宽下覆盖式面板一屏 24 格（8 × 3）。
- **播放队列 = 窄列（两档材料）**：任务是「管理已确定的内容」，一条列就够。设置 `ui.panelDock` 只决定材料——`卡片`（四周 `spaceM`、圆角 `radiusL`、描边 `stroke`）或 `通高列`（贴窗、直角、无描边、左缘一条分隔线）；出厂 `auto` 按皮肤取：A（浮）→ 卡片，B（分栏）/C（覆盖）→ 通高列。

**皮肤身份按材料与让位关系定，不按几何位置定**（4.3.0 口径）。A 的身份是「浮」，但「浮」的含义是「面板浮在画面上、chrome 给它让位」，不是「必须居中卡片」——为了守住「居中」而牺牲阅读面积，是本末倒置。

**覆盖式面板（三皮肤同一形态，宽度 0.9 × 窗宽、吃满窗高）**
- A（浮）：直角、四边贴窗、左缘一条 `stroke` 竖线，从右缘滑出（`motionDur5`），画面不压暗。
- B（分栏）：同样贴死窗缘、直角、无描边，压在 `scrim` 上，左缘一条竖线交代列边界（4.3.0 起不再四周留窗缘）。
- C（岛）：直角贴窗、无竖线、压在 `scrim` 上；打开媒体库时浮岛一起隐藏，面板底不再为它收底（§13.6 的静置计时只管播放页）。
- **打开时 chrome 让位**：A/B 的顶栏、右上三键、控制条整条退出；C 的浮岛也一起退出（面板占 9/10 时它是纯占面积）；C 的窗控三键仍留（在面板上层）。
- **退出只有两条路**：面板右上「关闭」，或点左侧露出的 1/10 画面（整窗点击层，A 不压暗、B/C 压暗）。`Esc` 仍可用。
- **媒体库不做皮肤差异化**（2026-12-26 决定）：皮肤只能在设置里切换，正常使用中不必时刻自证；媒体库本身要面积，为「在媒体库上认皮肤」牺牲有效面积不划算。所以三皮肤的面板几何同值（贴死窗缘、直角、无描边），只允许「压暗层有无 / 左缘竖线有无」按皮肤取值。判据见 `check_library_sheet.py` D8。
- **露出区仍然可操作**：左 1/10 上「点击 = 收起面板」，滚轮 = 画面那一份滚轮语义（音量 / 进度，按偏好），不因此恢复任何 chrome。滚轮语义只有一个写者 `qml/components/WheelAction.js`，画面与露出区都调它（D9）。

**队列两档：都让位，只有材料不同（4.3.0 改写）**
- 队列一打开，**顶栏与控制条一律向右收窄**，让出「列宽 + 缝」：A 的控制条右缘、B 的顶栏与控制条（含 `TransportCapacity.freeWidth`）、C 的胶囊与窗控；画面经 `win.setVideoInsets(0,0,列宽,0)` 左收。以前「悬浮」档是让面板压在控制条上，同一块画面上并排两块不透明底、接缝处看着是两种底色——这正是 4.1.5 被退回的那条，4.3.0 起不存在「压着」这一档。
- **卡片（`float`）**：宽度 = 列宽，高度 = 「可用高 − 2 × `spaceM`」，四周 `spaceM`、圆角 `concentric(窗口圆角, spaceM)`、描边 `stroke`；**左缘两角是直角**（见 11.1j），只有右两角是圆角。
- **通高列（`squeeze`）**：贴死右缘、通高、`radius 0`、无描边，左缘一条 `spaceHair` 分隔线。
- 让位宽度 = 面板左缘到窗口右缘（`Dock.chromeReserve`）：卡片档 = 列宽 + `spaceM`，通高列档 = 列宽。4.3.4 起 chrome 右缘与面板左缘同值，不再多让一道 `spaceM`；4.3.5 起 chrome 自己在让位宽度之外再退一个 `spaceM`（右缝 = 左缝，见 11.1j）。
- 缝只在 chrome 那侧：面板与画面之间严丝合缝，否则列边上会多出一条比画面亮的细线。换材料不换列宽。

**让位带必须不透明（4.3.0 修）**
让位出来的那条带子（`Main.qml` 的 `dockBand`，`objectName: "dockBand"`）铺 `stageVideo` / `stageIdle`。原生视频窗在 QML 覆盖窗下方，窗口背景盖不到这条带：实测卡片右侧 `spaceM` 与下方 `spaceM` 会透出桌面底色，同一块画面上出现第二种底色。判据 `check_queue_dock.py` Q4 锁「`dockBand` 存在且取 `stageVideo`」。

**列宽只有一个来源**
`queueDockWidthAt()`：标准档 380（紧凑 260）、宽档 440（300）、窄档 320（240）；再按 `queueDockMinVideo` 420 与 `queueDockMaxRatio` 0.3 夹取，宽档在小窗里不会吃掉画面。卡片与通高列同宽——换档不该改变面板里能放多少东西。

**队列来源锁定：从媒体库起播时是只读镜像**
详情页已经承载「选第几集」，再从队列里改顺序就是两个写者改同一个序列。所以从媒体库起播时 `PlayQueue.setSource("library", 剧集名)`：`readOnly` 为真，`append / removeAt / move / sort / clear` 全部早退；界面把动作行**整行收起**（不留一排灰按钮），只留一条来源条「来自媒体库 · X / 顺序由剧集决定，队列只读」和一个「转为可编辑队列」按钮（`queue.adoptManual()`）。手动开文件（`WindowController::openFile`）与重启后 `load()` 都复位成 `manual`。

**全屏**
媒体库与队列在全屏下用同一套入口（A/C 控制条、B 顶栏），不改结构。面板开着时双击画面不连锁退全屏（`Main.onDoubleClicked` 在 `overlayPanel !== "" || queueDockOpen` 时直接返回）；媒体库露出 1/10 区显示一次性提示「点击此处返回播放」（`backHintTimer` 1200ms，每次打开提示一次）。

**通用**
- 面板永远不改变控制条**高度**预算（§13.2）：挤压改的是宽度，悬浮什么都不改。
- 面板与 chrome 的边界只认令牌函数 `dockTopAt/dockBottomAt` 与 `Dock.js` 的列宽函数，不要在面板里各写 `70`/`104`/`368` 这类字面量——1.6.0 的队列因此压进 A 顶栏 14px，本轮又因此把 `libraryDockReserve`、`dockSqueezeReserveAt` 两个「第二写者」删掉。
- 取证要拍「面板 + 顶栏/胶囊 + 控制条」同框：只拍面板会漏掉窗控压在面板上、控制条被截断这类关系缺陷。走查器 D 链是这套规则的执行体：队列三主题各两档（6 张）+ 库在 A 的两档、在 C 的两档（`D10/D11`，海报墙）、在 C 的另两档（`D12/D13`，列表视图）、库的列表矩阵（`D14`–`D18`：A 挤压 / A 悬浮 / B 居中反证 / C 660 窄窗 / A 660 窄窗）、窄窗补格（`D19`–`D21`：A 海报 / B 海报 / B 队列挤压，全部 660×500）、队列时长（`D22`，靠 `SeedHistory` 种观看历史）、顶栏导航组（`D23/D24`：B 560 紧凑档 / 1440 宽窗，两枚面板入口都在且不压右侧窗控）、在 B 的一张「选了挤压仍打开库」的反证，缺一张就算没验完；4.3.0 起媒体库一律不成列（三皮肤的库都是覆盖式面板），那张「选了挤压仍打开库」的反证图保留作历史。
- C 的库是**全高抽屉**，控制条胶囊画在它上层：抽屉内容按 `tokens.capsuleBandAt(compact)`（非紧凑 = `capsuleHeight + space3XL` = 86）+ `spaceL` 收底，末行才不会压在胶囊下（实测内容底边 802、胶囊上沿 814，间隙 12）。让位是**常量**，不做「胶囊藏了就回收内距」——控制条显隐只认静置计时（§13.6），回收会让列表在静置 2.5s 后整块下跳；没有文件在播时 C 根本不画胶囊，这时不留空带。取证见 `docs/evidence/drawer-capsule-2026-12-20/`，断言与静态锁在走查器的库覆盖块。
- 只有队列有「列宽」这件事：按窗口夹取（380 / 320 / 440 三档，紧凑 260 / 240 / 300，`queueDockWidthAt`），再要求让位后画面剩 `queueDockMinVideo` 420、列宽不超过窗宽 × `queueDockMaxRatio`。媒体库没有列宽——它的宽度是「窗宽 × 0.9」，`tokens.libraryRailW`（352）已随挤压列一起退休。判定在 `Dock.js`：`panelColumn()` 出列宽、`squeezePanel()` 收不收。历史上 352 与 240 混用会当场出事（660 宽下媒体库工具行溢出到窗口外），证据 `docs/evidence/list-columns-2026-12-20/` 保留作反证。
- 列表的列预算只有一份：`qml/components/ListColumns.js` 的 `plan(rowWidth, railMode)`。名称先保底（宽形态 140 / 窄列 120），再按「格式 52 → 大小时长 76 → 修改日期 92 → 目录 100」依次放，放不下的**整列返回 0**——表头与行同时消失，不留空槽，文字一律 `elide`。以前表头与行各写一次「名称吃剩下的」两串魔法数（`railMode ? 118 : 324`）：118 要装 52 + 76 与两道 8 间距 = 144，于是 352 列里「大小时长」被面板右缘切掉 26；324 又把 C 窄窗抽屉（501）的名称压到 25，整列只剩省略号。
- 海报墙的列预算同样只有一份：`qml/components/PosterGrid.js` 的 `columns(width, railMode)`。目标卡宽 168（挤压列 156），先按目标宽取整除出列数，再给卡宽一条 4/3 上限：超了就补一列。于是卡宽恒落在 168–224（挤压列 156–208）区间，窄窗自然多出一列；1440 宽窗读数与改前完全一致（内容 1000 仍是 5 列、单卡 200），660 窄窗抽屉（内容 453）从 2 列 226 宽变 3 列 151。旧式 `Math.max(2, floor(width / 168))` 的问题不是「列数算错」，而是没有卡宽上限：窄窗永远只剩 2 列，省下来的宽度全摊到卡上，看着像一两块灰板。判据单测在 `tests/unit/tst_docklayout.cpp`（`posterColumnsDensifyNarrowDrawer` / `posterColumnsKeepCardWidthBounded`）。
- 窗控三键的取色看「三键底下压的是什么」，不看本主题有没有文件：C 里挤压列打开时三键已被 `rightMargin`（含 `columnReserve`）让进画面，本来就压在画面上，仍走 `float*`；只有**覆盖面板盖住右上角**（`drawerCovering`，面板宽 = 窗口 × 0.9）才切到界面档（`stateRest` / `border` / `text`）。判据只此一处 `hasFile && !drawerCovering`，别在别处再算一遍。把挤压列也算进去会得到「黑舞台上三枚浅色圆钮」，与「压画面用深底浅字」整条规则相反。
- C 的覆盖面板打开时收起左上文件名胶囊（`LayoutC.drawerCovering`）。面板宽 = 窗口 × 0.9、左缘落在画面里，而胶囊最宽 392，任何实用窗宽下都会与抽屉标题相撞（660 实测「媒体库」被文件名压住一半）。抽屉盖住画面时那条信息本来也没有价值，让位优于叠着。
- **矮窗（`height < tokens.breakpointShort` 520）里列表不成立**：660×500 的卡片高度 ≈ 312，而 chrome（标题 + 来源页签 + 类型筛选 + 搜索 + 工具行 + 目录标签 + 计数）≈ 300，列表只剩表头一行。判定放在 `LibraryPanel.listFits`，为假时 `posterMode` 强制为真、「列表」chip 置灰（`opacity 0.45` / `enabled: false`）+ `ToolTip` 说明原因。**按窗口高度判，不按内容区实测高度判**——提示行本身占高度，用实测值会「出现提示 → 高度变小 → 提示消失」来回振。同一态下压缩 chrome：收起类型筛选行、排序按钮、扫描计数行，只留来源页签、搜索、工具行与目录标签。
- **两种「不是你选的形态」都要说出处，且合成一行**：`LibraryPanel.fallbackNote`（`objectName: "dockFallbackNote"`）拼 `已按海报显示（窗口过矮）` / `已按悬浮显示（窗口不足）`，用「；」连接。矮窗里每行 chrome 都从内容区扣，不能各占一行（各占一行时第二行在 660 宽会被右缘省略）。结论在前、原因在后，也是为了这一行本身不被省略。
- 队列行时长：只对**观看历史里有时长**的条目标出（`MediaLibraryService.localKnownDuration`），44 宽右对齐，未播过留空——不做预扫描，打开队列不能因此变慢。格式唯一源 `qml/components/TimeText.js`（`m:ss` / `h:mm:ss`），媒体库、右键菜单、队列共用，不准各写一份换算。证据 `docs/evidence/narrow-window-2026-12-20/`。
- 上述让位对**两种列表形态都成立**，但两者被压住时的观感不同：海报墙是「少了半张卡」，列表是「末行读不全、行底线被胶囊截断、下一行的标题从胶囊底下透出来」。`library.viewMode` 是持久化项，只拍海报墙等于默认列表视图没人看过，故 `D12/D13` 专拍列表（挤压/悬浮成对）。列表档实测：改前行卡基线到 872、与胶囊上沿 814 重叠 58（第 10 行标题压在胶囊里），改后内容底边 801.5、间隙 12.5。取证见 `docs/evidence/drawer-capsule-list-2026-12-20/`。
- **门槛要写成用户能预期的数字，且只有一个来源**：设置页 hint 里的「窗口宽度不足 780 时自动回到悬浮」不是手写常量，而是 `Dock.libraryMinColumn + Dock.libraryGap + Dock.libraryMinVideo` 用 `.arg()` 拼出来的（352 + 8 + 420）。写死数字迟早与 `Dock.js` 分叉，用户就会觉得「说明和实际不一样」。文案只给结论与出口（低于这个宽度会怎样、怎么拿回挤压），不解释算法。取证 `F21`（1020 宽窗滚到 300 拍 hint 与开关同屏）。
- **顶栏导航组不参与控制条容量账本，且同组必须同进同出**：A/C 的面板入口长在控制条上，随 `TransportCapacity.showPanels` 在窄窗收掉；B 的两枚入口在顶栏（36 高、宽度富余），不走那本账，因此**不按 `compact` 收**。曾经的缺陷是「媒体库」多带一个 `!compact`、「播放队列」没有：560 紧凑档里同一个导航组一半有一半没有。新增导航项时先问它属于哪一面（顶栏 or 控制条），同面内的项共用一个可见条件。取证 `D23/D24`，证据 `docs/evidence/topbar-and-thresholds-2026-12-21/`。

### 11.1g 动效归一的四条语义（2026-12-20 UI 打磨方向 3）

1.6.0 之前 QML 里散着 `120 / 130 / 150 / 200 / 900 / 1100` 六个时长与两种裸 `Easing`，
同一动作在不同页面快慢不一：海报淡入 150、遮罩淡出 130、开关滑块 120，肉眼看是三种手感。
归一不去发明新数值，而是把它们按语义收进两组：

| 语义 | 原来散着的值 | 现在 | 为什么 |
| --- | --- | --- | --- |
| 状态微反馈 | 120 / 130 / 150 | `durationFast` 120 + `easingStandard`（OutCubic） | 都是「一次到位就停」的短过渡，误差 30ms 内不可辨，统一取最快档 |
| 内容尺寸过渡 | 200 | `durationNormal` 220 + `easingStandard` | 条状填充要能看出在长，但不得慢到像卡顿 |
| 循环脉冲 | 900（骨架、未知进度） | `durationPulse` 900 + `easingPulse`（InOutQuad） | 来回动画两端必须减速，否则折返处像瞬移 |
| 匀速横扫 | 1100（启动遮罩） | `durationSweep` 1100 + `easingSweep`（Linear） | 匀速才读作「在跑」，加缓动会像走走停停 |

判据：D11 抓裸 `duration: <数字>`，D12 抓调用点的 `Easing.Xxx`；`duration: player.duration`
与 `property real duration: 0`（`SeekBar` 的媒体时长字段）不是动效，规则只认数字字面量，因此不会误伤。
新判据上线时先对旧代码跑一遍拿到 15 条红（9 处裸值 + 6 处裸曲线），改完再跑转绿——先见红再修绿。

### 11.1h 设置页：页身份与页面划分（2026-12-20 UI 打磨方向 5）

**页身份只认 key。**`SettingsPanel` 的页序是 `pageKeys` / `pageTitles` 两个平行数组，内容页只写
`visible: panelRoot.page === panelRoot.pageIndex("storage")`，不写 `page === 7`。两件事逼出这条：
页签列表可按条件少一项（媒体库总开关关掉时整项摘掉），以及页序会变（本轮中间插了「文件关联」）。
序号判据在两种情况下都会整排错位——1.6.0 就发生过「点存储打开媒体库」。页签索引 ≠ 页号，别互相顶替。

**页面划分判据（拆页的标准，不是凭感觉）。**
- 同类且一次性设定 → 可独立成页；每次启动都要看的开关留在「通用」。
- 单页超过约 25 行、或某一同质清单超过 12 行（例：二十来条关联格式），就该拆。
- 拆页不许改变「在哪儿改」：入口可被搜索/跳转（`openUpdateChannels()` 之类）一律改走 `pageIndex(key)`。

**格式清单行形态（一次判定，别用 `SettingRow`）。**
`SettingRow` 是「标签 + 控件」两行结构（标签行 32 + 说明行），一行占 ~46；二十条清单会被撑成一屏四行。
清单行只认单行三槽：后缀（定宽 56 · `fontSmall`）→ 当前默认（`fontCaption`、`elide`、原始 ProgID 进 `ToolTip`）→ 右缘胶囊（定宽 84，避免「关联/已关联」两种字数把右缘晃成锯齿）。
行高 `ctrlH`、行间 `spaceS`；段与段之间用外层 `spaceL`，段首标题 `fontSubtitle` DemiBold。

**当前页序（9 页）**：通用 / 文件关联 / 播放 / 字幕 / 音频 / 快捷键 / 媒体库 / 存储 / 关于。
窄窗（560）横向页签排两行（5 + 4），中英一致；关掉媒体库的 8 项仍是一行。

**左栏分组导航（页数到 9 就该有）。**平铺列表的上限是「一屏看全、不用找」，九项已经到头；再往里加页就得靠分组。
分组是 `pageGroups`（组标题 + 该组的页 key），三组定式：**常用**（通用 / 播放 / 字幕 / 音频）、
**内容与文件**（媒体库 / 文件关联）、**系统**（快捷键 / 存储 / 关于）。
- 分组只决定**显示顺序**，页身份仍是 `pageKeys` 索引，`PALUNE_SETTINGS_PAGE` 口径不变——否则分组一动，走查与深链全要重编。
- 窄窗的横向页签按同一分组摊平（`tabModel` 由 `groupTabs()` 展开），保证宽窄两态顺序一致；横向不画组标题（一行放不下三行段落）。
- 组标题 `fontCaption` + muted、左缩进 `spaceL`、组间 `spaceM`，字号比页签项（`fontBodyL`）小两级；页签项高 34，宽度见下条。
- 导航列顶对齐（`Layout.alignment: Qt.AlignTop`）：分组后总高不再等于内容高，交给 RowLayout 居中会把首项推离标题栏一大截。
- 组内页被摘掉（关媒体库）时组不消失、组标题不空转——只剩一项也保留组。

**页签宽度不写死（写死 = 只对中文成立）。**左栏宽由最长页签标签决定：
`navColumn.tabWidth` 用 `TextMetrics`（`fontBodyL`）逐组量 `advanceWidth`，取 `max(118, 最宽 + spaceL×2)`。
定宽 118 在中文下够用（最长「文件关联」4 字），英文 `File associations` 约 185 会溢出 79px——
`Text` 默认不裁剪，直接压到右缘分隔线上。两条配套约束：
- **页签名取短**，不靠自适应硬撑：英文 `File associations` → `Associations`。自适应只兜住「个别语言略长」，
  不是给长标题腾位置——左栏一宽，播放页三栏（内容 + 字幕预览）就被挤。
- **窄窗横向页签不许均分**：560 宽下按项数均分只剩 ~55px，`Associations` 被截成「Associ…」；
  而按标签给宽后又会出现 8+1 孤行。规则是「一行放得下就统一用最宽标签宽，放不下就按 `ceil(n/2)` 均分排两行」——
  中文 9 项 60px 宽一行放不下（572 > 536）走两行 5+4，8 项（关媒体库）仍是一行；中英两态同构。
  页签 `Text` 一律带 `elide: Text.ElideRight` 兜底，宁截一项也不压隔壁。

**孤行段不许留。**一个段标题底下只剩一行，就该并进语义最近的段（「系统集成」原本只剩「系统媒体控制」一行，
mac/Linux 上这行还不可见，等于空标题）。并段时改段名对齐内容（`启动与关闭` → `启动与系统`），
并在 CHANGELOG 里写清旧名，否则按旧名搜文档的人找不到。

**取证要求。**每页至少「标准窗 + 窄窗（< 720）」两张；可滚页另需「先滚到底再切页」一张证明回顶。
后者有个坑：若目标页就是窗口打开时落到的页，`setPage` 只是同名赋值、不触发换页，拍出来是滚动位置的空白尾巴——
必须先落到另一个页、滚到底、再切回目标页，否则该场景永远假绿。滚动量随页面内容变短而变，
拆页/并段后所有「滚到 N」的取证场景都要重核，别只改代码不改读数。

### 11.2 按文件| 文件 | 替换处数 |
| --- | --- |
| `qml/SettingsPanel.qml` | 198 |
| `qml/UpdateSection.qml` | 52 |
| `qml/LibraryPanel.qml` | 49 |
| `qml/Main.qml` | 25 |
| `qml/layouts/LayoutB/LayoutB.qml` | 24 |
| `qml/components/WindowButtons.qml` | 19 |
| `qml/layouts/LayoutA/LayoutA.qml` | 17 |
| `qml/components/SeekBar.qml` | 11 |
| `qml/layouts/LayoutC/LayoutC.qml` | 8 |
| `qml/components/VolumeBar.qml` | 8 |
| `qml/components/SettingStepper.qml` | 7 |
| `qml/components/EmptyState.qml` | 5 |
| `qml/components/SettingSegments.qml` | 27 |
| `qml/components/SettingSelect.qml` | 10 |
| `qml/components/SettingSwitch.qml` | 5 |
| `qml/components/SettingRow.qml` | 4 |
| `qml/SettingsWindow.qml` | 1 |
| `qml/library/MediaLibraryEmpty.qml` | 1 |

2.9.0 起 `SettingCycle.qml` 已删除：37 处调用按档数改挂 `SettingSegments`（27 处，一次点击）与
`SettingSelect`（10 处，两次点击）。判据是档数 > 4 或条目由运行时给出（声卡、媒体库），不是口味。

### 11.3 行为不变的证据

- `Palune.exe --qml-check`：21 个 QML 全部加载通过（`qml-check.json: ok=true, count=21`）。
- `tools/release/check_qml.ps1`（qmllint）：21 个文件，未发现结构性错误，退出码 0。
- `cmake --build build --config Release`：全量编译通过（本次只改 QML 与检查脚本，未改 C++ 逻辑）。
- 归一化只改数值标尺，不改控件结构、布局槽位与主题选择逻辑。

---

### 11.1i 贴窗缘 chrome 的圆角必须与主窗口同心（4.3.1 立判据，4.3.2 补拖放框）

**判据**：内层矩形的圆角 = 「外层窗口圆角 − 内层与窗缘的缝」。唯一算式 `Tokens.concentric(outer, inset)` = `max(0, round(outer − inset))`；需要时永远调它，不许再写 `radiusL`。

**为什么**：只有同心时，内层弧与外层弧之间的距离才处处相等。缝记 `d`、窗口圆角 `R`、内层圆角 `r`，直边上缝恒为 `d`，角上沿 45° 的缝是

`√2·d − (√2 − 1)(R − r) = d + 0.414·(d − (R − r))`

`r = R − d` 时后一项为 0，角上与直边同缝；`r` 偏大就把角上缝撑开（4.3.0 的 A：`R` 12、`d` 8、`r` 18 → 角上 13.8 而直边 8，差 72%），`r` 偏小则把角上缝压紧。用户看到「圆角很粗糙」本质就是这一项不为 0。

**这条统一判据同时否掉了两个「为了好看」的念头**：把 `r` 调大让圆角更显眼（A 上就是 18），或把缝缩小去换一个看得见的圆角（`d` 4 → `r` 8）——后者会动布局边距，而缝是布局定的、圆角是算出来的，顺序不能反。

**各皮肤实值（窗口圆角来自 `ThemeRegistry::windowRadius`，QML 侧读 `win.windowRadius`）**

| 皮肤 | 窗口圆角 | 表面 | 缝 | 同心圆角 |
|---|---|---|---|---|
| A | 12 | 顶栏 | `spaceM` 8 | 4 |
| A | 12 | 控制条 | `spaceM` 8 | 4 |
| A | 12 | 队列卡片 | `spaceM` 8 | 4 |
| B | 8 | 控制条 | `barGap` 12 | 0 |
| C | 18 | 标题胶囊 / 控制条胶囊 | — | `height / 2`（胶囊是身份，按高度取，不参与同心） |
| A / B / C | 12 / 8 / 18 | 拖放提示框（4.3.2） | `spaceS` 6 | 6 / 2 / 12 |

- **A 一个缝**：4.2.0 曾把 A 的窗缘缝统一成 12；同心上线后改成 `spaceM` 8。缝等于窗口圆角时同心值退化为 0，控制条会变成直角板，而同屏的队列卡片（缝 8）还是 4，两者又不一致。现在 A 的顶栏、控制条、队列卡片共用「缝 8 + 圆角 4」这一对值。
- **缝 ≥ 窗口圆角时无解，只能夹到 0**：B 的窗口圆角 8、控制条离窗缘 `barGap` 12，同心值算出来是 −4，夹到 0；此时角上缝 13.7、直边 12，差 1.7px（肉眼不可辨）。要让它真正同心只有一条路——把 `barGap` 收到 ≤ 8，那是布局值的改动，不在圆角这条判据里做。
- **拖放提示框也是贴窗缘的面（4.3.2 补）**：`Main.qml` 里那圈 `anchors.fill + margins: spaceS` 的 accent 边框，原来写死 `radiusM` 12：A 上角缝 8.5 对直边 6、B 上角缝 10.1 对 6（窗口圆角才 8，边框比窗口还圆）。改成 `concentric(win.windowRadius, tokens.spaceS)` 后三皮肤的角缝都等于 6。
- **C 的胶囊豁免**：胶囊按 `height / 2` 取圆角是皮肤身份（§13.6），把它压成同心值会变成圆角矩形，等于换了一个皮肤。
- **`ChromeSheen` 必须跟父级 `radius`**：玻璃档那道光自己写令牌时，底板改了圆角它不跟，四个角上会露出直角高光。
- 判据落在 `tools/ci/check_concentric.py`（R1 算式唯一 / R2 A 三处必须调 `concentric` / R3 A 一个缝 / R4 B 同一算式 / R5 sheen 跟父级 / R6 拖放提示框同心），已接进 `ci.yml` 与 `release.yml`；每条都做过反证（写回旧值必须报红）。
- 机侧读数（A 浅色 1600×900）：控制条左缘直段 x=9（缝 8 + 1px 描边），从上/下角起 3–4 行才收到直段 → 实测圆角 4；队列卡片右缘直段 x=1590，顶上 4 行收弧 → 实测 4。

### 11.1j 接缝是连续表面：交界处不许留圆角（4.3.5 立判据）

**判据**：画面与右侧面板（队列列）之间是**同一条连续表面**。交界两侧的角必须是直角——画面一侧靠窗口形状、面板一侧靠卡面形状，两边都要各自交代。

**为什么两条账都得记**：圆角是「窗口/面板结束的地方」。把圆角留在交界处，弧外那圈像素既不属于画面也不属于面板：原生视频窗在这里按圆角切开，覆盖窗在该处是透明的（`dockBand` 只铺让位带，不铺画面区），于是桌面从缺口里透出来——深色窗口 + 浅色桌面上就是接缝上下各一个亮缺口。缺口不是面板漏色，改底色/加描边都盖不住。

**画面这一侧（`WindowController::applyWindowRegion`）**：`m_insetRight > 0.5` 时视频窗改走原生 Region——左右两角分别按「圆/直」拼，因为 DWM 的 `DWMWCP_ROUND` 只能四角同值：

- 先把 DWM 切成 `DWMWCP_DONOTROUND` 再 `SetWindowRgn`，两套掩码不许同时在（同时在就会在四角内侧留 1px 透明缝）；
- Region = `CreateRoundRectRgn(0,0,w+1,h+1,2r,2r)` 再 `CombineRgn(RGN_OR)` 一块 `[w−r, 0, w+1, h+1]` 的矩形，把右两角的弧盖掉；
- `r` 取 **`kDwmCornerLogical`（8）**，不是 `m_cornerRadius`：DWM 的圆角是固定值，令牌里的 12/8/18 到不了系统那一层，拿令牌去画左角就会在开合侧栏时让窗角跳 4px。DWM 不可用（Win10）时才退回令牌值。
- 让位关闭时**不设 Region**（`GetWindowRgn` 返回 0，形状仍归 DWM）。两种状态都实测过：让位态 `rgnType=3`（COMPLEXREGION）、左上/左下在区外、右上/右下在区内；关闭态两窗 `rgnType=0`。

**面板这一侧（`qml/QueuePanel.qml` 的 `dock`）**：`Rectangle` 只有单一 `radius`，做不到「左直右圆」，所以拆成「容器 `Item` + 卡面 `Rectangle`」——卡面向左多画一个 `radius`，由容器 `clip` 把左半段的弧裁掉，左缘那段描边也一起裁掉（否则接缝上会多一条竖线）。

**chrome 让位后要留自己的缝（同批）**：画面与面板无缝，不等于 chrome 右端可以贴在面板上。4.3.4 为了让「chrome 右缘 = 画面右缘 = 面板左缘」把缝收到 0，读起来是控制条和队列列粘在一起、右端没有呼吸位。4.3.5 起让位时 chrome 右缝 = 左缝 = `spaceM`（`LayoutA.barRightReserve = dockReserve + spaceM`）：右端退到「缝 8 → 让位带 8 → 面板」，与左端「窗缘 8 → 控制条」对称。顺带把 `barWidth` 对上了实际几何（以前右锚点是 `dockReserve`、公式却多扣一个 `spaceM`，`TransportCapacity` 一直按窄 8 的条算容量）。

**判据**：`tools/ci/check_queue_dock.py` Q7（卡片 `clip` + 卡面左移 + 补回宽度 / A 的 `barRightReserve` = `dockReserve + spaceM` 且顶栏与控制条共用 / 视频窗 `videoSquareRight` + `CombineRgn` + 先切不圆角 + 左角取 `kDwmCornerLogical`）。

**机侧读数（A 1600×900）**：控制条右缘 1203（1px 描边）→ 让位带 1204..1211（8）→ 卡片 1212；卡片左缘各行起点恒为 1212（直角），右缘 y=8/9/11/12 依次 1590/1587/1589/1590（收弧 4）。视频窗 1212×900 的 Region 大点：左上随 y 收弧、右上从 y=0 就是满行。

## 12. 按规范新写组件的示例

一个「按 §1–§8 写出来、且能通过 D1–D7」的组件（可直接放到 `qml/components/StatusChip.qml`）：

```qml
import QtQuick
import "../tokens"

// 状态徽标：图标 + 文本 + 可选计数，高度取 ctrlHS，命中区由父级行高保证。
Rectangle {
    id: chip

    property string text: ""
    property string icon: ""
    property bool active: false
    readonly property bool hovered: hover.hovered

    Tokens { id: tokens }

    implicitHeight: tokens.chipH          // 22，>= 唯一允许的 ctrlHS 档
    implicitWidth: row.implicitWidth + tokens.spaceM * 2
    radius: height / 2                    // 胶囊，几何推导
    color: chip.active ? tokens.accentSoft
                       : (chip.hovered ? tokens.stateHover : tokens.stateRest)
    border.width: chip.active ? tokens.strokeFocus : tokens.stroke
    border.color: chip.active ? tokens.accent : tokens.border

    Behavior on color {
        ColorAnimation { duration: tokens.durationFast; easing: tokens.easingStandard }
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: tokens.spaceHair         // 图标与文字微间距

        Text {
            visible: chip.icon !== ""
            text: chip.icon
            color: tokens.text
            font.pixelSize: tokens.fontBody
            font.family: tokens.fontMono
            anchors.verticalCenter: parent.verticalCenter
        }
        Text {
            text: chip.text
            color: chip.active ? tokens.accent : tokens.text
            font.pixelSize: tokens.fontSmall
            font.weight: chip.active ? Font.DemiBold : Font.Normal
            anchors.verticalCenter: parent.verticalCenter
        }
    }

    HoverHandler { id: hover }
}
```

自查对照：间距全部 `space*`；字号 `fontBody`/`fontSmall` 在阶梯内；高度 `chipH`；圆角用几何推导；
描边 `stroke`/`strokeFocus`；状态色 `stateHover`/`stateRest`；动效 `durationFast` + `easingStandard`；
没有 `themeId` 分支，三套主题下结构一致。

---

## 13. 层级与常驻清单（DPP §7.4 SP1–SP7）

三层归属只有三种，界面上的每个可见元素必须落进其中一层，**且只落一层**：

| 层 | 含义 | 本项目允许的形态 |
| --- | --- | --- |
| P0 常驻 | 每一秒都有信息价值，缺了完不成任务 | 控制条 / 胶囊条 / 窗口顶栏 / 侧栏 / 播放区 |
| P1 按需 | 有显式触发、有显式退出，默认不占布局 | 媒体库浮层、播放队列浮层、字幕/音轨菜单、设置窗、字幕与曲线预览栏、行内「参数」展开 |
| P2 一次性 | 完成即销毁，完成态不残留 | 清空队列的二次确认、连接失败原因行、拖放提示、更新提示条 |

「默认可见」不是 P0 的理由，只是它需要被降层的理由。新增元素必须先在下面两张表里登记，再写代码。

### 13.1 常驻清单：三皮肤 × 元素

高度取 `Tokens.qml` 实测值；`compact` 指宽度低于 `ui.layout.<主题>.compactBelow`（默认 560）。

**控制条容量账本（三皮肤共用，`qml/components/TransportCapacity.qml`）**

同一个按钮在三个皮肤里必须按同一套规则出现或收起，否则用户切皮肤要找一遍。规则只有一条账本：

| 顺序 | 组 | 成本 | 说明 |
| --- | --- | --- | --- |
| 常驻 | 播放 / 后退 / 前进 / 静音 / 设置 / 全屏 | `(ctrlH+8) + ctrlH×5 + spaceM×6` | 永远不收 |
| 1 | 倍速 | `ctrlH + spaceM` | 先付这一档 |
| 2 | 画面比例 | `ctrlH + spaceM` | |
| 3 | 音量条 | `transportVolumeW + spaceM` | 静音按钮与滚轮仍可用 |
| 4 | 音轨 / 字幕 / 章节 | `ctrlH×3 + spaceM×3` | 右键菜单仍有入口 |
| 5 | 媒体库 / 队列 | `ctrlH×2 + spaceM×2` | 右键菜单仍有入口 |

`freeWidth` 由各皮肤自己量，**不用窗口宽度**：行宽 − 两侧内边距 − 常驻动作 − 同行进度条的最小宽度
（`seekLabelW×2 + spaceM×2 + seekTrackMin`）。A 的进度条独占一行所以不占同行；B 给右侧检查器让位但控制条横跨整窗；
C 的胶囊封顶 980，必须用胶囊宽度而不是窗口宽度。后进先出，付不起就停在该档。

**浮层展开位置**：跟随触发按钮所在侧。三皮肤的音轨 / 字幕 / 章节按钮都在控制条右端，菜单贴右下角（右边界留 `spaceXL`×2，底边落在控制条上方），不做窗口水平居中——居中和按钮差出三分之一屏宽，看不出菜单属于哪个按钮。窄窗下左边界夹 `spaceXL`，不得顶出屏幕。

**皮肤 A（玻璃控制条，`transportHeight` = 86，紧凑 64）**

| 元素 | 层 | 高度 | 触发 | 退出 |
| --- | --- | --- | --- | --- |
| 播放/暂停、−10s、+10s、静音、音量 | P0 | `ctrlHL` 30（条高 86） | 常驻 | 窗口关闭 |
| 进度条 + 时间码 | P0 | `seekH` 24 | 常驻 | 同上 |
| 音轨 / 字幕 / 章节 | P1 | 触发器 30，菜单浮层 320 宽 | 点按钮 | 点外部或再点按钮 |
| 媒体库 | P0（≥ `bpWide` 900 时右侧常驻栏）/ P1（窄窗） | 栏宽 355 / 浮层覆盖 | 常驻 / 点按钮 | 拖窄到 900 以下则折叠为浮层 |
| 队列 | P1 | 浮层 | 点「队列」 | 点关闭或外部 |
| 设置 | P1 | 窗 1000×760 级 | 点「设置」 | 点关闭 / Esc |
| 全屏 | P0 | 30 | 常驻 | 退出全屏 |

**皮肤 B（导航顶栏 + 控制条双层，1.2 收紧）**

| 元素 | 层 | 高度 | 触发 | 退出 |
| --- | --- | --- | --- | --- |
| 窗口顶栏（左：品牌 + 媒体库 / 队列两枚**面板入口**；右：窗控。页签不再在这里，设置与全屏已下移。不印文件名——文件名在检查器里已有，印两遍是重复） | P0 | `topBarB` 36 | 常驻 | 窗口关闭 |
| 控制条（seek、时间码、播放、±10s、音量、静音、倍速、画面比例、音轨、字幕、章节、设置、全屏） | P0 | `controlBarB` 52（紧凑 `controlBarBCompact` 44） | 常驻 | 同上 |
| 右侧检查器（头部：当前媒体 / 最近打开两枚**页签**；正文：该页内容） | P0（常驻，占布局宽度） | 宽：宽窗用持久值；窗口窄于 `bpWide` 时按 36% 夹取、下限 224。高按内容自适应，上限 = 窗口高 − 顶栏 − 技术条 − 控制条 − 安全间距 | 常驻 | 常驻（只能切页签） |
| 音轨 / 字幕菜单 | P1 | 浮层 | 点按钮 | 点外部 |
| 设置 | P1 | 窗 | 点「设置」 | 点关闭 / Esc |

分工口径（1.2 起）：**导航与面板入口在顶栏，播放与全站动作在控制条，页内切换在检查器头部**。设置/全屏放在控制条右端是为了三套皮肤同位置——同一个动作不该在 B 里在上、在 A/C 里在下。

**皮肤 C（胶囊条，`capsuleHeight` = 62，紧凑 44）**

| 元素 | 层 | 高度 | 触发 | 退出 |
| --- | --- | --- | --- | --- |
| 播放/暂停、−10、+10、静音、音量、进度 | P0 | 条高 62（紧凑 44） | 常驻 | 窗口关闭 |
| 音轨 / 字幕 / 章节 | P1（紧凑下连触发器一并隐藏） | 触发器 30 | 点按钮 | 点外部 |
| 媒体库 / 队列 | P1 | 浮层 | 点按钮 | 点关闭或外部 |
| 设置 | P1 | 窗 | 点「设置」 | 点关闭 / Esc |
| 全屏 | P0 | 30 | 常驻 | 退出全屏 |

### 13.2 常驻预算（SP2：P0 高度合计 ≤ `min(96, 窗口高 × 10%)`）

900 高窗口的预算上限 = 90。逐皮肤核算：

| 皮肤 | P0 高度合计 | 判定 |
| --- | --- | --- |
| A | 86 | 通过（余 4） |
| B | 36 + 52 = **88** | 通过（余 2，1.2 合并后） |
| C | 62 | 通过（余 28） |

侧栏（A 的媒体库常驻栏）与播放区不计入高度预算，计宽度。

> 2026-12-19（1.2）合并后复核：B 的两层都取令牌（`topBarB` 36 / `controlBarB` 52 / `controlBarBCompact` 44），布局里不再写死高度——1.1.1 的「文档说 52、代码是 84」就是写死常量与令牌各存一份造成的。取 36 是因为窗控按钮 `ctrlH` 32 加上下各 2；取 52 是因为播放键 `ctrlH` + 8 = 40 加上下各 6。两条再往下压会撞到可点区下限，所以 88 是这版能到的最小值，余量只剩 2。
>
> 宽窗实拍复核（2026-12-19）：1440×900 与 900×900 下音轨/字幕/章节三枚按钮都还在（900 宽是 `bpWide` 的临界值，`TransportCapacity` 正好付得起）；660×500 紧凑档按 `compact` 规则收起倍速/画面比例/音量条与轨道三枚，与控制条同排的按钮不互相压。

### 13.3 已知的层归属不一致（按 DPP §7.4 SP7 末条登记）

SP7 要求「各皮肤的层归属必须一致（P0/P1/P2 判定相同）」，高度与内距才允许按皮肤各自登记。当前已无开放条目：

| 编号 | 元素 | 不一致处 | 处置 |
| --- | --- | --- | --- |
| `U-01` | 窗口顶栏 | ~~只有 B 有第二行常驻（52）；A/C 单行，仍导致 B 超 SP2 预算 44~~ **已关闭（1.2）** | B 的两层各留一行但都压到硬下限：顶栏 36 只放品牌与面板入口，页签进检查器头部，设置/全屏进控制条右端（与 A/C 同位置），常驻 88 进预算 |
| `U-02` | 媒体库 | ~~A ≥900 为 P0 常驻栏；A 窄窗 / C 为 P1 浮层；B 为 P0 检查器页签~~ **已关闭（1.1.1，原文与实现不符）** | 实现真相：三皮肤同为 P1 覆盖层（`LibraryPanel.qml`，shell 层），形态按 §1.3 分皮肤（A 352 滑出栏 / B 居中宽面板 / C 76% 抽屉）。同一 P1 内的形态差异不构成 SP7 偏离，文档已改写 |
| `U-03` | 队列 | ~~A/C 为 P1 浮层；B 为常驻检查器页签（P0）~~ **已关闭（1.1.1）** | B 改用壳层同一枚 P1 右侧浮窗（`Main.qml` 的 `queueLoader` 不再按皮肤排除），检查器页签位改放「最近打开」；浮窗打开时 `overlayName = "queue"`，B 的检查器随 `overlayAny` 让位，不叠层 |

`U-02`/`U-03` 已在 1.1.1 关闭（代码 + 证据见 `HANDOFF.md §3.4g`）；`U-01` 关闭前，SP7 在 B 的逐皮肤验收里记为**带偏离通过**，理由与复查触发见 §11。

**面板入口的位置（`P-01`，1.8.0 结案，不再列为开放项）**：A/C 的媒体库/队列入口在控制条右端、走容量账本第 5 档（付不起就收，右键菜单兜底）；B 的在顶栏、不进账本。1.8.0 复核过「B 控制条要不要补第二处」，结论是**不补**，依据是实测账本而不是口味：

| 宽度 | `freeWidth` | 扣掉倍速+画面比例后 | 账本第 5 档需要 | 结果 |
| --- | --- | --- | --- | --- |
| 660 | 140 | 60（音量 118 / 轨道 112 也都付不起） | `panelCost` 72 | 付不起 |
| 900 | 380 | 300 → 轨道 112 后 188 | 72 | 付得起，但此处顶栏已有入口 |

660 宽这一档如果硬塞，先要把倍速与画面比例两枚真动作挤掉，再让轨道三枚付不起——用两个真动作换两个**同窗口已有**的入口，是净亏。所以 B 的顶栏就是这两枚的常驻归属：它 36 高、宽度富余，且与检查器同属「导航」语义（§13.1 B 的分工口径）。**任何状态下同一个入口只出现一处**；矮窗（h < 520）里顶栏仍在，因此也不需要补位。

**矮窗抽屉头部的密度（`P-02`，1.8.0 复核后定为不压）**：C 抽屉在 660×420 下头部（标题行 + 来源页签 + 搜索行）吃掉 0–105，海报墙可用到 352（胶囊带让位边界），墙高 247，正好放下一张 246 高的卡——末排完整、不截断（量测见 `docs/evidence/layout-short-2026-12-21/`）。曾考虑在矮窗把「来源页签」并进标题行省 36px，算过账：并掉后墙高 283，而多出第二行需要 `246 + 8 + 246 = 500`，420 高的窗口怎么压头部都到不了——**省下的 36px 只会变成墙底空白，不多一行内容**，代价是 4 个页签收进「更多」多一次点击。所以 660×420 的抽屉维持「一整行 + 可滚动」，不压头部；要更多海报请把窗口拉高（≥ 660×700 时墙高够两行）。

**矮窗队列浮卡与控制条的距离（`P-03`，同样定为不留白）**：同一高度上队列是浮卡，`dockBottomAt("C", short) = 44 + 12 = 56` 给的是胶囊带顶边，卡底就停在那里——660×420 实测卡底 362.5、胶囊顶 365，只有 2px。看着贴，但与库抽屉（内容自适应、可以留 12px）不同，队列是**固定行高**的列表：补 12px 后视口跨过行边界，末行被切成半截字，比贴边难看。所以队列浮卡不接受额外底距，四行完整优先；判断口径写在走查 `U10`（C + 队列 + 高 ≤440 必须存在）。

### 13.4 控制条三段解剖（三皮肤同构）

容量账本（§13.1）管**谁先收**，本节管**谁在哪**。元素顺序只认三段，从左到右：

| 段 | 内容（固定序） | 宽度行为 |
| --- | --- | --- |
| 左·传输族 | 播放/暂停 → 后退 10s → 前进 10s → 音量条 → 静音 | 固定；音量条在不在由容量档位决定 |
| 中·进度 | `SeekBar`（当前时间 / 轨 / 总时长） | `Layout.fillWidth` 吃剩余宽度 |
| 右·视图与窗口 | 倍速 → 画面比例 → 音轨 → 字幕 → 章节 →（媒体库 → 队列）→ 设置 → 全屏 | 固定 |

两行变体（皮肤 A）：进度独占首行，仍是中段；第二行 = 左传输族 + 弹簧 + 右视图组，
弹簧就是「中段让位」的两行写法。单行变体（B/C）：三段连续。

三条硬口径：

1. **传输族不许被切开。** 音量条与静音跟播放键同族，必须连续、必须一起收——`TransportCapacity` 只按整族算成本，拆成两处就会出现「播放键留下了、音量被收了」的错位。
2. **中段之外不许有第二个滑杆。** 两条滑杆一前一后读起来像时间轴断了一截又续上（1.6.0 的 C 就是音量条紧贴时间码右侧）；音量属于左段，与进度条之间至少隔一枚按钮。
3. **时间码只走 `SeekBar`。** 控制条别处不再写一行 `Text` 显示时间；随时间变化的数字一律 `tokens.fontMono`，且族名的平台差异只写在 `Tokens.qml`（门禁 D13）。

顺序差异的处置（1.6.0 → 方向 4）：B 原来把 `SeekBar` 摆在这一行最左、播放键在它右边；C 把音量条夹在进度条与倍速之间。两条都是「同一套控件在别的皮肤里换个位置」，已按本节归位，A 本来就是基准形态、未动。

实拍对照见 `docs/evidence/controlbar-anatomy-2026-12-20/`。

### 13.5 迷你壳（`miniShell`）：一个窗口的两套容量

迷你模式不是第二套布局，是同一对原生窗（壳 + mpv 视频面子窗）换成 420×236 的几何再换一层壳——换来的是进出迷你不重开文件、字幕与音轨原地不动。正因为只有一块 420×236，它的容量账本必须单独算：

| 部位 | 内容（固定序） | 高度 / 宽度口径 |
| --- | --- | --- |
| 顶部拖拽带 | 无控件，按下即 `startSystemMove()` | `space3XL`（24） |
| 顶部信息带 | 文件名（`fillWidth` + `ElideRight`）→ 队列位置「n / N」→ 上一集 → 下一集 | `ctrlH`（32） |
| 底栏 `miniBar` | 播放/暂停 → `SeekBar` → 退出迷你 | `ctrlH + spaceM * 2`（48） |

四条硬口径：

1. **底栏只许这三件。** 420 宽下 `SeekBar` 的硬下限是 `seekLabelW*2 + spaceM*2 + seekTrackMin` = 240，加两枚 32 按钮与左右边距已经 336——再塞任何控件都会把时间码压成省略或让轨道低于最小值。要加能力走顶部信息带，不走底栏。
2. **底栏不许空闲隐藏。** 退出按钮是迷你窗唯一显眼的出口（Esc 是备用），藏掉就是「这窗怎么关」。画面让位由信息带自己让：它默认 `opacity: 0`。
3. **信息带只在三个时机亮。** 进迷你 1.6s（`miniHead.flashMs`）、标题变化（换片 / 切集）1.6s、鼠标进窗后常亮直到离开 2.5s（`holdMs`）；判定用整窗 `HoverHandler`（不消费点击，不会吃掉「单击播放/暂停」与拖拽带），不用铺满窗的 `MouseArea`。**「鼠标在窗内」与「鼠标在移动」必须分开**：续期信号只能是 `onHoveredChanged` 写的 `miniShell.hovered`，不能是 `onPointChanged`——后者在指针停住时就停止续期，2.5s 后信息带淡出，而切集键 `enabled` 绑的是 `opacity > 0.5`，于是按钮明明在眼前却点不动，要晃一下鼠标才活。
4. **信息带按条件整体出没。** 没有文件时整条 `visible: false`（空态只有底栏，没有「在放什么」可报）；队列 ≤ 1 时队列位置与两枚切集键一起不出现（`multi` 一个条件管三处），信息带本身仍在、只剩文件名。淡出后按钮仍占位，所以 `enabled` 必须绑 `opacity > 0.5`，否则会出现「看不见但点得到」的隐形热区。

细节口径：文件名走 `qml/components/NameText.js::displayName()`，与队列、最近打开同一份剥后缀规则（`S01E01.1080p` 里的点保留）；队列位置用 `tokens.fontMono`（随「秒数类数字一律等宽」的全局口径）；切集键 `buttonSize: tokens.ctrlHS` + `iconSize: tokens.iconM` + `showToolTip: false`（小窗里 tooltip 会盖住半个画面）。

迷你窗里**不显示续播胶囊**：它的锚点在画面正中，236 高的窗里会和「迷你模式：Esc 或再按一次退出」叠成一坨；「从头播放」这种决策回主窗做。

取证：`PALUNE_SHOT_MINI_INFO=1` 把信息带钉成常亮（绕过规则，只拍版式）；`PALUNE_SHOT_MINI_HOVER=1` 或统一写法 `PALUNE_SHOT_PIN=mini-hover` 把「鼠标在窗内」这个**输入**钉成 true（`hideTimer` 仍走真实规则，用来证明悬停不淡出）。CLI 没有鼠标注入，`SetCursorPos`/`EnumWindows` 在工具进程里拿不到 Palune 的窗口，所以真指针这条走不通。走查场景 `S1-迷你信息条A`（`-Only '^S1'`），实拍见 `docs/evidence/mini-info-2026-12-20/`。

### 13.6 控制条常显 / 自动隐藏（`controlZone` + `chromeHideTimer`）

控制条只有两种状态：常显、隐藏。谁说了算必须只有一处：

```
hidden  ← chromeHideTimer(tokens.chromeHideDelay) ← 有文件 且 正在播放 且 常显 且 鼠标不在热区 且 无面板
shown   ← controlZone.hovered（鼠标进热区）／手动 toggleChrome／打开面板
```

四条硬口径：

1. **「鼠标在热区」只算一次。** 热区 `Item` 自己持有 `hoveredRaw`（`HoverHandler` 写）与只读的 `hovered`，`chromeHideTimer` 与亮相逻辑都读 `controlZone.hovered`。不要在计时器条件里直接读 `HoverHandler.hovered`：钉输入钩子只替换得了 Item 上的属性，替换不了别人手里的另一个绑定，结果就是「一处钉得住、另一处照旧」。
2. **隐藏是计时器副作用，不是渲染开关。** 计时器是声明式 `running` 绑定，任一条件变化自动重置；不要改回 `onHoveredChanged` 里手动 `restart()`——启动后从未进入热区时计时器根本不跑，表现为「控制栏永不隐藏」。
3. **暂停态不自动隐藏。** 条件里有 `!player.paused`：暂停时控制条是被需要的，藏掉等于把「怎么继续」藏起来。
4. **隐藏时整层一起走。** 控制条、顶部标题条、窗口按钮同属 chrome，一起隐藏；隐藏态热区仍然在（`Item` 不随 `visible` 掉），所以鼠标扫到底部就能唤回。

取证（这一节的关键）：抓图流程里有一条**强制常显**——抓图前 `setChromeVisible(true)` 并等 60ms 稳定。它的理由是历史教训（播放中 2.5s 自动隐藏，第一版三主题证据全被拍空），代价是它把显隐规则本身盖掉了：不处理的话，无论鼠标在不在热区，抓出来一律是常显版，两张"对照"会一模一样。所以拍规则必须显式关掉这条强制：

- `PALUNE_SHOT_CHROME=auto`：跳过强制常显，让真实计时器决定。
- `PALUNE_SHOT_PIN=chrome-hover`：把「鼠标在热区」钉成 true（只替换输入，计时器照走）。

两条合起来才拍得出对照：同一命令、同一抓图点（播放 10s 后，越过 2.5s 阈值），钉住的那张控制条在、不钉的那张整层消失。实拍见 `docs/evidence/chrome-hover-2026-12-20/`。

**已固化进走查（T 链）。** `tools/qa/run_experience_audit.ps1` 的 `T 控制条显隐` 链覆盖**三个主题**，每个主题一对：`T1/T3/T5-…-钉住热区`（`PALUNE_SHOT_CHROME=auto` + `PALUNE_SHOT_PIN=chrome-hover`）与 `T2/T4/T6-…-静置隐藏`（只带 `auto`），抓图点由 `PALUNE_SHOT_DELAY=10000` 钉在启动后 10s。三套壳层的 chrome 组成不同（A 顶栏 + 两行控制条；B 另有右上文件信息卡与底部技术信息条，共三层；C 是文件名胶囊 + 浮起胶囊控制条），「整层一起走」是三次独立实现，只测 A 等于默认另外两个皮肤没事。四道锁，缺一不可：

1. **场景表静态断言**：逐主题（A/B/C）必须凑齐「钉住 + 不钉」两张且都带 `auto`，抓图点不得早于 `tokens.chromeHideDelay` 的**标准档 2500ms**（2.1 起该值可被用户调到 5s/10s/常显，走查一律用标准档配置跑，档位证明见 `docs/evidence/ui-custom-2026-12-22/`）。
2. **源码静态锁**：`AppController` 里那段强制常显必须仍挂在 `forceChrome` 上。改回无条件执行时，两张图会重新变成同一张，而运行记录照样是 OK。
3. **跑完的像素判据**：同主题两张必须尺寸相同、画面差异 ≥0.5%（实测 A 9.35% / B 17.92% / C 5.03%）。
4. **静置那张整窗全暗**（亮像素 ≤0.02%）。只比差异不够：B 的技术信息条若没跟着走，差异依然有 9% 以上，判据照样通过，而用户看到的是「控件藏了一半」。实测三主题静置图 SHA256 完全相同——都是同一张纯黑。

第 3 条里的「尺寸相同」不是形式要求：第一次跑就抓到 **T1 1440×809 / T2 1440×900** ——「贴合视频比例」的 150ms 异步重试与钉尺寸抢顺序，谁后跑到谁的。现在 `setWindowSize` 之后窗口尺寸终局（`WindowController::m_sizePinned` 拦住后续贴合），同一条命令两次必得同一尺寸。凡是「显式钉住的几何」都不该被异步逻辑改写，这与控制条热区单源化是同一条原则：**一个状态只能有一个决定者**。

抓图延迟大的场景要同步抬等待上限：`PALUNE_SHOT_DELAY=10000` 的场景本来就 10s 才出图，再叠启动遮罩淡出（最多 6s）与落盘，写死 20s 会在慢机上把正常场景判成「未拿到截图」（实测 T1 撞到 20051ms）。现在上限是 `15 + delay 秒数`。

已知取证边界：`--ui-capture` 抓的是 Qt 壳层窗口，mpv 的画面画在独立的子窗上，**不在这张图里**——所以任何"播放中"的证据图，画面区都是黑的。判据只能看控件与时间码，不能看画面内容；要证明"画面还在动"，看时间码在走，不看像素。

---

## 14. 用户自定义的三处（2.2 起）

这一节只写「用户能改什么、改了之后判据怎么保证不崩」，不写实现流水。三处都有同一个前提：**界面颜色不能出现没有判据接手的表达式**。

### 14.1 强调色：一个种子，两档收敛

- **存种子，不存结果**。配置里只有 `ui.accentSeed`（`#rrggbb`，空=皮肤默认）。界面用的强调色是种子按当前明暗**收敛**后的值，不落盘。这样调明暗、换主题都不需要迁移配置。
- **两档，不是一个门槛**（2.2.1 起）：
  - `accent`（文字/图标/描边/进度条）→ 对比度 ≥ `accentMinContrast = 4.5`：字必须先看清。
  - `accentFill`（选中块、开关轨道这类大色块）→ ≥ `accentFillMinContrast = 3.0`：块只要看得见，不必压成墨。
  - `accentFillInk`（压在大色块上的字）→ 回到 4.5 复算，**块放宽了、块上的字没放宽**。
  - 上一版只用 4.5 一档：浅色选蓝被压到 `#467084`、选绿到 `#4e714a`，色相还在、辨识度没了——等于用户选了色也认不出。
- **收敛规则（D17 强制）**：向亮（深色主题）或向深（浅色主题）每档混 5%，直到达标才停；带 `0.05` 余量抵 8 位量化。两档都按同一套混色，只是停手门槛不同。判据还会断言 `accentFillMinContrast` 必须严于 1.0 且宽于文字档——两档写反时直接红。
- **颜色推导只吃 color 令牌**：`_accentTone` 第一参必须是 `accentSeedColor`（`property color`），**不许**传 `accentSeedRaw`（string）。2.2.0 就栽在这里——字符串进函数后 `.r/.g/.b` 全 undefined，NaN 让收敛循环走满 60 步落到兜底值，于是任何种子都被算成浅底纯黑 / 深底纯白，而 Python 侧的数值判据照样全绿。这一条只能由 D17 守「类型」，算不出来。
- **派生令牌必须引用来源**：`accent` / `accentFill` / `accentFillInk` / `accentSeedColor` / `accentHover` / `accentSoft` / `accentFaint` / `accentBorder` / `accentOn` / `floatAccent` / `switchOnTrack` / `switchOnKnob` / `chipActiveFill` / `chipActiveInk` / `chipActiveBorder` / `chromePlate` / `chromePlateEdge` 全部进 D14 派生白名单——**不许写颜色字面量**，**必须引用** `accentSeed` / `accent` / `dark` / `tokens.` / `Qt.` 之一。
- **兜底**：种子非法（非 `#rrggbb`）时逐字沿用上一版字面量（`*Default`），默认观感不许因为「加了自定义」而变化。
- **不许只改一半**：开关轨道、左栏选中块、滑杆填充都吃强调色。新增任何「被强调色染过」的元素，必须同时进白名单，否则就是「强调色改了、开关还是原色」的半成品。

### 14.2 控制条三档：实色 / 着色 / 玻璃

- **三档语义**：实色 = 不透明底板；着色 = 单色半透明；玻璃 = 半透明 + 顶边受光（`ChromeSheen`）。
- **玻璃是伪玻璃**：控制条压在 mpv 原生视频子窗上，QML 拿不到视频像素。真模糊要换渲染路径，属另一件事。文案里不许暗示「模糊」。
- **不透明度下限按明暗分档**：深色 75%、浅色 55%（`chromeOpacityFloor`）。下限的依据是「控制条压纯白画面」的最坏情况：D17 按 `chromePlateBase + 下限` 算底板色，要求底板上的正文 ≥4.5、次要文字 ≥3.0。**改下限必须同时改 D17 的取样**，否则判据还是按旧下限算。
- **实色档恒 100%**：这一项只在着色与玻璃档生效，设置页里显示的百分比读的是**抬到下限之后**的实际值，不是用户拖到的原始值——显示原始值会出现「拖到 20% 但界面没变」。

### 14.3 窗口边界：分层 + 压暗，不描线（内侧受光已于 2.2.3 下线）

叠放（设置独立窗压在主窗上）要能看出边界，但**不许画轮廓线**（用户明确否掉的方案）。两层同时成立才算数：

| 层 | 手段 | 判据 |
|---|---|---|
| B | 立面色分层 `panelElevated` vs 主窗 `bg` | L\* 差 ≥4（实测深 5.3 / 浅 7.0） |
| C | 打开设置窗时主窗压暗 8–12% | `backdropDim` 暗幕 + mpv 亮度偏移；关窗回读用户当前亮度，不加回偏移 |

- **B 的差值必须量出来再落值**，不许目测：`panelElevated` 与 `bg` 靠得太近就没有「浮起来」的意思，过远又像另一个主题。
- **C 的偏移量是 mpv 亮度单位**（观感 8–12% 对应 `-22`）。恢复走回读，因为用户可能在设置里改过亮度；加回偏移会叠两次。
- **A 档（设置窗顶部 24px 内侧受光 `panelTopLight` → 透明）已下线**：真机上那道渐变被读成「窗口里面脏了一块阴影」，而不是「上缘受光」（2026-12-23 用户实测）。设置窗改成纯平面 + B/C 两层，边界靠底色差和主窗压暗读前后关系。
- `panelTopLight` 令牌保留，只服务控制条「玻璃」档的顶边受光（`ChromeSheen`）——那是用户显式选的样式，不随这条一起删。

---

## 15. 设置页行制度（2.2.4 起）

设置页只回答一件事：**一行一个配置项，右边缘只有一条**。三个判据同时成立才算合规。

| 判据 | 取值 | 为什么 |
|---|---|---|
| 行高 | `tokens.ctrlH`（32），由行内 `RowLayout` 定，不由右侧控件隐式高定 | 2.2.3 之前开关行 20、按钮行 40，同页行距在 28/40/48 之间跳，读起来像几组不同的表 |
| 控件列右缘 | 全页同一条（内容区右边缘） | 动作按钮贴左 + 「清除」贴右＝一页两条动作列，眼睛要来回找 |
| 破坏性动作 | `PillButton.danger`（红边红字，`tokens.danger` / `dangerHover`） | 与「保存并连接」同形的「删除连接」，误点代价不可逆 |

- **竖向居中，不顶部对齐**：标签组与控件组都 `Qt.AlignVCenter`。行内控件高度不一致时（如「截图目录」两个按钮），对齐基线比对齐顶边更稳。
- **表单是例外，但只例外一处**：媒体库表单的输入框左缘与胶囊共用同一条列（`Layout.preferredWidth: 64` 的标签 + `spaceM`），标签字号与颜色取 `tokens.text` / `fontM`，与 `SettingRow` 一致——不许出现「表单标签比设置项标签浅一档」。
- **状态文案跟着它的动作**：「尚未检查更新」这类文字描述的是相邻按钮的结果，必须与按钮同一行、同一栏；独占一行横铺会被读成另一段的说明。
- **隐藏控件不占位，但会漏一个间距**（Qt 行布局既有行为）：库未开启时「重建媒体库索引」隐藏，那一组右缘短 3px。这类残差**不进代码**（不做占位骗术），进 release notes 的已知限制。