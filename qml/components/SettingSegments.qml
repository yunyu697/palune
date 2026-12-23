import QtQuick
import QtQuick.Controls.Basic
import "../tokens"

// 一次点完的「多选一」：全部选项平铺成芯片，点哪个就是哪个。
// 旧 SettingCycle 是「点一下跳到下一档」——三档要连点两次、四档三次，选项一多就变成
// 数字游戏，还看不到有哪几档（2026-12-23 用户口径：每页操作尽量一次点击完成）。
// 选项多到一行放不下（声道 14 档、字体 6 档、服务器库按后端返回）时改用 SettingSelect：
// 下拉是两次点击，仍在「不超过两次」之内。
Row {
    id: segments

    // [{ label: "...", value: ... }]；current 保存当前 value。
    property var options: []
    property var current: undefined
    signal picked(var value)

    spacing: tokens.spaceHair
    // Row 是 Positioner，implicitHeight 只读（由子项算出）；这里给 height 定成行高，
    // 子芯片再取 segments.height，芯片与行才同一条线。
    height: tokens.ctrlH
    activeFocusOnTab: true

    readonly property int currentIndex: {
        for (var i = 0; i < options.length; ++i) {
            if (options[i].value === current)
                return i
        }
        return -1
    }

    Tokens { id: tokens }

    Repeater {
        model: segments.options
        delegate: Rectangle {
            id: chip
            required property int index
            required property var modelData

            readonly property bool active: segments.currentIndex === index

            // 高度与行高同一条（ctrlH 32）：设置行的行距靠它对齐，芯片矮一档整行就会浮起来。
            // 宽度下限取 ctrlH，单字选项（关 / 轻 / 中 / 强）才不会被压成一个窄条。
            width: Math.max(tokens.ctrlH, chipLabel.implicitWidth + tokens.spaceM * 2)
            height: segments.height
            radius: tokens.radiusS
            color: active ? tokens.chipActiveFill
                          : (chipHover.containsMouse && segments.enabled
                             ? tokens.stateHover : tokens.stateRest)
            border.width: segments.activeFocus && active ? tokens.strokeFocus : tokens.stroke
            border.color: segments.activeFocus && active ? tokens.accent
                          : (active ? tokens.chipActiveBorder : tokens.border)
            opacity: segments.enabled ? 1 : 0.45

            Text {
                id: chipLabel
                anchors.centerIn: parent
                text: chip.modelData.label
                color: chip.active ? tokens.chipActiveInk : tokens.text
                font.pixelSize: tokens.fontM
            }

            MouseArea {
                id: chipHover
                anchors.fill: parent
                hoverEnabled: true
                enabled: segments.enabled
                cursorShape: segments.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                onClicked: {
                    segments.forceActiveFocus()
                    segments.picked(chip.modelData.value)
                }
            }
        }
    }

    // 键盘：左右键换档（与芯片顺序一致），空格/回车不做事——选项已经全在屏幕上，
    // 「再点一下」没有可表达的语义。
    Keys.onPressed: function (event) {
        if (options.length === 0)
            return
        var step = 0
        if (event.key === Qt.Key_Left)
            step = -1
        else if (event.key === Qt.Key_Right)
            step = 1
        if (step === 0)
            return
        var index = currentIndex
        if (index < 0)
            index = step > 0 ? -1 : 0
        var next = (index + step + options.length) % options.length
        segments.picked(options[next].value)
        event.accepted = true
    }
}