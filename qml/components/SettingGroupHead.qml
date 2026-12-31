import QtQuick
import QtQuick.Layouts
import "../tokens"

// 页内小组标题（3.1）：页面标题（fontSubtitle）之下再分一层，用来把十几行切成几段。
// 鼠标页原来是一列十项平铺，找「滚轮方向」得从头数；分组之后一段三到四行，扫一眼就定位。
// 与既有分区线同形——细线一条，标题压在线左上，不额外占一条横带。
ColumnLayout {
    id: groupHead

    property string title: ""

    Layout.fillWidth: true
    Layout.minimumWidth: 0
    // 分组之间要拉开：只靠 spacing 时，标题会贴死在上一段最后一行下面，看起来像给上一行加的注脚。
    Layout.topMargin: tokens.spaceM
    spacing: tokens.spaceXS

    readonly property QtObject tokens: Tokens

    Text {
        text: groupHead.title
        color: tokens.textMuted
        font.pixelSize: tokens.fontSmall
        font.weight: Font.DemiBold
        Layout.minimumWidth: 0
        Layout.fillWidth: true
        elide: Text.ElideRight
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: tokens.stroke
        color: tokens.border
    }
}
