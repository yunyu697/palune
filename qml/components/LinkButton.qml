import QtQuick
import "../tokens"

// L1：文字按钮（无底板、无描边的第二级入口）。
// 用途：空态里「设置」「媒体库」这类不是「打开一个视频」的动作。
// 1.6.x 打磨前它们和「打开文件」是同一档胶囊按钮，四个等权按钮并排，
// 第一屏看不出哪一个是下一步——所以把非打开类动作降成文字链，
// 命中区仍按 tokens.rowHL（34 ≥ minHit 32），不靠缩小可点区换层级。
Rectangle {
    id: link

    property string label: ""
    property string actionId: ""
    property bool enabled: true
    signal clicked()

    readonly property bool restorable: actionId !== ""
    readonly property bool hovered: hoverArea.containsMouse

    implicitWidth: labelText.implicitWidth + tokens.spaceL * 2
    implicitHeight: tokens.rowHL
    radius: tokens.radiusS
    color: hovered && enabled ? tokens.stateRest : "transparent"
    opacity: enabled ? 1.0 : 0.55
    border.width: 0
    border.color: tokens.accent
    activeFocusOnTab: restorable && enabled

    // 键盘焦点环（4.9.0 T-80）：同 FocusRing.qml 口径，方角随控件 radiusS。
    FocusRing {
        id: focusRing
        ringRadius: tokens.radiusS
    }

    readonly property QtObject tokens: Tokens

    Text {
        id: labelText
        anchors.centerIn: parent
        text: link.label
        color: link.enabled && (link.hovered || link.activeFocus) ? tokens.accent : tokens.textMuted
        font.pixelSize: tokens.fontS
    }

    MouseArea {
        id: hoverArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            if (!link.enabled)
                return
            link.forceActiveFocus()
            link.clicked()
        }
    }

    onActiveFocusChanged: {
        if (link.activeFocus && link.restorable && typeof uiState !== "undefined")
            uiState.focusActionId = link.actionId
    }

    Component.onCompleted: {
        // 布局重建后按等价 ActionId 恢复焦点（与 PillButton 同一套语义）。
        if (link.restorable && link.visible && typeof uiState !== "undefined"
                && uiState.focusActionId === link.actionId)
            Qt.callLater(function () { link.forceActiveFocus() })
    }

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                || event.key === Qt.Key_Space) {
            link.clicked()
            event.accepted = true
        }
    }
}
