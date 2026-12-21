import QtQuick
import QtQuick.Controls
import "../tokens"

// 视图切换：海报 / 列表。
// 抽成组件是因为它现在出现在两处（常规工具行、剧集钻取行）。以前内联写了两份同样的
// 硬编码尺寸（26 高、半径 radiusS、内边距 18），改一处就会走形。
// 高度按令牌取 chipH（22）：它是个辅助切换，不该和主按钮一样高。
//
// 「列表」有一档不可用：窗口矮到列表只剩一条表头时（660×500 实测），点了它等于把内容
// 藏起来。这一档按钮置灰并把原因挂在提示上——不能静默换成海报，用户得知道为什么点不动。
Row {
    id: toggle
    spacing: tokens.spaceHair

    // 由调用方传 LibraryPanel 根对象：海报/列表状态挂在面板上（posterMode）。
    property var panel

    Tokens { id: tokens }

    readonly property string mode: panel && panel.posterMode ? "poster" : "list"
    // 列表能不能用：面板按窗口高度判（LibraryPanel.listFits），组件不自己再猜一遍。
    readonly property bool listAvailable: !panel || panel.listFits !== false

    Repeater {
        model: [
            { key: "poster", label: qsTr("海报") },
            { key: "list", label: qsTr("列表") }
        ]
        delegate: Rectangle {
            id: cell
            required property var modelData
            readonly property bool active: toggle.mode === modelData.key
            readonly property bool blocked: modelData.key === "list" && !toggle.listAvailable
            width: cellLabel.implicitWidth + 18
            height: tokens.chipH
            radius: tokens.radiusS
            color: active ? tokens.chipActiveFill : tokens.stateRest
            border.width: tokens.stroke
            border.color: active ? tokens.chipActiveBorder : tokens.border
            opacity: blocked ? 0.45 : 1

            Text {
                id: cellLabel
                anchors.centerIn: parent
                text: cell.modelData.label
                color: cell.active ? tokens.chipActiveInk : tokens.text
                font.pixelSize: tokens.fontM
            }

            HoverHandler { id: cellHover }

            ToolTip.visible: cell.blocked && cellHover.hovered
            ToolTip.text: qsTr("窗口过矮，列表放不下：先拉高窗口，或继续用海报墙")

            MouseArea {
                anchors.fill: parent
                enabled: !cell.blocked
                cursorShape: cell.blocked ? Qt.ArrowCursor : Qt.PointingHandCursor
                onClicked: library.setViewMode(cell.modelData.key)
            }
        }
    }
}