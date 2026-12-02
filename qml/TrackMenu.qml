import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "tokens"
import "components"

// 播放内二级菜单：音轨 / 字幕 / 章节共用，A/B/C 三套布局都通过
// win.action("showTrackMenu", "audio|subtitle|chapters") 打开。
Popup {
    id: trackMenu
    parent: Overlay.overlay
    width: Math.min(440, (parent ? parent.width : 440) - 48)
    x: parent ? Math.round((parent.width - width) / 2) : 0
    y: parent ? Math.max(24, parent.height - height - 110) : 24
    padding: tokens.spaceL
    modal: true
    dim: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Tokens { id: tokens }

    property string menuKind: "audio"
    readonly property var rows: menuKind === "audio"
                                 ? (typeof player !== "undefined" ? player.audioTracks : [])
                                 : menuKind === "subtitle"
                                   ? (typeof player !== "undefined" ? player.subtitleTracks : [])
                                   : (typeof player !== "undefined" ? player.chapters : [])

    function openFor(kind) {
        menuKind = kind === "subtitle" || kind === "chapters" ? kind : "audio"
        open()
    }

    function titleFor(kind) {
        return kind === "audio" ? qsTr("音轨")
             : kind === "subtitle" ? qsTr("字幕")
             : qsTr("章节")
    }

    function timeText(seconds) {
        const total = Math.max(0, Math.round(Number(seconds) || 0))
        const h = Math.floor(total / 3600)
        const m = Math.floor((total % 3600) / 60)
        const s = total % 60
        return h > 0
               ? h + ":" + String(m).padStart(2, "0") + ":" + String(s).padStart(2, "0")
               : m + ":" + String(s).padStart(2, "0")
    }

    background: Rectangle {
        color: tokens.layerPopover
        radius: tokens.radiusL
        border.width: tokens.stroke
        border.color: tokens.border
    }

    contentItem: ColumnLayout {
        width: trackMenu.availableWidth
        spacing: tokens.spaceS

        Text {
            Layout.fillWidth: true
            text: trackMenu.titleFor(trackMenu.menuKind)
            color: tokens.text
            font.pixelSize: tokens.fontSubtitle
            font.weight: Font.DemiBold
        }

        Text {
            Layout.fillWidth: true
            visible: trackMenu.rows.length === 0
            text: trackMenu.menuKind === "chapters"
                  ? qsTr("当前文件没有章节")
                  : qsTr("当前文件没有可选轨道")
            color: tokens.textMuted
            font.pixelSize: tokens.fontS
        }

        ListView {
            id: rowList
            Layout.fillWidth: true
            height: Math.min(trackMenu.rows.length * 42, 320)
            clip: true
            model: trackMenu.rows
            boundsBehavior: Flickable.StopAtBounds

            delegate: Rectangle {
                width: rowList.width
                height: 42
                radius: tokens.radiusS
                color: rowMouse.containsMouse ? tokens.stateHover : "transparent"

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: tokens.spaceM
                    anchors.right: meta.left
                    anchors.rightMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    text: trackMenu.menuKind === "chapters"
                          ? (modelData.title || qsTr("章节"))
                          : (modelData.title || modelData.lang || qsTr("轨道 %1").arg(modelData.id))
                    color: tokens.text
                    font.pixelSize: tokens.fontS
                    elide: Text.ElideRight
                }

                Text {
                    id: meta
                    anchors.right: check.left
                    anchors.rightMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, 110)
                    text: trackMenu.menuKind === "chapters"
                          ? trackMenu.timeText(modelData.time)
                          : [modelData.lang, modelData.codec].filter(function (v) { return v }).join(" · ")
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontCaption
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignRight
                }

                Text {
                    id: check
                    anchors.right: parent.right
                    anchors.rightMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    width: 18
                    text: modelData.selected === true ? "✓" : ""
                    color: tokens.accent
                    font.pixelSize: tokens.fontS
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (trackMenu.menuKind === "audio")
                            win.action("audioSet", modelData.id)
                        else if (trackMenu.menuKind === "subtitle")
                            win.action("subtitleSet", modelData.id)
                        else
                            win.action("setChapter", modelData.index)
                        trackMenu.close()
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: trackMenu.menuKind === "subtitle"
            spacing: tokens.spaceS

            PillButton {
                label: qsTr("关闭字幕")
                onClicked: {
                    win.action("subtitleSet", -1)
                    trackMenu.close()
                }
            }
            PillButton {
                label: qsTr("加载字幕文件…")
                highlighted: true
                onClicked: {
                    win.openSubtitleFile()
                    trackMenu.close()
                }
            }
            Item { Layout.fillWidth: true }
        }
    }
}
