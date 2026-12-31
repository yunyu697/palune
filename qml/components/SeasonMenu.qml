import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../tokens"

// 季选择：一枚药丸显示当前季，点开选季。
//
// 为什么不是一排季标签：A 布局的媒体库是 352px 侧栏，标题 + 返回 + 视图切换之后
// 剩下的宽度放不下「全部季 / 第 1 季 / 第 2 季」，Flow 会把它们折成两三行，
// 把剧集列表挤得只剩一条缝。季只有几个档，收进下拉既省地方，也和倍速菜单同一个形态。
Item {
    id: root
    implicitWidth: pill.implicitWidth
    implicitHeight: pill.implicitHeight

    // 由调用方传 LibraryPanel 根对象：季数据与当前季都挂在面板上。
    property var panel
    property var options: panel ? panel.seasonOptions : []
    property int current: panel ? panel.seasonFilter : -1

    readonly property QtObject tokens: Tokens

    // 截图/自检用：把季菜单打开（正常由点药丸触发）。
    function openMenu() {
        seasonPopup.open()
    }

    function seasonLabel(value) {
        return value < 0 ? qsTr("全部季") : qsTr("第 %1 季").arg(value)
    }

    PillButton {
        id: pill
        label: root.seasonLabel(root.current) + "  ▾"
        onClicked: seasonPopup.open()
    }

    Popup {
        id: seasonPopup
        parent: root
        y: Math.round(pill.height + tokens.spaceS)
        width: Math.max(132, Math.round(pill.width + tokens.spaceXL))
        padding: tokens.spaceS
        modal: true
        dim: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: tokens.layerPopover
            radius: tokens.radiusM
            border.width: tokens.stroke
            border.color: tokens.border
        }

        contentItem: ColumnLayout {
            width: seasonPopup.availableWidth
            spacing: tokens.spaceHair

            Repeater {
                model: root.options
                delegate: Rectangle {
                    required property int modelData
                    Layout.fillWidth: true
                    implicitHeight: tokens.ctrlH
                    radius: tokens.radiusM
                    color: rowArea.containsMouse || root.current === modelData
                           ? tokens.stateHover : "transparent"

                    Text {
                        anchors.centerIn: parent
                        text: root.seasonLabel(modelData)
                        color: root.current === modelData ? tokens.accent : tokens.text
                        font.pixelSize: tokens.fontS
                    }

                    MouseArea {
                        id: rowArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            if (root.panel)
                                root.panel.seasonFilter = modelData
                            seasonPopup.close()
                        }
                    }
                }
            }
        }
    }
}
