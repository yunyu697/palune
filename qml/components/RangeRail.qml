import QtQuick
import "../tokens"

// 只读刻度轨：把「当前值在允许区间里的位置」和「默认值在哪」画出来。
// 3.10.0 引入，专用于区间很宽、但不需要拖动的数值项（缩略图上限 100–20000、
// 日志保留 1–365）。这类项原来只有「− 2000 +」，用户看不出自己在区间的哪一头，
// 也看不出离默认值偏了多少（2026-12-25 用户口径：希望有图形和数值）。
//
// 为什么是只读而不是可拖：这些值都是「设一次就忘」的容量配置，拖动收益很小，
// 而误触代价是直接改掉落盘参数；± 步进保持唯一操作入口。
//
// 视觉上要与 SettingSlider（可拖）明确区分：轨更细（railH）、点更小（railKnob）、
// 没有 hover 放大、没有焦点环，并额外画一根默认位竖线。
Item {
    id: rail

    property real value: 0
    property real minimum: 0
    property real maximum: 100
    property real defaultValue: -1  // <0 = 不画默认位
    property bool showEnds: true
    // 与 SettingSegments / SettingSlider 同一套约定：>0 表示「吃控件列的余量」，
    // 由 SettingRow.applyControlColumn() 算好后写进来（它会先扣掉同排定宽控件的宽度）。
    property int slotWidth: 0

    readonly property QtObject tokens: Tokens

    width: slotWidth > 0 ? slotWidth : implicitWidth
    // 轨道两端各留出圆点半径，否则 value=min 时圆点会被裁掉一半。
    readonly property int padH: Math.ceil(tokens.railKnob / 2)
    readonly property real ratio: {
        var span = maximum - minimum
        if (span <= 0)
            return 0
        return Math.max(0, Math.min(1, (value - minimum) / span))
    }
    readonly property real defRatio: {
        if (defaultValue < 0)
            return -1
        var span = maximum - minimum
        if (span <= 0)
            return 0
        return Math.max(0, Math.min(1, (defaultValue - minimum) / span))
    }
    // 轨的竖直中心落在圆点中心上，端头刻字挂在圆点下方。
    readonly property int railY: contentY + Math.round((tokens.railKnob - tokens.railH) / 2)
    // 内容整体高度与在控件行里的落位：行高是 ctrlH，内容比它矮时上下居中，
    // 否则 Row 会把内容顶到行顶，和右边的步进器错开半行。
    readonly property int contentH: tokens.railKnob
                                     + (showEnds ? tokens.spaceXS + tokens.fontSmall + 4 : 0)
    readonly property int contentY: Math.max(0, Math.round((tokens.ctrlH - contentH) / 2))

    implicitHeight: Math.max(tokens.ctrlH, contentH)
    implicitWidth: tokens.ctrlH * 5

    Rectangle {
        id: groove
        x: rail.padH
        width: Math.max(0, rail.width - rail.padH * 2)
        y: rail.railY
        height: tokens.railH
        radius: tokens.railH / 2
        color: tokens.track
    }

    // 已走过的部分：表达「位置」，不是「进度」，所以不画成完成度那种高对比。
    Rectangle {
        x: groove.x
        width: groove.width * rail.ratio
        y: groove.y
        height: groove.height
        radius: groove.radius
        color: tokens.accentFill
        opacity: 0.55
    }

    // 默认位：一根 1px 竖线。要知道「偏离默认多远」，没有它只有绝对值。
    Rectangle {
        visible: rail.defRatio >= 0 && rail.showEnds
        x: groove.x + Math.round(groove.width * Math.max(0, rail.defRatio)) - Math.round(tokens.stroke / 2)
        y: groove.y - tokens.spaceXS
        width: tokens.stroke
        height: groove.height + tokens.spaceXS * 2
        color: Qt.rgba(tokens.text.r, tokens.text.g, tokens.text.b, 0.42)
    }

    Rectangle {
        x: groove.x + groove.width * rail.ratio - width / 2
        y: rail.contentY
        width: tokens.railKnob
        height: tokens.railKnob
        radius: tokens.railKnob / 2
        color: tokens.accentFill
        border.width: tokens.stroke
        border.color: tokens.bg
    }

    // 两端刻字：让「区间」这件事可见，不用去 tooltip 里查。
    Item {
        visible: rail.showEnds
        x: groove.x
        y: rail.contentY + tokens.railKnob + tokens.spaceXS
        width: groove.width
        height: tokens.fontSmall + 4

        Text {
            anchors.left: parent.left
            text: String(rail.minimum)
            color: tokens.textFaint
            font.pixelSize: tokens.fontSmall
        }
        Text {
            anchors.right: parent.right
            text: String(rail.maximum)
            color: tokens.textFaint
            font.pixelSize: tokens.fontSmall
        }
    }
}
