import QtQuick
import "../../../qml/tokens"
import "../../../qml/components"

// OSD 调整提示（2.10.0 设计稿，暂放 tools 下做稿侧渲染；定稿后搬进 qml/components）
//
// 一行式：左侧图标 + 中间细轨 + 右侧数值。形状跟主题走：
//   A/B 圆角矩形（radiusL）、C 胶囊（height/2）——与控制条同形，同屏成套。
// 不描边、不加内阴影（用户否决过设置窗内阴影，同一口径）；强调色只出现在轨的填充段。
Item {
    id: osd

    property string variant: "readout"      // readout | action
    property bool capsule: false            // C 主题为 true
    property int plateWidth: tokens.osdWidthStandard
    property string iconSource: ""
    property string value: ""
    property string unit: ""
    property string actionText: ""
    property real ratio: 0.0

    Tokens { id: tokens }

    implicitWidth: variant === "action" ? actionContent.implicitWidth + tokens.spaceXL * 2
                                        : plateWidth
    implicitHeight: tokens.osdH

    // 稿侧渲染要报几何，这里把三段的实测值露出来（正式组件里不进公开 API）。
    readonly property real railWidth: rail.width
    readonly property real valueColumnX: readValue.x
    readonly property real valueColumnW: readValue.width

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