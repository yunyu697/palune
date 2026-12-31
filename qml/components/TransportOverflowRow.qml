import QtQuick
import QtQuick.Layouts
import "../tokens"

// 溢出菜单的一行：名字在左、当前值在右（4.6.0 / T-53）。
//
// 单独成文件而不是内联 component：三皮肤 + 后续的片段导出菜单都要用同一种行，
// 一处定义才不会长成两种行高、两种右对齐。
Rectangle {
    id: row

    property string name: ""
    property string value: ""
    // 点亮：这一项当前处于「非默认」状态（画面比例已改 / A-B 循环中 / 有章节）。
    property bool highlighted: false

    Layout.fillWidth: true
    implicitHeight: tokens.ctrlHXL
    radius: tokens.radiusM
    color: rowArea.containsMouse ? tokens.stateHover : "transparent"

    readonly property QtObject tokens: Tokens

    signal activated()

    Text {
        id: nameText
        anchors.left: parent.left
        anchors.leftMargin: tokens.spaceS
        anchors.verticalCenter: parent.verticalCenter
        // 名字最多占到「留出右值一半」为止，超出省略：4.6.0 实测 160 宽菜单里
        // 「设置 A-B 循环」和右值直接叠成一团糊字。
        width: Math.max(0, parent.width * 0.52 - tokens.spaceS)
        text: row.name
        color: row.highlighted ? tokens.accent : tokens.text
        font.pixelSize: tokens.fontS
        elide: Text.ElideRight
    }
    Text {
        anchors.right: parent.right
        anchors.rightMargin: tokens.spaceS
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(0, parent.width * 0.44 - tokens.spaceS)
        text: row.value
        color: tokens.textMuted
        font.pixelSize: tokens.fontCaption
        horizontalAlignment: Text.AlignRight
        elide: Text.ElideRight
    }
    MouseArea {
        id: rowArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: row.activated()
    }
}
