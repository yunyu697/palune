import QtQuick
import QtQuick.Layouts
import "tokens"
import "components"

// 播放队列侧栏（shell 层，不属于任何布局）。
// A/B/C 共用同一个入口：右键菜单「播放队列…」、Ctrl+Shift+Q、A/C 工具栏「队列」按钮。
// 数据源：PlayQueue（configDir/queue.json 自动持久化）。
//
// 形态：右侧停靠、**挤压画面**（与 B 版右侧检查器同一条公式 win.setVideoInsets）。
// 1.0.0 时这里是 scrim + 居中 760×620 卡，整块盖住视频；用户明确说这是坏设计
// （"弹窗挡在视频前面"）。改成窄栏后：画面右缘让出 dockWidth，谁也挡不住谁。
Item {
    id: queuePanel
    objectName: "queuePanel"
    signal closeRequested()

    Tokens { id: tokens }

    readonly property bool hasItems: typeof queue !== "undefined" && queue.items.length > 0
    property bool confirmClear: false

    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    // 侧栏宽度：令牌给 360（紧凑 240），但要同时满足两条约束 —— 画面至少留 420、
    // 侧栏不超过窗口 30%。1000 宽下只有 360 会吃掉 36%，画面剩 628，读起来像"半屏"。
    readonly property int dockWidth: Math.max(tokens.queueDockWidthCompact,
                                              Math.min(compact ? tokens.queueDockWidthCompact
                                                               : tokens.queueDockWidth,
                                                       width - tokens.queueDockMinVideo,
                                                       Math.round(width * tokens.queueDockMaxRatio)))
    // 上下预留：侧栏只能占「顶栏与控制条之间」那条带，否则控制条会从侧栏底下穿过去
    // （布局槽位 z 高于面板，实机表现是"侧栏被控制条横切一刀"）。
    // A 底部控制条 = transportHeight + 8 外边距，C 胶囊 = capsuleHeight + 24，其余按 B 的档位。
    readonly property string themeId: typeof themeRegistry !== "undefined" ? themeRegistry.currentTheme : "A"
    readonly property int topReserve: tokens.capsuleHeight + tokens.spaceM
    readonly property int bottomReserve: (themeId === "A" ? tokens.transportHeight + tokens.spaceM
                                       : themeId === "C" ? tokens.capsuleHeight + tokens.space3XL
                                                         : tokens.controlBarB) + tokens.spaceM
    readonly property int usableHeight: Math.max(0, height - topReserve - bottomReserve)
    // 矮窗口里「最近打开」会把队列本体挤没：低于 320 先让位给队列条目。
    readonly property bool showRecent: usableHeight >= 320

    // 只显示「所在文件夹」，不铺整条绝对路径：整条路径在条目里既读不完也读不懂，
    // 真正有用的信息是"这条来自哪个目录"。根目录之外用「…/」开头表示省略。
    function sourceText(path) {
        const value = String(path || "")
        if (value.indexOf("://") >= 0)
            return qsTr("服务器")
        const normalized = value.replace(/\\/g, "/")
        const cut = normalized.lastIndexOf("/")
        if (cut <= 0)
            return qsTr("本地文件")
        const folder = normalized.substring(0, cut)
        const name = folder.substring(folder.lastIndexOf("/") + 1)
        return name === "" ? qsTr("本地文件") : qsTr("…/%1").arg(name)
    }

    // 侧栏卡：右缘贴齐（留 spaceL 外边距，与 B 检查器一致），纵向落在顶栏与控制条之间。
    Rectangle {
        id: dock
        objectName: "queueDock"
        width: queuePanel.dockWidth
        height: queuePanel.usableHeight
        anchors.right: parent.right
        anchors.rightMargin: tokens.spaceL
        y: queuePanel.topReserve
        radius: tokens.radiusS
        // 必须不透明：layerCard 带 95% 透明度，视频亮部会从下面透上来，
        // 实机表现为条目文字后面有影子、长列表整体发花。
        color: tokens.layerSolidAlt
        border.width: tokens.stroke
        border.color: tokens.border

        // 卡片自身吃掉点击：不吃的话单击会落到下层视频层，变成"点侧栏却暂停了播放"。
        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: tokens.spaceL
            spacing: tokens.spaceM

            // 标题行：栏宽只有 360，六个动作平铺在这一行会互相挤成三字半，
            // 这里只留「标题 + 关闭」，动作下沉成一行等宽按钮。
            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceS

                Text {
                    text: qsTr("播放队列 %1").arg(queue.count)
                    color: tokens.accent
                    font.pixelSize: tokens.fontSubtitle
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }
                PillButton {
                    label: qsTr("关闭")
                    onClicked: queuePanel.closeRequested()
                }
            }

            // 动作按用途分两段读：左边「往队列里放东西」，右边界外存盘。
            // 四个等宽比六个参差更像一排；「清空队列」是危险操作，不放这一行。
            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceXS

                PillButton {
                    Layout.fillWidth: true
                    label: qsTr("添加")
                    actionId: "addToQueue"
                    onClicked: win.action("addToQueue")
                }
                PillButton {
                    Layout.fillWidth: true
                    label: qsTr("排序")
                    onClicked: queue.sortByName()
                }
                PillButton {
                    Layout.fillWidth: true
                    label: qsTr("保存")
                    actionId: "saveQueue"
                    onClicked: win.action("saveQueue")
                }
                PillButton {
                    Layout.fillWidth: true
                    label: qsTr("载入")
                    actionId: "loadQueue"
                    onClicked: win.action("loadQueue")
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }

            Text {
                visible: !queuePanel.hasItems
                Layout.fillWidth: true
                text: qsTr("队列为空：打开文件、拖入多个文件，或点「添加」")
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                wrapMode: Text.Wrap
            }

            ListView {
                id: queueList
                objectName: "queueList"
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
                    height: 44
                    radius: tokens.radiusS
                    color: current ? tokens.accentSoft
                                   : (queueHover.containsMouse ? tokens.stateRow : "transparent")

                    Column {
                        anchors.left: parent.left
                        anchors.leftMargin: tokens.spaceM
                        anchors.right: parent.right
                        anchors.rightMargin: tokens.space3XL * 2
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: tokens.spaceHair
                        Text {
                            width: parent.width
                            text: (queueRow.current ? "▶ " : "") + queueRow.modelData.name
                            color: queueRow.current ? tokens.accent : tokens.text
                            font.pixelSize: tokens.fontS
                            elide: Text.ElideMiddle
                        }
                        Text {
                            width: parent.width
                            text: queuePanel.sourceText(queueRow.modelData.path)
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                            elide: Text.ElideMiddle
                        }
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

            // 清空不可撤销，二次确认。侧栏窄，确认文案与按钮上下排，不做一行硬塞。
            ColumnLayout {
                Layout.fillWidth: true
                visible: queuePanel.confirmClear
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
                        onClicked: queuePanel.confirmClear = false
                    }
                    PillButton {
                        label: qsTr("清空")
                        highlighted: true
                        onClicked: {
                            queuePanel.confirmClear = false
                            queue.clear()
                        }
                    }
                }
            }

            // 危险动作单独一行、贴右，与「清空最近」隔开（UI-06：两处「清空」作用域必须能分开读）。
            RowLayout {
                Layout.fillWidth: true
                visible: queuePanel.hasItems && !queuePanel.confirmClear
                Item { Layout.fillWidth: true }
                PillButton {
                    label: qsTr("清空队列")
                    onClicked: queuePanel.confirmClear = true
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                visible: queuePanel.showRecent
                color: tokens.border
            }

            RowLayout {
                Layout.fillWidth: true
                visible: queuePanel.showRecent
                Text {
                    text: qsTr("最近打开")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                    font.letterSpacing: tokens.trackingS
                }
                Item { Layout.fillWidth: true }
                PillButton {
                    visible: win.recentFiles.length > 0
                    label: qsTr("清空最近")
                    onClicked: win.clearRecentFiles()
                }
            }

            Text {
                visible: queuePanel.showRecent && win.recentFiles.length === 0
                Layout.fillWidth: true
                text: qsTr("暂无最近记录")
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
            }

            ListView {
                id: recentList
                Layout.fillWidth: true
                visible: queuePanel.showRecent
                // 自适应：按条目数收缩，最多 4 行。
                Layout.preferredHeight: recentList.count === 0 ? 0
                                                                : Math.min(128, recentList.count * 34)
                clip: true
                model: win.recentFiles
                spacing: tokens.spaceHair

                delegate: Rectangle {
                    id: recentRow
                    required property var modelData
                    required property int index
                    width: recentList.width
                    height: 32
                    radius: tokens.radiusS
                    color: recentHover.containsMouse ? tokens.stateRow : "transparent"

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: tokens.spaceM
                        anchors.rightMargin: tokens.spaceM
                        verticalAlignment: Text.AlignVCenter
                        text: recentRow.modelData.name
                        color: tokens.text
                        font.pixelSize: tokens.fontS
                        elide: Text.ElideMiddle
                    }
                    MouseArea {
                        id: recentHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            queuePanel.closeRequested()
                            win.action("openRecent", recentRow.modelData.path)
                        }
                    }
                }
            }
        }
    }
}