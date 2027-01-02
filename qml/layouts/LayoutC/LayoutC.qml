import QtQuick
import QtQuick.Layouts
import "../../tokens"
import "../../components"
import "../../components/Dock.js" as Dock
import "../../components/LayoutMetrics.js" as Metrics
import "../../components/ShowModel.js" as ShowModel

// 布局 C：紧凑影院（设计稿 3.C）。
// 窗口圆角 20（由壳层控制）；顶部细进度仅全屏显示；底部悬浮胶囊 62px 单行，
// 进度与时间都在胶囊内；左上标题胶囊、右上三枚圆形窗口按钮。
Item {
    id: layoutC

    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    // 矮窗（1.8.0）：窗口高低于 tokens.bpShort(520) 时与宽度紧凑同一档：
    // 胶囊 62→44、底边距 24→12，矮窗里把 30px 还给画面。
    readonly property bool shortLayout: layoutC.height < tokens.bpShort
    readonly property bool denseChrome: layoutC.compact || layoutC.shortLayout
    readonly property bool hasFile: player.filePath !== ""
    // C 的控制条只有一行：进度条有最小宽度，窗口一窄就必须按优先级收按钮，
    // 否则整行溢出、图标被窗口边缘裁掉（2026-12-18 实测 660 宽时章节图标被切）。
    // 优先级：播放/±10/追剧三键/进度/静音/设置/全屏 常驻 → 音量条 → 倍速 → 轨道 → 媒体库/队列；
    // 章节、画面比例、A-B、书签不占走带位，收进「⋯」溢出菜单（4.6.0）。
    readonly property bool showVolume: capacity.showVolume
    readonly property bool showSpeed: capacity.showSpeed
    readonly property bool showTracks: capacity.showTracks
    readonly property bool showPanelEntries: capacity.showPanels
    readonly property bool showLibraryEntry: capacity.showLibrary
    readonly property bool showQueueEntry: capacity.showQueue
    // 胶囊自身宽度：封顶 980（紧凑 720）。判断容量必须用胶囊宽度，不是窗口宽度——
    // 1400 宽窗口里胶囊只有 980，按窗口宽度算会把按钮放进一个塞不下的盒子。
    // 挤压档下胶囊只能在画面里居中：宽度扣掉列宽，中心左移半个列宽，
    // 否则胶囊右半截会钻到面板底下（A/B 的对应处理分别是收控制条、收顶栏与走带行）。
    // 面板状态唯一来源（T-120）：与 A 一样只读 Main 同步下来的 overlayName。
    readonly property string overlayName: typeof uiState !== "undefined"
                                          ? ShowModel.normalizePanel(uiState.overlayName) : ""
    // T-123：队列让位进度（0..1），与 Main / A 共用同一个时基。
    readonly property real dockReveal: typeof uiState !== "undefined" ? uiState.dockReveal : 0
    readonly property bool queueButtonLit: ShowModel.queueButtonActive(layoutC.overlayName,
                                                                        typeof prefs !== "undefined" && prefs.queuePinned)
    // 4.3.0：队列两档都让位（C 出厂走通高列），媒体库是覆盖面板不让位。
    readonly property string queueMode: Dock.queueMode(typeof prefs !== "undefined" ? prefs.panelDock : "auto",
                                                       "C")
    readonly property int columnWidth: Dock.panelColumn(tokens, layoutC.overlayName, layoutC.width, layoutC.compact)
    readonly property bool columnOpen: Dock.squeezePanel("C",
                                                          layoutC.queueMode,
                                                          layoutC.overlayName,
                                                          layoutC.overlayName === "queue"
                                                          || layoutC.dockReveal > 0) !== ""
    // 4.4.0：让位带宽统一读 LayoutMetrics（与 A / B / Main 同一个函数）。
    // T-123：跟随队列开合进度连续缩放，关闭时不再在 overlayName 清空那一刻弹回 0。
    readonly property real columnReserve: Metrics.yieldWidth(tokens, layoutC.width, layoutC.compact,
                                                             layoutC.overlayName, layoutC.queueMode,
                                                             layoutC.dockReveal)
    readonly property real capsuleW: Math.min(width - (compact ? 24 : 48)
                                             - (columnOpen ? columnReserve : 0),
                                             compact ? 720 : 980)

    readonly property Tokens tokens: Tokens
    readonly property string iconBase: "qrc:/resources/icons/"

    // 容量账本：单行胶囊里进度条与按钮抢同一行，所以要先扣掉进度条的最小宽度
    // （时间标签 ×2 + 轨道最小长）和两侧内边距，账面剩下的才是按钮能花的钱。
    TransportCapacity {
        id: capacity
        compact: layoutC.compact
        // 状态带没内容就不计票（4.6.0）：胶囊只有 980 宽，白扣 104px 会挤掉媒体库入口。
        chipsActive: playerState.chipKeys.length > 0
        libraryAvailable: win.libraryEnabled
        freeWidth: Math.max(0, layoutC.capsuleW - tokens.spaceM - tokens.spaceL
                               - (tokens.seekLabelW * 2 + tokens.spaceM * 2 + tokens.seekTrackMin)
                               - capacity.permanentCost)
    }

    EmptyState {
        // 覆盖式面板才挡住空态卡；队列是侧栏，不遮空态卡（T-120）。
        visible: ShowModel.emptyCardPresent(layoutC.hasFile, layoutC.overlayName)
        anchors.centerIn: parent
        onOpenRequested: win.action("openFile")
    }

    // 全屏时才显示 2px 顶部进度条（设计稿 3.C）
    Item {
        id: topProgress
        // T-106：贴在窗顶，属顶带。T-120：覆盖面板打开时随顶带一起退出。
        visible: win.fullscreen && ShowModel.chromeTopPresent(layoutC.hasFile, layoutC.overlayName)
                 && uiState.chromeTopReveal > 0.004
        opacity: uiState.chromeTopReveal
        height: 2
        anchors { top: parent.top; left: parent.left; right: parent.right }
        Rectangle {
            // T-120：只删 anchors.fill（它会接管 width，让播放比例宽度失效），四边各给一份。
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
            color: tokens.accent
            width: parent.width * (player.duration > 0 ? player.position / player.duration : 0)
        }
    }

    // 左上标题胶囊
    // 媒体库覆盖面板打开时收起：面板宽 = 窗口 × 0.9，左缘落在画面里，而胶囊最宽 392，
    // 任何实用窗宽下都会与抽屉标题撞在一起（660 窄窗实测「媒体库」被胶囊压住一半）。
    // 抽屉盖住画面时，画面上的信息胶囊本来也就没有价值，让位比叠着更好读。
    readonly property bool drawerCovering: ShowModel.chromeSuppressed(layoutC.overlayName)
    Rectangle {
        visible: ShowModel.chromeTopPresent(layoutC.hasFile, layoutC.overlayName)
                 && uiState.chromeTopReveal > 0.004
        opacity: uiState.chromeTopReveal
        transform: Translate { y: (1 - uiState.chromeTopReveal) * -6 }
        anchors { top: parent.top; left: parent.left; margins: tokens.spaceXL }
        height: 36
        width: titleText.implicitWidth + 32
        radius: tokens.radiusL
        color: tokens.chromePlate
        border.width: tokens.stroke
        border.color: tokens.border

        ChromeSheen { anchors.fill: parent; cornerRadius: parent.radius }

        Text {
            id: titleText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, 360)
            text: player.title === "" ? "PALUNE" : player.title
            color: tokens.text
            font.pixelSize: tokens.fontM
            elide: Text.ElideRight
        }
    }

    // 右上圆形窗口按钮
    // 4.8.0（T-13）：媒体库抽屉打开时三键一起收起，与 A/B 同一口径（A 的滑出面板、B 的
    // 覆盖面板都藏三键）。以前这里保留三键、只把 overVideo 切成界面色，结果三皮肤里只有 C
    // 一直浮着三个钮压在抽屉标题行上方——靠换色掩盖重叠，不是真解决。抽屉自己有「关闭」，
    // Esc 与露出的 1/10 也都能收，关窗退到「先收面板」这一步与 A/B 一致。
    WindowButtons {
        visible: ShowModel.windowButtonsPresent(layoutC.hasFile, layoutC.overlayName)
                 && uiState.chromeTopReveal > 0.004
        opacity: uiState.chromeTopReveal
        transform: Translate { y: (1 - uiState.chromeTopReveal) * -6 }
        // 有画面才压在画面上；空态时舞台是界面底色，三个键要跟着变浅。
        // 媒体库覆盖面板宽 = 窗口 × 0.9，盖住右上角，三键此时压在面板上，
        // 必须跟抽屉一起走界面色（否则浅色下是三个深灰圆钮压在白抽屉上）。
        // 挤压列不算：下面 rightMargin 已经把三键让进画面里。
        overVideo: ShowModel.chromeTopPresent(layoutC.hasFile, layoutC.overlayName)
        anchors { top: parent.top; right: parent.right
                  // 4.9.0-beta14（T-100）：三皮肤顶部统一一条窗顶线（原先这里是 spaceXL 16，
                  // A 34、B 2），切皮肤时三键不再上下跳。
                  topMargin: tokens.chromeTopInset
                  rightMargin: tokens.spaceXL + (layoutC.columnOpen ? layoutC.columnReserve : 0) }
        compact: layoutC.compact
    }

    // 底部悬浮胶囊
    Rectangle {
        id: capsule
        objectName: "chromeBottomC"
        // T-106：底带只看 chromeBottomReveal，指针进窗顶时这枚胶囊不该跟着亮。
        visible: ShowModel.chromeBottomPresent(layoutC.hasFile, layoutC.overlayName)
                 && uiState.chromeBottomReveal > 0.004
        opacity: uiState.chromeBottomReveal
        transform: Translate { y: (1 - uiState.chromeBottomReveal) * 6 }
        anchors.horizontalCenter: parent.horizontalCenter
        // 挤压档：视觉中心落在画面中央，而不是整窗中央。
        // T-123：按动画进度连续左移，不取整，避免开合时胶囊逐帧抖动/贴合。
        anchors.horizontalCenterOffset: layoutC.columnOpen ? -layoutC.columnReserve / 2 : 0
        anchors.bottom: parent.bottom
        anchors.bottomMargin: layoutC.denseChrome ? tokens.spaceL : tokens.space3XL
        // 胶囊高度只取令牌：紧凑档 44 以前在这里写死，令牌里的 compactCapsuleH 没人用，
        // 改令牌不会生效（D6 的同类问题）。矮窗（<520）按同一档压。
        height: layoutC.denseChrome ? tokens.compactCapsuleH : tokens.capsuleHeight
        width: layoutC.capsuleW
        radius: height / 2
        color: tokens.chromePlate
        border.width: tokens.stroke
        border.color: tokens.borderStrong

        ChromeSheen { anchors.fill: parent; cornerRadius: parent.radius; reach: 0.30 }

        // 控制条空白处吞掉全部鼠标操作，不让单击 / 双击 / 右键 / 滚轮 / 侧键穿透到视频层；不启 hoverEnabled。
        MouseArea {
            objectName: "chromeBlankClickGuard"
            anchors.fill: parent
            acceptedButtons: Qt.AllButtons
            onClicked: {}
            onDoubleClicked: {}
            onWheel: function (wheel) { wheel.accepted = true }
        }

        // 4.1.3：胶囊本体上报悬停，走 uiState（C++ 单例）。4.1.2 写的
        // `Window.window.chromeBarHovered` 落在 QQuickView 窗口对象上，属性不在那里，
        // 赋值被静默丢弃，判定恒 false，闪烁照旧。
        HoverHandler {
            // 不消费 hover：胶囊里的按钮/滑杆还要各自拿悬停态。
            blocking: false
            onHoveredChanged: {
                if (typeof uiState !== "undefined")
                    uiState.barHovered = hovered
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: tokens.spaceM
            anchors.rightMargin: tokens.spaceL
            spacing: tokens.spaceM

            IconButton {
                buttonSize: tokens.ctrlH + 8
                iconSize: tokens.iconXL
                label: player.paused ? qsTr("播放") : qsTr("暂停")
                icon: layoutC.iconBase + (player.paused ? "play.svg" : "pause.svg")
                actionId: "playPause"
                onClicked: win.action("playPause")
            }
            IconButton {
                label: qsTr("后退 10 秒")
                icon: layoutC.iconBase + "seek-back.svg"
                actionId: "seekBack10"
                onClicked: win.action("seekBack10")
            }
            IconButton {
                label: qsTr("前进 10 秒")
                icon: layoutC.iconBase + "seek-forward.svg"
                actionId: "seekForward10"
                onClicked: win.action("seekForward10")
            }
            // 追剧动线（4.6.0 / T-53）：播放 → 前后 10 秒 → 上一集 → 下一集 → 跳片头。
            // 窄胶囊里这三枚比章节/画面比例更值钱，所以换出。
            IconButton {
                label: qsTr("上一集")
                icon: layoutC.iconBase + "prev-episode.svg"
                actionId: "prevEpisode"
                onClicked: win.action("prevEpisode")
            }
            IconButton {
                label: qsTr("下一集")
                icon: layoutC.iconBase + "next-episode.svg"
                actionId: "nextEpisode"
                onClicked: win.action("nextEpisode")
            }
            IconButton {
                label: qsTr("跳过片头")
                icon: layoutC.iconBase + "skip-intro.svg"
                // 判据是设置里的片头秒数（skipIntro 走 introSkipSeconds 定点跳转）；没配走统一禁用态。
                enabled: typeof prefs !== "undefined" && prefs.introSkipSeconds > 0
                actionId: "skipIntro"
                onClicked: win.action("skipIntro")
            }

            VolumeBar {
                visible: layoutC.showVolume
                Layout.preferredWidth: tokens.transportVolumeW
                value: player.muted ? 0 : player.volume
                onVolumeSet: function (v) { win.action("volumeSet", v) }
            }
            IconButton {
                label: player.muted ? qsTr("取消静音") : qsTr("静音")
                icon: layoutC.iconBase + (player.muted ? "volume-mute.svg" : "volume.svg")
                active: player.muted
                actionId: "toggleMute"
                onClicked: win.action("toggleMute")
            }

            // 三段解剖（DESIGN-SYSTEM §13.4）：左=传输族（播放→-10s→+10s→音量→静音），
            // 中=进度与时间，右=视图与窗口。以前进度条夹在传输键与音量之间，
            // 把同一族拆成两截，与 A/B 对不上。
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

            // 4.5.0（T-30）：非默认状态直接摆在胶囊里。
            StatusChips { visible: capacity.showStatus; maxChips: capacity.showStatusTwo ? 2 : 1 }
            SpeedMenu {
                visible: layoutC.showSpeed
            }
            // 低频动作进溢出菜单（4.6.0 / T-53）：章节 / 画面比例 / A-B 循环 / 书签。
            TransportOverflow {
                iconBase: layoutC.iconBase
                visibleWhen: true
            }
            IconButton {
                visible: layoutC.showTracks
                label: qsTr("音轨：%1 条").arg(player.audioTracks.length)
                icon: layoutC.iconBase + "audio-track.svg"
                actionId: "showAudioMenu"
                onClicked: win.action("showAudioMenu")
            }
            IconButton {
                visible: layoutC.showTracks
                label: qsTr("字幕：%1 条").arg(player.subtitleTracks.length)
                icon: layoutC.iconBase + "subtitle.svg"
                active: player.subtitleTracks.length > 0
                actionId: "showSubtitleMenu"
                onClicked: win.action("showSubtitleMenu")
            }
            // 章节入口搬进溢出菜单（4.6.0 / T-53），A7 的「常显不藏」由菜单一行延续。
            IconButton {
                visible: layoutC.showLibraryEntry
                label: qsTr("媒体库")
                icon: layoutC.iconBase + "library.svg"
                actionId: "openLibrary"
                onClicked: win.action("openLibrary")
            }
            IconButton {
                visible: layoutC.showQueueEntry
                // 4.9.0 T-105 / T-120：点亮 = 面板在屏幕上或自动显示开着；文案按「点了会怎样」写。
                label: layoutC.overlayName === "queue"
                       ? qsTr("播放队列（自动显示已开，点此隐藏）")
                       : qsTr("播放队列（点此显示）")
                icon: layoutC.iconBase + "queue.svg"
                actionId: "openQueue"
                active: layoutC.queueButtonLit
                onClicked: win.action("openQueue")
            }
            IconButton {
                label: qsTr("设置")
                icon: layoutC.iconBase + "settings.svg"
                actionId: "openSettings"
                onClicked: win.action("openSettings")
            }
            IconButton {
                label: win.fullscreen ? qsTr("退出全屏") : qsTr("全屏")
                icon: layoutC.iconBase + (win.fullscreen ? "fullscreen-exit.svg" : "fullscreen.svg")
                actionId: "toggleFullscreen"
                onClicked: win.action("toggleFullscreen")
            }
        }
    }
}
