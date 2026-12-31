import QtQuick
import "../tokens"

// 动态处理的前后对比（4.1.0 / G2-A）。
//
// 三个开关（下混归一化、音量归一化、夜间模式）的 hint 讲的是过程，
// 用户想知道的是「开了之后我这片子会变成什么样」。所以图里左右各半：
// 左＝处理前（中性灰，恒定），右＝开启后（强调色，靠不透明度表达开/关）。
//
// 判据二：开关类图形只表达「开之后的状态」，不表达动画过程。
// 因此右半不重绘、不位移、不变尺寸，只做 opacity 过渡（tokens.motionDur2）；
// 关态给 0.32 是「看得见结构、但不抢注意力」，不是把它藏起来。
Item {
    id: preview

    // downmix：六声道直接相加会越 0 dBFS，归一后压回线内
    // loudness：三段片源响度不一，归一后对齐同一条目标线
    // night：突发巨响被压低、轻声对白相对抬起（动态范围收窄）
    property string mode: "downmix"
    property bool active: false

    implicitWidth: tokens.audioFigureW
    // 设计稿基准 330×68 / 330×62，按高度取不同底数，纵横比才不会被拉歪。
    implicitHeight: mode === "downmix" ? tokens.audioDynH : tokens.audioDynLoudH

    readonly property real baseW: 330
    readonly property real baseH: mode === "downmix" ? tokens.audioDynH : tokens.audioDynLoudH
    readonly property real sx: width / baseW
    readonly property real sy: height / baseH

    readonly property QtObject tokens: Tokens

    // 与 ChannelField 同一条理由：Canvas 不继承 QML 字体，族名取隐藏 Text 的（Qt 6 没有 Qt.application.font）。
    Text {
        id: fontProbe
        visible: false
        text: ""
    }
    readonly property string textFamily: fontProbe.font.family

    onModeChanged: {
        base.requestPaint()
        overlayCanvas.requestPaint()
    }

    function px(v) { return v * sx }
    function py(v) { return v * sy }

    function strokePath(ctx, points, color, lineWidth) {
        ctx.beginPath()
        ctx.moveTo(px(points[0]), py(points[1]))
        for (var i = 2; i + 1 < points.length; i += 2)
            ctx.lineTo(px(points[i]), py(points[i + 1]))
        ctx.strokeStyle = color
        ctx.lineWidth = lineWidth
        ctx.stroke()
    }

    function paintCommon(ctx) {
        ctx.reset()
        ctx.lineWidth = 1
        // 中缝：左「之前」与右「之后」的分界，两半的横轴不是同一段时间，
        // 所以画一条实缝分开，而不是拼成一条连续波形（那会读成同一时刻）。
        // 取值用 borderStrong 而不是 selFill：selFill 在深色底上几乎不可见，
        // 分界一旦读不出来，「前后对比」就退回成一堆没关系的柱子（2026-12-25 机侧实测）。
        ctx.strokeStyle = tokens.borderStrong
        ctx.beginPath()
        ctx.moveTo(px(196), py(12))
        ctx.lineTo(px(196), py(preview.mode === "downmix" ? 52 : 56))
        ctx.stroke()

        if (preview.mode !== "downmix")
            return

        // 0 dBFS 上限：danger 族只用于「越线」，不作装饰。
        ctx.setLineDash([3, 3])
        ctx.strokeStyle = tokens.danger
        ctx.globalAlpha = 0.65
        ctx.beginPath()
        ctx.moveTo(px(6), py(12))
        ctx.lineTo(px(324), py(12))
        ctx.stroke()
        ctx.globalAlpha = 1
        ctx.setLineDash([])
        ctx.fillStyle = tokens.danger
        // 右对齐到中缝左侧：左端是「削波峰」折线的位置（x 14…90 会越线），
        // 标签压在那里会被红折线穿过（2026-12-25 机侧实测），读到的是乱码。
        ctx.textAlign = "right"
        ctx.textBaseline = "alphabetic"
        ctx.font = Math.max(8, tokens.fontCaption - 2) + 'px "' + textFamily + '"'
        ctx.fillText("0 dBFS", px(192), py(10))
    }

    // 处理前：中性灰，恒定。它不变，才能当参照。
    Canvas {
        id: base
        anchors.fill: parent

        Connections {
            target: tokens
            function onDarkChanged() { base.requestPaint() }
        }

        onPaint: {
            var ctx = base.getContext("2d")
            preview.paintCommon(ctx)
            var i
            if (preview.mode === "downmix") {
                var lh = [26, 36, 18, 42, 21, 31]
                ctx.fillStyle = tokens.textFaint
                for (i = 0; i < lh.length; ++i)
                    ctx.fillRect(preview.px(10 + i * 14), preview.py(62 - lh[i]), preview.px(9), preview.py(lh[i]))
                preview.strokePath(ctx, [14, 8, 28, 4, 42, 11, 56, 6, 70, 9, 84, 7], tokens.danger, 1.5)
            } else if (preview.mode === "loudness") {
                var ly = [18, 30, 40]
                var lhh = [38, 26, 16]
                ctx.globalAlpha = 0.5
                ctx.fillStyle = tokens.textFaint
                for (i = 0; i < ly.length; ++i)
                    ctx.fillRect(preview.px(8 + i * 60), preview.py(ly[i]), preview.px(52), preview.py(lhh[i]))
                ctx.globalAlpha = 1
            } else {
                preview.strokePath(ctx,
                    [10, 52, 10, 16, 34, 16, 34, 30, 58, 30, 58, 12, 82, 12,
                     82, 34, 106, 34, 106, 46, 130, 46, 130, 52], tokens.textFaint, 1.5)
            }
        }
    }

    // 处理后：只换不透明度。关态 0.32 = 结构可见、不当成已生效。
    Item {
        anchors.fill: parent
        opacity: preview.active ? 1 : 0.32
        Behavior on opacity {
            NumberAnimation {
                duration: tokens.motionDur2
                easing.type: tokens.easingStandard
                easing.bezierCurve: tokens.easingStandardCurve
            }
        }

        Canvas {
            id: overlayCanvas
            anchors.fill: parent

            Connections {
                target: tokens
                function onDarkChanged() { overlayCanvas.requestPaint() }
            }

            onPaint: {
                var ctx = overlayCanvas.getContext("2d")
                ctx.reset()
                var i
                if (preview.mode === "downmix") {
                    var rh = [24, 29, 20, 32, 22, 27]
                    ctx.fillStyle = tokens.accent
                    for (i = 0; i < rh.length; ++i)
                        ctx.fillRect(preview.px(178 + i * 14), preview.py(62 - rh[i]), preview.px(9), preview.py(rh[i]))
                    preview.strokePath(ctx, [182, 30, 196, 26, 210, 31, 224, 25, 238, 28, 252, 27], tokens.accent, 1.5)
                } else if (preview.mode === "loudness") {
                    // 目标线 + 三段等高的结果：归一化的效果就是「长短不一 → 齐平」。
                    // 线略高于柱顶（16 对 20）：同高会被柱盖住，图上就只剩三块等高的方块，
                    // 「对齐到一条线」这件事反而读不出来（2026-12-25 机侧实测）。
                    ctx.setLineDash([3, 2])
                    ctx.strokeStyle = tokens.accent
                    ctx.globalAlpha = 0.6
                    ctx.beginPath()
                    ctx.moveTo(preview.px(206), preview.py(16))
                    ctx.lineTo(preview.px(324), preview.py(16))
                    ctx.stroke()
                    ctx.globalAlpha = 0.75
                    ctx.setLineDash([])
                    ctx.fillStyle = tokens.accent
                    for (i = 0; i < 3; ++i)
                        ctx.fillRect(preview.px(206 + i * 40), preview.py(20), preview.px(36), preview.py(36))
                } else {
                    preview.strokePath(ctx,
                        [206, 52, 206, 26, 230, 26, 230, 32, 254, 32, 254, 22, 278, 22,
                         278, 34, 302, 34, 302, 40, 324, 40], tokens.accent, 1.5)
                }
            }
        }
    }
}
