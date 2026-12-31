import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "tokens"
import "components"

// 字幕搜索弹层：字幕菜单里的「在线搜索…」打开。
// 设计口径：
//  - 本地结果永远先出，且不需要任何配置——「我本机就有字幕，只想挂上去」是最常见的情形；
//  - 在线结果按 OpenSubtitles 检索，必须在弹层里就能配 API Key，不逼用户去设置页翻；
//  - 结果行只放「文件名 + 语言 + 下载量」，片名/年份已经由查询词表达，重复展示只会挤掉文件名。
Popup {
    id: subSearch
    parent: Overlay.overlay
    width: Math.min(460, (parent ? parent.width : 460) - 48)
    x: parent ? Math.round(Math.max(tokens.spaceXL, parent.width - width - tokens.spaceXL * 2)) : 0
    y: parent ? Math.max(16, Math.round(parent.height * 0.12)) : 16
    padding: tokens.spaceL
    modal: true
    dim: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    readonly property QtObject tokens: Tokens

    // 弹层打开时把片名从当前片源里读出来预填，并立刻跑一次搜索：
    // 用户点「在线搜索」的意图就是「给我这部片的字幕」，不该再让他按一次搜索。
    onOpened: {
        const path = typeof player !== "undefined" ? player.filePath : ""
        const suggestion = win.subtitleFinder.suggestQuery(path)
        if (suggestion !== "")
            queryField.text = suggestion
        if (queryField.text !== "")
            win.subtitleFinder.search(queryField.text, path)
        queryField.forceActiveFocus()
        queryField.selectAll()
    }

    background: Rectangle {
        color: tokens.layerPopover
        radius: tokens.radiusL
        border.width: tokens.stroke
        border.color: tokens.border
    }

    contentItem: ColumnLayout {
        width: subSearch.availableWidth
        spacing: tokens.spaceS

        Text {
            Layout.fillWidth: true
            text: qsTr("搜索字幕")
            color: tokens.text
            font.pixelSize: tokens.fontSubtitle
            font.weight: Font.DemiBold
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: tokens.spaceS

            TextField {
                id: queryField
                Layout.fillWidth: true
                placeholderText: qsTr("片名，例如 星际穿越")
                color: tokens.text
                placeholderTextColor: tokens.textFaint
                font.pixelSize: tokens.fontS
                leftPadding: tokens.spaceM
                rightPadding: tokens.spaceM
                topPadding: tokens.spaceS
                bottomPadding: tokens.spaceS
                selectByMouse: true
                background: Rectangle {
                    color: tokens.layerCard
                    radius: tokens.radiusS
                    border.width: tokens.stroke
                    border.color: queryField.activeFocus ? tokens.accent : tokens.border
                }
                onAccepted: win.subtitleFinder.search(text, player.filePath)
            }

            PillButton {
                label: qsTr("搜索")
                highlighted: true
                onClicked: win.subtitleFinder.search(queryField.text, player.filePath)
            }
        }

        Text {
            Layout.fillWidth: true
            visible: text !== ""
            text: win.subtitleFinder.status
            color: win.subtitleFinder.busy ? tokens.accent : tokens.textMuted
            font.pixelSize: tokens.fontCaption
            wrapMode: Text.WordWrap
        }

        // 结果列表：高度按条数收敛，最多 6 行，再多给滚动。
        ListView {
            id: resultList
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(Math.max(win.subtitleFinder.results.length, 1) * 44, 264)
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            model: win.subtitleFinder.results

            delegate: Rectangle {
                width: resultList.width
                height: 44
                radius: tokens.radiusS
                color: rowMouse.containsMouse ? tokens.stateHover : "transparent"

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: tokens.spaceS
                    anchors.right: rowMeta.left
                    anchors.rightMargin: tokens.spaceS
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.fileName
                    color: tokens.text
                    font.pixelSize: tokens.fontS
                    elide: Text.ElideMiddle
                }

                Text {
                    id: rowMeta
                    anchors.right: parent.right
                    anchors.rightMargin: tokens.spaceS
                    anchors.verticalCenter: parent.verticalCenter
                    text: {
                        const parts = []
                        if (modelData.source === "online")
                            parts.push(qsTr("在线"))
                        else
                            parts.push(qsTr("本地"))
                        if (modelData.language)
                            parts.push(modelData.language)
                        if (modelData.downloads > 0)
                            parts.push("↓" + modelData.downloads)
                        return parts.join(" · ")
                    }
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontCaption
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        win.subtitleFinder.pick(index)
                        // 本地字幕点完就已经挂上了，弹层留着只会挡画面；
                        // 在线要下载，弹层留着让状态行显示进度。
                        if (modelData.source !== "online")
                            subSearch.close()
                    }
                }
            }
        }

        Text {
            Layout.fillWidth: true
            visible: win.subtitleFinder.results.length === 0 && !win.subtitleFinder.busy
            text: win.subtitleFinder.onlineEnabled
                  ? qsTr("没有结果。换个写法试试，比如只填片名。")
                  : qsTr("没有本地字幕。要搜在线字幕，得先填 OpenSubtitles API Key（免费注册）。")
            color: tokens.textFaint
            font.pixelSize: tokens.fontCaption
            wrapMode: Text.WordWrap
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.preferredHeight: 1
            color: tokens.stateHover
        }

        // 在线源设置：key 就地填、就地生效，保存后立即重搜。
        ColumnLayout {
            Layout.fillWidth: true
            spacing: tokens.spaceXS

            Text {
                Layout.fillWidth: true
                text: win.subtitleFinder.onlineEnabled
                      ? qsTr("在线源：OpenSubtitles 已启用")
                      : qsTr("在线源：未配置。填 Key 后可以搜中文与英文字幕。")
                color: tokens.textMuted
                font.pixelSize: tokens.fontCaption
            }

            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceS
                visible: !win.subtitleFinder.onlineEnabled

                TextField {
                    id: keyField
                    Layout.fillWidth: true
                    placeholderText: qsTr("OpenSubtitles API Key")
                    color: tokens.text
                    placeholderTextColor: tokens.textFaint
                    font.pixelSize: tokens.fontS
                    echoMode: TextInput.Password
                    leftPadding: tokens.spaceM
                    rightPadding: tokens.spaceM
                    topPadding: tokens.spaceS
                    bottomPadding: tokens.spaceS
                    selectByMouse: true
                    background: Rectangle {
                        color: tokens.layerCard
                        radius: tokens.radiusS
                        border.width: tokens.stroke
                        border.color: keyField.activeFocus ? tokens.accent : tokens.border
                    }
                    onAccepted: saveKey.clicked()
                }

                PillButton {
                    id: saveKey
                    label: qsTr("保存并搜索")
                    onClicked: {
                        prefs.openSubtitleApiKey = keyField.text
                        keyField.text = ""
                        win.subtitleFinder.search(queryField.text, player.filePath)
                    }
                }
            }

            Text {
                Layout.fillWidth: true
                visible: !win.subtitleFinder.onlineEnabled
                text: qsTr("Key 明文保存在设置文件的 [sub] openSubtitlesApiKey 里。")
                color: tokens.textFaint
                font.pixelSize: tokens.fontCaption
                wrapMode: Text.WordWrap
            }
        }
    }
}
