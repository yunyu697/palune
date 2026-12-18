import QtQuick
import "../tokens"

// 视图切换：海报 / 列表。
// 抽成组件是因为它现在出现在两处（常规工具行、剧集钻取行）。以前内联写了两份同样的
// 硬编码尺寸（26 高、半径 radiusS、内边距 18），改一处就会走形。
// 高度按令牌取 chipH（22）：它是个辅助切换，不该和主按钮一样高。
Row {
    id: toggle
    spacing: tokens.spaceHair

    // 由调用方传 LibraryPanel 根对象：海报/列表状态挂在面板上（posterMode）。
    property var panel

    Tokens { id: tokens }

    readonly property string mode: panel && panel.posterMode ? "poster" : "list"

    Repeater {
        model: [
            { key: "poster", label: qsTr("海报") },
            { key: "list", label: qsTr("列表") }
        ]
        delegate: Rectangle {
            required property var modelData
            readonly property bool active: toggle.mode === modelData.key
            width: cellLabel.implicitWidth + 18
            height: tokens.chipH
            radius: tokens.radiusS
            color: active ? tokens.accentSoft : tokens.stateRest
            border.width: tokens.stroke
            border.color: active ? tokens.accent : tokens.border
            Text {
                id: cellLabel
                anchors.centerIn: parent
                text: modelData.label
                color: parent.active ? tokens.accent : tokens.text
                font.pixelSize: tokens.fontM
            }
            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: library.setViewMode(modelData.key)
            }
        }
    }
}