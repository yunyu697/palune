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

    readonly property QtObject tokens: Tokens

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

    readonly property var directions: [
        { label: qsTr("逆时针 90°"), action: "rotateVideo", value: -90 },
        { label: qsTr("顺时针 90°"), action: "rotateVideo", value: 90 },
        { label: qsTr("左右镜像"), action: "toggleMirror", value: null },
        { label: qsTr("复位方向"), action: "resetOrientation", value: null }
    ]

    // 只报「转过多少」与「有没有镜像」，原方向时留空——不写「原方向」这种废话。
    readonly property string orientationSummary: {
        var parts = []
        if (player.videoRotation !== 0)
            parts.push(player.videoRotation + "°")
        if (player.videoMirrored)
            parts.push(qsTr("镜像"))
        return parts.join(" · ")
    }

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

        // 画面方向与比例是两件事：比例改的是「画幅怎么装进窗口」，方向改的是「画幅本身怎么摆」。
        // 竖屏素材、投到天花板看的片子都靠这组，放在比例下面共用同一个弹层，不另开图标。
        Rectangle {
            Layout.fillWidth: true
            Layout.topMargin: tokens.spaceS
            implicitHeight: tokens.stroke
            color: tokens.border
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.leftMargin: tokens.spaceS
            Layout.rightMargin: tokens.spaceS
            Layout.topMargin: tokens.spaceXS
            Text {
                text: qsTr("画面方向")
                color: tokens.textMuted
                font.pixelSize: tokens.fontCaption
            }
            Item { Layout.fillWidth: true }
            // 当前状态写在分组标题右侧：不占一行、也不给方向行加选中点——
            // 旋转是「再转 90°」的连续动作，行上没有唯一选中态可言。
            Text {
                visible: popup.orientationSummary.length > 0
                text: popup.orientationSummary
                color: tokens.textMuted
                font.pixelSize: tokens.fontCaption
            }
        }

        Repeater {
            model: popup.directions
            delegate: Rectangle {
                required property var modelData
                readonly property bool selected:
                    modelData.action === "toggleMirror" ? player.videoMirrored
                    : modelData.action === "resetOrientation"
                      ? (player.videoRotation === 0 && !player.videoMirrored)
                      : false
                Layout.fillWidth: true
                implicitHeight: tokens.ctrlHXL
                radius: tokens.radiusM
                color: dirArea.containsMouse ? tokens.stateHover : "transparent"

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.label
                    color: parent.selected ? tokens.accent : tokens.text
                    font.pixelSize: tokens.fontS
                    font.weight: parent.selected ? Font.DemiBold : Font.Normal
                }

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
                    id: dirArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    // 这一组点完不关弹层：转到对的方向常常要连点两三次，
                    // 每点一次就收起来再点开成本比留着高。
                    onClicked: {
                        if (modelData.action === "rotateVideo")
                            win.action("rotateVideo", modelData.value)
                        else
                            win.action(modelData.action)
                    }
                }
            }
        }
    }
}
