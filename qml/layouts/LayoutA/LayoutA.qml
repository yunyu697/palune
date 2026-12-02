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
    readonly property bool showSecondary: width >= tokens.bpWide && !layoutA.compact
    // 设计稿 §1.5：A 的空态隐藏标题条与控制条，只留空态卡。
    readonly property bool hasFile: player.filePath !== ""
    // 媒体库以 352px 滑出侧栏打开时，底部控制条右边界收至 368px（设计稿 §3.A）。
    readonly property bool libraryOpen: typeof uiState !== "undefined" && uiState.overlayOpen

    Tokens { id: tokens }

    EmptyState {
        visible: !layoutA.hasFile
        anchors.centerIn: parent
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

                PillButton {
                    label: Math.round(player.speed * 100) / 100 + "x"
                    actionId: "speedUp"
                    onClicked: win.action("speedUp")
                }
                PillButton {
                    visible: layoutA.showSecondary
                    label: qsTr("音轨 ") + player.audioTracks.length
                    actionId: "showAudioMenu"
                    onClicked: win.action("showTrackMenu", "audio")
                }
                PillButton {
                    visible: layoutA.showSecondary
                    label: qsTr("字幕 ") + player.subtitleTracks.length
                    actionId: "showSubtitleMenu"
                    onClicked: win.action("showTrackMenu", "subtitle")
                }
                PillButton {
                    visible: layoutA.showSecondary && player.chapters.length > 0
                    label: qsTr("章节")
                    actionId: "showChapterMenu"
                    onClicked: win.action("showTrackMenu", "chapters")
                }
                PillButton { visible: layoutA.showSecondary; label: qsTr("媒体库"); actionId: "openLibrary"; onClicked: win.action("openLibrary") }
                PillButton { visible: layoutA.showSecondary; label: qsTr("队列"); actionId: "openQueue"; onClicked: win.action("openQueue") }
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
