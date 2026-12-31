import QtQuick
import "../tokens"

// 开关：比较小、可键盘操作（Tab 聚焦 + 空格切换）。
Item {
    id: toggle

    property bool checked: false
    signal toggled(bool value)

    implicitWidth: tokens.switchW
    implicitHeight: tokens.switchH
    activeFocusOnTab: true

    readonly property QtObject tokens: Tokens

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: toggle.checked ? tokens.switchOnTrack : tokens.switchOffTrack
        // 键盘焦点不再改轨道自身的描边（T-80）：轨道的线只表达开/关，
        // 焦点交给 FocusRing 叠层，避免「开关的线忽粗忽细」。
        border.width: tokens.stroke
        border.color: toggle.checked ? tokens.switchOnTrack : tokens.border

        FocusRing {
            target: toggle
            ringRadius: Math.round(height / 2)
        }

        Rectangle {
            id: knob
            width: tokens.switchKnob
            height: tokens.switchKnob
            radius: width / 2
            y: (parent.height - height) / 2
            x: toggle.checked ? parent.width - width - (parent.height - height) / 2
                              : (parent.height - height) / 2
            color: toggle.checked ? tokens.switchOnKnob : tokens.switchOffKnob
            Behavior on x {
                NumberAnimation {
                    duration: tokens.motionDur2
                    easing.type: tokens.easingStandard
                    easing.bezierCurve: tokens.easingStandardCurve
                }
            }
        }

        MouseArea {
            // 视觉 20px，命中区补到 26px（命中区最小值见 DESIGN-SYSTEM §3）。
            anchors.fill: parent
            anchors.margins: -tokens.hitPad
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                toggle.forceActiveFocus()
                toggle.checked = !toggle.checked
                toggle.toggled(toggle.checked)
            }
        }
    }

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            toggle.checked = !toggle.checked
            toggle.toggled(toggle.checked)
            event.accepted = true
        }
    }
}
