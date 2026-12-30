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
| `menuW` | 264 | 应用内右键菜单宽度（主窗与队列行共用，4.9.0 T-82） | 行高 `rowH`；勾选位 `iconM`+`spaceS`，子菜单箭头 `iconS`；最长项「打开路径或地址…」在 264 下不挤 |
| `menuMaxRows` | 16 | 右键菜单最多显示行数，超出滚动（4.9.0 T-82） | 乘 `rowH` 得 480；只夹窗口高度时 35 项主菜单会顶满整窗、与光标脱钩，16 行让菜单仍落在光标处 |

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
- 窗口圆角只有一个来源：`ThemeRegistry::windowRadius`，取值只能是**系统真在画的两档**
  （`radiusS` 8 / `radiusXS` 4），且三套皮肤取**同一档**：4.9.0-beta12 起统一 `ROUND` 8。
  理由见 §5.1：外框弧要抗锯齿就只能让 DWM 画，而 DWM 只有 `ROUND`（逻辑 8）与
  `ROUNDSMALL`（逻辑 4）两档，写 12/18 屏幕上照样是 8——4.9.0 之前的 A12/B8/C18 是"写了不算数"的档位。
  **外框不承担皮肤识别**：让 B 走小档，实机上读作「同一个窗口换个布局窗角就小一圈」；
  皮肤区别只落内层令牌（面线、控制条形态、检查器列宽）。D8c 现在判「三套出现两个档位就红」。
  设置窗不再维护第二张表。QML 不读这个值去自绘窗口外框，只用于需要与原生裁切对齐的面。
- **贴窗缘的表面，圆角取窗口圆角本身，不做减法**（4.9.0-beta10 起）。顶栏、控制条、右侧队列面板都是「窗口的一块面」：`radius: win.windowRadius`。旧减法在缝一变大就塌（A 8−8=0、B 4−12 夹成 0、队列卡片档 8−4=4 在 2 倍屏读作没画角）；半径等于窗口圆角时内层弧落在窗口弧内侧，不会鼓出。只有**浮在画面上的卡片/提示框**才继续 `tokens.concentric()`。R2/R4/R7 把这条变成红。
- **控制条是浮在画面上的卡：四周都留 `spaceM`，四周都画 1px 描边**（4.9.0-beta20 起，T-109）。左/下贴 `spaceM`，右端 = 左缝同值（不让位 `spaceM`、让位 `让位带宽 + spaceM`，走 `LayoutMetrics.chromeRightGap`），圆角取窗口圆角本身，描边走 `tokens.stroke` / `tokens.border`，上缘那条 hairline 退场（描边已表达边界，两条会叠成双线）。**判据是「缝的分布」，不是「有没有缝」**：只在底边留一道缝，它横贯整窗、两端接到窗角，加上浅色底板截在它上面——读作「窗口底部一条黑线」（beta13 因此把缝归零，T-99）；四周一致留缝时，它是卡片四周的一圈底——读作「卡片浮在画面上」（beta20 因「间距没了」改回，T-109）。两次改的都是同一个量，差别只在缝是「一条」还是「一圈」。缝里露出的是画面本身（T-74 单窗管线，`VideoHost` 铺满整窗），不是窗口清屏色，所以不会出现「窗底色带」。C 的浮起胶囊不在此列，它的落差是形态本身。R3/R4/R9 把这条变成红。
- **窗顶到 chrome 内容只有一条线：`chromeTopInset` = 8**（4.9.0-beta14 起，T-100）。窗顶是窗口的一条边，不分皮肤、不分有没有在放片：品牌字、标题、窗控三键的顶边一律取 `tokens.chromeTopInset`，**不许再用「条高减控件高除以二」在各自的条里居中算**——同一个窗顶曾量出四个值（A 34、A 空态 16、B 2、C 16；2 倍屏设备像素 68/32/4/32），开关媒体库就跳 18px。字号不同的字与按钮共用一条中心线（`chromeTopInset + ctrlH/2`）而不是各自顶对齐。B 顶栏因此 36 → 48，浮起身份只由底部胶囊承担。R10 把这条变成红。
- **贴窗的角要由面板自己画，且只画贴窗的那几个角**（4.9.0-beta11 起）。覆盖式大面板（媒体库）上/右/下贴死窗缘，`radius: 0` 等于把角的大小交给窗外的 DWM：最大化、清 Region、或任何 DWM 不裁的场合，面板就是四角笔直的板子。做法是给贴窗的两个右角写 `topRightRadius` / `bottomRightRadius: win.windowRadius`（三套都是 8），左缘两个角保持直角——左缘是压在画面上的直缝，切了就是缺口。半径等于窗口圆角时面板弧与窗口弧重合，既不鼓出窗角，也不再依赖合成器。R8 把这条变成红。
- **缝的定位、尺寸扣减、取值条件都只能有一处**（4.9.0-beta15 / beta19 起，T-101 + T-108）。离窗缘留几条缝只由 `dockInset` 决定：`rightMargin`、`dock.y`、`usableHeight` 三处都读它，谁改定位就必须同时改扣减（T-101：只改定位没改扣减，A 上缝 4、下缝 12，读作「底部间距明显不一样」）。**取值还看有没有画面**：缝里铺的是让位带底色——有画面 = `stageVideo`（#0b0c10），没画面 = `stageIdle`（#eceef2），后者与面板面 `layerPopover`（#ffffff）只差 18 级，实机读作「描边外面还有一圈白底」。所以没有画面可浮的时候不浮（缝 0），有画面时给回 `spaceM` 8（缝 4 让卡片贴死窗缘，读作「间距被去掉了」）。注意这条缝在**面板右缘与窗缘之间**，画面接缝仍是「画面右缘 = 面板左缘」，不开凹口。Q8/Q9 把这条变成红。
- **松手之后显示的是「要去哪」，不是「现在在哪」**（4.9.0-beta16 起，T-103）。进度条（以及任何「拖一下、等后端追上来」的控件）松手瞬间不能把显示交还给后端读数：`position` 要等 seek 解码到位才变，交还的结果就是先弹回旧值、再跳到落点，读起来是「拖完卡一下」。做法是记下落点并停在落点，等后端追上来（容差 0.35s）或超时（4s）再交还；三档优先级「拖动 > 待落定 > 实时」只在一个 `.js` 里判，填充、滑块、时间标签同源。拖动期间时间标签也必须跟指针走——标签停在后端读数上，是「不跟手」的另一半。`tst_seekscrub` 与 `--seek-scrub-probe` 把这条变成红。
- 窗口形状的**唯一落笔点**是 `src/window/SurfaceShape.h`：调用方只声明「四角半径 + 是否右直角」，
  用 DWM 还是原生 Region、要不要先关 DWM、Region 怎么拼，全部只在那一个文件里决定。
  各窗口文件里**不允许**出现 `CreateRoundRectRgn` / `SetWindowRgn` / `CombineRgn`
  （`tools/ci/check_catalog.py` 的 C7 判红）。
  为什么收敛：这两个机制是两套半径不同的掩码，交给各窗口自己判断，开合侧栏 / 切皮肤 / 换 DPI
  时就必然漂移——窗角跳一下、一边圆一边直、换个窗口又冒白边。收敛后改窗角只改一处，所有窗口一起变。
- **形状怎么自证**：`PALUNE_SHOT_RGN=<路径>` 会把每个窗口的机制与四角半径读回来落成一行文本
  （`SurfaceShape.h` 的 `sampleSurfaceShape`）。4.9.0-beta8 起圆角常态没有 Region——
  行里写「形状=DWM(无 Region，弧由合成器画) DWM偏好=ROUND 8」；Win10 兜底时写
  「形状=Region 兜底 TL/TR/BL/BR=…」。**这条只报机制，报不了"弧滑不滑"**：
  两种机制都不改 QML 场景，`--ui-capture` 也拍不到窗角，所以抗锯齿与否另由
  `tools/qa/capture_window_corner.ps1` 抓桌面像素判，判据落在因果上：装了 Region 判硬边
  （二值掩码必有台阶）、没装 Region 且 DWM 偏好是 ROUND/ROUNDSMALL 判抗锯齿（弧由合成器画）；
  角部像素读数（44×44 里多少行边缘出现中间色）只作旁证打出来，不当判据——
  它随窗面内容与背后桌面一起变（同一台机实测颜色数 25～227、中间色行占比 53%～90%），
  拿它卡阈值会误判。角部原图同时落盘，要人眼确认就看那张。
  两条一起看才算取证。
  为什么要读回：形状有两个来源，肉眼只能靠用户截图发现，而整屏截图在 DWM 开启的 Windows 上
  抓不到别的窗口（`QScreen::grabWindow(0)` 只回桌面背景层）。读 Region 与 DWM 偏好不依赖合成通道。
- **接缝怎么自证**：`PALUNE_SHOT_GEOM=<路径>` 沿**可视子树**列出每个带 `objectName` 的表面的
  `x / 右缝 / 宽 / 高 / y / 是否可见`（逻辑像素，右缝 = 窗宽 − x − 宽）。判据按条的**类型**分三型：
  浮起条左右缝同值；通栏条左端贴窗缘、右端贴面板左缘；居中条中心 = 画面区中心。
  三型都要读运行期——左缝和右缝在源码里往往不是同一个符号（A 的右缝藏在
  `LayoutMetrics.chromeRightGap` 函数内部），静态比对判不了。
  两个必须知道的坑：①要用**可视子树**（`childItems()`）而不是 `QObject::findChildren`，
  布局是 `LayoutHost` 造出来再 `setParentItem()` 挂的，只建立 item 父子不动 QObject 父子；
  ②窗口**不能最小化**跑，渲染循环降频后 `Behavior` 动画不推进，读到的是中间帧。
  面板 `reveal` 也不许写成 `property real reveal: want ? 1 : 0` 去驱动 `Behavior`——
  binding 每次重算都把目标重赋一遍，动画永远差几像素收不了尾（`check_chrome_seam.py` 的 S3 判红）。
  为什么不靠截图：DWM 开启时 `QScreen::grabWindow(0)` 只回桌面背景层，拿不到别的窗口
  （2026-12-26 实测两次输出字节完全相同，都是同一张壁纸），`--ui-screen-capture` 在
  Windows 上对窗口内容无效；`--ui-capture` 又只截客户区，贴窗缘的接缝根本不在图里。
  QML 表面的 radius 目前仍只能读源码（T-47）。

### 5.1 窗口外框：交给系统，QML 不自绘

| 平台 | 圆角 | 边框 | 说明 |
| --- | --- | --- | --- |
| Windows 11 | `DWMWA_WINDOW_CORNER_PREFERENCE`：`ROUND`（8）或 `ROUNDSMALL`（4） | `DWMWA_BORDER_COLOR = DWMWA_COLOR_NONE` | 三个 DWM 属性必须一起下发：圆角偏好 + `DWMWA_USE_IMMERSIVE_DARK_MODE` + 边框色（一律关掉）。**DWM 接管时必须清掉 Region**，形状只能有一套掩码；两套半径不同的圆角会在四角内侧留下 1px 透明缝（浅色桌面上就是白边）。DWM 画弧带抗锯齿，这是唯一一条能拿到平滑窗角的路径 |
| Windows 10 | 无系统圆角 | 无 | 回退：`CreateRoundRectRgn` + `SetWindowRgn` 裁切（**二值掩码、硬边、无抗锯齿**），半径取 `windowRadius`；此时不要再设 DWM 圆角 |
| macOS | 跟随系统窗口圆角 | 系统 | 不做 Region 裁切；无边框窗口没有系统圆角时保持直角，这是平台限制，不自绘补 |
| Linux | 无系统圆角 | 无 | 回退同上：不做自绘圆角描边，窗口直角 |

约束：

- **DWM 只替带系统框样式的窗口画弧**：裸 `WS_POPUP` 上 `DwmSetWindowAttribute` 会
  "接受设置但不画弧"（读回 2=ROUND，屏幕四角见方，4.9.0-beta2 就栽在这里）。
  所以两个顶层窗都要补 `WS_THICKFRAME` 并接管 `WM_NCCALCSIZE`/`WM_NCPAINT`/`WM_NCACTIVATE`：
  主窗在 `OverlayWindow`（还要 `WM_NCHITTEST` 保留贴边缩放），设置窗在 `SettingsWindow::nativeEvent`
  （定尺寸窗，`WM_NCHITTEST` 一律回 `HTCLIENT`，边缘不给缩放命中）。
  样式不在就老实回 Region 兜底——`SystemChrome.h` 的 `dwmRoundableStyle` 判这一条。
- **外框弧的取值受系统约束**：`ROUND`=8、`ROUNDSMALL`=4，没有第三种带抗锯齿的半径
  （逐像素 alpha 的分层窗要和 GPU 视频直出打架，已判死）。想要更大更小的弧只能牺牲平滑度，
  已定：平滑优先，皮肤区分不放在外框。
- QML 里**不允许**出现窗口级 `border` / `radius: win.windowRadius ± n`。窗口外框只有系统一层，
  应用内面板、按钮、输入框保留自己的圆角。
- 透明覆盖窗与视频面的分工（4.9.0 单窗化）：画面与面板在同一个窗口的同一帧里，
  形状只有一套。历史包袱已清：4.3.5 的「视频窗右两角直角」是两窗模型下防桌面透底的补丁，
  单窗之后继续压直角只会让开面板时窗口右侧变方（beta1 实测反馈）。
- 静态检查 D8–D13（`tools/ci/check_design_tokens.py`）拦住：窗口圆角越档（只许 8/4，
  且令牌值必须与 `SystemChrome.h` 的常量同源）、设置窗另起一张表、
  同一组件并存两档圆角、窗口圆角做偏移、动效时长与曲线裸写、字体族裸写。
  机制侧另由单测 `tst_surface` 钉住「想要 12 也只画 8」「无框样式必须回退」。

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
2. **不做强调色档与圆角档**：D14 要求每个颜色令牌写 `dark ? 深 : 浅` 两个字面量，令牌变成表达式后没有字面量可判；D8 要求窗口圆角取阶梯值，令牌变表达式后阶梯为空、判据静默失效。要做得先改判据，属另一件事（原 FEATURE-GAP 已移出仓库，见 `docs/HISTORY.md`）。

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

**焦点环的实现口径（4.9.0 / T-80）**：上表「只在键盘 Tab 时出现」以前只是愿望——五个控件各自拿 `activeFocus` 改自己的 `border.width`，而点击处理器里又 `forceActiveFocus()`，于是鼠标点过的键永久挂一个 2px 强调环，并且和控件自己的 1px 描边抢同一条边。现在统一走 `qml/components/FocusRing.qml`：

- 出现条件 = `activeFocus && uiState.focusRingArmed`；`focusRingArmed` 由窗口事件过滤器写（指针按下 → false，按键 → true），主窗与设置窗各一处，QML 只读；
- 环是独立一层、`Behavior on opacity` 淡入（`motionDur2`），不参与布局、不改控件描边；
- 五类可聚焦控件（IconButton / PillButton / LinkButton / SettingSelect / SettingSwitch）必须挂它，`tools/ci/check_focus_ring.py` 的 F1～F5 守着，少一处即红。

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
| D8 | 窗口圆角只有一个来源：`ThemeRegistry::windowRadius` 的返回值只能是系统真画的两档（`RadiusTokens::s`=8 / `RadiusTokens::xs`=4），且必须与 `SystemChrome.h` 的 `kDwmCornerLogical`/`kDwmCornerSmallLogical` 同值，三套不得全占同一档；`SettingsWindow` 不得另起一张表 |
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

## 11. 归一化偏差清单

> 本节记录 2026-12 一次全站归一化时逐项列出的偏差与处置（约 280 行），已移出仓库（原 DESIGN-SYSTEM-normalization-log.md），取回方式见 docs/HISTORY.md。
> 现行偏差判据一律走门禁（check_design_tokens.py 的 D14/D17 与 check_qml.ps1），不再维护人工清单。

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

`U-02`/`U-03` 已在 1.1.1 关闭（代码 + 证据见 `docs/HISTORY.md` 索引的 HANDOFF 存档）；`U-01` 关闭前，SP7 在 B 的逐皮肤验收里记为**带偏离通过**，理由与复查触发见 §11。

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
| 右·视图与窗口 | 倍速 → 状态提示带 → 画面比例 → 音轨 → 字幕 → 章节 →（媒体库 → 队列）→ 设置 → 全屏 | 固定；状态带在 A/C 出现，B 由右侧检查器承担 |

两行变体（皮肤 A）：进度独占首行，仍是中段；第二行 = 左传输族 + 弹簧 + 右视图组，
弹簧就是「中段让位」的两行写法。单行变体（B/C）：三段连续。

三条硬口径：

1. **传输族不许被切开。** 音量条与静音跟播放键同族，必须连续、必须一起收——`TransportCapacity` 只按整族算成本，拆成两处就会出现「播放键留下了、音量被收了」的错位。
2. **中段之外不许有第二个滑杆。** 两条滑杆一前一后读起来像时间轴断了一截又续上（1.6.0 的 C 就是音量条紧贴时间码右侧）；音量属于左段，与进度条之间至少隔一枚按钮。
3. **时间码只走 `SeekBar`。** 控制条别处不再写一行 `Text` 显示时间；随时间变化的数字一律 `tokens.fontMono`，且族名的平台差异只写在 `Tokens.qml`（门禁 D13）。
4. **状态提示带只说非默认，且一种事实只说一遍（4.5.0）。** 每一枚胶囊对应一种「与默认不同」的事实——字幕该有却关着、当前不是首条音轨、这条片源没启用硬解；默认态一个字都不显示（倍速 1x、字幕正常、硬解开着），否则条上会挂四五枚读数，比不说更吵。判据只写在 `PlayerState::chipKeys()` 一处，组件只翻文案、只派发动作（门禁 C10-6a）。**皮肤差异是结构性的，不是偷懒**：B 的右侧检查器本来就常显「音轨 / 字幕 / 解码」三行，控制条再摆一遍就是同一事实说两遍，还会白占一个画面比例按钮的钱——所以 B 传 `capacity.chips = false`，A/C 才有这条带。宽度按「一枚」「第二枚」分开点票（`statusCost` / `statusMoreCost`），付得起第二枚才给两枚，付不起就只留最要紧的那一枚。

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

**贴边吸附（4.6.1 起，`src/window/PipSnap.h`）。** 迷你窗拖到屏幕边缘附近停手后自动贴边，四条口径：

1. **只在迷你态生效。** 主窗有自己的系统 Aero Snap（`WS_THICKFRAME` 命中），再叠一层会和贴边手势互相拉扯。
2. **阈值 24 = 迷你窗默认边距。** 与「默认落右下角留 24」同一个数，用户把窗推到「平时它自己待的位置」附近就该吸附。横竖独立判定。
3. **只改位置，不改尺寸。** 窗比可用区还大时原样返回，不做任何夹取。
4. **停手 220ms 才计算。** 拖动过程中位置每变一次就重启计时，否则一路拖一路吸，手感是「被拽」。

读数参考（640×480 屏 / 可用区 640×432）：贴右下 6px → `220,196`；中央 `100,100` 原地不动；距右下 60px 原地不动；贴左上 10px → `0,0`；只贴左边 8px → `0,60`（纵向不动）；全程 `420×236` 不变。

**任务栏缩略图三键（4.6.1 起，`src/window/TaskbarThumbs.*`）。** 悬停任务栏缩略图露出「上一集 / 播放暂停 / 下一集」，三条口径：

1. **三键不是第二条播放路径。** id `1/2/3` 一律派发到 `WindowController::action()`，与键盘 `P` / `Space` / `N` 同一入口；任何绕开 `action()` 的直连都要判红。
2. **图标手绘，不读 svg。** 出包有「安装树白名单 + PE 导入表」双门禁，为了四个字形引入 imageformat 插件等于多一条运行时依赖。颜色按系统明暗主题取。
3. **挂不上就是没有。** 系统过旧、任务栏自动隐藏、窗口还没进任务栏都只记一条 info，界面不提示、不留空壳；跳转列表（最近文件）按既定口径挂账。

### 13.6 控制条常显 / 自动隐藏（顶带 + 底带，两只计时器，4.9.0 拆带）

chrome 分两条带各管一段：**顶带**（标题条 / 右上三键）、**底带**（控制条）。两条各有一个 visible 与一个 0..1 reveal，谁说了算必须只有一处（每带一处）：

```
顶带 hidden ← chromeHideTimerTop(tokens.chromeHideDelay)    ← 有文件 且 正在播放 且 常显 且 !topZone.hovered    且 无面板
底带 hidden ← chromeHideTimerBottom(tokens.chromeHideDelay) ← 有文件 且 正在播放 且 常显 且 !controlZone.hovered 且 !chromeBarHovered 且 无面板
shown(顶/底) ← 对应热区 hovered ／ 手动 toggleChrome ／ 打开面板（这两条整窗入口一次写两条带）
```

五条硬口径：

1. **「鼠标在热区」只算一次。** 热区 `Item` 自己持有 `hoveredRaw`（`HoverHandler` 写）与只读的 `hovered`，两只计时器与亮相逻辑都读各自那条的 `.hovered`。不要在计时器条件里直接读 `HoverHandler.hovered`：钉输入钩子只替换得了 Item 上的属性，替换不了别人手里的另一个绑定，结果就是「一处钉得住、另一处照旧」。
2. **隐藏是计时器副作用，不是渲染开关。** 计时器是声明式 `running` 绑定，任一条件变化自动重置；不要改回 `onHoveredChanged` 里手动 `restart()`——启动后从未进入热区时计时器根本不跑，表现为「控制栏永不隐藏」。
3. **暂停态不自动隐藏。** 条件里有 `!player.paused`：暂停时控制条是被需要的，藏掉等于把「怎么继续」藏起来。
4. **两条带各走各的（4.9.0）。** 单条计时器只排除自己那条热区，到点用 `cursorInTopBand` / `cursorInBottomBand` 做几何兜底；聚合值 `chromeVisible` / `chromeReveal` 降级为派生（OR / max），由 `UiStateStore::syncChromeAggregate()` 一处写且只在真翻面时发信号——跟着每帧动画发信号会让三套布局每帧重算。整窗入口（`setChromeVisible(bool)`、`toggleChrome`、全屏、最小化恢复、抓图强制常显）语义仍是「一次写两条带」。判据：`tst_settings` 的 `uiStateChromeBandsAreIndependent` + `check_chrome_hover.py` D2（两只计时器互不引用对方热区，改回去变红）。

取证（这一节的关键）：抓图流程里有一条**强制常显**——抓图前 `setChromeVisible(true)` 并等 60ms 稳定。它的理由是历史教训（播放中 2.5s 自动隐藏，第一版三主题证据全被拍空），代价是它把显隐规则本身盖掉了：不处理的话，无论鼠标在不在热区，抓出来一律是常显版，两张"对照"会一模一样。所以拍规则必须显式关掉这条强制：

- `PALUNE_SHOT_CHROME=auto`：跳过强制常显，让真实计时器决定。
- `PALUNE_SHOT_PIN=chrome-hover` / `chrome-top-only` / `chrome-bottom-only`：把「鼠标在热区」钉成 true（只替换输入，计时器照走）；后两者只钉一条带，另一条必须拍到空的。两条合起来才拍得出对照：同一命令、同一抓图点（播放 10s 后，越过 2.5s 阈值），钉住的那张在、不钉的那张消失。实拍见 `docs/evidence/chrome-hover-2026-12-20/`。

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

## 16. 滚动视口边界（4.6.1 起）

任何纵向可滚区域（设置页内容列，以及以后新增的同类视口）的上下缘必须是**淡出**，不能是 `clip` 的硬边。滚到中间时视口上缘露出上一屏卡片的半截，是这条判据要拦的东西。

| 判据 | 取值 | 为什么 |
|---|---|---|
| 收边高度 | `tokens.spaceXL`（16） | 设置行正文行高约 16：12px 只能把半截字压到六成，仍读得出「这行还在」 |
| 收边曲线 | 贴边 40% 全遮 + 后 60% 淡到 0（下缘镜像） | 纯线性淡出时贴边那行仍有约六成可见，看着还是半截卡 |
| 出现条件 | 该侧还有内容可滚（`contentY > 0` / 底部余量 > 0） | 静止页面上不许有常驻遮罩——那不是边界，是一层雾 |
| 底色来源 | 视口真正压住的那一层（独立窗口 `panelElevated`，浮层 `layerCard`） | 换一个色阶会在上下缘留一条比卡片更亮/更暗的带 |
| 右缘让位 | 让开浮在视口右缘的滚动条（`tokens.spaceM` = 8） | 收边不该把滚动条的头削掉一截 |

- **边界靠底色，不靠加亮或描边**：2026-12-23 的顶部 24px 内侧受光（`panelTopLight`）在真机上被读成「窗口里脏了一块阴影」，已下线（§14.3）。收边是同一条道理的反面用法——用与底色同源的色去**藏**内容，而不是往界面上加一层可见的亮/暗。
- **判据要能被证伪**：取证用 `PALUNE_SHOT_PIN=settings-scroll`（滚到 0.36，落点切在布局卡带上）与 `settings-scroll-deep`（0.62，切在正文行中间）定位；`settings-nofade` 关掉收边、在同位置拍对照。拿不出「关掉就露残片」的同位置对照，就只能证明「看起来还行」，不能证明判据在管这件事。

## 17. 播放队列（4.6.1 起：自由编辑 + 来源标记）

队列的顺序属于用户，不属于来源。剧集序列打开时只给一条**来源标记**说明「这份顺序最初从哪来」，不把增删排序锁死：点了没反应的按钮是最难解释的界面。

| 判据 | 取值 | 为什么 |
|---|---|---|
| 来源可见 | 来源条 `queueSourceBar`：`来自媒体库 · <剧名>` | 用户得知道这份顺序不是自己排的 |
| 编辑不被门控 | 增删 / 拖动 / 排序在任何来源下都可点；`queuePanel.locked` 不得回潮（`check_queue_dock.py` Q5） | 4.3.0 的锁定态已退场，回潮就是「点了没反应」 |
| 摘标记出口 | 来源条上「摘掉来源标记」→ `queue.adoptManual()` | 用户要能把这串变成自己的一份 |
| 换集不重建 | 同剧再点另一集只改当前项，不重排已有顺序 | 队列是用户的东西，换集不重置 |

- **文案跟着事实走**：4.3.0 的来源条写「为什么不能改」，4.6.1 起必须写成「现在可以随意增删和拖动」——留住旧文案等于界面在骗人。
- **判据要能被证伪**：Q5 的红验证是把 `queuePanel.locked` 塞回 `QueuePanel.qml`（写进注释即可命中），门禁必须报「锁定态应已退场」。
- **显示逻辑：开关位与显示位分开存**（4.9.0-beta17 起，T-105）。开关位 `ui.queuePinned`（持久，控制栏按钮 / 面板图钉 / 菜单同源）= 用户要不要；显示位 `queueDockOpen` = 此刻在不在。一个布尔同时当两者，必然出现「按钮亮着面板不在」「点一下变再开一次」。开关关着时右缘悬停、面板悬停、键盘焦点一律不许让它出来，否决只写在 `QueueDock.shouldShow()` 第一分支，不许各入口各写一遍。
- **显式打开的停留窗与唤出入口**（同起）：点按钮那一刻指针在底部按钮上，没停留窗（`queueOpenStickyMs` = 2500）会被自己的收起规则在 700ms 后收掉，指针进面板即清零。唤出动作要挂在输入属性变化上、不许塞进 `HoverHandler`（塞进去会「真实指针能唤出、钉住输入唤不出」）；右缘热区 y/高由 `QueueDock.edgeBand()` 算，不吃上下两条 chrome 带。判据：`tst_queuedock`（16 面穷举 + 停留窗）、`--queue-dock-probe`（九步，含 `edgeZone`）。

## 18. 媒体库检索与跨源去重（4.7.0 起）

库里有服务器条目时，「搜得到」不算完：筛完的那一屏必须能自证每条为什么命中，本地与服务器同片必须只出一条。

| 判据 | 取值 | 为什么 |
|---|---|---|
| 筛选形态 | 三档下拉（`MetaFilterMenu`）：「全部类型 / 全部年份 / 全部演员」，`全部` 固定第一项 | 类型十几项、年份跨十年、演员更长；摊成一排标签会把工具行折成三行（A 布局 352px 侧栏首当其冲） |
| 筛选值可见 | 选中后药丸换成该值并点亮，行尾出现「清除筛选」 | 列表变短时用户第一反应是「我的文件呢」，不给当前值等于让人怀疑数据丢了 |
| 命中可核对 | 海报副行必须写出 `年份 · 类型`（类型最多两个），演员进悬停提示 `主演：…` | 只给会动的控件、不在条目上写维度，筛选结果无法核对 |
| 选项来源 | 从当前页签 `visibleItems` 收集，去重排序（年份倒序）；一个值都没有时整行不出现（`hasMetaFilters`） | 纯本地目录没有元数据，摆三个永远空着的下拉就是无效操作（EX-04） |
| 去重时机 | 先跨源去重，再类型筛选、元数据筛选、搜索、排序 | 顺序反了会让同片两次参与筛选与计数（标题旁的数字虚高） |
| 去重口径 | 只合并 `movie`；键 = 归一化标题（去扩展名 / 清晰度与来源标记 / 括号内容 / 分隔符）；保留服务器那条并标「本机也有」 | 剧集按「剧名+季集」另有分组，混进标题键会把不同集并成一条 |
| 最近观看排序 | 第四档 `recent` 只按 `lastPlayedMs`；本地条目没有这一列，恒 0 排在后面 | 不拿文件修改时间冒充「看过」——那是两个事实 |
| 检索维度 | 标题 / 文件名 / 演员 / 类型 / 年份（年份按字符串精确匹配） | 收了这几列却不给搜，等于白收 |

- **服务器没给就留空，不猜**：年份为 0、类型为空时副行不写这一段，也不从文件名里抠「2024」补上。猜错一次，整列筛选就没人信了。
- **判据要能被证伪**：取证通道 `PALUNE_SHOT_META=1` 塞三部带元数据的服务器电影（动画 2024 / 剧情 2019 / 科幻 2024）+ 一条与第一部同名的本地条目；截图用 `--ui-actions metaFilter:genre=动画` 与 `metaMenu:genre` 停在「筛选中」与「下拉展开」两屏。红验证有两条：摘掉副行的年份/类型 → 筛选后列表变动无法核对；摘掉 `dedupeCrossSource` → 同片出两条、标题旁计数从 3 变 4。

## 19. 几何与形态的六处定论（4.8.0 起）

这几条长期挂在「待定论」里：不改像素也能定，改错了要重拍整套取证图。下面写的是取值与理由，读数来自 `Tokens.qml` 与 `SettingsWindow.cpp`。

| 判据 | 取值 | 为什么 |
|---|---|---|
| 缝与内层圆角 | 缝 ≥ 窗口圆角时内层取**直角**（`concentric` 退化为 0）。B 底条缝 12、窗口圆角 8 → 直角板 | 圆角 8 的窗口在 45° 处边线内收 2.34px（\(8 \times (1 - 1/\sqrt{2})\)），缝 12 早已把内层让进直边区；缝内再补圆角会让玻璃高光在四角外翻，且与「间隙 ≥ 圆角」这条唯一规则冲突 |
| 窗缘缝的值 | B 底条 12 不动（与右列 12、`spaceL` 同值），不再追 8 | 收到 8 既不改变直角结论、也不消掉那 2.34px，只会让 B 同一窗口里出现两种缝 |
| 浮窗档的外缝 | 卡片档（`float`）四周 `spaceM` 缝里**必须是画面像素**，不是桌面色；有画面时读成深色环属设计口径 | 缝是「浮窗离开窗缘」的唯一物理证据；填成卡片底色等于把卡片档做成通栏档 |
| 覆盖面板与窗控三键 | 媒体库覆盖/滑出面板打开时，三皮肤一律收起窗控三键 | 三键压在抽屉标题行上只能靠换色掩盖重叠；面板自带「关闭」，Esc 与露出的 1/10 也能收，关窗退到「先收面板」与另两皮肤一致 |
| 设置窗宽度 | 上限 = 各主题设计宽 ×1.25（A 1280 / B 1350 / C 700）；内容块按设计宽居中（`padH`），宽窗只加两侧留白 | 高分屏上音轨映射、链路图这类长行需要更宽的窗口；内容块跟着变长会把行内弹簧拉成「一行横跳半屏」 |
| 队列来源条出口 | 带字胶囊「改为我的顺序」，不用图标 | 它换的是队列的来源语义，一个 `edit` 图标承担语义变更太轻，不悬停没人知道点下去会怎样 |
| 入口顺序 | 媒体库 → 播放队列 → 设置 → 全屏，三皮肤一致，**不随全屏/窗口态改顺序** | 全屏下两个面板入口由容量规则（`showPanels = !compact && …`）保证可见；按模式改位置断的是肌肉记忆 |
