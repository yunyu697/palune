import QtQuick
import QtQuick.Layouts
import "../../tokens"
import "../../components"

// 布局 B：专业工作台（设计稿 3.B）。
// 顶部扁平栏 52px（品牌 / 标签页 / 文件名 / 窗口按钮）、右侧检查器 344px、
// 底部技术信息条 34px + 控制条 82px。拖拽与缩放由壳层统一接管。
Item {
    id: layoutB

    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    // 拖动中的临时宽度；松手后写入 UiStateStore（按主题独立持久化）。
    property real dragWidth: 0
    readonly property int storedWidth: typeof uiState !== "undefined" ? uiState.panelWidth("B") : 344
    readonly property int dockWidth: layoutB.compact ? 224 : (dragWidth > 0 ? dragWidth : storedWidth)
    readonly property bool shortHeight: layoutB.height < tokens.bpNarrow
    readonly property bool hasFile: player.filePath !== ""
    readonly property bool overlayAny: typeof uiState !== "undefined" && uiState.overlayOpen
    property string inspectorTab: "media"
    // 队列清空确认：B 检查器里也必须二次确认（同一动作不能两套安全口径）。
    property bool confirmClear: false

    readonly property int topBarHeight: 52
    readonly property int techBarHeight: layoutB.compact ? 0 : 34
    readonly property int controlBarHeight: layoutB.compact ? 64 : 82

    // 技术条按宽度分档：字段全摆出来时窗口一窄就互相挤，最后两个字直接被截掉
    // （实机表现为「时长 00:0…」「工作台」贴边）。宁可少显示两栏，也不要显示半截。
    readonly property bool techMid: layoutB.width >= tokens.bpWide
    readonly property bool techFull: layoutB.width >= tokens.bpRoomy

    Tokens { id: tokens }
    readonly property string iconBase: "qrc:/resources/icons/"
    // 走带行同样只有一行：进度条有最小宽度，行内放不下时必须按优先级收按钮，
    // 否则最后一个轨道图标会被窗口右边缘切掉（2026-12-18 实测 660 宽时复现）。
    // 容量规则与 A/C 共用一套（TransportCapacity），不再各自定阈值。
    readonly property bool showVolume: capacity.showVolume
    readonly property bool showSpeed: capacity.showSpeed
    readonly property bool showTracks: capacity.showTracks
    readonly property bool showAspect: capacity.showAspect

    // B 的控制条横跨整窗、右侧检查器不占控制条那一行，所以只要扣两侧内边距、
    // 进度条最小宽度与常驻动作；不做「宽窗多给一点」的额外补偿。
    TransportCapacity {
        id: capacity
        compact: layoutB.compact
        freeWidth: Math.max(0, layoutB.width - (layoutB.compact ? tokens.spaceM : tokens.spaceXL) * 2
                               - (tokens.seekLabelW * 2 + tokens.spaceM * 2 + tokens.seekTrackMin)
                               - ((tokens.ctrlH + 8) + tokens.ctrlH * 5 + tokens.spaceM * 6))
    }

    EmptyState {
        // 面板打开时隐藏：布局槽位 z 高于覆盖面板，否则空态卡会浮在面板上。
        visible: player.filePath === "" && !layoutB.overlayAny
        anchors.centerIn: parent
        onOpenRequested: win.action("openFile")
    }

    // 右列不透明底：B 的视频窗按检查器宽度向右内缩（dockWidth + 12），检查器上下留白
    // 与底部的右列区域没有视频；而 topBar/techBar/controlBar 都是半透明玻璃，
    // 桌面/上一个窗口会直接透上来（实机表现为「右侧变透明」）。
    // 先在整个右列铺一层不透明底，宽度与 WindowController::setVideoInsets 的右内缩完全一致。
    Rectangle {
        id: sideBackdrop
        // 与 dock 同步让位：这层是不透明底，留在面板之上会把面板右侧整块盖住。
        visible: uiState.chromeVisible && !layoutB.overlayAny
        anchors { top: parent.top; right: parent.right; bottom: parent.bottom }
        width: layoutB.dockWidth + 12
        color: tokens.layerSolidAlt
    }

    // 顶部扁平栏
    Rectangle {
        id: topBar
        visible: uiState.chromeVisible
        height: layoutB.topBarHeight
        anchors { top: parent.top; left: parent.left; right: parent.right }
        color: tokens.glass

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: tokens.spaceXL
            anchors.rightMargin: tokens.spaceL
            spacing: tokens.spaceM

            Text {
                text: "PALUNE"
                color: tokens.accent
                font.pixelSize: tokens.fontS
                font.letterSpacing: tokens.trackingM
                font.weight: Font.DemiBold
            }
            Rectangle { width: 1; height: 20; color: tokens.border }

            // 页签也是按钮：图标 + 悬停提示，选中态用图标底色而不是加粗文字。
            IconButton {
                label: qsTr("当前媒体")
                // 用「画面」而不是播放三角：控制条里已经有一个播放键，
                // 同一个窗口出现两个三角会让人分不清哪个是播放。
                icon: layoutB.iconBase + "media.svg"
                active: layoutB.inspectorTab === "media"
                actionId: "openFile"
                onClicked: layoutB.inspectorTab = "media"
            }
            IconButton {
                visible: !layoutB.compact && win.libraryEnabled
                label: qsTr("媒体库")
                icon: layoutB.iconBase + "library.svg"
                actionId: "openLibrary"
                onClicked: win.action("openLibrary")
            }
            IconButton {
                label: qsTr("播放队列")
                icon: layoutB.iconBase + "queue.svg"
                active: layoutB.inspectorTab === "queue"
                actionId: "openQueue"
                onClicked: layoutB.inspectorTab = "queue"
            }

            Item { Layout.fillWidth: true }

            // 当前文件名单独占中段并居中：之前它和「媒体/队列」并排贴在一起，
            // 看起来像第四个导航页签，长文件名还会把两侧按钮挤走。
            Text {
                Layout.maximumWidth: layoutB.width * tokens.filenameMaxRatio
                visible: !layoutB.compact && layoutB.hasFile
                horizontalAlignment: Text.AlignHCenter
                text: player.title
                color: tokens.textMuted
                font.pixelSize: tokens.fontS
                elide: Text.ElideMiddle
            }

            Item { Layout.fillWidth: true }

            IconButton {
                visible: !layoutB.compact
                label: qsTr("设置")
                icon: layoutB.iconBase + "settings.svg"
                actionId: "openSettings"
                onClicked: win.action("openSettings")
            }
            IconButton {
                label: win.fullscreen ? qsTr("退出全屏") : qsTr("全屏")
                icon: layoutB.iconBase + (win.fullscreen ? "fullscreen-exit.svg" : "fullscreen.svg")
                actionId: "toggleFullscreen"
                onClicked: win.action("toggleFullscreen")
            }
            WindowButtons {
                Layout.alignment: Qt.AlignVCenter
                compact: layoutB.compact
            }
        }
    }

    // 右侧检查器
    // 右侧检查器：设计稿里是浮在视频之上的独立卡片（四周留 12px，圆角 8），
    // 不是贴死窗口右缘/底缘的实心栏。
    Rectangle {
        id: dock
        objectName: "dockB"
        // 覆盖面板打开时让位：布局槽位 z 高于面板，检查器与它的不透明底会压住面板右侧。
        visible: uiState.chromeVisible && !layoutB.overlayAny
        width: layoutB.dockWidth
        radius: tokens.radiusS
        anchors {
            right: parent.right
            top: parent.top
            bottom: parent.bottom
            rightMargin: tokens.spaceL
            topMargin: layoutB.topBarHeight + 8
            bottomMargin: layoutB.techBarHeight + layoutB.controlBarHeight + 16
        }
        // 不透明底：alpha 0xf2 会让视频透上来，实机表现为「点击后右栏变透明」。
        color: tokens.layerSolidAlt
        border.width: tokens.stroke
        border.color: tokens.border
        // 显式压在控制条之上、且留 16px 安全间距，避免任何状态（主题切换/紧凑切换）
        // 下与控制条重叠（alpha10 问题 4）。
        z: 2

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: tokens.spaceM
            spacing: tokens.spaceS

            // 媒体页
            ColumnLayout {
                visible: layoutB.inspectorTab === "media"
                Layout.fillWidth: true
                spacing: tokens.spaceS

                Text {
                    text: qsTr("媒体信息")
                    color: tokens.accent
                    font.pixelSize: tokens.fontS
                    font.letterSpacing: tokens.trackingS
                }
                Text {
                    Layout.fillWidth: true
                    text: layoutB.hasFile ? player.title : "—"
                    color: tokens.text
                    font.pixelSize: tokens.fontTitle
                    font.weight: Font.DemiBold
                    wrapMode: Text.WrapAnywhere
                }
                Text {
                    Layout.fillWidth: true
                    text: layoutB.hasFile ? player.filePath : ""
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                    elide: Text.ElideMiddle
                }
                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }
                Text {
                    text: layoutB.hasFile ? qsTr("时长 ") + fmt(player.duration) : qsTr("时长 —")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                }
                Text {
                    text: layoutB.hasFile
                          ? qsTr("音轨 ") + player.audioTracks.length + qsTr(" · 字幕 ") + player.subtitleTracks.length
                          : qsTr("音轨 — · 字幕 —")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                }
                Text {
                    text: layoutB.hasFile
                          ? qsTr("解码 ") + layoutB.codecShort(player.videoCodec)
                          : qsTr("解码 —")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                    elide: Text.ElideRight
                    Layout.fillWidth: true
                }
                Text {
                    text: layoutB.hasFile
                          ? qsTr("速度 ") + (Math.round(player.speed * 100) / 100) + "x"
                          : qsTr("速度 —")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                }
                Item { Layout.fillHeight: true }
            }

            // 队列页：可编辑播放队列 + 独立的最近打开。
            ColumnLayout {
                visible: layoutB.inspectorTab === "queue"
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: tokens.spaceS
                // 344 宽的检查器塞不下「标题 + 五个按钮」：1.0.0 实测「清空」整颗被裁在右边外，
                // 只剩半个「清」字。标题行只留四个常用动作，清空下沉成单独一行。
                RowLayout {
                    Layout.fillWidth: true
                    spacing: tokens.spaceXS
                    Text {
                        text: qsTr("播放队列 %1").arg(queue.count)
                        color: tokens.accent
                        font.pixelSize: tokens.fontS
                        font.letterSpacing: tokens.trackingS
                    }
                    Item { Layout.fillWidth: true }
                    // 队列页的四个行内动作：图标 + 悬停提示（文字只做提示，不再占行宽）。
                    IconButton { buttonSize: 24; iconSize: tokens.iconM; label: qsTr("添加文件"); icon: layoutB.iconBase + "plus.svg"; onClicked: win.action("addToQueue") }
                    IconButton { buttonSize: 24; iconSize: tokens.iconM; label: qsTr("按名称排序"); icon: layoutB.iconBase + "sort.svg"; onClicked: queue.sortByName() }
                    IconButton { buttonSize: 24; iconSize: tokens.iconM; label: qsTr("保存队列"); icon: layoutB.iconBase + "save.svg"; onClicked: win.action("saveQueue") }
                    IconButton { buttonSize: 24; iconSize: tokens.iconM; label: qsTr("载入队列"); icon: layoutB.iconBase + "load.svg"; onClicked: win.action("loadQueue") }
                }
                Text {
                    visible: queue.count === 0
                    Layout.fillWidth: true
                    text: qsTr("队列为空：打开文件、拖入多个文件，或点「添加」")
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontS
                    wrapMode: Text.Wrap
                }
                ListView {
                    id: queueList
                    objectName: "queueListB"
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    model: queue.items
                    spacing: tokens.spaceHair
                    delegate: Rectangle {
                        id: queueRow
                        required property var modelData
                        required property int index
                        readonly property bool current: queue.currentIndex === index
                        width: queueList.width
                        height: 30
                        radius: tokens.radiusS
                        color: current ? tokens.accentSoft
                                       : (queueHover.containsMouse ? tokens.stateRow : "transparent")
                        Text {
                            anchors.fill: parent
                            anchors.leftMargin: tokens.spaceM
                            anchors.rightMargin: tokens.space3XL * 2
                            verticalAlignment: Text.AlignVCenter
                            text: (current ? "▶ " : "") + modelData.name
                            color: current ? tokens.accent : tokens.text
                            font.pixelSize: tokens.fontS
                            elide: Text.ElideMiddle
                        }
                        MouseArea {
                            id: queueHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: queue.setCurrentIndex(queueRow.index)
                        }
                        Row {
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceXS
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: tokens.spaceHair
                            visible: queueHover.containsMouse
                            Text {
                                text: qsTr("↑")
                                color: tokens.textMuted
                                font.pixelSize: tokens.fontS
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: queue.moveUp(queueRow.index)
                                }
                            }
                            Text {
                                text: qsTr("↓")
                                color: tokens.textMuted
                                font.pixelSize: tokens.fontS
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: queue.moveDown(queueRow.index)
                                }
                            }
                            Text {
                                text: "×"
                                color: tokens.textMuted
                                font.pixelSize: tokens.fontS
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: queue.removeAt(queueRow.index)
                                }
                            }
                        }
                    }
                }
                // 清空不可撤销：单独一行贴右 + 二次确认，与壳层侧栏同一口径。
                ColumnLayout {
                    Layout.fillWidth: true
                    visible: layoutB.confirmClear
                    spacing: tokens.spaceXS
                    Text {
                        Layout.fillWidth: true
                        text: qsTr("确认清空整个播放队列？此操作不可撤销。")
                        color: tokens.dangerDim
                        font.pixelSize: tokens.fontS
                        wrapMode: Text.WordWrap
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: tokens.spaceXS
                        Item { Layout.fillWidth: true }
                        PillButton {
                            label: qsTr("取消")
                            onClicked: layoutB.confirmClear = false
                        }
                        PillButton {
                            label: qsTr("清空")
                            highlighted: true
                            onClicked: {
                                layoutB.confirmClear = false
                                queue.clear()
                            }
                        }
                    }
                }
                RowLayout {
                    Layout.fillWidth: true
                    visible: queue.count > 0 && !layoutB.confirmClear
                    Item { Layout.fillWidth: true }
                    PillButton {
                        label: qsTr("清空队列")
                        onClicked: layoutB.confirmClear = true
                    }
                }
                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }
                Text {
                    text: qsTr("最近打开")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                    font.letterSpacing: tokens.trackingS
                }
                ListView {
                    id: recentList
                    objectName: "recentListB"
                    Layout.fillWidth: true
                    Layout.preferredHeight: 110
                    clip: true
                    model: win.recentFiles
                    spacing: tokens.spaceHair
                    currentIndex: typeof uiState !== "undefined" ? uiState.scrollIndex : -1
                    onCurrentIndexChanged: {
                        if (typeof uiState !== "undefined" && currentIndex >= 0
                                && recentList.count > 0)
                            uiState.scrollIndex = currentIndex
                    }

                    delegate: Rectangle {
                        id: recentRow
                        required property var modelData
                        required property int index
                        width: recentList.width
                        height: 30
                        radius: tokens.radiusS
                        readonly property bool selected: typeof uiState !== "undefined"
                                                          && uiState.selectedItemId === modelData.path
                        color: selected ? tokens.accentSoft
                                        : (recentHover.containsMouse ? tokens.stateRow : "transparent")

                        Text {
                            anchors.fill: parent
                            anchors.leftMargin: tokens.spaceM
                            anchors.rightMargin: tokens.spaceM
                            verticalAlignment: Text.AlignVCenter
                            text: modelData.name
                            color: selected ? tokens.accent : tokens.text
                            font.pixelSize: tokens.fontS
                            elide: Text.ElideMiddle
                        }
                        MouseArea {
                            id: recentHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                recentList.currentIndex = recentRow.index
                                if (typeof uiState !== "undefined")
                                    uiState.selectedItemId = recentRow.modelData.path
                                win.action("openRecent", recentRow.modelData.path)
                            }
                        }
                    }
                }
            }
        }

        // 左边缘拖拽改检查器宽度（紧凑模式固定宽度）
        Rectangle {
            id: resizeHandle
            visible: !layoutB.compact
            width: 6
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
            color: "transparent"

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.SizeHorCursor
                property real startMouseX: 0
                property int startWidth: 0
                property bool dragging: false
                onPressed: function (mouse) {
                    dragging = true
                    startWidth = dock.width
                    startMouseX = mapToItem(layoutB, mouse.x, 0).x
                }
                onPositionChanged: function (mouse) {
                    if (!dragging)
                        return
                    const globalX = mapToItem(layoutB, mouse.x, 0).x
                    layoutB.dragWidth = Math.max(240, Math.min(720,
                        startWidth + startMouseX - globalX))
                }
                onReleased: {
                    dragging = false
                    if (typeof uiState !== "undefined" && layoutB.dragWidth > 0)
                        uiState.setPanelWidth("B", layoutB.dragWidth)
                }
                onCanceled: dragging = false
            }
        }
    }

    // 底部技术信息条（设计稿 §4：字段来自播放器门面 player 暴露的技术属性；空态隐藏）
    Rectangle {
        id: techBar
        // 面板打开时收起：这层是纯信息条（解码/帧率/时长），留在面板上会糊住面板底部，
        // 而底部控制条属于可操作控件，必须留着。
        visible: uiState.chromeVisible && !layoutB.compact && layoutB.hasFile && !layoutB.overlayAny
        height: layoutB.techBarHeight
        anchors {
            left: parent.left
            right: parent.right
            bottom: controlBar.top
        }
        color: tokens.layerOverlay
        border.width: tokens.stroke
        border.color: tokens.border

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: tokens.spaceXL
            anchors.rightMargin: tokens.spaceXL
            spacing: tokens.spaceXL
            Text {
                text: qsTr("解码 ") + layoutB.codecShort(player.videoCodec)
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                elide: Text.ElideRight
                Layout.maximumWidth: 260
            }
            Text {
                text: qsTr("硬解 ") + layoutB.techValue(player.hwdec)
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.family: "Consolas"
            }
            Text {
                visible: layoutB.techMid
                text: player.videoFps > 0 ? player.videoFps.toFixed(3) + " fps" : "—"
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.family: "Consolas"
            }
            Text {
                visible: layoutB.techMid
                text: layoutB.bitrateText(player.videoBitrate)
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.family: "Consolas"
            }
            // 宽屏才摆 HDR / 音轨数 / 字幕数：这三栏是补充信息，挤掉时长与状态更不划算。
            Text {
                visible: layoutB.techFull
                text: qsTr("HDR ") + layoutB.techValue(player.hdrMode)
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
            }
            Text {
                visible: layoutB.techFull
                text: qsTr("音轨 ") + player.audioTracks.length
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
            }
            Text {
                visible: layoutB.techFull
                text: qsTr("字幕 ") + player.subtitleTracks.length
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
            }
            Item { Layout.fillWidth: true }
            Text {
                text: qsTr("时长 ") + fmt(player.duration)
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.family: "Consolas"
            }
            Text {
                text: qsTr("工作台")
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.letterSpacing: tokens.trackingS
            }
        }
    }

    // 底部控制条
    Rectangle {
        id: controlBar
        visible: uiState.chromeVisible
        height: layoutB.controlBarHeight
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        color: tokens.glass

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: layoutB.compact ? tokens.spaceM : tokens.spaceXL
            anchors.rightMargin: layoutB.compact ? tokens.spaceM : tokens.spaceXL
            anchors.topMargin: layoutB.compact ? tokens.spaceS : tokens.spaceM
            anchors.bottomMargin: layoutB.compact ? tokens.spaceS : tokens.spaceM
            spacing: tokens.spaceM

            SeekBar {
                Layout.fillWidth: true
                position: player.position
                duration: player.duration
                chapters: player.chapters
                abA: player.abLoopA
                abB: player.abLoopB
                onSeekRequested: function (value) { win.action("seekTo", value) }
            }
            IconButton {
                buttonSize: tokens.ctrlH + 8
                iconSize: tokens.iconXL
                label: player.paused ? qsTr("播放") : qsTr("暂停")
                icon: layoutB.iconBase + (player.paused ? "play.svg" : "pause.svg")
                actionId: "playPause"
                onClicked: win.action("playPause")
            }
            IconButton {
                label: qsTr("后退 10 秒")
                icon: layoutB.iconBase + "seek-back.svg"
                actionId: "seekBack10"
                onClicked: win.action("seekBack10")
            }
            IconButton {
                label: qsTr("前进 10 秒")
                icon: layoutB.iconBase + "seek-forward.svg"
                actionId: "seekForward10"
                onClicked: win.action("seekForward10")
            }
            VolumeBar {
                visible: layoutB.showVolume
                Layout.preferredWidth: tokens.transportVolumeW
                value: player.muted ? 0 : player.volume
                onVolumeSet: function (v) { win.action("volumeSet", v) }
            }
            IconButton {
                label: player.muted ? qsTr("取消静音") : qsTr("静音")
                icon: layoutB.iconBase + (player.muted ? "volume-mute.svg" : "volume.svg")
                active: player.muted
                actionId: "toggleMute"
                onClicked: win.action("toggleMute")
            }
            SpeedMenu { visible: layoutB.showSpeed }
            // 画面比例：非自动档点亮，提示画面已被改过。
            IconButton {
                visible: layoutB.showAspect
                label: qsTr("画面比例")
                icon: layoutB.iconBase + "aspect.svg"
                active: player.aspectRatio !== "" && player.aspectRatio !== "auto"
                actionId: "showAspectMenu"
                onClicked: win.action("showAspectMenu")
            }
            IconButton {
                visible: layoutB.showTracks
                label: qsTr("音轨：%1 条").arg(player.audioTracks.length)
                icon: layoutB.iconBase + "audio-track.svg"
                actionId: "showAudioMenu"
                onClicked: win.action("showTrackMenu", "audio")
            }
            IconButton {
                visible: layoutB.showTracks
                label: qsTr("字幕：%1 条").arg(player.subtitleTracks.length)
                icon: layoutB.iconBase + "subtitle.svg"
                active: player.subtitleTracks.length > 0
                actionId: "showSubtitleMenu"
                onClicked: win.action("showTrackMenu", "subtitle")
            }
            // A7：无章节也保留入口，只在视觉上压暗；点开由菜单空态文案解释。
            IconButton {
                visible: layoutB.showTracks
                label: qsTr("章节：%1 个").arg(player.chapters.length)
                icon: layoutB.iconBase + "chapters.svg"
                opacity: player.chapters.length > 0 ? 1 : 0.55
                actionId: "showChapterMenu"
                onClicked: win.action("showTrackMenu", "chapters")
            }
        }
    }

    // 视频区让位给右侧常驻检查器；布局切换时新布局会重新下发自己的内缩值。
    function syncVideoInsets() {
        if (typeof win === "undefined")
            return
        win.setVideoInsets(0, 0, dock.visible ? dock.width + 12 : 0, 0)
    }

    // 壳层「播放队列」入口（右键菜单 / Ctrl+Shift+Q / 工具栏）在 B 里落到检查器页签：
    // 再叠一层覆盖面板正是用户在 1.0.0 之后否掉的那个设计。
    // 直接监听 C++ 下发的动作信号，不依赖壳层去探测布局对象。
    Connections {
        target: win
        function onUiActionRequested(name, value) {
            if (name === "openQueue")
                layoutB.inspectorTab = "queue"
        }
    }

    Component.onCompleted: layoutB.syncVideoInsets()
    Component.onDestruction: if (typeof win !== "undefined") win.setVideoInsets(0, 0, 0, 0)

    Connections {
        target: dock
        function onWidthChanged() { layoutB.syncVideoInsets() }
        function onVisibleChanged() { layoutB.syncVideoInsets() }
    }

    function techValue(value) {
        return value && value !== "" ? value : "—"
    }

    // player.videoCodec 会给出完整描述（H.264 / AVC / MPEG-4 AVC / ...），
    // 技术条只显示第一段，避免把其余字段挤出可视区。
    function codecShort(value) {
        if (!value || value === "")
            return "—"
        return String(value).split(" / ")[0]
    }

    function bitrateText(value) {
        if (!value || value <= 0)
            return "—"
        return (value / 1000000).toFixed(2) + " Mbps"
    }

    function fmt(seconds) {
        if (!seconds || seconds <= 0)
            return "00:00"
        var total = Math.floor(seconds)
        var h = Math.floor(total / 3600)
        var m = Math.floor((total % 3600) / 60)
        var s = total % 60
        function pad(v) { return v < 10 ? "0" + v : "" + v }
        return (h > 0 ? h + ":" : "") + pad(m) + ":" + pad(s)
    }
}
