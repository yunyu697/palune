import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../tokens"

// 画面比例档位弹层：控制条上的「画面比例」图标按钮点开后选档。
// 取值与播放器后端的画面比例接口一一对应：auto / 16:9 / 4:3 / 21:9 / 1:1 / fill。
// 单独拆成组件，是因为三个布局都要用，而按钮要写在布局里（门禁按 actionId 逐主题核对）。
Popup {
    id: popup
    parent: Overlay.overlay
    width: tokens.aspectMenuW
    padding: tokens.spaceS
    modal: true
    dim: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    x: parent ? Math.round((parent.width - width) / 2) : 0
    // 贴在控制条上沿之上，不居中原点：居中会正好压在控制条上，
    // 半透明底透出下排图标，看着像弹层画在了按钮下面。
    y: parent ? Math.max(tokens.spaceL, parent.height - height - tokens.menuBottomGap) : 0

    Tokens { id: tokens }

    readonly property var options: [
        { label: qsTr("自动（跟随片源）"), value: "auto" },
        { label: "16:9", value: "16:9" },
        { label: "4:3", value: "4:3" },
        { label: "21:9", value: "21:9" },
        { label: "1:1", value: "1:1" },
        { label: qsTr("填充（裁掉黑边）"), value: "fill" }
    ]

    // 未设置时后端侧就是 auto；空串（极少见的中间态）同样按自动显示。
    readonly property string current:
        player.aspectRatio && String(player.aspectRatio).length > 0
        ? String(player.aspectRatio) : "auto"

    function labelOf(value) {
        for (var i = 0; i < options.length; ++i) {
            if (options[i].value === value)
                return options[i].label
        }
        return value
    }

    background: Rectangle {
        // 弹层压在画面上，底必须实心：半透明底会把后面的提示条/图标透出来，
        // 看着像文字印在弹层里（实测控制条提示与「继续播放」胶囊都会透）。
        color: tokens.layerSolid
        radius: tokens.radiusM
        border.width: tokens.stroke
        border.color: tokens.border
    }

    contentItem: ColumnLayout {
        width: popup.availableWidth
        spacing: tokens.spaceHair

        Text {
            Layout.fillWidth: true
            leftPadding: tokens.spaceS
            topPadding: tokens.spaceXS
            bottomPadding: tokens.spaceXS
            text: qsTr("画面比例")
            color: tokens.textMuted
            font.pixelSize: tokens.fontCaption
        }

        Repeater {
            model: popup.options
            delegate: Rectangle {
                required property var modelData
                readonly property bool selected: modelData.value === popup.current
                Layout.fillWidth: true
                implicitHeight: tokens.ctrlHXL
                radius: tokens.radiusM
                color: rowArea.containsMouse ? tokens.stateHover : "transparent"

                Text {
                    id: rowLabel
                    anchors.left: parent.left
                    anchors.leftMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.label
                    color: parent.selected ? tokens.accent : tokens.text
                    font.pixelSize: tokens.fontS
                    font.weight: parent.selected ? Font.DemiBold : Font.Normal
                }

                // 选中态用一个小圆点而不是对勾字形：图标体系里不出现字形占位，
                // 也不会因为缺字体变成豆腐块。
                Rectangle {
                    visible: parent.selected
                    anchors.right: parent.right
                    anchors.rightMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    width: tokens.dotS
                    height: tokens.dotS
                    radius: tokens.dotRadius
                    color: tokens.accent
                }

                MouseArea {
                    id: rowArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        win.action("setAspectRatio", modelData.value)
                        popup.close()
                    }
                }
            }
        }
    }
}