import QtQuick
import "../tokens"

// 解码链两态（4.1.0 / G3）。
//
// 直通开关原来只有一句 hint（「AC3 / E-AC3 / DTS 的原码流交给它解」），
// 看不出「开了之后本机还在不在解码」。这条链把信号经过谁画出来：
// 同一条链，开与关只换中间那一段的执行者。
//
// 画法只有三种：当前执行者＝强调色描边，其余中性；非执行的那一段用虚线框，
// 表示「信号从这里路过，但不在这里被处理」。宽度按 330 基准等比缩放，
// 字号固定：通栏时块会更宽、字不会跟着变大（同页字号只有一套）。
Item {
    id: chain

    property bool active: false

    implicitWidth: tokens.audioFigureW
    implicitHeight: tokens.audioChainH

    readonly property QtObject tokens: Tokens

    readonly property real unit: width / 330
    readonly property real blockW: 76 * unit
    readonly property real blockGap: 28 * unit
    readonly property real blockH: 22
    readonly property real blockY: Math.round((height - blockH) / 2)

    // 三个块 + 两段线在 330 基准里共占 288，左右各余 21：整体居中，
    // 不左对齐——左对齐时右端会空出 42（占宽 13%），整条链看起来像没画完。
    function blockX(index) {
        return (21 + index * 104) * unit
    }

    Rectangle {
        id: sourceBlock
        x: chain.blockX(0)
        y: chain.blockY
        width: chain.blockW
        height: chain.blockH
        radius: tokens.radiusChip
        color: "transparent"
        border.width: tokens.stroke
        border.color: tokens.border

        Text {
            anchors.centerIn: parent
            text: qsTr("AC3 原码流")
            color: tokens.textMuted
            font.pixelSize: tokens.fontCaption
        }
    }

    // 第一段连线：
    Rectangle {
        x: sourceBlock.x + sourceBlock.width + 2 * chain.unit
        y: Math.round(chain.height / 2)
        width: 24 * chain.unit
        height: tokens.stroke
        color: chain.active ? tokens.accent : tokens.textFaint

        Behavior on color {
            ColorAnimation {
                duration: tokens.motionDur2
                easing.type: tokens.easingStandard
                easing.bezierCurve: tokens.easingStandardCurve
            }
        }
    }

    // 中段：本机解码（关）／原样透传（开）。
    Rectangle {
        id: middleBlock
        x: chain.blockX(1)
        y: chain.blockY
        width: chain.blockW
        height: chain.blockH
        radius: tokens.radiusChip
        color: "transparent"
        // 关态：实线描边＝当前执行者；开态：交给下面的虚线层，实线让位（否则变成双框）。
        border.width: chain.active ? 0 : tokens.stroke
        border.color: chain.active ? tokens.textFaint : tokens.accent

        Behavior on border.color {
            ColorAnimation {
                duration: tokens.motionDur2
                easing.type: tokens.easingStandard
                easing.bezierCurve: tokens.easingStandardCurve
            }
        }

        Text {
            anchors.centerIn: parent
            text: chain.active ? qsTr("原样透传") : qsTr("本机解码")
            color: chain.active ? tokens.textMuted : tokens.accent
            font.pixelSize: tokens.fontCaption

            Behavior on color {
                ColorAnimation {
                    duration: tokens.motionDur2
                    easing.type: tokens.easingStandard
                    easing.bezierCurve: tokens.easingStandardCurve
                }
            }
        }

        // 开态的「透传」用虚线框：Rectangle 的 border 画不了虚线，
        // 这一格单独用一层静态 Canvas 描四条边（只在开态可见，主题变时重绘）。
        Canvas {
            id: dashedBorder
            anchors.fill: parent
            visible: chain.active

            Connections {
                target: tokens
                function onDarkChanged() { dashedBorder.requestPaint() }
            }

            onPaint: {
                var ctx = dashedBorder.getContext("2d")
                ctx.reset()
                ctx.setLineDash([3, 2])
                ctx.lineWidth = 1
                ctx.strokeStyle = tokens.textFaint
                var r = tokens.radiusChip
                ctx.beginPath()
                ctx.moveTo(r, 0.5)
                ctx.lineTo(width - r, 0.5)
                ctx.moveTo(width - 0.5, r)
                ctx.lineTo(width - 0.5, height - r)
                ctx.moveTo(width - r, height - 0.5)
                ctx.lineTo(r, height - 0.5)
                ctx.moveTo(0.5, height - r)
                ctx.lineTo(0.5, r)
                ctx.stroke()
            }
        }
    }

    Rectangle {
        x: middleBlock.x + middleBlock.width + 2 * chain.unit
        y: Math.round(chain.height / 2)
        width: 24 * chain.unit
        height: tokens.stroke
        color: chain.active ? tokens.accent : tokens.textFaint

        Behavior on color {
            ColorAnimation {
                duration: tokens.motionDur2
                easing.type: tokens.easingStandard
                easing.bezierCurve: tokens.easingStandardCurve
            }
        }
    }

    // 末段：本机解完 PCM 交声卡（关）／功放收原码流自己解（开）。
    Rectangle {
        id: sinkBlock
        x: chain.blockX(2)
        y: chain.blockY
        width: chain.blockW
        height: chain.blockH
        radius: tokens.radiusChip
        color: "transparent"
        border.width: tokens.stroke
        border.color: chain.active ? tokens.accent : tokens.border

        Behavior on border.color {
            ColorAnimation {
                duration: tokens.motionDur2
                easing.type: tokens.easingStandard
                easing.bezierCurve: tokens.easingStandardCurve
            }
        }

        Text {
            anchors.centerIn: parent
            text: chain.active ? qsTr("功放解码") : qsTr("PCM → 声卡")
            color: chain.active ? tokens.accent : tokens.textMuted
            font.pixelSize: tokens.fontCaption

            Behavior on color {
                ColorAnimation {
                    duration: tokens.motionDur2
                    easing.type: tokens.easingStandard
                    easing.bezierCurve: tokens.easingStandardCurve
                }
            }
        }
    }
}
