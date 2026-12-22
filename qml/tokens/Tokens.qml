import QtQuick

// L0：设计令牌（单例对象）。所有间距/字号/行高/圆角/描边/控件高度/动效/断点只在这里取值，
// 组件与布局里不写裸数值。规范见 docs/DESIGN-SYSTEM.md。
// 三套主题（A/B/C）的结构规则完全一致，差异只能体现在本文件的取值上。
QtObject {
    // ---------- 明暗（1.7 外观） ----------
    // 唯一判据：prefs.darkAppearance（auto 档在 C++ 里按系统深浅色解析成 bool）。
    // 组件不要各自去问系统主题——同一次切换里菜单、面板、控制条会前后错位。
    // 没有 prefs 的场合（--qml-check、纯 JS 求值、单测）按深色，与 1.6.x 的观感一致。
    readonly property bool dark: typeof prefs === "undefined" || prefs === null
                                 ? true : prefs.darkAppearance
    readonly property bool light: !dark

    // ---------- 用户自定义（2.1 界面自定义） ----------
    // 四组档位只在这里解析一次，组件继续只读 tokens.*：同一个控件在两处各乘一次系数，
    // 就会出现「列表 12 / 按钮 13」这种同屏两套字号。与 dark 同口径——没有 prefs 的场合
    // （--qml-check、纯 JS 求值、单测）取标准档，画面与 2.0.0 完全一致。
    readonly property string uiFontTier: (typeof prefs === "undefined" || prefs === null)
                                         ? "standard" : prefs.fontTier
    // 小 0.92 / 标准 1.0 / 大 1.10。只缩字号与配套行高，不动间距与控件高度：
    // 大档把 12 号字抬到 13，30 高的行仍装得下（行高按 1.4 比例，13×1.4≈18）。
    readonly property real fontScale: uiFontTier === "small" ? 0.92
                                     : uiFontTier === "large" ? 1.10 : 1.0
    readonly property string uiMotionTier: (typeof prefs === "undefined" || prefs === null)
                                           ? "full" : prefs.motionTier
    // 完整 1.0 / 精简 0.55 / 关闭 0。关闭档不是「全 0」：循环脉冲与横扫压到 300/400ms，
    // duration 为 0 的无限循环动画会变成满 CPU 空转（帧率无关，纯耗电）。
    readonly property real motionScale: uiMotionTier === "off" ? 0.0
                                       : uiMotionTier === "reduced" ? 0.55 : 1.0
    // 控制条自动隐藏：0 = 常显（计时器不启动）。Main.qml 的 chromeHideTimer 只读这一处。
    readonly property int chromeHideDelay: {
        const tier = (typeof prefs === "undefined" || prefs === null)
                     ? "2.5s" : prefs.chromeAutoHide
        return tier === "never" ? 0 : tier === "5s" ? 5000 : tier === "10s" ? 10000 : 2500
    }
    // 播放队列列宽档：窄 300 / 标准 360 / 宽 420（紧凑档同步给 220/240/280）。
    // 仍受 queueDockMaxRatio 与 queueDockMinVideo 两道夹取——宽档在小窗里不会吃掉画面。
    readonly property string queueDockTier: (typeof prefs === "undefined" || prefs === null)
                                            ? "standard" : prefs.queueDockWidthTier
    readonly property int queueDockWidthTierValue: queueDockTier === "narrow" ? 300
                                                  : queueDockTier === "wide" ? 420 : 360
    readonly property int queueDockWidthCompactTierValue: queueDockTier === "narrow" ? 220
                                                         : queueDockTier === "wide" ? 280 : 240

    // ---------- 颜色：品牌与层次 ----------
    // 双值写法：`dark ? 深色值 : 浅色值`，两套值必须同时给（D14 逐条校验）。
    // 取值口径见 docs/DESIGN-SYSTEM.md「明暗两套配色」：文字与底线要过 WCAG 4.5:1、
    // 图标与描边过 3:1；浅色不是把深色反相，是重新选一轮值（反相出来的灰阶永远差半档）。
    readonly property color bg: dark ? "#0b0c10" : "#eceef2"
    // ---------- 舞台底色（视频承载面） ----------
    // 舞台不是「一块界面」，是「一块内容面」：没有画面时它必须跟界面同一个明暗，
    // 否则浅色主题会变成「白卡片浮在黑窗口上」——卡片是浅的、整屏是黑的。
    // 有画面时它永远是黑场：视频黑边、字幕、封面白素材都按深底设计，浅色底会把
    // 电影画面框成一块发灰的相框。
    // 这两个值 C++ 侧也有一份（src/window/WindowController.cpp 的 stageColor），
    // 改这里要同步改那边；门禁 check_design_tokens 只能管 QML，管不到原生窗口。
    readonly property color stageIdle: dark ? "#0b0c10" : "#eceef2"
    readonly property color stageVideo: "#0b0c10"
    readonly property color bgElevated: dark ? "#12141a" : "#ffffff"
    readonly property color glass: dark ? "#cc101216" : "#f7f8fafc"
    readonly property color glassSoft: dark ? "#9910141a" : "#eef7f8fa"
    // 浅色的 accent 是「墨」不是「砂」：它只用来写字、画图标、填进度，
    // 上一版把强调色压到 #a45f1c 再拿去当描边和淡底，白底上就成了米黄+焦糖三重叠加。
    readonly property color accent: dark ? "#e7b27c" : "#8a4a12"
    readonly property color accentSoft: dark ? "#33e7b27c" : "#33e6a253"
    readonly property color accentFaint: dark ? "#22e7b27c" : "#1fe6a253"
    readonly property color accentOn: dark ? "#15110c" : "#ffffff"
    readonly property color text: dark ? "#e8eaee" : "#1b1f26"
    readonly property color textMuted: dark ? "#9aa0a6" : "#5b6270"
    readonly property color textFaint: dark ? "#6b7076" : "#767d89"
    readonly property color border: dark ? "#26ffffff" : "#26000000"
    readonly property color borderStrong: dark ? "#40ffffff" : "#40000000"
    readonly property color danger: dark ? "#ef8f7a" : "#b93b2a"
    readonly property color dangerStrong: dark ? "#ff8a80" : "#a32a17"
    // 关闭键的悬停态长在浮层深底板上（见下方 floatPlate 一节），不跟随界面明暗：
    // 浅色主题里它若跟着变浅，红底上的浅字就没了。
    readonly property color dangerHover: "#cc8a3b3b"
    readonly property color dangerHoverText: "#ffd9d9"
    readonly property color switchOffKnob: dark ? "#f2f3f5" : "#ffffff"
    readonly property color track: dark ? "#33ffffff" : "#24000000"
    // 开关的「开」态：深色沿用「淡金底 + 金钮」，浅色改成「实心墨棕轨 + 白钮」——
    // 上一版浅色是棕边 + 米底 + 棕钮，看着像一块焦糖。off 态给一条能看出边界的灰轨。
    readonly property color switchOnTrack: dark ? "#33e7b27c" : "#8a4a12"
    readonly property color switchOnKnob: dark ? "#e7b27c" : "#ffffff"
    readonly property color switchOffTrack: dark ? "#14ffffff" : "#2e000000"
    // 选中项（筛选 chip、设置左栏当前页）：浅色用实心墨棕 + 白字，不再「描边 + 淡底 + 棕字」三件套。
    readonly property color chipActiveFill: dark ? "#33e7b27c" : "#8a4a12"
    readonly property color chipActiveInk: dark ? "#e7b27c" : "#ffffff"
    readonly property color chipActiveBorder: dark ? "#e7b27c" : "#8a4a12"

    // ---------- 颜色：层次/遮罩（阴影用透明层模拟，不引 DropShadow） ----------
    readonly property color scrim: dark ? "#99000000" : "#59000000"
    readonly property color layerCard: dark ? "#f20d0e11" : "#f2ffffff"
    readonly property color layerSolid: dark ? "#ff0d0e11" : "#ffffffff"
    readonly property color layerPopover: dark ? "#f210141a" : "#ffffffff"
    readonly property color layerSunken: dark ? "#0b0c10" : "#e6e9ee"
    readonly property color layerOverlay: dark ? "#cc0d0f14" : "#f2f4f5f8"

    // ---------- 颜色：交互状态 ----------
    readonly property color stateRest: dark ? "#14ffffff" : "#0f000000"
    readonly property color stateHover: dark ? "#26ffffff" : "#1a000000"
    readonly property color statePressed: dark ? "#33ffffff" : "#26000000"
    readonly property color stateRow: dark ? "#22ffffff" : "#14000000"
    readonly property color stateZebra: dark ? "#08ffffff" : "#05000000"
    readonly property color stateHeader: dark ? "#0affffff" : "#0a000000"

    // ---------- 颜色：压在「任意内容」上的浮层底板（不跟随明暗） ----------
    // stateRest 这类「白色低透明度」在深色画面上够用，一旦画面是白底（文档、幻灯、
    // 高调素材）就会和背景融成一片：白底上图标对比度只有 1.2:1，连按钮边界都看不见。
    // 浮层控件（窗控三键、封面徽标）改用深色底板，白底上仍有 3.9:1。
    // 明暗切换只管界面底色，不管这一组：它们对付的是白底**素材**，不是白底**界面**。
    // 底板深 → 底板上的字色也必须固定为浅色，否则浅色主题下会变成深字压深底。
    readonly property color floatPlate: "#8c000000"
    readonly property color floatPlateHover: "#a6000000"
    readonly property color floatBorder: "#26ffffff"
    readonly property color floatOn: "#e8eaee"
    readonly property color floatOnMuted: "#9aa0a6"
    // 徽标上的强调色：深底上用浅琥珀。界面里的 accent 在浅色主题会变深，
    // 直接套到徽标上就只剩 2.3:1。
    readonly property color floatAccent: "#e7b27c"

    // ---------- 描边/分隔线颜色与网格 ----------
    readonly property color accentBorder: dark ? "#66e7b27c" : "#3de6a253"
    readonly property color accentHover: dark ? "#f0c394" : "#6f3a0c"
    readonly property color gridLine: dark ? "#3affffff" : "#3a000000"
    readonly property color layerDanger: dark ? "#f2160f12" : "#f2fdf3f2"
    readonly property color layerSolidAlt: dark ? "#ff0c0e12" : "#fff7f8fa"
    // 封面徽标压在缩略图上，与 floatPlate 同理：两套主题都保持深底。
    readonly property color badgeBg: "#cc0b0c10"
    readonly property color posterBg: dark ? "#14161c" : "#e9ebef"
    readonly property color posterGradTop: dark ? "#20242c" : "#dfe3e8"
    readonly property color dangerDim: dark ? "#e08a8a" : "#a8584a"

    // ---------- 间距标尺（4 基） ----------
    readonly property int spaceHair: 2
    readonly property int spaceXS: 4
    readonly property int spaceS: 6
    readonly property int spaceM: 8
    readonly property int spaceL: 12
    readonly property int spaceXL: 16
    readonly property int spaceXXL: 20
    readonly property int space3XL: 24

    // ---------- 圆角 ----------
    readonly property int radiusXS: 4
    readonly property int radiusS: 8
    readonly property int radiusM: 12
    readonly property int radiusL: 18

    // ---------- 描边/分隔线 ----------
    readonly property int stroke: 1
    readonly property int strokeFocus: 2

    // ---------- 字号阶梯 ----------
    // 基准值是标准档（与 2.0.0 一致），实际像素 = 基准 × fontScale，取整避免 11.96 这类半像素。
    readonly property int fontCaption: Math.round(10 * fontScale)
    readonly property int fontSmall: Math.round(11 * fontScale)
    readonly property int fontBody: Math.round(12 * fontScale)
    readonly property int fontBodyL: Math.round(13 * fontScale)
    readonly property int fontSubtitle: Math.round(14 * fontScale)
    readonly property int fontTitle: Math.round(16 * fontScale)
    readonly property int fontDisplay: Math.round(20 * fontScale)
    // 兼容旧调用点（等价于上面的阶梯）
    readonly property int fontS: fontSmall
    readonly property int fontM: fontBody
    readonly property int fontL: fontDisplay

    // ---------- 行高（与字号成对使用） ----------
    readonly property int lineCaption: Math.round(14 * fontScale)
    readonly property int lineBody: Math.round(18 * fontScale)
    readonly property int lineTitle: Math.round(22 * fontScale)
    // 多行文本用比例行高：lineHeight: tokens.lineRatioBody
    readonly property real lineRatioBody: 1.4
    readonly property real lineRatioTitle: 1.25

    // ---------- 字距 / 等宽数字 ----------
    readonly property int trackingS: 2
    readonly property int trackingM: 3
    readonly property int trackingL: 4
    // 等宽族只在这里写一次。以前是裸 "Consolas"：Windows 有、mac/Linux 没有，
    // Qt 找不到就静默回落到比例字体，同一个时间码在别人机器上会左右抖（本机看不出）。
    readonly property string fontMono: Qt.platform.os === "osx" ? "Menlo"
                                      : Qt.platform.os === "linux" ? "DejaVu Sans Mono"
                                      : "Consolas"

    // ---------- 控件高度与命中区 ----------
    // 桌面命中区下限 32（DPP §7.4 SP5）。ctrlH/ctrlHL 直接取 32，视觉与热区同尺寸；
    // 更小的徽标（ctrlHS 22、开关 20）靠 hitPad 向外补到 32，不允许靠缩热区换空间。
    readonly property int minHit: 32
    readonly property int hitPad: 6
    readonly property int ctrlHS: 22
    readonly property int ctrlH: 32
    readonly property int ctrlHL: 32
    readonly property int ctrlHXL: 32
    readonly property int ctrlHXXL: 36
    readonly property int rowH: 30
    readonly property int rowHL: 34
    readonly property int rowHXL: 56
    readonly property int switchW: 38
    readonly property int switchH: 20
    readonly property int switchKnob: 14
    readonly property int stepperW: 112
    readonly property int stepperBtnW: 26
    readonly property int stepperMinW: 72
    readonly property int trackThickness: 2
    readonly property int knobSize: 9
    readonly property int seekH: 24
    readonly property int seekLabelW: 52
    // 进度条轨道的最小可读长度（除两侧时间标签之外）：低于这个长度就别再挤同行按钮，
    // 该收的是可收的按钮，不是进度条。
    readonly property int seekTrackMin: 120
    readonly property int volumeW: 120
    // 控制条里的音量条宽度：三布局共用一个值，否则容量账本（TransportCapacity）
    // 在 A/B/C 里算出来的可用空间不可比，同一个窗口切主题会出现按钮进出。
    readonly property int transportVolumeW: 110
    readonly property int speedMenuW: 160
    // 画面比例弹层：最大的档位名是「自动（跟随片源）」，比倍速菜单宽一档。
    readonly property int aspectMenuW: 196
    // 选中态小圆点（弹层里表示「当前这一档」），尺寸与圆角成对给。
    readonly property int dotS: 6
    readonly property int dotRadius: 3
    // 停在控制条上方的弹层底距：控制条 86 + 22 的间隙。
    // 弹层若居中会盖住控制条本身（半透明底会把下排图标透出来），所以贴底上沿排。
    readonly property int menuBottomGap: 112
    readonly property int trackHitH: 18
    readonly property int badgeH: 18
    readonly property int chipH: 22

    // ---------- 图标阶梯 ----------
    readonly property int iconXS: 6
    readonly property int iconS: 10
    readonly property int iconM: 14
    readonly property int iconL: 20
    readonly property int iconXL: 24

    // ---------- 布局骨架（设计稿 7.1 / 8.2） ----------
    readonly property int topBarHeight: 84
    readonly property int dragStripA: 94
    readonly property int transportHeight: 86
    readonly property int capsuleHeight: 62
    // U-01（1.2）：B 的常驻从「顶栏 52 + 控制条 82 = 134」收到「36 + 52 = 88」。
    // 顶栏只留品牌 / 面板入口 / 窗控（32 高按钮 + 上下各 2），控制条按 40 高的播放键
    // 加 6 的内距成 52，两条加起来才进得了 900 高窗口的 90 预算（余 2）。
    readonly property int topBarB: 36
    readonly property int techBarB: 34
    readonly property int controlBarB: 52
    readonly property int controlBarBCompact: 44
    readonly property int compactBarH: 64
    readonly property int compactCapsuleH: 44
    readonly property int dockBW: 344
    readonly property int dockBCompactW: 224
    // 播放队列侧栏（A/C 共用，B 用自带检查器）。360 与 dockBW 344 属同一读感档位，
    // 不再另立一套数值；窄窗口由 QueuePanel 按「画面至少留 420」夹取。
    readonly property int queueDockWidth: queueDockWidthTierValue
    readonly property int queueDockWidthCompact: queueDockWidthCompactTierValue
    readonly property int queueDockMinVideo: 420
    // 侧栏最多占窗口 30%：1000 宽下 360 会吃掉 36%，画面只剩 628，读起来像"半屏"。
    readonly property real queueDockMaxRatio: 0.3
    readonly property int libraryRailW: 352
    readonly property int libraryPanelW: 1120
    readonly property int libraryPanelH: 640
    readonly property int settingsCardW: 1020
    readonly property int settingsCardWB: 1080
    readonly property int settingsCardH: 660
    readonly property int settingsCardCW: 560
    readonly property int settingsCardCH: 452
    readonly property int settingsGutter: 72
    readonly property int themeCardW: 108
    readonly property int themeCardH: 66
    readonly property int themeCardSlotH: 88
    readonly property int subtitlePreviewH: 84
    readonly property int subtitlePreviewHL: 150
    readonly property int toastInset: 110
    readonly property int windowButtonsReserve: 112
    readonly property int emptyCardW: 460
    readonly property int emptyCardH: 168

    // ---------- 动效 ----------
    // 时长与曲线只从这里取（D11 / D12）：散落的 120/130/150/200/900/1100 已归一。
    // 三档状态时长 + 两档循环时长是两种不同语义：状态时长是「一次到位就停」，
    // 循环时长是「来回跑到用户看不见为止」，混用会让骨架脉冲看起来在抽帧。
    readonly property int durationFast: Math.round(120 * motionScale)      // 状态切换：开关、图标、淡入淡出
    readonly property int durationNormal: Math.round(220 * motionScale)    // 内容与尺寸过渡：条状进度、轨道展开
    readonly property int durationSlow: Math.round(320 * motionScale)      // 大面展开：面板几何
    // 循环两档留下限：0ms 的无限循环动画等于满核空转（见上方 motionScale 注释）。
    readonly property int durationPulse: Math.max(300, Math.round(900 * motionScale))   // 循环脉冲：骨架 / 未知进度
    readonly property int durationSweep: Math.max(400, Math.round(1100 * motionScale))  // 匀速横扫：不确定进度条
    readonly property int toastDuration: 2600
    readonly property int easingStandard: Easing.OutCubic   // 状态与内容过渡：减速收尾
    readonly property int easingPulse: Easing.InOutQuad     // 循环脉冲：两端都慢，首尾接得上
    readonly property int easingSweep: Easing.Linear        // 匀速横扫：速度恒定才像在跑

    // ---------- 响应式断点 ----------
    readonly property int bpNarrow: 360
    readonly property int bpShort: 520
    readonly property int bpCompact: 720
    readonly property int bpWide: 900
    // 控制条专用断点：图标化后一排按钮的总宽比文字按钮时代窄一截，
    // 但"能放下音量条"和"能放下音轨/字幕/章节"之间仍差一档，单独给两档值，
    // 免得各个布局各写一个裸数字（D6 禁止裸写断点）。
    readonly property int bpTransport: 620
    readonly property int bpTransportWide: 820
    readonly property int bpRoomy: 1100
    readonly property int bpTiny: 320

    // ---------- 排版比例 ----------
    // 窗口标题（B 主题顶栏的文件名）最多占顶栏宽度的比例：超出的部分省略号截断，
    // 不能让它把两侧按钮挤走。比例放令牌里，避免布局里散落 0.42 这类魔法数。
    readonly property real filenameMaxRatio: 0.42

    // ---------- 推导函数 ----------
    // 播放队列侧栏的实际宽度。QueuePanel 用它定自身宽度，Main 用同一个它下发视频内缩，
    // 保证「侧栏宽度」与「画面让出的宽度」只有一个来源（窗口更宽时侧栏不超标、更窄时先保画面）。
    function queueDockWidthAt(winWidth, compact) {
        return Math.max(queueDockWidthCompact,
                        Math.min(compact ? queueDockWidthCompact : queueDockWidth,
                                 winWidth - queueDockMinVideo,
                                 Math.round(winWidth * queueDockMaxRatio)))
    }

    // ---------- 右侧侧栏槽位（媒体库滑出栏 / 播放队列共用） ----------
    // 两个面板是同一族的"右侧停靠列"，上下边界必须由壳层统一给，不能各自算：
    // 之前队列按 capsuleHeight、媒体库按固定 104，同屏差 34px，切换时面板会跳。
    // 上边界 = 顶栏下沿 + 间距，三套同一个公式。B 以前多加了一条 techBarB：
    // 技术条与面板从不共存（techBar.visible 带 !overlayAny），那条 34 只在面板顶上
    // 留出一截空白，矮窗里更是直接从面板高度里扣掉。
    function dockTopAt(themeId) {
        if (themeId === "B")
            return topBarB + spaceM
        if (themeId === "C")
            return spaceXL + capsuleHeight + spaceM
        return topBarHeight + spaceM
    }

    // 下边界 = 该主题控制条上沿（含外边距）。矮窗（窗口高 < bpShort）里三套控制条
    // 都压到紧凑档（见各布局的 shortLayout），这里必须跟着压——面板底边多留的那
    // 8~18px 用户看不到，只会觉得「列表最后一行到不了底」。
    function dockBottomAt(themeId, opts) {
        const isShort = opts !== undefined && opts !== null && opts.short === true
        if (themeId === "B")
            return (isShort ? controlBarBCompact : controlBarB) + spaceS
        if (themeId === "C")
            // 紧凑/矮窗的胶囊底边距也从 space3XL 收到 spaceL，和 capsuleBandAt 同一口径。
            return isShort ? compactCapsuleH + spaceL : capsuleHeight + space3XL
        return (isShort ? compactBarH : transportHeight) + spaceM
    }

    // C 的底部胶囊画在抽屉上层（抽屉是全高的），抽屉里的内容列必须按「胶囊带」收底，
    // 否则列表最后几行永远压在胶囊下面：用户滚到底也读不到，且看不见的东西点不到。
    // 处理方式是内容让位而不是把胶囊藏掉——控制条显隐只认静置计时（§13.6 四道锁）。
    function capsuleBandAt(compact) {
        return (compact ? compactCapsuleH : capsuleHeight)
               + (compact ? spaceL : space3XL)
    }
}
