import QtQuick
import "../tokens"

// 占用堆叠条：一条按比例切开的横条，用来回答「盘被谁占了」。
// 3.10.0 存储页专用原型，但只依赖 segments 数组，任何「几项占比」都能用。
//
// 分母由 budget 决定，不是「各项之和」：只按已用切分的话，几段加起来永远是 100%，
// 条永远满的，用户看不出「还剩多少」——而那正是存储页最该回答的问题。
// 余量不单独画段，靠**底槽露出来**表达：槽是预算，实色段是已占用。
// 这样 100% 闲置时条几乎是空的（一眼就知道没占东西），而不是一条满槽灰条。
//
// 为什么必须有最小段宽：配置只占 624 B，按比例算出来是 0.001px —— 不兜底就整段消失，
// 界面看着像「这一项没统计到」，而它的读数明明写在图例里（2026-12-25 设计稿定案）。
Item {
    id: bar

    // [{ value: <数值>, color: <颜色> }]，顺序即绘制顺序（调用方负责按大小排）。
    property var segments: []
    // 分母（预算）。<= 0 时退回「各项之和」，即纯占比条。
    property real budget: 0
    property int barHeight: tokens.segBarH
    // 兜底宽度：低于它的段一律抬到这么宽，否则读数为正却在条上找不到。
    property int minSegWidth: tokens.segMinW
    property int gap: tokens.segGap

    implicitHeight: barHeight
    implicitWidth: 0

    readonly property QtObject tokens: Tokens

    readonly property real total: {
        var sum = 0
        for (var i = 0; i < segments.length; ++i)
            sum += Math.max(0, Number(segments[i].value) || 0)
        return sum
    }
    readonly property real span: budget > 0 ? budget : total

    // 两轮分配：先把「小到需要兜底」的段钉在 minSegWidth，剩下的宽度按比例分给其余段。
    // 只做一轮的话，被兜底的段会把总宽顶出去（624 B 吃掉 2px 后，缩略图那段仍按原比例画）。
    readonly property var widths: {
        var n = segments.length
        if (n === 0)
            return []
        var avail = bar.width - gap * (n - 1)
        if (avail <= 0)
            return []
        var out = []
        var fixedSum = 0
        var freeRatio = 0
        var i
        for (i = 0; i < n; ++i) {
            var raw = span > 0 ? (Math.max(0, Number(segments[i].value) || 0) / span) * avail : 0
            if (raw < minSegWidth) {
                out[i] = minSegWidth
                fixedSum += minSegWidth
            } else {
                out[i] = -1
                freeRatio += raw
            }
        }
        var freeAvail = Math.max(0, avail - fixedSum)
        // free 段的 raw 已经是「按 avail 算好的绝对宽度」，正常情况下直接用。
        // 只有在兜底段吃掉的宽度让剩余空间不够分时，才按比例压缩——否则归一化会把
        // 一个只占 13.6% 的段直接拉满整条（2026-12-25 机侧抓图发现，条上看着像占满）。
        var squeeze = freeRatio > freeAvail && freeRatio > 0
        for (i = 0; i < n; ++i) {
            if (out[i] >= 0)
                continue
            var raw2 = span > 0 ? (Math.max(0, Number(segments[i].value) || 0) / span) * avail : 0
            out[i] = squeeze ? Math.max(minSegWidth, raw2 / freeRatio * freeAvail) : raw2
        }
        return out
    }

    // 底槽＝预算。它必须比卡片底色亮一档（segTrack），否则「剩余空间」在视觉上等于不存在。
    Rectangle {
        anchors.fill: parent
        radius: tokens.radiusXS
        color: tokens.segTrack
    }

    Row {
        anchors.fill: parent
        spacing: bar.gap

        Repeater {
            model: bar.segments
            delegate: Rectangle {
                required property int index
                required property var modelData

                width: index < bar.widths.length ? bar.widths[index] : 0
                height: bar.height
                // 每段都是 radiusXS。不做「首末段半圆端」：per-corner 圆角要 Qt 6.7+，
                // 而这条组件要能在 6.8 的 qmllint 与三平台 CI 上同样成立；
                // 条高 10 + 圆角 4 在机上看已经是圆头条，端头差 1px 不值得引入版本依赖。
                radius: tokens.radiusXS
                color: modelData.color
            }
        }
    }
}
