import QtQuick
import "../tokens"

// OSD 调整提示（2.10.0 正式组件，规格见 docs/OSD-SPEC.md）
//
// 一行三段：左侧图标 + 中间细轨 + 右侧数值。形状跟主题走——
//   A/B 圆角矩形（radiusL）、C 胶囊（height/2），与控制条同形，同屏成套。
// 不描边、不加阴影（设置窗内阴影用户否决过，同一口径）；强调色只出现在轨的填充段。
// 组件本身不做进出场动效：显隐、淡入淡出、缩放由持有方（Main.qml 的 osdLayer）统一控制，
// 免得「换一条读数」时把整块淡出再淡入。
Item {
    id: osd

    property string variant: "readout"      // readout | action
    property bool capsule: false            // C 主题为 true
    property string size: "standard"        // narrow | standard | wide
    property string iconSource: ""
    property string value: ""
    property string unit: ""
    property string actionText: ""
    property real ratio: 0.0

    readonly property int plateWidth: size === "narrow" ? tokens.osdWidthNarrow
                                     : size === "wide" ? tokens.osdWidthWide
                                                       : tokens.osdWidthStandard

    readonly property QtObject tokens: Tokens

    implicitWidth: variant === "action" ? actionContent.implicitWidth + tokens.spaceXL * 2
                                        : Math.max(plateWidth, tokens.osdWidthNarrow)
    implicitHeight: tokens.osdH

    // ---------- 底板 ----------
    Rectangle {
        anchors.fill: parent
        radius: osd.capsule ? height / 2 : tokens.radiusL
        color: tokens.layerFloating
    }

    // ---------- 读数型：图标 + 轨 + 数值 ----------
    TintedIcon {
        id: readIcon
        visible: osd.variant === "readout"
        anchors.left: parent.left
        anchors.leftMargin: tokens.spaceXL
        anchors.verticalCenter: parent.verticalCenter
        size: tokens.fontDisplay
        source: osd.iconSource
        color: tokens.textMuted
    }
    Item {
        id: rail
        visible: osd.variant === "readout"
        anchors.left: readIcon.right
        anchors.leftMargin: tokens.spaceM
        anchors.right: readValue.left
        anchors.rightMargin: tokens.spaceM
        anchors.verticalCenter: parent.verticalCenter
        height: tokens.trackThickness
        // 轨最窄也要 osdRailMin：宽档拉长的是轨，不是把数字挤到边上去。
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
                NumberAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
            }
        }
    }
    Row {
        id: readValue
        visible: osd.variant === "readout"
        anchors.right: parent.right
        anchors.rightMargin: tokens.spaceXL
        anchors.verticalCenter: parent.verticalCenter
        spacing: tokens.spaceXS
        Text {
            id: readValueText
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
            anchors.baseline: readValueText.baseline
        }
    }

    // ---------- 动作型：图标 + 一行短句（没有轨与数值） ----------
    Row {
        id: actionContent
        visible: osd.variant === "action"
        anchors.centerIn: parent
        spacing: tokens.spaceM
        TintedIcon {
            anchors.verticalCenter: parent.verticalCenter
            size: tokens.fontDisplay
            source: osd.iconSource
            color: tokens.textMuted
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: osd.actionText
            color: tokens.text
            font.pixelSize: tokens.fontBodyL
        }
    }
}
