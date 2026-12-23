import QtQuick
import QtQuick.Controls.Basic
import "../tokens"

// 选项循环器：点击在 options 里循环切换。
// options 为 [{ label: "...", value: ... }]；current 保存当前 value。
Item {
    id: cycle

    property var options: []
    property var current: undefined
    signal picked(var value)

    readonly property var currentOption: {
        for (var i = 0; i < options.length; ++i) {
            if (options[i].value === current)
                return options[i]
        }
        return options.length > 0 ? options[0] : null
    }

    implicitWidth: Math.max(72, labelText.implicitWidth + 24)
    implicitHeight: tokens.ctrlH
    activeFocusOnTab: true

    // 这个控件是「点一下跳到下一个选项」而不是下拉菜单：界面上只有一个当前值，
    // 不给提示的话，一行里出现「深色」「标准」「完整」这种词，用户只会当成静态标签
    // （本轮就是照着实机截图问「这些能不能点」）。悬停把全部选项和切换方式一次说清。
    readonly property string optionHint: {
        var names = []
        for (var i = 0; i < options.length; ++i)
            names.push(options[i].label)
        return names.length > 0
                ? qsTr("点击切换：") + names.join(" · ")
                : ""
    }

    Tokens { id: tokens }

    Rectangle {
        anchors.fill: parent
        radius: tokens.radiusS
        color: hoverArea.containsMouse ? tokens.stateHover : tokens.stateRest
        border.width: cycle.activeFocus ? tokens.strokeFocus : tokens.stroke
        border.color: cycle.activeFocus ? tokens.accent : tokens.border

        Text {
            id: labelText
            anchors.centerIn: parent
            text: cycle.currentOption ? cycle.currentOption.label : "—"
            color: tokens.text
            font.pixelSize: tokens.fontSmall
        }

        MouseArea {
            id: hoverArea
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: {
                cycle.forceActiveFocus()
                cycle.next()
            }
            ToolTip.visible: hoverArea.containsMouse && cycle.optionHint !== ""
            ToolTip.delay: 600
            ToolTip.text: cycle.optionHint
        }
    }

    function next() {
        if (options.length === 0)
            return
        var index = 0
        for (var i = 0; i < options.length; ++i) {
            if (options[i].value === current) {
                index = i
                break
            }
        }
        var nextOption = options[(index + 1) % options.length]
        cycle.picked(nextOption.value)
    }

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter || event.key === Qt.Key_Right) {
            cycle.next()
            event.accepted = true
        } else if (event.key === Qt.Key_Left) {
            if (options.length > 0) {
                var index = 0
                for (var i = 0; i < options.length; ++i) {
                    if (options[i].value === current) { index = i; break }
                }
                var prev = options[(index - 1 + options.length) % options.length]
                cycle.picked(prev.value)
            }
            event.accepted = true
        }
    }
}
