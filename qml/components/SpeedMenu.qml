import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../tokens"

// 倍速预设菜单：按钮显示当前倍速，点开选择常用档位。
Item {
    id: root
    implicitWidth: pill.implicitWidth
    implicitHeight: pill.implicitHeight

    Tokens { id: tokens }

    readonly property var presets: [0.5, 0.75, 1.0, 1.25, 1.5, 2.0]

    function isCurrent(value) {
        return Math.abs(Number(player.speed || 1) - Number(value)) < 0.001
    }

    PillButton {
        id: pill
        label: Math.round(Number(player.speed || 1) * 100) / 100 + "x"
        actionId: "speedMenu"
        onClicked: speedPopup.open()
    }

    Popup {
        id: speedPopup
        parent: Overlay.overlay
        width: tokens.speedMenuW
        padding: tokens.spaceS
        modal: true
        dim: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        x: parent ? Math.round((parent.width - width) / 2) : 0
        y: parent ? Math.round((parent.height - height) / 2) : 0

        background: Rectangle {
            color: tokens.layerPopover
            radius: tokens.radiusM
            border.width: tokens.stroke
            border.color: tokens.border
        }

        contentItem: ColumnLayout {
            width: speedPopup.availableWidth
            spacing: tokens.spaceHair

            Repeater {
                model: root.presets
                delegate: Rectangle {
                    required property var modelData
                    Layout.fillWidth: true
                    implicitHeight: tokens.ctrlHXL
                    radius: tokens.radiusM
                    color: rowArea.containsMouse || root.isCurrent(modelData)
                           ? tokens.stateHover : "transparent"

                    Text {
                        anchors.centerIn: parent
                        text: modelData + "x"
                        color: root.isCurrent(modelData) ? tokens.accent : tokens.text
                        font.pixelSize: tokens.fontS
                    }

                    MouseArea {
                        id: rowArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            win.action("speedSet", modelData)
                            speedPopup.close()
                        }
                    }
                }
            }
        }
    }
}
