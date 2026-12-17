import QtQuick
import QtQuick.Layouts
import "../../tokens"
import "../../components"

// 布局 C：紧凑影院（设计稿 3.C）。
// 窗口圆角 20（由壳层控制）；顶部细进度仅全屏显示；底部悬浮胶囊 62px 单行，
// 进度与时间都在胶囊内；左上标题胶囊、右上三枚圆形窗口按钮。
Item {
    id: layoutC

    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    readonly property bool hasFile: player.filePath !== ""
    readonly property bool overlayAny: typeof uiState !== "undefined" && uiState.overlayOpen

    Tokens { id: tokens }

    EmptyState {
        // 面板打开时不画空态卡：布局槽位 z 高于面板，否则卡片会盖在抽屉上。
        visible: !layoutC.hasFile && !layoutC.overlayAny
        anchors.centerIn: parent
        // 与 A 同口径：队列侧栏占右缘时，空态在剩余画面里居中。
        anchors.horizontalCenterOffset: -(typeof uiState !== "undefined" ? uiState.queueDockReserve : 0) / 2
        onOpenRequested: win.action("openFile")
    }

    // 全屏时才显示 2px 顶部进度条（设计稿 3.C）
    Item {
        id: topProgress
        visible: uiState.chromeVisible && win.fullscreen
        height: 2
        anchors { top: parent.top; left: parent.left; right: parent.right }
        Rectangle {
            anchors.fill: parent
            color: tokens.accent
            width: parent.width * (player.duration > 0 ? player.position / player.duration : 0)
        }
    }

    // 左上标题胶囊
    Rectangle {
        visible: uiState.chromeVisible && layoutC.hasFile
        anchors { top: parent.top; left: parent.left; margins: tokens.spaceXL }
        height: 36
        width: titleText.implicitWidth + 32
        radius: tokens.radiusL
        color: tokens.glass
        border.width: tokens.stroke
        border.color: tokens.border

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
    WindowButtons {
        visible: uiState.chromeVisible
        anchors { top: parent.top; right: parent.right; margins: tokens.spaceXL }
        compact: layoutC.compact
    }

    // 底部悬浮胶囊
    Rectangle {
        id: capsule
        visible: uiState.chromeVisible && layoutC.hasFile
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: layoutC.compact ? tokens.spaceL : tokens.space3XL
        height: layoutC.compact ? 44 : tokens.capsuleHeight
        width: Math.min(parent.width - (layoutC.compact ? 24 : 48),
                        layoutC.compact ? 720 : 980)
        radius: height / 2
        color: tokens.glass
        border.width: tokens.stroke
        border.color: tokens.borderStrong

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: tokens.spaceM
            anchors.rightMargin: tokens.spaceL
            spacing: tokens.spaceM

            PillButton {
                label: player.paused ? qsTr("播放") : qsTr("暂停")
                highlighted: true
                actionId: "playPause"
                onClicked: win.action("playPause")
            }
            PillButton { label: "-10"; actionId: "seekBack10"; onClicked: win.action("seekBack10") }
            PillButton { label: "+10"; actionId: "seekForward10"; onClicked: win.action("seekForward10") }

            SeekBar {
                Layout.fillWidth: true
                position: player.position
                duration: player.duration
                chapters: player.chapters
                abA: player.abLoopA
                abB: player.abLoopB
                onSeekRequested: function (value) { win.action("seekTo", value) }
            }

            VolumeBar {
                visible: !layoutC.compact
                Layout.preferredWidth: 92
                value: player.muted ? 0 : player.volume
                onVolumeSet: function (v) { win.action("volumeSet", v) }
            }
            PillButton {
                visible: !layoutC.compact
                label: player.muted ? qsTr("取消静音") : qsTr("静音")
                actionId: "toggleMute"
                onClicked: win.action("toggleMute")
            }
            SpeedMenu {
                visible: !layoutC.compact
            }
            PillButton { visible: !layoutC.compact; label: qsTr("音轨"); actionId: "showAudioMenu"; onClicked: win.action("showTrackMenu", "audio") }
            PillButton { visible: !layoutC.compact; label: qsTr("字幕"); actionId: "showSubtitleMenu"; onClicked: win.action("showTrackMenu", "subtitle") }
            // A7：无章节也保留入口，只在视觉上压暗；点开由菜单空态文案解释。
            PillButton { visible: !layoutC.compact; label: qsTr("章节"); opacity: player.chapters.length > 0 ? 1 : 0.55; actionId: "showChapterMenu"; onClicked: win.action("showTrackMenu", "chapters") }
            PillButton { visible: win.libraryEnabled; label: qsTr("媒体库"); actionId: "openLibrary"; onClicked: win.action("openLibrary") }
            PillButton { visible: !layoutC.compact; label: qsTr("队列"); actionId: "openQueue"; onClicked: win.action("openQueue") }
            PillButton { label: qsTr("设置"); actionId: "openSettings"; onClicked: win.action("openSettings") }
            PillButton {
                label: win.fullscreen ? qsTr("还原") : qsTr("全屏")
                actionId: "toggleFullscreen"
                onClicked: win.action("toggleFullscreen")
            }
        }
    }
}
