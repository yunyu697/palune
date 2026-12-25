import QtQuick
import "../tokens"
import "ChannelLayouts.js" as ChannelLayouts

// 声道布局的俯视声场（4.1.0 / G1-B）。
//
// 为什么不是一排格子：14 档里有两对「名字不同、个数相同、只有方位不同」的布局
// （5.1 / 5.1(side)、7.1 / 7.1(wide)）。格子只能数个数，数的还是同一批字；
// 声场画的是角度，而角度正好是这两对唯一的差别。
//
// 三种画法，只有三种：
//   实块 = 当前布局真的有的喇叭（accent）
//   虚框 = 环绕族里本布局没有、更宽一档才出现的位置（textFaint 虚线，只作参照）
//   auto = 不指定布局、跟随片源：不画喇叭，圆心写「跟随片源」
//
// 方位与喇叭集合全部来自 ChannelLayouts.js（真值表），这一层只管画，
// 不写「5.1 就画六个块」这类硬编码 —— 那是 4.1.0 判据一。
Item {
    id: field

    property string layout: "auto"

    implicitWidth: tokens.audioFigureW
    implicitHeight: tokens.audioFieldH

    Tokens { id: tokens }

    // Canvas 的 ctx.font 不继承 QML 字体：不写族名就落到 canvas 默认 sans-serif，
    // 与界面正文不同族（4.1.0 机侧对比可见字重不一致）。Qt.application.font 在 Qt 6
    // 的 qmllint 里是 missing-property（CI 判结构性错误），所以取一个隐藏 Text 的族名，
    // 它继承的是同一条父链字体，与界面完全一致。
    Text {
        id: fontProbe
        visible: false
        text: ""
    }
    readonly property string textFamily: fontProbe.font.family

    // 圆心与喇叭环半径：128 高的画布里上下都要留出标签位（顶部 C、底部 BL/BR）。
    // 46 是「圆 + 上下各 20 的标签带」在 128 里能取到的最大值，再大标签就贴边。
    readonly property int centerY: 66
    readonly property int speakerRing: 46

    onLayoutChanged: canvas.requestPaint()

    Canvas {
        id: canvas
        anchors.fill: parent

        // 主题切换必须重绘：Canvas 的像素不会跟着 color 令牌自己变，
        // 不重绘的话浅色主题下声场还是深色底上那套颜色（3.10.0 堆叠条同一个坑）。
        Connections {
            target: tokens
            function onDarkChanged() { canvas.requestPaint() }
        }

        onPaint: field.paint(canvas.getContext("2d"), canvas.width, canvas.height)
    }

    // 圆角矩形路径：Canvas 的 roundRect 在 Qt 各小版本里支持不一致，
    // 块只有 14×9、圆角 2，手写路径比赌 API 稳。
    function roundedPath(ctx, x, y, w, h, r) {
        ctx.beginPath()
        ctx.moveTo(x + r, y)
        ctx.lineTo(x + w - r, y)
        ctx.quadraticCurveTo(x + w, y, x + w, y + r)
        ctx.lineTo(x + w, y + h - r)
        ctx.quadraticCurveTo(x + w, y + h, x + w - r, y + h)
        ctx.lineTo(x + r, y + h)
        ctx.quadraticCurveTo(x, y + h, x, y + h - r)
        ctx.lineTo(x, y + r)
        ctx.quadraticCurveTo(x, y, x + r, y)
        ctx.closePath()
    }

    // 一个方位的块中心坐标（极坐标换成画布坐标）。
    function slotX(cx, key) {
        return ChannelLayouts.pointX(cx, ChannelLayouts.angleOf(key), ChannelLayouts.geomOf(key).r)
    }

    function slotY(key) {
        return ChannelLayouts.pointY(centerY, ChannelLayouts.angleOf(key), ChannelLayouts.geomOf(key).r)
    }

    // 未点亮的参照块：只描边、虚线，不带填充。
    function paintGhost(ctx, cx, key) {
        var geom = ChannelLayouts.geomOf(key)
        var x = slotX(cx, key)
        var y = slotY(key)
        var angle = ChannelLayouts.angleOf(key)
        ctx.save()
        ctx.translate(x, y)
        ctx.rotate(angle * Math.PI / 180)
        ctx.setLineDash([2, 2])
        ctx.lineWidth = 1
        ctx.strokeStyle = tokens.textFaint
        roundedPath(ctx, -geom.bw / 2, -geom.bh / 2, geom.bw, geom.bh, 2)
        ctx.stroke()
        ctx.restore()
        ctx.setLineDash([])
    }

    // 点亮的喇叭：实心一块，长边沿切线方向（rotation 取方位角）。
    function paintSpeaker(ctx, cx, key) {
        var geom = ChannelLayouts.geomOf(key)
        var x = slotX(cx, key)
        var y = slotY(key)
        var angle = ChannelLayouts.angleOf(key)
        ctx.save()
        ctx.translate(x, y)
        ctx.rotate(angle * Math.PI / 180)
        ctx.fillStyle = tokens.accent
        roundedPath(ctx, -geom.bw / 2, -geom.bh / 2, geom.bw, geom.bh, 2)
        ctx.fill()
        ctx.restore()
    }

    // 标签位：外推方向由方位决定。
    // 顶部（FC）、底部（BL/BR/BC）、宽声道（FLC/FRC）这三族挤在上下边，
    // 统一改成「沿轴向直推 + 居中对齐」，斜推会让文字压到相邻的块上（4.1.0 实测）。
    // 宽声道（FLC/FRC）另加一条：标签往圆心侧收、按左右对齐，
    // 否则两个标签会在 FC 块下方并成一串「FLC FRC」。
    function paintLabel(ctx, cx, key, color) {
        var angle = ChannelLayouts.angleOf(key)
        var bx = slotX(cx, key)
        var by = slotY(key)
        var lx = bx
        var ly = by
        var align = "center"
        if (key === "FC") {
            ly = by - 14
        } else if (key === "BC") {
            // 后中比 BL/BR 再低一档：三者同在底边，等距会排成「BL BC BR」一串。
            ly = by + 21
        } else if (key === "BL" || key === "BR") {
            ly = by + 14
        } else if (key === "FLC") {
            lx = bx - 3
            ly = by + 11
            align = "right"
        } else if (key === "FRC") {
            lx = bx + 3
            ly = by + 11
            align = "left"
        } else {
            var rad = angle * Math.PI / 180
            lx = bx + Math.sin(rad) * 14
            ly = by - Math.cos(rad) * 14
            align = Math.sin(rad) < 0 ? "right" : "left"
        }
        ctx.fillStyle = color
        ctx.textAlign = align
        ctx.textBaseline = "middle"
        ctx.font = tokens.fontCaption + 'px "' + textFamily + '"'
        ctx.fillText(key, lx, ly)
    }

    function paint(ctx, w, h) {
        ctx.reset()
        var cx = Math.round(w / 2)
        var speakers = ChannelLayouts.speakers(field.layout)
        var ghostList = ChannelLayouts.ghosts(field.layout)
        var i

        // 场地：一圈虚线 + 圆心的人。（先画，后面所有块压在它上面。）
        ctx.lineWidth = 1
        ctx.setLineDash([2, 4])
        ctx.strokeStyle = tokens.selFill
        ctx.beginPath()
        ctx.arc(cx, centerY, speakerRing, 0, Math.PI * 2)
        ctx.stroke()
        ctx.setLineDash([])

        // auto：没有确定的喇叭可画，也不该画成空场。
        if (speakers.length === 0) {
            ctx.fillStyle = tokens.textFaint
            ctx.beginPath()
            ctx.arc(cx, centerY, 3.5, 0, Math.PI * 2)
            ctx.fill()
            ctx.fillStyle = tokens.textMuted
            ctx.textAlign = "center"
            ctx.textBaseline = "middle"
            ctx.font = tokens.fontCaption + 'px "' + textFamily + '"'
            ctx.fillText(qsTr("跟随片源"), cx, centerY - speakerRing - 2)
            return
        }

        for (i = 0; i < ghostList.length; ++i)
            paintGhost(ctx, cx, ghostList[i])

        for (i = 0; i < speakers.length; ++i) {
            if (speakers[i] === "LFE")
                continue
            paintSpeaker(ctx, cx, speakers[i])
        }

        // LFE 不占方位：圆心下方一个小圆点，与「它在低频、不参与定位」这件事对应。
        if (ChannelLayouts.hasSpeaker(field.layout, "LFE")) {
            ctx.fillStyle = tokens.accent
            ctx.beginPath()
            ctx.arc(cx, centerY + 16, 4, 0, Math.PI * 2)
            ctx.fill()
        }

        ctx.fillStyle = tokens.textFaint
        ctx.beginPath()
        ctx.arc(cx, centerY, 3.5, 0, Math.PI * 2)
        ctx.fill()

        // 虚框只标位置，不标文字：它表示「这里还有一对、本布局没有」，
        // 三个字挤进 128 高的图里只会和实块标签糊在一起（2026-12-25 实测）。
        for (i = 0; i < speakers.length; ++i) {
            if (speakers[i] === "LFE")
                continue
            paintLabel(ctx, cx, speakers[i], tokens.textMuted)
        }

        if (ChannelLayouts.hasSpeaker(field.layout, "LFE")) {
            ctx.fillStyle = tokens.textMuted
            ctx.textAlign = "left"
            ctx.textBaseline = "middle"
            ctx.font = tokens.fontCaption + 'px "' + textFamily + '"'
            ctx.fillText("LFE", cx + 8, centerY + 17)
        }
    }
}