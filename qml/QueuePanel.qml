import QtQuick
import QtQuick.Layouts
import "tokens"
import "components"

// 播放队列覆盖面板（shell 层，不属于任何布局）。
// A/B/C 共用同一个入口：右键菜单「播放队列…」、Ctrl+Shift+Q、A/C 工具栏「队列」按钮。
// 数据源：PlayQueue（configDir/queue.json 自动持久化）。
Item {
    id: queuePanel
    objectName: "queuePanel"
    signal closeRequested()

    Tokens { id: tokens }

    readonly property bool hasItems: typeof queue !== "undefined" && queue.items.length > 0
    property bool confirmClear: false

    function sourceText(path) {
        const value = String(path || "")
        if (value.indexOf("://") >= 0)
            return qsTr("服务器")
        const normalized = value.replace(/\\/g, "/")
        const cut = normalized.lastIndexOf("/")
        return cut > 0 ? normalized.substring(0, cut) : qsTr("本地文件")
    }

    Rectangle {
        anchors.fill: parent
        color: tokens.scrim
        MouseArea {
            anchors.fill: parent
            onClicked: queuePanel.closeRequested()
        }
    }

    Rectangle {
        id: card
        width: Math.min(760, parent.width - 96)
        height: Math.min(620, parent.height - 96)
        anchors.centerIn: parent
        radius: tokens.radiusL
        color: tokens.layerCard
        border.width: tokens.stroke
        border.color: tokens.border

        // 卡片自身吃掉点击，避免落到遮罩把面板关掉。
        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: tokens.spaceXL
            spacing: tokens.spaceM

            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceXS

                Text {
                    text: qsTr("播放队列 %1").arg(queue.count)
                    color: tokens.accent
                    font.pixelSize: tokens.fontSubtitle
                    font.weight: Font.DemiBold
                }
                Item { Layout.fillWidth: true }
                PillButton {
                    label: qsTr("添加")
                    actionId: "addToQueue"
                    onClicked: win.action("addToQueue")
                }
                PillButton { label: qsTr("排序"); onClicked: queue.sortByName() }
                PillButton {
                    label: qsTr("保存")
                    actionId: "saveQueue"
                    onClicked: win.action("saveQueue")
                }
                PillButton {
                    label: qsTr("载入")
                    actionId: "loadQueue"
                    onClicked: win.action("loadQueue")
                }
                PillButton { label: qsTr("清空"); onClicked: queuePanel.confirmClear = true }
                PillButton { label: qsTr("关闭"); onClicked: queuePanel.closeRequested() }
            }

            // 清空不可撤销，二次确认。
            RowLayout {
                Layout.fillWidth: true
                visible: queuePanel.confirmClear
                spacing: tokens.spaceM
                Text {
                    Layout.fillWidth: true
                    text: qsTr("确认清空整个播放队列？此操作不可撤销。")
                    color: tokens.dangerDim
                    font.pixelSize: tokens.fontS
                    wrapMode: Text.WordWrap
                }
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

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }

            RowLayout {
                Layout.fillWidth: true
                Text {
                    text: qsTr("最近打开")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                    font.letterSpacing: tokens.trackingS
                }
                Item { Layout.fillWidth: true }
                PillButton {
                    visible: win.recentFiles.length > 0
                    label: qsTr("清空")
                    onClicked: win.clearRecentFiles()
                }
            }

            Text {
                visible: win.recentFiles.length === 0
                Layout.fillWidth: true
                text: qsTr("暂无最近记录")
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
            }

            ListView {
                id: recentList
                Layout.fillWidth: true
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
