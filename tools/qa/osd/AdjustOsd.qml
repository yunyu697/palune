import QtQuick
import "../../../qml/tokens"
import "../../../qml/components"

// OSD 调整提示（2.10.0 设计稿候选，暂放 tools 下做稿侧渲染；定稿后搬进 qml/components）
//
// 只做「压着画面的一张浮层」，不做控件：
//   * 不描边（边界靠底板与画面本身的明度差 + 圆角读出来）
//   * 不加内阴影（用户明确否决过设置窗里的内阴影，同一口径）
//   * 强调色只用在一处：细轨填充 / 环的进度段；其余全部 text / textMuted
//
// 两种形态：
//   readout（读数型）—— 图标 + 大号等宽数字 + 图形（rail 细轨 / ring 环）
//   action（动作型）—— 胶囊，图标 + 一行短句
Item {
    id: osd

    property string variant: "readout"      // readout | action
    property string gauge: "rail"           // readout 的图形：rail | ring
    property string iconSource: ""
    property string value: ""
    property string unit: ""
    property string secondary: ""
    property string caption: ""
    property string actionText: ""
    property real ratio: 0.0

    Tokens { id: tokens }

    implicitWidth: variant === "action" ? actionRow.implicitWidth + tokens.spaceXXL * 2
                 : gauge === "ring" ? tokens.osdRingPlateW : tokens.osdPlateW
    implicitHeight: variant === "action" ? tokens.osdActionH
                  : gauge === "ring" ? tokens.osdRingPlateH : tokens.osdPlateH

    // ---------- 动作型：胶囊 ----------
    Rectangle {
        id: actionPlate
        anchors.fill: parent
        visible: osd.variant === "action"
        radius: height / 2
        color: tokens.layerFloating
    }
    Row {
        id: actionRow
        visible: osd.variant === "action"
        anchors.centerIn: parent
        spacing: tokens.spaceM
        TintedIcon {
            anchors.verticalCenter: parent.verticalCenter
            size: tokens.fontDisplay
            source: osd.iconSource
            color: tokens.text
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: osd.actionText
            color: tokens.text
            font.pixelSize: tokens.fontSubtitle
        }
    }

    // ---------- 读数型 · 细轨 ----------
    Rectangle {
        id: railPlate
        anchors.fill: parent
        visible: osd.variant === "readout" && osd.gauge === "rail"
        radius: tokens.radiusL
        color: tokens.layerFloating
    }
    Column {
        id: railCol
        visible: railPlate.visible
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: tokens.spaceXXL
        anchors.rightMargin: tokens.spaceXXL
        anchors.verticalCenter: parent.verticalCenter
        spacing: tokens.spaceL
        Row {
            spacing: tokens.spaceM
            TintedIcon {
                anchors.verticalCenter: parent.verticalCenter
                size: tokens.space3XL
                source: osd.iconSource
                color: tokens.textMuted
            }
            Text {
                id: railValue
                text: osd.value
                color: tokens.text
                font.pixelSize: tokens.fontOsd
                font.family: tokens.fontMono
                font.weight: Font.DemiBold
                anchors.verticalCenter: parent.verticalCenter
            }
            Text {
                visible: osd.unit !== ""
                text: osd.unit
                color: tokens.textMuted
                font.pixelSize: tokens.fontSubtitle
                anchors.baseline: railValue.baseline
            }
            Text {
                visible: osd.secondary !== ""
                text: osd.secondary
                color: tokens.textMuted
                font.pixelSize: tokens.fontBody
                font.family: tokens.fontMono
                anchors.baseline: railValue.baseline
            }
        }
        Item {
            width: railCol.width
            height: tokens.trackThickness
            Rectangle {
                anchors.fill: parent
                radius: height / 2
                color: tokens.stateHover
            }
            Rectangle {
                width: Math.max(tokens.trackThickness, parent.width * Math.min(1, Math.max(0, osd.ratio)))
                height: parent.height
                radius: height / 2
                color: tokens.accentFill
                Behavior on width {
                    enabled: tokens.motionScale > 0
                    NumberAnimation { duration: tokens.durationFast; easing.type: tokens.easingStandard }
                }
            }
        }
    }

    // ---------- 读数型 · 环 ----------
    Rectangle {
        id: ringPlate
        anchors.fill: parent
        visible: osd.variant === "readout" && osd.gauge === "ring"
        radius: tokens.radiusL
        color: tokens.layerFloating
    }
    Column {
        id: ringCol
        visible: ringPlate.visible
        anchors.centerIn: parent
        spacing: tokens.spaceM
        Item {
            width: tokens.osdRing
            height: tokens.osdRing
            Canvas {
                id: ring
                anchors.fill: parent
                onPaint: {
                    const ctx = getContext("2d")
                    ctx.reset()
                    const cx = width / 2
                    const cy = height / 2
                    const line = tokens.trackThickness
                    const r = Math.min(cx, cy) - line
                    ctx.lineWidth = line
                    ctx.lineCap = "round"
                    ctx.strokeStyle = tokens.stateHover
                    ctx.beginPath()
                    ctx.arc(cx, cy, r, 0, Math.PI * 2)
                    ctx.stroke()
                    const sweep = Math.min(1, Math.max(0, osd.ratio)) * Math.PI * 2
                    if (sweep > 0.0001) {
                        ctx.strokeStyle = tokens.accentFill
                        ctx.beginPath()
                        ctx.arc(cx, cy, r, -Math.PI / 2, -Math.PI / 2 + sweep)
                        ctx.stroke()
                    }
                }
                Connections {
                    target: osd
                    function onRatioChanged() { ring.requestPaint() }
                }
                Connections {
                    target: tokens
                    function onDarkChanged() { ring.requestPaint() }
                }
            }
            Row {
                anchors.centerIn: parent
                spacing: tokens.spaceXS
                Text {
                    id: ringValue
                    text: osd.value
                    color: tokens.text
                    font.pixelSize: tokens.fontOsd
                    font.family: tokens.fontMono
                    font.weight: Font.DemiBold
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    visible: osd.unit !== ""
                    text: osd.unit
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                    anchors.baseline: ringValue.baseline
                }
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: osd.caption
            color: tokens.textMuted
            font.pixelSize: tokens.fontSmall
        }
    }
}