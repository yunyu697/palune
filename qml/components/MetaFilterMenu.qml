import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../tokens"

// 元数据筛选（B4 / T-37）：类型、年份、演员共用一个下拉形态。
//
// 为什么不是一个值一枚药丸：类型动辄十几项、年份横跨十年、演员更长，
// 摊成一排会把媒体库的工具行折成三行（A 布局 352px 侧栏尤其明显），
// 内容区每行 chrome 都被扣一次。这里与季选择（SeasonMenu）同一个形态：
// 一枚药丸显示当前值，点开是列表。
//
// 选项由调用方给：{ value, text } 数组，value 统一用字符串，
// 这样年份（"2024"）与类型/演员（中文串）走同一条比较逻辑，空串 = 全部。
Item {
    id: root
    implicitWidth: pill.implicitWidth
    implicitHeight: pill.implicitHeight

    property string allLabel: qsTr("全部")
    property var options: []
    property string current: ""

    signal picked(string value)

    readonly property QtObject tokens: Tokens

    // 截图/自检用：把菜单打开（正常由点药丸触发）。
    function openMenu() {
        filterPopup.open()
    }

    function currentText() {
        for (let i = 0; i < root.options.length; ++i) {
            if (String(root.options[i].value) === root.current)
                return String(root.options[i].text)
        }
        return root.allLabel
    }

    PillButton {
        id: pill
        // 选中时点亮：一眼能看出「列表已经被筛过」，而不是以为库就这么多。
        highlighted: root.current !== ""
        label: root.currentText() + "  ▾"
        onClicked: filterPopup.open()
    }

    Popup {
        id: filterPopup
        parent: root
        y: Math.round(pill.height + tokens.spaceS)
        width: Math.max(140, Math.round(pill.width + tokens.spaceXL))
        // 选项多时不能顶出屏幕：上限 320，超出部分滚动。
        height: Math.min(contentColumn.implicitHeight + tokens.spaceS * 2, 320)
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

        contentItem: Flickable {
            id: filterFlick
            clip: true
            contentWidth: width
            contentHeight: contentColumn.implicitHeight
            boundsBehavior: Flickable.StopAtBounds

            ColumnLayout {
                id: contentColumn
                width: filterFlick.width
                spacing: tokens.spaceHair

                // 「全部」永远是第一项：出口固定，不用滚到底找。
                Rectangle {
                    Layout.fillWidth: true
                    implicitHeight: tokens.ctrlH
                    radius: tokens.radiusM
                    color: rowAll.containsMouse || root.current === ""
                           ? tokens.stateHover : "transparent"

                    Text {
                        anchors.centerIn: parent
                        text: root.allLabel
                        color: root.current === "" ? tokens.accent : tokens.text
                        font.pixelSize: tokens.fontS
                    }

                    MouseArea {
                        id: rowAll
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            root.picked("")
                            filterPopup.close()
                        }
                    }
                }

                Repeater {
                    model: root.options
                    delegate: Rectangle {
                        required property var modelData
                        Layout.fillWidth: true
                        implicitHeight: tokens.ctrlH
                        radius: tokens.radiusM
                        color: rowArea.containsMouse
                               || root.current === String(modelData.value)
                               ? tokens.stateHover : "transparent"

                        Text {
                            anchors.centerIn: parent
                            text: String(modelData.text)
                            color: root.current === String(modelData.value) ? tokens.accent
                                                                            : tokens.text
                            font.pixelSize: tokens.fontS
                        }

                        MouseArea {
                            id: rowArea
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                root.picked(String(modelData.value))
                                filterPopup.close()
                            }
                        }
                    }
                }
            }
        }
    }
}
