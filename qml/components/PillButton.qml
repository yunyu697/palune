import QtQuick
import "../tokens"

// L1：胶囊按钮。只发 clicked，不碰播放器。
// actionId 用于跨主题焦点恢复：重建布局后按同一个动作 ID 找等价控件。
Rectangle {
    id: btn

    property string label: ""
    property bool highlighted: false
    // 破坏性动作（删连接、清历史）：同尺寸、不抢位，只靠色相 + 描边分辨。
    // 以前「删除连接」和「保存并连接」长得一模一样，误点代价不可逆（2.2.4）。
    property bool danger: false
    property string actionId: ""
    // 禁用态：文案转次级色、不响应点击。对话框里的「打开」在输入为空时要能表达「还没到那一步」。
    property bool enabled: true
    signal clicked()

    readonly property bool restorable: actionId !== ""
    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    // 悬停态外露：胶囊被用在需要「悬停才解释」的地方（状态提示带、工具栏文字按钮）。
    readonly property bool hovered: hoverArea.containsMouse

    implicitWidth: labelText.implicitWidth + (compact ? 18 : 26)
    implicitHeight: compact ? tokens.ctrlH : tokens.ctrlHL
    // 整圆端头（胶囊）：控制条外轮廓是胶囊、图标按钮高亮是正圆，
    // 中间的「1x」「打开」如果还是 8 圆角的矩形，三种形状挤在一行里互相打架（2.2.3）。
    radius: height / 2
    opacity: enabled ? 1.0 : 0.55
    color: danger && enabled
           ? (hoverArea.containsMouse ? tokens.dangerHover : tokens.stateRest)
           : (highlighted && enabled
              ? tokens.selFill
              : (hoverArea.containsMouse && enabled ? tokens.stateHover : tokens.stateRest))
    // 底色/描边/字色三件一起用 dur-2 过渡：只动底色会看到"底淡进去、字硬跳"。
    Behavior on color {
        enabled: tokens.motionScale > 0
        ColorAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
    }
    scale: (hoverArea.pressed && enabled) ? 0.985 : 1.0
    Behavior on scale {
        enabled: tokens.motionScale > 0
        NumberAnimation { duration: tokens.motionDur1; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
    }
    border.width: tokens.stroke
    border.color: danger && enabled ? tokens.danger
                                    : (highlighted && enabled ? tokens.chipActiveBorder : tokens.border)
    Behavior on border.color {
        enabled: tokens.motionScale > 0
        ColorAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
    }
    activeFocusOnTab: restorable && enabled

    readonly property QtObject tokens: Tokens

    // 键盘焦点环（4.9.0 T-80）：原来这圈是 `border.width` 上的 activeFocus 分支，
    // 鼠标点一下就常驻 2px 强调边；改成独立叠层，只在键盘走到时淡入。
    FocusRing {
        id: focusRing
        ringRadius: Math.round(btn.height / 2)
    }

    Text {
        id: labelText
        anchors.centerIn: parent
        text: btn.label
        color: btn.danger && btn.enabled
               ? (hoverArea.containsMouse ? tokens.dangerHoverText : tokens.danger)
               : tokens.text
        font.pixelSize: tokens.fontM
        Behavior on color {
            enabled: tokens.motionScale > 0
            ColorAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
        }
    }

    MouseArea {
        id: hoverArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            if (!btn.enabled)
                return
            btn.forceActiveFocus()
            btn.clicked()
        }
    }

    onActiveFocusChanged: {
        if (btn.activeFocus && btn.restorable && typeof uiState !== "undefined")
            uiState.focusActionId = btn.actionId
    }

    Component.onCompleted: {
        // 布局重建后按等价 ActionId 恢复焦点。
        if (btn.restorable && btn.visible && typeof uiState !== "undefined"
                && uiState.focusActionId === btn.actionId)
            Qt.callLater(function () { btn.forceActiveFocus() })
    }

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                || event.key === Qt.Key_Space) {
            btn.clicked()
            event.accepted = true
        }
    }
}
