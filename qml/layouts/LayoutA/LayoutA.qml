import QtQuick
import QtQuick.Layouts
import "../../tokens"
import "../../components"

// 布局 A：经典播放器（设计稿 3.A）。
// 顶部悬浮标题条 84px（品牌 / 居中标题 / 窗口按钮），底部双行控制栏 86px。
// 拖拽与边缘缩放由 Main.qml 的壳层统一接管，布局内不再自己算位移。
Item {
    id: layoutA

    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    // 控制条容量按「控制条自身可用宽度」判断，不按窗口宽度：
    // 媒体库侧栏打开时控制条要收 368px，用窗口宽度判断会把按钮挤到被裁掉（体验走查 EX-01）。
    readonly property bool libraryOpen: typeof uiState !== "undefined" && uiState.overlayName === "library"
    readonly property bool overlayAny: typeof uiState !== "undefined" && uiState.overlayOpen
    readonly property real barWidth: width - tokens.spaceM * 2
                                       - (layoutA.libraryOpen ? tokens.libraryDockReserve : 0)
    readonly property bool showSecondary: layoutA.barWidth >= 820 && !layoutA.compact
    // 轨道菜单先收，面板入口后收；设置与全屏永远保留。
    readonly property bool showTrackButtons: layoutA.barWidth >= 960 && !layoutA.compact
    readonly property bool showPanelButtons: layoutA.barWidth >= 860 && !layoutA.compact
    // 设计稿 §1.5：A 的空态隐藏标题条与控制条，只留空态卡。
    readonly property bool hasFile: player.filePath !== ""

    Tokens { id: tokens }

    EmptyState {
        // 覆盖面板打开时不再画空态卡，否则它会浮在面板之上（布局槽位 z 高于面板）。
        visible: !layoutA.hasFile && !layoutA.overlayAny
        anchors.centerIn: parent
        // 队列侧栏占住右缘时，空态卡要在剩下的画面里居中：
        // 视频窗已经内缩，QML 还按整窗居中就会从侧栏底下穿过去（1000 宽实测）。
        anchors.horizontalCenterOffset: -(typeof uiState !== "undefined" ? uiState.queueDockReserve : 0) / 2
        onOpenRequested: win.action("openFile")
    }

    // 空态下标题条隐藏，但仍需要能关闭/最小化窗口（窗口按钮单独浮在右上）。
    WindowButtons {
        visible: !layoutA.hasFile && uiState.chromeVisible
        anchors { top: parent.top; right: parent.right; margins: tokens.spaceXL }
        compact: layoutA.compact
    }

    // 顶部悬浮标题条：设计稿 a-main 里没有实体底条，品牌/标题/窗控直接浮在画面上。
    Rectangle {
        id: topBar
        visible: uiState.chromeVisible && layoutA.hasFile
        anchors {
            top: parent.top
            left: parent.left
            right: parent.right
            margins: tokens.spaceM
        }
        height: tokens.topBarHeight
        radius: tokens.radiusL
        color: "transparent"
        border.width: 0

        Text {
            id: brand
            anchors.left: parent.left
            anchors.leftMargin: tokens.space3XL
            anchors.verticalCenter: parent.verticalCenter
            text: "PALUNE"
            color: tokens.accent
            font.pixelSize: tokens.fontS
            font.letterSpacing: tokens.trackingM
            font.weight: Font.DemiBold
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(parent.width - 320, 520)
            horizontalAlignment: Text.AlignHCenter
            text: player.title === "" ? qsTr("未打开文件") : player.title
            color: tokens.text
            font.pixelSize: tokens.fontSubtitle
            elide: Text.ElideRight
        }

        WindowButtons {
            anchors.right: parent.right
            anchors.rightMargin: tokens.spaceXL
            anchors.verticalCenter: parent.verticalCenter
            compact: layoutA.compact
        }
    }

    // 底部双行控制栏
    Rectangle {
        id: bottomBar
        visible: uiState.chromeVisible && layoutA.hasFile
        anchors {
            bottom: parent.bottom
            left: parent.left
            right: parent.right
            topMargin: 0
            bottomMargin: tokens.spaceM
            leftMargin: tokens.spaceM
            rightMargin: layoutA.libraryOpen ? tokens.libraryDockReserve : tokens.spaceM
        }
        height: layoutA.compact ? tokens.compactBarH : tokens.transportHeight
        radius: tokens.radiusL
        color: tokens.glass
        border.width: tokens.stroke
        border.color: tokens.border

        ColumnLayout {
            anchors.fill: parent
            anchors.leftMargin: tokens.spaceXXL
            anchors.rightMargin: tokens.spaceXXL
            anchors.topMargin: tokens.spaceM
            anchors.bottomMargin: tokens.spaceM
            spacing: tokens.spaceHair

            SeekBar {
                Layout.fillWidth: true
                position: player.position
                duration: player.duration
                chapters: player.chapters
                abA: player.abLoopA
                abB: player.abLoopB
                onSeekRequested: function (value) { win.action("seekTo", value) }
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceM

                PillButton {
                    label: player.paused ? qsTr("播放") : qsTr("暂停")
                    highlighted: true
                    actionId: "playPause"
                    onClicked: win.action("playPause")
                }
                PillButton { label: "-10s"; actionId: "seekBack10"; onClicked: win.action("seekBack10") }
                PillButton { label: "+10s"; actionId: "seekForward10"; onClicked: win.action("seekForward10") }

                VolumeBar {
                    visible: layoutA.showSecondary
                    Layout.preferredWidth: 110
                    Layout.alignment: Qt.AlignVCenter
                    value: player.muted ? 0 : player.volume
                    onVolumeSet: function (v) { win.action("volumeSet", v) }
                }
                PillButton {
                    label: player.muted ? qsTr("取消静音") : qsTr("静音")
                    actionId: "toggleMute"
                    onClicked: win.action("toggleMute")
                }

                Item { Layout.fillWidth: true }

                SpeedMenu {}
                // A-B 循环进行中才出现：这条按钮本身就是「现在在循环」的状态灯，
                // 点一下就是取消，不需要再去找快捷键。
                PillButton {
                    visible: player.abLoopB >= 0
                    label: qsTr("A-B 循环中")
                    highlighted: true
                    actionId: "abLoopClear"
                    onClicked: win.action("abLoopClear")
                }
                // 收起的入口仍可从右键菜单进入（音轨/字幕/章节/媒体库/播放队列）。
                PillButton {
                    visible: layoutA.showTrackButtons
                    label: qsTr("音轨 ") + player.audioTracks.length
                    actionId: "showAudioMenu"
                    onClicked: win.action("showTrackMenu", "audio")
                }
                PillButton {
                    visible: layoutA.showTrackButtons
                    label: qsTr("字幕 ") + player.subtitleTracks.length
                    actionId: "showSubtitleMenu"
                    onClicked: win.action("showTrackMenu", "subtitle")
                }
                // A7：无章节不再藏按钮（藏起来等于告诉用户「这播放器没有章节功能」）。
                // 按钮常显、标签带章数，点开由菜单空态文案解释「当前文件没有章节」。
                PillButton {
                    visible: layoutA.showTrackButtons
                    label: qsTr("章节 ") + player.chapters.length
                    opacity: player.chapters.length > 0 ? 1 : 0.55
                    actionId: "showChapterMenu"
                    onClicked: win.action("showTrackMenu", "chapters")
                }
                PillButton { visible: layoutA.showPanelButtons && win.libraryEnabled; label: qsTr("媒体库"); actionId: "openLibrary"; onClicked: win.action("openLibrary") }
                PillButton { visible: layoutA.showPanelButtons; label: qsTr("队列"); actionId: "openQueue"; onClicked: win.action("openQueue") }
                PillButton { label: qsTr("设置"); actionId: "openSettings"; onClicked: win.action("openSettings") }
                PillButton {
                    label: win.fullscreen ? qsTr("退出全屏") : qsTr("全屏")
                    actionId: "toggleFullscreen"
                    onClicked: win.action("toggleFullscreen")
                }
            }
        }
    }
}
