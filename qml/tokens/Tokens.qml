pragma Singleton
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
    // 系统「减少动态效果」是硬闸：它开着就一律 0（dur-0），压过应用内档位——
    // 无障碍要求不能拿「本应用的设置」去绕过去。
    readonly property bool systemReduceMotion: (typeof prefs === "undefined" || prefs === null)
                                               ? false : prefs.systemReduceMotion
    readonly property real motionScale: (uiMotionTier === "off" || systemReduceMotion) ? 0.0
                                       : uiMotionTier === "reduced" ? 0.55 : 1.0
    // 控制条自动隐藏：0 = 常显（计时器不启动）。Main.qml 的 chromeHideTimer 只读这一处。
    readonly property int chromeHideDelay: {
        const tier = (typeof prefs === "undefined" || prefs === null)
                     ? "2.5s" : prefs.chromeAutoHide
        return tier === "never" ? 0 : tier === "5s" ? 5000 : tier === "10s" ? 10000 : 2500
    }
    // 播放列表（队列）自动收起延迟（4.9.0 T-105）：开关为「显示」时，指针离开面板与右缘热区
    // 之后等这么久再收。比 chromeHideDelay 短得多，因为两件事的目的不同——控制条是「沉浸看片
    // 时别挡画面」，队列是「腾画面」：七百毫秒够用户从面板挪到旁边再决定，又不至于让画面
    // 一直被占着。行为常量，不是设置项（同 EDGE_GRACE_MS 的理由：选项越多越像在考用户）。
    readonly property int queueAutoHideDelay: 700
    // 显式打播放列表后的「停留窗」（4.9.0 T-105）：点按钮那一刻指针必然在底部按钮上，
    // 既不在面板里也不在右缘。没有这个窗，面板会被自己的收起规则在 700ms 后收掉——
    // 用户看到的是「点了按钮，面板闪一下就没了」。指针进过面板就提前清零，不是常驻开关。
    readonly property int queueOpenStickyMs: 2500
    // 播放队列列宽档：窄 320 / 标准 380 / 宽 440（紧凑档同步给 240/260/300）。
    // 4.3.0 把标准档从 360 抬到 380：卡片形态自己还要吃掉左右各 12 的内距与 8 的外边距，
    // 360 时内容区只剩 336，两列海报放不下；380 是「两列 + 时长列」的最小值。
    // 仍受 queueDockMaxRatio 与 queueDockMinVideo 两道夹取——宽档在小窗里不会吃掉画面。
    readonly property string queueDockTier: (typeof prefs === "undefined" || prefs === null)
                                            ? "standard" : prefs.queueDockWidthTier
    readonly property int queueDockWidthTierValue: queueDockTier === "narrow" ? 320
                                                  : queueDockTier === "wide" ? 440 : 380
    readonly property int queueDockWidthCompactTierValue: queueDockTier === "narrow" ? 240
                                                         : queueDockTier === "wide" ? 300 : 260

    // ---------- 强调色种子（2.2 可自定义）----------
    // 配置里只存一个「种子色」，亮/暗两套强调色都由它算出来：浅色要压深、深色要提亮，
    // 两个值互相无关——存计算结果等于把明暗切换时的重算锁死。
    // 空串 = 皮肤默认（2.1 的琥珀），保证老配置与默认观感逐像素不变。
    readonly property string accentSeedRaw: (typeof prefs === "undefined" || prefs === null)
                                            ? "" : prefs.accentSeed
    readonly property bool accentSeedValid: /^#[0-9a-fA-F]{6}$/.test(accentSeedRaw)
    // 种子以「字符串」进、以「颜色」算：_accentTone 内部要读 .r/.g/.b，
    // 直接传字符串会得到 undefined → NaN → 循环走满 60 步 → 落到 toward（深底纯白 / 浅底纯黑）。
    // 2.2.0 就是栽在这里：任何种子都算成黑白，浅色下选蓝等于选黑。
    readonly property color accentSeedColor: accentSeedValid ? accentSeedRaw : accentDefault
    // 文字/图标与底色的最小对比度（WCAG AA）。判据 D17 拿这个数复算一遍——
    // 真实下限只有这一处，改这里等于同时改判据。
    // 两档对比度门槛，不是拍脑袋：
    //   4.5 是正文字级（accent 当字色、图标色、描边色用）；
    //   3.0 是非文字图形级（大色块：选中块、开关轨道、实心按钮）。
    // 2.2.0 只用 4.5 一档，结果浅色主题下选蓝/选绿都被压成一团灰蓝灰绿——那是「把文字标准
    // 强加给色块」。2.2.1 拆开：色块按 3.0 收敛，色块上的字（accentFillInk）另按 4.5 复核。
    readonly property real accentMinContrast: 4.5
    readonly property real accentFillMinContrast: 3.0
    // 收敛余量：QML 里通道是浮点、渲染时才量化到 8 位，留 0.05 抵掉量化损失。
    readonly property real accentToneMargin: 0.05

    // ---------- 控制条底板（2.2 可自定义样式与不透明度）----------
    // 三档：实色（不透明）/ 着色（单一 tint + 半透明）/ 玻璃（半透明 + 顶边受光）。
    // 「玻璃」只能是伪玻璃：mpv 是 wid 原生子窗，QML 采不到视频像素，
    // 真模糊要把渲染路径换成 QML 纹理，属另一件事（见 docs/DESIGN-SYSTEM.md 6.2）。
    readonly property string chromeStyleTier: (typeof prefs === "undefined" || prefs === null)
                                             ? "tinted" : prefs.chromeStyle
    readonly property real chromeOpacityPref: (typeof prefs === "undefined" || prefs === null)
                                              ? 0.92 : prefs.chromeOpacity
    readonly property color chromePlateBase: dark ? "#101216" : "#f7f8fa"
    readonly property color chromeEdgeBase: dark ? "#1affffff" : "#80ffffff"
    // 不透明度下限不是偏好：控制条压在画面上，透明度一低，正文与图标就会跟画面混色。
    // 4.1.3 修了这条算式的方向：0.55 是按「最坏情况是纯白画面」算的，那是<深色底板>的算式。
    // 浅色底板压的是黑场（播放时舞台恒为 #0b0c10），白 alpha 0.55 叠黑 = #8D8E91，
    // 整窗当场变成一块灰。浅色档按「最坏情况是纯黑画面」重算，下限取 0.88（#DCDCDE），
    // 图标与 12px 正文在该底上仍过 4.5:1。
    readonly property real chromeOpacityFloor: dark ? 0.75 : 0.88
    readonly property real chromeOpacity: chromeStyleTier === "solid"
                                          ? 1.0 : Math.max(chromeOpacityFloor, chromeOpacityPref)
    readonly property color chromePlate: Qt.rgba(chromePlateBase.r, chromePlateBase.g,
                                                chromePlateBase.b, chromeOpacity)
    // 窗口表面（4.1.3）：顶栏、技术条、检查器这类「窗口自己的面」，恒定不透明。
    // 不能跟控制条共用 chromePlate——控制条的 alpha 是「压在画面上」的让步，
    // 表面一旦也半透明，下面是谁就画成什么样：主窗是透明 QQuickView，视频窗只盖住视频区，
    // 表面就会直接透出桌面壁纸（浅色档尤其明显），整窗看起来「脏」。
    // 与 chromePlateBase 同值、不同义：那个是「底板的基色」，这个必须是实色。
    readonly property color chromeSurface: dark ? "#101216" : "#f7f8fa"
    readonly property color chromePlateEdge: Qt.rgba(chromeEdgeBase.r, chromeEdgeBase.g,
                                                    chromeEdgeBase.b,
                                                    chromeStyleTier === "glass" ? 1.0 : 0.0)

    // ---------- 立面与压暗（2.2 窗口边界）----------
    // 独立设置窗与主窗叠在一起时不画轮廓线：靠「底色差一档 + 顶部受光 + 主窗压暗」读前后关系。
    // panelElevated 与 bg 的 L* 差约 5（深色）/ 7（浅色），都超过 4 的下限。
    readonly property color panelElevated: dark ? "#15171d" : "#ffffff"
    readonly property color panelTopLight: dark ? "#0dffffff" : "#0a000000"
    readonly property color backdropDim: dark ? "#2e000000" : "#1a000000"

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
    // ---------- 存储占用段色（3.10.0） ----------
    // 堆叠条要在一根 10px 高的条上区分五六项占用，靠的是「色相不同、明度同级」。
    // 三条硬约束，改色前先看：
    //   1) 不复用 accent：accent 是可被用户改种子的派生色，条上五段跟着它变会互相撞色；
    //   2) 明暗各取一套，浅色不是把深色提亮，是重新选深一档的墨色（与 bg 对比 ≥3:1）；
    //   3) 段色只按「占用项」固定，不按大小分配——同一项在两次刷新之间不能换颜色，
    //      否则用户刚记住的「橙色是缩略图」就失效了。
    readonly property color storageSeg1: dark ? "#e7b27c" : "#b0701f"  // 缩略图
    readonly property color storageSeg2: dark ? "#c98a52" : "#8f5a22"  // 播放封面
    readonly property color storageSeg3: dark ? "#7fa8d8" : "#2f6398"  // 索引
    readonly property color storageSeg4: dark ? "#74a68c" : "#2c6950"  // 日志
    readonly property color storageSeg5: dark ? "#9aa0a6" : "#6b7076"  // 配置
    readonly property color storageSegRest: dark ? "#3a3f47" : "#d7dae0"  // 上限余量
    // 堆叠条底槽＝预算。它必须比卡片底色亮一档：用 layerSunken 会取到与 bg 同值，
    // 槽直接消失，「还剩多少空间」这件事就没了参照物。
    readonly property color segTrack: dark ? "#1c1f26" : "#dfe3e9"
    // ---------- 明暗小样（3.10.0，展示用静态色板） ----------
    // 「明暗」三档原来只有六个字，用户要先切一次才知道切过去长什么样。小样要同时画出
    // 浅色和深色两套，所以不能读 bg / text / accentDefault——那两个令牌只给当前主题的值。
    // 这是全仓唯一允许「脱离当前主题」的色组，四条硬约束：
    //   1) 每组三色固定顺序：底 / 字 / 主色，一一对应真实令牌；
    //   2) 值必须与 bg、text、accentDefault 的对应分支**逐字相同**（门禁 D20 复算，
    //      改那三个令牌必须同时改这里，否则门禁红）；
    //   3) 主色取默认琥珀，不跟用户的 accentSeed 走——小样表达的是「这套明暗的底色关系」，
    //      不是「你现在选的强调色」；
    //   4) 只读展示，不得拿去做任何控件的实际配色。
    readonly property color swatchLightBg: "#eceef2"
    readonly property color swatchLightInk: "#1b1f26"
    readonly property color swatchLightAccent: "#7a3d0a"
    readonly property color swatchDarkBg: "#0b0c10"
    readonly property color swatchDarkInk: "#e8eaee"
    readonly property color swatchDarkAccent: "#cfa06a"
    // 浅色的 accent 是「墨」不是「砂」：它只用来写字、画图标、填进度，
    // 上一版把强调色压到 #a45f1c 再拿去当描边和淡底，白底上就成了米黄+焦糖三重叠加。
    // 2.2 起这一组改成「默认值 + 派生值」两段：
    //   *Default 是 2.1 的原字面量，种子色为空时逐字沿用（默认观感不变、老配置不回退）；
    //   accent* 是派生令牌，种子色有效时由 _accentTone 算出，对比度由判据 D17 复算。
    // 2.2.1 又把派生值拆成两档，因为「一个令牌两种用途」在浅色主题下必然打架：
    //   accent    = 文字/图标/描边/进度条，按 4.5:1 收敛（字必须先看清）；
    //   accentFill= 选中块、开关轨道这类大色块，按 3:1 收敛（块只要看得见，不必压成墨）；
    //   accentFillInk = 压在那块底色上的字，回到 4.5:1 另算。
    // 2.2.0 只用 4.5 一档时，浅色选蓝得到 #467084、选绿得到 #4e714a——色相还在，辨识度没了。
    readonly property color accentDefault: dark ? "#cfa06a" : "#7a3d0a"
    readonly property color accentSoftDefault: dark ? "#33cfa06a" : "#337a3d0a"
    readonly property color accentFaintDefault: dark ? "#22cfa06a" : "#1f7a3d0a"
    readonly property color accentOnDefault: dark ? "#15110c" : "#ffffff"
    // 大色块用的两档：accentFill 是按 3:1 收敛的「底色级」强调色，
    // accentFillInk 是压在这块底色上的字。默认档逐字沿用 2.1 的值。
    readonly property color accentFillDefault: dark ? "#cfa06a" : "#7a3d0a"
    readonly property color accentFillInkDefault: dark ? "#15110c" : "#ffffff"
    readonly property color accentHoverDefault: dark ? "#dcb07d" : "#66330a"
    readonly property color accentBorderDefault: dark ? "#66cfa06a" : "#3d7a3d0a"
    readonly property color accent: accentSeedValid
                                    ? _accentTone(accentSeedColor, bg, accentMinContrast + accentToneMargin)
                                    : accentDefault
    readonly property color accentFill: accentSeedValid
                                        ? _accentTone(accentSeedColor, bg,
                                                      accentFillMinContrast + accentToneMargin)
                                        : accentFillDefault
    readonly property color accentFillInk: accentSeedValid ? _accentInk(accentFill)
                                                           : accentFillInkDefault
    readonly property color accentSoft: accentSeedValid
                                        ? Qt.rgba(accent.r, accent.g, accent.b, 0.20) : accentSoftDefault
    readonly property color accentFaint: accentSeedValid
                                         ? Qt.rgba(accent.r, accent.g, accent.b, 0.12) : accentFaintDefault
    readonly property color accentOn: accentSeedValid ? _accentInk(accent) : accentOnDefault

    // 强调色候选（设置页色块）。这八个是「种子」，不是成品色：选中后仍要过 _accentTone，
    // 深色提亮、浅色压深——所以深色下的色块看起来会比选出来的界面强调色略暗。
    // 只给色值不给名字：色块自己会说话，加名字反而要翻译八个词。
    readonly property color accentPresetAmber: "#e7b27c"
    readonly property color accentPresetBlue: "#7cc4e7"
    readonly property color accentPresetGreen: "#8fd18a"
    readonly property color accentPresetPink: "#e78fb8"
    readonly property color accentPresetViolet: "#c4a0f0"
    readonly property color accentPresetOrange: "#e7a05c"
    readonly property color accentPresetTeal: "#6fc9c2"
    readonly property color accentPresetSlate: "#b9bcc4"
    readonly property var accentPresets: [
        accentPresetAmber, accentPresetBlue, accentPresetGreen, accentPresetPink,
        accentPresetViolet, accentPresetOrange, accentPresetTeal, accentPresetSlate
    ]
    readonly property color text: dark ? "#e8eaee" : "#1b1f26"
    readonly property color textMuted: dark ? "#9aa0a6" : "#5b6270"
    // 4.0.0：淡字回到 4.5 档。它原先被当「视觉上可以更淡」的自由档用（量程刻字、
    // 配置路径、时间码、版本副标都是 11px 小字），实测深 3.91 / 浅 3.57 双双不达标。
    // 现在两套都在 4.5 以上，判据 D25 守这条线——想再淡就先改判据。
    readonly property color textFaint: dark ? "#7d8288" : "#5f6673"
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
    // 2.2 起这两行跟随强调色种子：改了强调色、开关还是金棕，等于只改了一半界面。
    // 浅色的「开」是实心色块，走 3:1 那档（accentFill），块上的滑块按 4.5 另取（accentFillInk）。
    // 4.0.0 起「开」态不再整颗上色：轨道回中性、只有滑块带强调色。
    // 深色把轨道做到 #414348（track 压 bgElevated 的合成值）——轨道与滑块同色时，
    // 整颗开关就是一块 42×24 的亮色，比它要表达的「开/关」大得多。
    // 浅色的轨道取「强调色朝白推 30%」的一档，不直接用 accentFill：
    // 轨道与强调色同值时，整颗开关仍然是一块亮面，只是换了个明度。
    readonly property color switchOnTrackDefault: dark ? "#414348" : "#a06a3d"
    readonly property color switchOnKnobDefault: dark ? "#cfa06a" : "#ffffff"
    readonly property color switchOnTrack: accentSeedValid
                                          ? (dark ? "#414348"
                                                  : _accentMix(accentFill, Qt.rgba(1, 1, 1, 1), 0.30))
                                          : switchOnTrackDefault
    readonly property color switchOnKnob: accentSeedValid
                                         ? (dark ? accent : accentFillInk) : switchOnKnobDefault
    readonly property color switchOffTrack: dark ? "#14ffffff" : "#2e000000"
    // ---------- 选中态（4.0.0 面线分离）----------
    // 强调色只做「线」：指示条、滑块、进度、焦点环保留 accent；所有「面」回中性。
    // 选中项由原来的「淡强调底 + 强调描边 + 强调字」三重，收成「中性面 + 一处记号」：
    //   * 矮块（底槽 chip、视图切换、PillButton、窄窗页签）→ 中性面 + 1px 强调边；
    //   * 高项（左栏当前页、队列当前行、菜单当前项）→ 中性面 + 2px 左侧竖条。
    // 为什么面不跟种子色走：面是「位置信息」，色相是「状态信息」，两者叠在一起时
    // 用户既读不出选的是哪个，也读不出界面主色是什么——一屏看下来全是黄就是这个。
    // 浅色取 #dfe3e9：它比 bg 的 L* 低 4.2，刚好过「面与面差 ≥4」的口径；
    // 再淡一点（#e6e9ee 只差 2.1）选中项就与面板糊在一起，等于没有选中态。
    readonly property color selFill: dark ? "#2b3038" : "#dfe3e9"
    // 竖条几何：宽 2，上下各让 8（项高 34 时留出 18 的可见段）。
    readonly property int selMarkerW: 2
    readonly property int selMarkerInset: 8
    // 选中项（筛选 chip、设置左栏当前页）：浅色用实心色块 + 深字，不再「描边 + 淡底 + 棕字」三件套。
    // 2.2.1 起这块底色是 accentFill（3:1 档），字是 accentFillInk（回到 4.5 档）——
    // 2.2.0 用 4.5 一档填块，浅色下蓝绿粉全被压成灰调，等于没选色。
    // 4.0.0：底色改中性（selFill），字回到 text，只有 1px 边跟强调色——「选中的是哪块」
    // 靠位置与边，不再靠一层强调色的底。浅色仍取白：它压在 segTrack 槽里，比槽亮才看得出来。
    readonly property color chipActiveFillDefault: dark ? "#2b3038" : "#ffffff"
    readonly property color chipActiveInkDefault: dark ? "#e8eaee" : "#1b1f26"
    readonly property color chipActiveBorderDefault: dark ? "#72cfa06a" : "#807a3d0a"
    readonly property color chipActiveFill: accentSeedValid
                                           ? (dark ? "#2b3038" : "#ffffff")
                                           : chipActiveFillDefault
    readonly property color chipActiveInk: accentSeedValid
                                          ? (dark ? "#e8eaee" : "#1b1f26") : chipActiveInkDefault
    readonly property color chipActiveBorder: accentSeedValid
                                             ? Qt.rgba(accent.r, accent.g, accent.b, dark ? 0.45 : 0.50)
                                             : chipActiveBorderDefault

    // ---------- 颜色：层次/遮罩（阴影用透明层模拟，不引 DropShadow） ----------
    readonly property color scrim: dark ? "#99000000" : "#59000000"
    readonly property color layerCard: dark ? "#f20d0e11" : "#f2ffffff"
    readonly property color layerSolid: dark ? "#ff0d0e11" : "#ffffffff"
    readonly property color layerPopover: dark ? "#f210141a" : "#ffffffff"
    // 浮在「面板」上的浮层（设置页里的下拉清单）：必须比 panelElevated 亮一档且不透明。
    // layerPopover 是给压在视频上的菜单用的，深色 #10141a 比面板 #15171d 还暗，放到设置页里
    // 边界直接消失、下一行的文字还会从 5% 的透明里透出来（2.9.0 走查实测）。
    readonly property color layerFloating: dark ? "#1c2128" : "#ffffff"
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
    // 直接套到徽标上就只剩 2.3:1。种子色有效时按「黑底」收敛一版，追随强调色但不跟着变暗。
    readonly property color floatAccentDefault: "#cfa06a"
    readonly property color floatAccent: accentSeedValid
                                         ? _accentTone(accentSeedColor, Qt.rgba(0, 0, 0, 1), 4.5)
                                         : floatAccentDefault

    // ---------- 描边/分隔线颜色与网格 ----------
    readonly property color accentBorder: accentSeedValid
                                          ? Qt.rgba(accent.r, accent.g, accent.b, 0.40) : accentBorderDefault
    readonly property color accentHover: accentSeedValid
                                         ? _accentMix(accent, dark ? Qt.rgba(1, 1, 1, 1)
                                                                   : Qt.rgba(0, 0, 0, 1), 0.12)
                                         : accentHoverDefault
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
    // 链路节点（BypassChain 的三个块）：6 是「一眼看出是节点、又不像按钮」的档位，
    // 与 radiusS(8) 的按钮区分开。
    readonly property int radiusChip: 6
    readonly property int radiusS: 8
    readonly property int radiusM: 12
    readonly property int radiusL: 18

    // ---------- 描边/分隔线 ----------
    readonly property int stroke: 1
    readonly property int strokeFocus: 2

    // ---------- 图形化尺寸（3.10.0） ----------
    // 堆叠条：条高 10 是「一眼能看出比例、又不至于抢走标题」的折中；段间缝 2 靠底色断开；
    // 最小段宽 2 是硬兜底——配置只占 624 B，按比例算不足 0.01px，不兜底整段消失。
    readonly property int segBarH: 10
    readonly property int segGap: 2
    readonly property int segMinW: 2
    // 读数轨比可拖滑杆（trackThickness 4 / knobSize 13）细一档：轨 3、点 9。
    // 「比可拖控件细」本身就是只读的信号，不要为了统一把它们拉成一样粗。
    readonly property int railH: 3
    readonly property int railKnob: 9

    // ---------- 音频页图形（4.1.0） ----------
    // 图宽取 300：比控件列（320）窄一档，右缘与开关同一条线，左边留出的 20
    // 刚好让「标签列 → 图」之间有一点气，不贴到标签上。
    readonly property int audioFigureW: 300
    // 声场 128 = 半径 46 + 圆内圆心 + 上下各 20 的标签带。设计稿是 124 / 半径 48，
    // 落地时半径收到 46：C 的标签与底部 BL/BR 的标签都要落在画布里，48 会把字切掉。
    readonly property int audioFieldH: 128
    // 下混对比 68：柱底 62 + 顶部 0 dBFS 那条线的位置（12）之间的留白。
    readonly property int audioDynH: 68
    // 响度 / 夜间 62：没有上限线，比下混矮一档。
    readonly property int audioDynLoudH: 62
    // 解码链 48：块 22 + 上下各 13。
    readonly property int audioChainH: 48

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

    // ---------- OSD 调整提示（2.10.0） ----------
    // 一行式浮层：左侧图标 + 中间细轨 + 右侧数值，默认贴窗口顶部居中（不压画面中心）。
    // 形状跟主题走：A/B 圆角矩形（radiusL），C 胶囊（height/2）；高度统一 osdH。
    // 尺寸三档在设置里选（宽 x 只影响浮层，不影响字号与轨粗）：小 240 / 标准 320 / 大 440。
    // fontOsd 是阶梯里唯一一档「画面读数」字号（18），界面里没有别处用它。
    readonly property int fontOsd: Math.round(18 * fontScale)
    readonly property int osdH: 44
    readonly property int osdWidthNarrow: 240
    readonly property int osdWidthStandard: 320
    readonly property int osdWidthWide: 440
    // 轨最短可读长度：再窄就别挤图标与数值，该让浮层变宽。
    readonly property int osdRailMin: 96
    // 距窗口顶部的默认留白（标题条被隐藏时也落在这条线上，不跟着 chrome 上下跳）。
    readonly property int osdTopInset: 56
    // 边距三档（3.1）：贴边 32 / 标准 56 / 宽松 88。只作用于顶部档与底部档——
    // 正中档垂直居中，边距对它没有意义。顶部档压字幕时选贴边，字幕贴得极近时选宽松。
    readonly property int osdInset: {
        const tier = (typeof prefs === "undefined" || prefs === null)
                     ? "standard" : (prefs.osdMargin || "standard")
        return tier === "tight" ? 32 : (tier === "loose" ? 88 : osdTopInset)
    }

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
    // 进度条：进度条独占控制条一整行，轨道就没必要留成 2px 的"发丝线"。
    // 2.2.3 起 4px 轨道 + 13px 滑块 + 22px 命中区：整行都是热区，压着鼠标就能抓，
    // 不用对着一条线去点（设计稿 8.2 的 2px/9px 是"和按钮同高"那套算法下的值，已作废）。
    readonly property int trackThickness: 4
    readonly property int knobSize: 13
    readonly property int seekH: 24
    readonly property int seekLabelW: 52
    // 进度条轨道的最小可读长度（除两侧时间标签之外）：低于这个长度就别再挤同行按钮，
    // 该收的是可收的按钮，不是进度条。
    readonly property int seekTrackMin: 120
    // 进度条缩略图（4.9.0 T-113）：四档显示宽（逻辑像素），高按片子长宽比装进 16:9 的框。
    // beta24：小档 = 原中档 240，往上依次 360 / 480 / 特大 640。
    // 出图像素宽是这里的 2 倍（SeekThumbService::pixelWidthForTier），缩放屏不糊。
    readonly property string seekThumbTier: (typeof prefs === "undefined" || prefs === null
                                             || !prefs.seekThumbSize)
                                            ? "medium" : prefs.seekThumbSize
    readonly property int seekThumbWSmall: 240
    readonly property int seekThumbWMedium: 360
    readonly property int seekThumbWLarge: 480
    readonly property int seekThumbWXLarge: 640
    readonly property int seekThumbW: seekThumbTier === "small" ? seekThumbWSmall
                                    : seekThumbTier === "large" ? seekThumbWLarge
                                    : seekThumbTier === "xlarge" ? seekThumbWXLarge : seekThumbWMedium
    readonly property int seekThumbH: Math.round(seekThumbW * 9 / 16)
    readonly property int volumeW: 120
    // 设置页比例滑杆（2.2 控制条不透明度）：比音量条短一档，
    // 一行里还要放得下「标签 + 滑杆 + 百分比」，560 窄窗不折行。
    readonly property int sliderW: 96
    // 设置页「控件列」宽（3.2）：同页所有行共用一条控件列，满列控件（底槽 / 下拉 / 滑杆）
    // 占满这条列，窄控件（步进器 / 开关）在列内右对齐。
    // 3.1 只钉了底槽总宽，行与行之间控件左边界仍各走各的：字幕页同一列里左端能差出 260px
    // （字号 890 / ASS 样式 630 / 字重 930），扫一列时视线每行都要重新找起点（3.2 机侧取证）。
    // 320 的依据：最长的一行是「ASS 颜色换算」四档（不做换算 / 1080p / 完整 / 强制 601），
    // 按 320 等分后每格 79，最窄的「1080p」也放得下。
    readonly property int settingControlW: 320
    // 设置页内容列宽上限：4.3.4 起**取消**，内容列铺满内容区（不再封顶）。
    // 封顶的初衷（3.3）是不让行内弹簧把「标签 → 控件」那一截拉太长；但那个约束
    // 真正的作用对象是「窗口能被拉多宽」，不是「内容列能有多宽」——设计宽 A 1020 /
    // B 1080 下内容区约 820 / 880，封 660 只会把 160–220px 变成窗口右侧一块空白。
    // 现在宽度上限交给 SettingsWindow 的 maximumWidth（= 各主题设计宽），
    // 内容列按内容区自适应，窄窗行为不变。
    // 设置页标签列宽（3.3）：钉住之后同一页所有行的标签起点、问号位置、控件列全是一条线。
    // 340 的依据：最长标签「ASS 颜色换算」实测约 120，留到能放下三倍长度仍有余量；
    // 窄窗时按「行宽 − 控件列 − 最小空隙」实时收缩，超长标签走 elide。
    readonly property int settingLabelW: 260
    // 控制条里的音量条宽度：三布局共用一个值，否则容量账本（TransportCapacity）
    // 在 A/B/C 里算出来的可用空间不可比，同一个窗口切主题会出现按钮进出。
    readonly property int transportVolumeW: 110
    readonly property int speedMenuW: 160
    // 画面比例弹层：最大的档位名是「自动（跟随片源）」，比倍速菜单宽一档。
    readonly property int aspectMenuW: 196
    // 应用内右键菜单（4.9.0 / T-82）：菜单项最长的是「打开路径或地址…」与
    // 「打开截图目录」，加上勾选位（14）与子菜单箭头（10）后 264 才不挤；
    // 它同时是主窗菜单与队列行菜单的唯一宽度，三皮肤不再各写一份。
    readonly property int menuW: 264
    // 右键菜单最多显示多少行（4.9.0 / T-82）：主菜单 35 项，全展开在 900 高的窗里
    // 会顶满整窗，菜单从「贴着光标弹出」变成「挡住半个画面的一块板」。16 行 =
    // 30×16 = 480，光标在中部时菜单仍落在光标处，超出部分滚动看。
    readonly property int menuMaxRows: 16
    // 选中态小圆点（弹层里表示「当前这一档」），尺寸与圆角成对给。
    readonly property int dotS: 6
    readonly property int dotRadius: 3
    // 停在控制条上方的弹层底距：控制条 86 + 22 的间隙。
    // 弹层若居中会盖住控制条本身（半透明底会把下排图标透出来），所以贴底上沿排。
    readonly property int menuBottomGap: 112
    // 命中区高度：18 时贴着轨道点下去经常差几像素落空，22 等于整行都算数。
    readonly property int trackHitH: 22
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
    // 窗顶到「chrome 顶部内容」（品牌字 / 标题 / 窗控三键）顶边的距离，三皮肤同值
    // （4.9.0-beta14 / T-100）。此前这距离由各皮肤自己凑：A 的内容在 84 高的条里居中
    // → 34，A 空态的独立三键 16，B 在 36 高的条里居中 → 2，C 取 spaceXL → 16。
    // 同一个「窗口顶部」在四种情况下有四个读数，切皮肤或开关媒体库时按钮会上下跳。
    // 窗口的顶是一条边，不是某一套皮肤的装饰，所以这里只留一个值：与 spaceM 同档。
    readonly property int chromeTopInset: 8
    // U-01（1.2）：B 的常驻从「顶栏 52 + 控制条 82 = 134」收到「36 + 52 = 88」。
    // 顶栏只留品牌 / 面板入口 / 窗控（32 高按钮 + 上下各 2），控制条按 40 高的播放键
    // 加 6 的内距成 52，两条加起来才进得了 900 高窗口的 90 预算（余 2）。
    // 4.9.0-beta14（T-100）：36 → 48。「上下各 2」正是用户说的「B 的间距太小」——
    // 8 的顶部内距 + 32 的按钮 + 8 的底部内距，顶栏才装得下与 A/C 同一条窗顶线。
    // 4.9.0-beta21（T-110）：B 主题整体移除，topBarB / techBarB / controlBarB /
    // controlBarBCompact / settingsCardWB / dockBW / dockBCompactW 七个 B 专属令牌
    // 一并删除。留着没人读的令牌，下一个改界面的人会以为还有一套 B 在跑。
    readonly property int compactBarH: 64
    readonly property int compactCapsuleH: 44
    // 播放队列侧栏（A/C 共用）。360 与历史 B 的 344 属同一读感档位，
    // 窄窗口由 QueuePanel 按「画面至少留 420」夹取。
    readonly property int queueDockWidth: queueDockWidthTierValue
    readonly property int queueDockWidthCompact: queueDockWidthCompactTierValue
    readonly property int queueDockMinVideo: 420
    // 侧栏最多占窗口 30%：1000 宽下 360 会吃掉 36%，画面只剩 628，读起来像"半屏"。
    readonly property real queueDockMaxRatio: 0.3
    readonly property int libraryPanelW: 1120
    readonly property int libraryPanelH: 640
    readonly property int settingsCardW: 1020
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
    // 3.7 空态「最近播放」首条：封面 104×59 + 名称/进度/2px 进度轨三行，
    // 72 是能让三行站成一列的最小高度（59 封面居中不贴边）。
    readonly property int emptyRecentPrimaryH: 72
    // 后续两条：封面 52×30 + 两行文字（进度轨零间距贴齐），34 装不下 30 封面。
    readonly property int emptyRecentRowH: 40

    // ---------- 动效 ----------
    // 时长只取 DPP SPEC §1.9 的 dur 族七档，曲线只取三档 ease 族（3.9.0 对齐）。
    // 组件里写裸 duration / 裸 easing 会被 tools/ci/check_motion_tokens.py 拦住：
    // 「80 还是 120」这种选择只该在这里做一次。
    // motionScale 是总闸（用户档位 × 系统减少动效）：0 时所有档位落到 dur-0，
    // 终帧仍必须到位——关的是过程，不是结果。
    readonly property int motionDur0: 0                                              // 关动效
    readonly property int motionDur1: Math.round(80 * motionScale)                   // 按压、滑块、图标变形
    readonly property int motionDur2: Math.round(120 * motionScale)                  // hover / focus 的颜色与描边
    readonly property int motionDur3: Math.round(160 * motionScale)                  // 气泡、下拉、控制条亮出、OSD 进场
    readonly property int motionDur4: Math.round(200 * motionScale)                  // 抽屉、侧栏、列表展开、出场
    readonly property int motionDur5: Math.round(260 * motionScale)                  // 对话框、整页覆盖、遮罩
    readonly property int motionDur6: Math.round(320 * motionScale)                  // 上限：强调型大面积入场
    // 循环两档留下限：0ms 的无限循环动画等于满核空转（见上方 motionScale 注释）。
    readonly property int durationPulse: Math.max(300, Math.round(900 * motionScale))   // 循环脉冲：骨架 / 未知进度
    readonly property int durationSweep: Math.max(400, Math.round(1100 * motionScale))  // 匀速横扫：不确定进度条
    // 旧名保留：语义已由 dur 族接管，只作兼容别名，新代码一律用 motionDur*。
    readonly property int durationFast: motionDur2
    readonly property int durationNormal: motionDur4
    readonly property int durationSlow: motionDur6
    readonly property int toastDuration: 2600
    // 三档曲线与 DPP 一一对应。Qt 只有 Easing.Bezier 能吃精确控制点，
    // 所以 type 与 curve 必须成对使用（少了 curve 会退化成线性）。
    readonly property int easingStandard: Easing.Bezier
    readonly property var easingStandardCurve: [0.2, 0.0, 0.0, 1.0]   // cubic-bezier(.2,0,0,1)
    readonly property int easingEnter: Easing.Bezier
    readonly property var easingEnterCurve: [0.0, 0.0, 0.2, 1.0]      // cubic-bezier(0,0,.2,1)
    readonly property int easingExit: Easing.Bezier
    readonly property var easingExitCurve: [0.4, 0.0, 1.0, 1.0]       // cubic-bezier(.4,0,1,1)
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
    // 存储页图例：两列时每列要同时放下「名称 + 数值 + 占比」三段，
    // 内容列窄于这个值就只剩砍名字，于是降单列（3.10.0）。
    readonly property int bpLegendTwoCol: 620
    readonly property int bpRoomy: 1100
    readonly property int bpTiny: 320

    // ---------- 排版比例 ----------
    // 窗口标题（B 主题顶栏的文件名）最多占顶栏宽度的比例：超出的部分省略号截断，
    // 不能让它把两侧按钮挤走。比例放令牌里，避免布局里散落 0.42 这类魔法数。
    readonly property real filenameMaxRatio: 0.42

    // ---------- 推导函数 ----------
    // 播放队列侧栏的实际宽度。QueuePanel 用它定自身宽度，Main 用同一个它下发视频内缩，
    // 保证「侧栏宽度」与「画面让出的宽度」只有一个来源（窗口更宽时侧栏不超标、更窄时先保画面）。
    // 同心圆角：内层矩形的圆角必须等于「外层窗口圆角 − 内层与窗缘的间隙」。
// 两条弧不同心时，45° 方向的间隙会忽宽忽窄：卡片 18 圆角塞在 12 圆角的窗口里、
// 只留 8 缝，看着就是「圆角对不上」的粗糙感（4.3.1 用户指出）。
// 间隙 ≥ 窗口圆角时内层落在直边区，与窗角不相切，此时同心值退化为 0（直角）。
function concentric(outer, inset) {
    var r = Number(outer)
    if (!isFinite(r) || r <= 0)
        return 0
    var gap = Number(inset)
    if (!isFinite(gap) || gap < 0)
        gap = 0
    return Math.max(0, Math.round(r - gap))
}

function queueDockWidthAt(winWidth, compact) {
        return Math.max(queueDockWidthCompact,
                        Math.min(compact ? queueDockWidthCompact : queueDockWidth,
                                 winWidth - queueDockMinVideo,
                                 Math.round(winWidth * queueDockMaxRatio)))
    }

    // ---------- 右侧侧栏槽位（媒体库滑出栏 / 播放队列共用） ----------
    // 两个面板是同一族的"右侧停靠列"，上下边界必须由壳层统一给，不能各自算：
    // 之前队列按 capsuleHeight、媒体库按固定 104，同屏差 34px，切换时面板会跳。
    // 上边界 = 顶栏下沿 + 间距，两套同一个公式（B 移除后不再有「多一条技术条」的
    // 例外——技术条与面板从不共存，那条 34 只在面板顶上留一截空白，矮窗里直接从
    // 面板高度里扣掉）。
    function dockTopAt(themeId) {
        if (themeId === "C")
            return spaceXL + capsuleHeight + spaceM
        return topBarHeight + spaceM
    }

    // 下边界 = 该主题控制条上沿（含外边距）。矮窗（窗口高 < bpShort）里两套控制条
    // 都压到紧凑档（见各布局的 shortLayout），这里必须跟着压——面板底边多留的那
    // 8~18px 用户看不到，只会觉得「列表最后一行到不了底」。
    function dockBottomAt(themeId, opts) {
        const isShort = opts !== undefined && opts !== null && opts.short === true
        if (themeId === "C")
            // 紧凑/矮窗的胶囊底边距也从 space3XL 收到 spaceL，和 capsuleBandAt 同一口径。
            return isShort ? compactCapsuleH + spaceL : capsuleHeight + space3XL
        // 4.2.0：A 的窗缘统一到 spaceL 之后，浮卡收底 = 条高 + 窗缘 12 + 间隔 8；
        // 原来只加 spaceM(8)，卡底正好压在条顶（1600×900 实测卡底 800、条顶 796）。
        return (isShort ? compactBarH : transportHeight) + spaceL + spaceL
    }

    // C 的底部胶囊画在抽屉上层（抽屉是全高的），抽屉里的内容列必须按「胶囊带」收底，
    // 否则列表最后几行永远压在胶囊下面：用户滚到底也读不到，且看不见的东西点不到。
    // 处理方式是内容让位而不是把胶囊藏掉——控制条显隐只认静置计时（§13.6 四道锁）。
    function capsuleBandAt(compact) {
        return (compact ? compactCapsuleH : capsuleHeight)
               + (compact ? spaceL : space3XL)
    }

    // ---------- 颜色推导（强调色 / 控制条）----------
    // WCAG 相对亮度与对比度。与 tools/ci/check_design_tokens.py 的 _luminance/contrast_ratio
    // 同一套公式，但**刻意各写一份**：判据与实现共享代码时，实现错了判据也跟着错。
    function _linear(channel) {
        return channel <= 0.04045 ? channel / 12.92 : Math.pow((channel + 0.055) / 1.055, 2.4)
    }
    function _luminance(color) {
        return 0.2126 * _linear(color.r) + 0.7152 * _linear(color.g) + 0.0722 * _linear(color.b)
    }
    function contrastRatio(a, b) {
        const la = _luminance(a)
        const lb = _luminance(b)
        const hi = Math.max(la, lb)
        const lo = Math.min(la, lb)
        return (hi + 0.05) / (lo + 0.05)
    }
    function _accentMix(a, b, t) {
        return Qt.rgba(a.r * (1 - t) + b.r * t, a.g * (1 - t) + b.g * t,
                       a.b * (1 - t) + b.b * t, 1.0)
    }
    // 把种子色朝白/朝黑推，每步 5%、最多 60 步：深底提亮、浅底压深，直到够对比度。
    // 用混色而不是 Qt.lighter/Qt.darker：后者按 HSL 的 V 缩，纯黑永远推不亮（V=0），
    // 而用户把种子色选成 #000000 是完全合法的输入。
    function _accentTone(seed, surface, minRatio) {
        const toward = _luminance(surface) < 0.2 ? Qt.rgba(1, 1, 1, 1) : Qt.rgba(0, 0, 0, 1)
        let current = seed
        for (let step = 0; step < 60; ++step) {
            if (contrastRatio(current, surface) >= minRatio)
                return current
            current = _accentMix(current, toward, 0.05)
        }
        return toward
    }
    // 强调色上的字：白字与黑字取对比度大的那个，别假设种子色永远是浅色。
    function _accentInk(base) {
        const white = Qt.rgba(1, 1, 1, 1)
        const black = Qt.rgba(0, 0, 0, 1)
        return contrastRatio(white, base) >= contrastRatio(black, base) ? white : black
    }
}
