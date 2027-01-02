import QtQuick
import QtQuick.Layouts
import "../../tokens"
import "../../components"
import "../../components/Dock.js" as Dock
import "../../components/LayoutMetrics.js" as Metrics
import "../../components/ShowModel.js" as ShowModel

// 布局 A：经典播放器（设计稿 3.A）。
// 顶部悬浮标题条 84px（品牌 / 居中标题 / 窗口按钮），底部双行控制栏 86px。
// 拖拽与边缘缩放由 Main.qml 的壳层统一接管，布局内不再自己算位移。
Item {
    id: layoutA

    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    // 矮窗（1.8.0）：窗口高低于 tokens.bpShort(520) 时三套皮肤都切紧凑 chrome。
    // 660×500 实测 A 的双行控制条 86 + 底边距 8 = 94，占窗口高的 19%；矮窗里压到
    // compactBarH 64，舞台多出 22px。
    readonly property bool shortLayout: layoutA.height < tokens.bpShort
    // 宽度紧凑（<560）与高度矮（<520）共用一套「压一档」判定。
    readonly property bool denseChrome: layoutA.compact || layoutA.shortLayout
    // 控制条容量按「控制条自身可用宽度」判断，不按窗口宽度：
    // 挤压方式下侧栏把控制条缩短，用窗口宽度判断会把按钮挤到被裁掉（体验走查 EX-01）。
    // 面板状态唯一来源（T-120）：uiState.overlayName 由 Main.overlayPanel 同步写入，
    // 布局只读它；「哪个面板会让 chrome 退出」统一问 ShowModel，不再各写一套布尔。
    readonly property string overlayName: typeof uiState !== "undefined"
                                          ? ShowModel.normalizePanel(uiState.overlayName) : ""
    // T-123：队列让位进度（0..1），与 Main 的视频内缩、队列面板平移同一个时基。
    readonly property real dockReveal: typeof uiState !== "undefined" ? uiState.dockReveal : 0
    readonly property bool libraryOpen: layoutA.overlayName === "library"
    // 4.3.0：媒体库是 9/10 宽的滑出面板，打开时 chrome 全部退出（用户口径：
    // 「媒体库面板显示的时候不显示标题栏和控制条，因为这个时候没有必要显示」）。
    // 退出方式只有两个：面板上的关闭按钮，或点左侧露出的 1/10 画面。
    readonly property bool librarySheetOpen: ShowModel.chromeSuppressed(layoutA.overlayName)
    readonly property bool queueOpen: layoutA.overlayName === "queue"
    // 4.3.0：队列两档都让位（卡片 / 通高列只是材料不同），媒体库是覆盖面板不让位。
    // 判定统一走 components/Dock.js，布局里不再各算一套。
    readonly property string queueMode: Dock.queueMode(typeof prefs !== "undefined" ? prefs.panelDock : "auto",
                                                       "A")
    readonly property int columnWidth: Dock.panelColumn(tokens, layoutA.overlayName, layoutA.width, layoutA.compact)
    readonly property bool squeezeReserve: Dock.squeezePanel("A",
                                                              layoutA.queueMode,
                                                              layoutA.overlayName,
                                                              layoutA.queueOpen
                                                              || layoutA.dockReveal > 0) !== ""
    readonly property real dockReserve: Dock.chromeReserve(tokens, layoutA.width, layoutA.compact,
                                                           layoutA.overlayName, layoutA.queueMode,
                                                           layoutA.dockReveal)
    // 4.4.0（T-38）：条宽与右缝不再在本文件里算，统一读 components/LayoutMetrics.js。
    // 4.3.5 的读数是「让位时右缝 = 左缝 = spaceM」；口径写在该文件里，这里只留派生值。
    readonly property real barRightReserve: Metrics.chromeRightGap(tokens, layoutA.dockReserve,
                                                                    layoutA.squeezeReserve)
    readonly property real barWidth: Metrics.barWidth(tokens, layoutA.width, layoutA.dockReserve,
                                                      layoutA.squeezeReserve)
    // 常驻动作（播放 40 + 后退/前进/静音/设置/全屏各 32）与它们之间的间距，
    // 以及给中间弹簧留的最小 0 宽——这是「收按钮之前必须先扣掉的账」。
    // 4.5.0：状态提示带的宽度只在容量账本里扣一次（capacity.statusCost，从余额里花），
    // 这里不重复预扣——两处都扣等于双重收费，别的皮肤会凭空少两个按钮。
    // 常驻动作的成本（4.6.0 / T-53）：公式搬进 TransportCapacity.permanentCost，
    // 三皮肤共用一份，加常驻键只改那里。
    readonly property real permanentWidth: capacity.permanentCost
    // 设计稿 §1.5：A 的空态隐藏标题条与控制条，只留空态卡。
    readonly property bool hasFile: player.filePath !== ""
    // 控制条队列按钮的点亮位：面板在屏幕上，或自动显示开关开着（T-120 统一口径）。
    readonly property bool queueButtonLit: ShowModel.queueButtonActive(layoutA.overlayName,
                                                                        typeof prefs !== "undefined" && prefs.queuePinned)
    // 控制条：图标按钮 + 悬停提示（文字只做动态提示，不再常驻占位）。
    readonly property string iconBase: "qrc:/resources/icons/"

    readonly property Tokens tokens: Tokens

    // 控制条容量：进度条独占一行，所以它不占同行像素；只需扣掉两侧内边距与常驻动作。
    TransportCapacity {
        id: capacity
        compact: layoutA.compact
        // 状态带没内容就不计票（4.6.0）：否则普通片源也要白扣 104px。
        chipsActive: playerState.chipKeys.length > 0
        libraryAvailable: win.libraryEnabled
        freeWidth: Math.max(0, layoutA.barWidth - tokens.spaceXXL * 2
                               - layoutA.permanentWidth - tokens.spaceM * 2)
    }

    EmptyState {
        // 只在无片且没有被覆盖式面板挡住时显示；队列是侧栏，不遮空态卡（T-120）。
        visible: ShowModel.emptyCardPresent(layoutA.hasFile, layoutA.overlayName)
        anchors.centerIn: parent
        onOpenRequested: win.action("openFile")
    }

    // 空态下标题条隐藏，但仍需要能关闭/最小化窗口（窗口按钮单独浮在右上）。
    // 这一枚底下是舞台（无画面 → 界面底色），所以走界面色，不套浮层深底板。
    WindowButtons {
        // T-106：三键属顶带，只跟 chromeTopReveal。读聚合 chromeReveal 的话，
        // 鼠标扫过窗底亮起控制栏时，这三个钮会在空态窗口右上角一起冒出来。
        visible: !layoutA.hasFile && ShowModel.windowButtonsPresent(layoutA.hasFile, layoutA.overlayName)
                 && uiState.chromeTopReveal > 0.004
        opacity: uiState.chromeTopReveal
        transform: Translate { y: (1 - uiState.chromeTopReveal) * -6 }
        overVideo: false
        anchors {
            top: parent.top
            right: parent.right
            // 4.9.0-beta14（T-100）：空态这枚三键原先留 spaceXL 16，有画面时却是 34——
            // 同一个窗口、同一块屏幕，开个片子按钮就跳 18px。现在两处都取 chromeTopInset。
            topMargin: tokens.chromeTopInset
            // 4.4.0：让位时的右缝走 LayoutMetrics（右缝 = 左缝 = spaceM）；不让位时保持
            // 与 topMargin 对称的 spaceXL——这枚按钮在空态是单独浮的，上下都留 16。
            // T-123：队列开合期间在同一进度上从 spaceXL 连续过渡到让位态右缝，避免收尾跳 8px。
            rightMargin: tokens.spaceXL + Math.max(0, layoutA.dockReserve
                                                      - tokens.spaceM * layoutA.dockReveal)
        }
        compact: layoutA.compact
    }

    // 顶部悬浮标题条：设计稿 a-main 里没有实体底条，品牌/标题/窗控直接浮在画面上。
    Rectangle {
        id: topBar
        // 几何取证的寻址名（PALUNE_SHOT_GEOM 按它读运行期 x/width）。
        // 判据要的「左缝 == 右缝」只能读运行期值：A 的右缝藏在 Metrics.chromeRightGap
        // 函数内部，静态文本查不到它和 leftMargin 是不是同一个数。
        objectName: "chromeTopA"
        // 顶带只看 chromeTopReveal（T-106 拆带后）：这里不能用 chromeTopVisible——
        // 它一翻 false 就把 visible 关掉，淡出动画连第一帧都画不出来。
        // 也不能再读聚合 chromeReveal：底条一亮，顶栏会跟着淡进来。
        visible: ShowModel.chromeTopPresent(layoutA.hasFile, layoutA.overlayName)
                 && uiState.chromeTopReveal > 0.004
        opacity: uiState.chromeTopReveal
        // 顶栏从上方收，底栏从下方收：各用自己那条带的 reveal，靠符号表达"从哪来"。
        transform: Translate { y: (1 - uiState.chromeTopReveal) * -6 }
        // 挤压档下顶栏也要收窄：窗口按钮必须停在画面右缘，不能浮在侧栏列上
        // （否则按钮压在面板背景上，对比度随面板底色变化，等于把系统控件画进了面板）。
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            // 4.9.0-beta14（T-100）：顶栏贴死窗顶（原先留 spaceM 8）。它是透明层，
            // 贴不贴窗缘本来不改变观感，但「窗顶到内容」的距离必须与 B/C 同值，
            // 而那条距离是从条顶算起的——条自己留着 8 的缝，加出来就是 34，正是用户
            // 说的「A 的间距太大」。缝归零后改由 tokens.chromeTopInset 统一收紧。
            topMargin: 0
            leftMargin: tokens.spaceM
            // 4.3.5：让位时右缝 = 左缝，不再贴在队列列上。
            rightMargin: layoutA.barRightReserve
        }
        height: tokens.topBarHeight
        // 4.9.0-beta10（T-95）：贴窗缘的面取「窗口圆角本身」，不再做「窗口圆角 − 缝」。
        // 减法只在缝小于圆角时成立；A 的窗缘缝是 spaceM 8、窗口圆角也是 8，一减就是 0，
        // 顶栏/控制条当场变成直角板（2026-12-30 实机判定）。半径等于窗口圆角不会往外鼓：
        // 内层弧始终落在窗口弧内侧，45° 方向只是缝变窄，弧本身不越界。
        radius: win.windowRadius
        color: "transparent"
        border.width: 0

        Text {
            id: brand
            anchors.left: parent.left
            anchors.leftMargin: tokens.space3XL
            // 4.9.0-beta14（T-100）：不再在 84 高的条里居中。文字与窗控三键共用一条中心线
            // （窗顶 + chromeTopInset + ctrlH/2），这样字号不同的两行文字也不会一高一低。
            anchors.verticalCenter: topBar.top
            anchors.verticalCenterOffset: tokens.chromeTopInset + Math.round(tokens.ctrlH / 2)
            text: "PALUNE"
            // 顶栏在 A 里是透明的，字直接压在画面上：这边用浮层字色，
            // 浅色主题下不会变成「深灰字压近黑画面」（2026-12-21 实测对比度掉到 1.3:1）。
            color: tokens.floatAccent
            font.pixelSize: tokens.fontS
            font.letterSpacing: tokens.trackingM
            font.weight: Font.DemiBold
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            // 与品牌字同一中心线（见 brand 的注释）。
            anchors.verticalCenter: topBar.top
            anchors.verticalCenterOffset: tokens.chromeTopInset + Math.round(tokens.ctrlH / 2)
            width: Math.min(parent.width - 320, 520)
            horizontalAlignment: Text.AlignHCenter
            text: player.title === "" ? qsTr("未打开文件") : player.title
            // 同上：顶栏无底板，标题必须走浮层字色。
            color: tokens.floatOn
            font.pixelSize: tokens.fontSubtitle
            elide: Text.ElideRight
        }

        WindowButtons {
            anchors.right: parent.right
            anchors.rightMargin: tokens.spaceXL
            // 4.9.0-beta14（T-100）：三键顶边距窗顶 = chromeTopInset（与 B/C 同值）。
            anchors.top: parent.top
            anchors.topMargin: tokens.chromeTopInset
            compact: layoutA.compact
        }
    }

    // 底部双行控制栏
    Rectangle {
        id: bottomBar
        objectName: "chromeBottomA"
        // 媒体库滑出面板打开时整条 chrome 退出：面板占 9/10，底条只会在面板下缘露出一截。
        // T-106：底带只看 chromeBottomReveal——指针进窗顶时这条不该跟着亮。
        visible: ShowModel.chromeBottomPresent(layoutA.hasFile, layoutA.overlayName)
                 && uiState.chromeBottomReveal > 0.004
        opacity: uiState.chromeBottomReveal
        transform: Translate { y: (1 - uiState.chromeBottomReveal) * 6 }
        // 4.9.0-beta20（T-109）：控制条四周留 spaceM 缝，回到「浮在画面上的卡片」。
        //
        // beta13（T-99）贴死窗缘，是为了消掉「窗口底部一条黑线」。那条黑线的成因不是
        // 「有缝」，而是**只有底边一条缝、左右贴死**：缝在窗底横贯整窗，两端接到窗角，
        // 加上浅色底板截在它上面，就成了给窗口描的一条边。四周都有缝时读法完全不同——
        // 卡片四周一圈等宽的底，是「卡片浮在画面上」，不是「窗口有一条边」。
        // 而且 T-74 之后画面由 VideoHost 在场景图里画、铺满整窗，缝里露出的是画面本身，
        // 不是窗口清屏色（beta13 时代的成因），所以不会再出现「窗底色带」。
        anchors {
            bottom: parent.bottom
            left: parent.left
            right: parent.right
            topMargin: 0
            bottomMargin: tokens.spaceM
            leftMargin: tokens.spaceM
            // 让位时右缝 = 让位带 + spaceM，与左缝同值；不让位时 = spaceM。
            rightMargin: layoutA.barRightReserve
        }
        height: (layoutA.compact || layoutA.shortLayout) ? tokens.compactBarH : tokens.transportHeight
        // 浮起的卡片：圆角取窗口圆角本身（8），与窗弧同一档，不往外鼓。
        radius: win.windowRadius
        // 底板走 chromePlate：样式（实色/着色/玻璃）与不透明度都由令牌层算，
        // 下限（深 0.75 / 浅 0.55）保证压在纯白画面上字还看得见（D17 复算）。
        color: tokens.chromePlate
        // 浮卡四周画 1px 描边：卡片四边都离开窗缘，描边是卡片自己的边界，不再压在窗缘上，
        // 因此不会读成「给窗口描轮廓」（那是贴死时的问题，见 T-99）。
        border.width: tokens.stroke
        border.color: tokens.border

        ChromeSheen {
            anchors.fill: parent
            cornerRadius: bottomBar.radius
        }

        // 控制条空白处吞掉全部鼠标操作，不让单击 / 双击 / 右键 / 滚轮 / 侧键穿透到视频层。
        // 不启 hoverEnabled：悬停仍由底条 HoverHandler 与条内控件自己收。
        MouseArea {
            objectName: "chromeBlankClickGuard"
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onClicked: {}
            onDoubleClicked: {}
            onWheel: function (wheel) { wheel.accepted = true }
        }

        // 4.1.2：底条本体也上报悬停，Main.qml 的 chromeHideTimer 取「底部热区 ∪ 本条」并集。
        // 只让热区作数时，控制条压在热区之上、抢走 hover，热区就判成「鼠标离开」，
        // 2.5s 后照常隐藏、光标落回热区又亮起——用户看到的就是「鼠标停在控制条上一直闪」。
        // 4.1.3：底条本体上报悬停，走 uiState（C++ 单例）——三套布局都能写、Main.qml 都能读。
        // 4.1.2 写的是 `Window.window.chromeBarHovered`：那是 QQuickView 窗口对象，属性并不在那里，
        // 赋值被静默丢弃，判定恒 false，闪烁照旧。
        HoverHandler {
            // 不消费 hover：条内的按钮/滑杆还要各自拿悬停态。
            blocking: false
            onHoveredChanged: {
                if (typeof uiState !== "undefined")
                    uiState.barHovered = hovered
            }
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: tokens.spaceXXL
            anchors.rightMargin: tokens.spaceXXL
            anchors.topMargin: layoutA.denseChrome ? tokens.spaceXS : tokens.spaceM
            anchors.bottomMargin: layoutA.denseChrome ? tokens.spaceXS : tokens.spaceM
            // 紧凑档把进度条与走带行之间的 2px 去掉：64 的条高正好等于
            // 24（进度条）+ 32（主动作）+ 上下各 4，多这 2px 就要从进度条里挤。
            spacing: layoutA.denseChrome ? 0 : tokens.spaceHair

            SeekBar {
                Layout.fillWidth: true
                position: player.position
                fastSeek: player.fastSeekMode
                duration: player.duration
                live: player.live
                chapters: player.chapters
                abA: player.abLoopA
                abB: player.abLoopB
                previewEnabled: typeof prefs !== "undefined" ? prefs.seekPreview : true
                thumbEnabled: typeof prefs !== "undefined" ? prefs.seekThumb : true
                onSeekRequested: function (value) { win.action("seekTo", value) }
                onScrubStarted: win.action("seekScrubBegin")
                onScrubMoved: function (value) { win.action("seekScrubTo", value) }
                onScrubEnded: win.action("seekScrubEnd")
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceM

                IconButton {
                    // 播放/暂停是控制条的主动作：比其它图标大一号，靠尺寸而不是加底色区分主次。
                    // 紧凑档（宽度 < 560 或窗口矮于 520）降回 ctrlH：DESIGN-SYSTEM §8 的
                    //「紧凑下按钮由 ctrlHL 降为 ctrlH」在这里落地——64 的条高（本条 + 上 8 + 下 8）
                    // 只付得起 24 的进度条 + 32 的主动作，40 会把 RowLayout 顶出条外。
                    buttonSize: layoutA.denseChrome ? tokens.ctrlH : tokens.ctrlH + 8
                    iconSize: layoutA.denseChrome ? tokens.iconL : tokens.iconXL
                    label: player.paused ? qsTr("播放") : qsTr("暂停")
                    icon: layoutA.iconBase + (player.paused ? "play.svg" : "pause.svg")
                    actionId: "playPause"
                    onClicked: win.action("playPause")
                }
                IconButton {
                    label: qsTr("后退 10 秒")
                    icon: layoutA.iconBase + "seek-back.svg"
                    actionId: "seekBack10"
                    onClicked: win.action("seekBack10")
                }
                IconButton {
                    label: qsTr("前进 10 秒")
                    icon: layoutA.iconBase + "seek-forward.svg"
                    actionId: "seekForward10"
                    onClicked: win.action("seekForward10")
                }
                // 追剧动线（4.6.0 / T-53）：播放 → 前后 10 秒 → 上一集 → 下一集 → 跳片头。
                // 「接着看下一集」是剧集场景里比任何设置都高频的动作，此前只在右键菜单和
                // 快捷键 N/P 里，等于让用户去背键位。
                IconButton {
                    label: qsTr("上一集")
                    icon: layoutA.iconBase + "prev-episode.svg"
                    actionId: "prevEpisode"
                    onClicked: win.action("prevEpisode")
                }
                IconButton {
                    label: qsTr("下一集")
                    icon: layoutA.iconBase + "next-episode.svg"
                    actionId: "nextEpisode"
                    onClicked: win.action("nextEpisode")
                }
                // 跳片头：真正的判据是「设置 → 播放 里的片头秒数」，不是有没有章节——
                // skipIntro 走的是 introSkipSeconds 定点跳转（WindowController::skipTo）。
                // 没配秒数就按统一禁用态呈现（不接点击、图标 0.4），不再用 opacity 0.55 假装禁用却仍可点。
                IconButton {
                    label: qsTr("跳过片头")
                    icon: layoutA.iconBase + "skip-intro.svg"
                    enabled: typeof prefs !== "undefined" && prefs.introSkipSeconds > 0
                    actionId: "skipIntro"
                    onClicked: win.action("skipIntro")
                }

                VolumeBar {
                    visible: capacity.showVolume
                    Layout.preferredWidth: tokens.transportVolumeW
                    Layout.alignment: Qt.AlignVCenter
                    value: player.muted ? 0 : player.volume
                    onVolumeSet: function (v) { win.action("volumeSet", v) }
                }
                IconButton {
                    label: player.muted ? qsTr("取消静音") : qsTr("静音")
                    icon: layoutA.iconBase + (player.muted ? "volume-mute.svg" : "volume.svg")
                    active: player.muted
                    actionId: "toggleMute"
                    onClicked: win.action("toggleMute")
                }

                Item { Layout.fillWidth: true }

                // 4.5.0（T-30）：非默认状态直接摆在条上（字幕关 / 非首条音轨 / 软解），
                // 数据来自 playerState，宽不够时由 capacity.showStatus 一票收起。
                StatusChips { visible: capacity.showStatus; maxChips: capacity.showStatusTwo ? 2 : 1 }
                SpeedMenu { visible: capacity.showSpeed }
                // 低频动作统一进溢出菜单（4.6.0 / T-53）：章节 / 画面比例 / A-B 循环 / 书签。
                // 它们此前各占一枚图标，把「下一集」这类高频动作挤出了条外。
                // 循环进行中这枚按钮会点亮，菜单项改成「取消 A-B 循环」——T-58 的出口之一。
                TransportOverflow {
                    iconBase: layoutA.iconBase
                    visibleWhen: true
                }
                // 收起的入口仍可从右键菜单进入（音轨/字幕/章节/媒体库/播放队列）。
                IconButton {
                    visible: capacity.showTracks
                    label: qsTr("音轨：%1 条").arg(player.audioTracks.length)
                    icon: layoutA.iconBase + "audio-track.svg"
                    // 4.5.0（T-33）：这里原来写 actionId "showAudioMenu"、派发 "showTrackMenu"，
                    // 同一条按钮两个名字——命令面板里出现的 showAudioMenu 与这条按钮不是同一个
                    // 入口的等价物，焦点恢复与按键查表都会对不上。现在两边同名。
                    actionId: "showAudioMenu"
                    onClicked: win.action("showAudioMenu")
                }
                IconButton {
                    visible: capacity.showTracks
                    label: qsTr("字幕：%1 条").arg(player.subtitleTracks.length)
                    icon: layoutA.iconBase + "subtitle.svg"
                    // 有字幕轨时点亮：一条状态，不用再读数字。
                    active: player.subtitleTracks.length > 0
                    actionId: "showSubtitleMenu"
                    onClicked: win.action("showSubtitleMenu")
                }
                // 章节入口搬进溢出菜单（4.6.0 / T-53）：A7 的「常显不藏」原则由菜单延续——
                // 菜单里「章节：N 个 / 无」一行常显，点开仍是同一个 showChapterMenu。
                IconButton {
                    visible: capacity.showLibrary
                    label: qsTr("媒体库")
                    icon: layoutA.iconBase + "library.svg"
                    actionId: "openLibrary"
                    onClicked: win.action("openLibrary")
                }
                IconButton {
                    visible: capacity.showQueue
                    // 4.9.0 T-105 / T-120：点亮 = 面板在屏幕上或自动显示开着；文案按「点了会怎样」写。
                    label: layoutA.queueOpen
                           ? qsTr("播放队列（自动显示已开，点此隐藏）")
                           : qsTr("播放队列（点此显示）")
                    icon: layoutA.iconBase + "queue.svg"
                    actionId: "openQueue"
                    active: layoutA.queueButtonLit
                    onClicked: win.action("openQueue")
                }
                IconButton {
                    label: qsTr("设置")
                    icon: layoutA.iconBase + "settings.svg"
                    actionId: "openSettings"
                    onClicked: win.action("openSettings")
                }
                IconButton {
                    label: win.fullscreen ? qsTr("退出全屏") : qsTr("全屏")
                    icon: layoutA.iconBase + (win.fullscreen ? "fullscreen-exit.svg" : "fullscreen.svg")
                    actionId: "toggleFullscreen"
                    onClicked: win.action("toggleFullscreen")
                }
            }
        }
    }
}
