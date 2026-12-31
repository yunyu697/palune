import QtQuick
import "../tokens"

// L1：窗口控制按钮（最小化 / 最大化 / 关闭）。
// 无边框窗口必须始终保留这三个入口，A/B/C 三套布局共用同一实现。
//
// 图标统一用几何图元绘制（不混用等宽字体里的 \u2014 / \u25a1 / \u2750 / \u2715，
// 那四个字符在不同字体下粗细、大小、基线都不一致）。三个按钮共用同一个
// 10×10 视觉画布、1px 描边，缩放时不会出现“最小化像短线、关闭像斜杠”的错位。
//
// 取色只看「底下压的是什么」，不看明暗（2026-12-21 补）：
// - overVideo（压在画面/封面素材上）：深底板 + 浅字。白素材上仍有 4.4:1，
//   换浅底板会在白底画面上整个消失。
// - 否则（空态、B 的顶栏、C 无文件）：界面色。浅色主题下这三个键以前是
//   「三个黑点飘在白页上」，是浅色看着怪的直接来源之一。
Row {
    id: row
    // 探针用（2.10.0）：顶部热区要保证「三键整块落在热区里」，自检靠这个名字取几何。
    objectName: "windowButtons"
    spacing: tokens.spaceM

    property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    // 默认压画面：三处调用里两处都在画面上，空态与 B 顶栏显式传 false。
    property bool overVideo: true
    readonly property int size: row.compact ? tokens.ctrlH : tokens.ctrlHL
    readonly property int iconSize: tokens.iconS

    readonly property color plateColor: row.overVideo ? tokens.floatPlate : tokens.stateRest
    readonly property color plateHoverColor: row.overVideo ? tokens.floatPlateHover : tokens.stateHover
    readonly property color plateBorderColor: row.overVideo ? tokens.floatBorder : tokens.border
    readonly property color glyphColor: row.overVideo ? tokens.floatOn : tokens.text
    // 关闭键悬停：浮层档用固定的暗红板（原本就长在深底上，两套主题通用）；
    // 界面档必须换成主题 danger，否则浅色下是「近白字压半透明红」≈2.4:1。
    readonly property color closeHoverPlate: row.overVideo ? tokens.dangerHover : tokens.danger
    readonly property color closeHoverGlyph: row.overVideo ? tokens.dangerHoverText : tokens.bg

    readonly property QtObject tokens: Tokens

    // 最小化：一条 10×1 横线
    Rectangle {
        width: row.size
        height: row.size
        radius: width / 2
        color: minHover.containsMouse ? row.plateHoverColor : row.plateColor
        // 悬停/按下与 IconButton 同口径（4.9.0 T-80）：以前这三个键是「瞬时换底色、
        // 按下毫无反馈」，在控制条同一行里和图标按钮手感不一致，是「粗糙」的另一半来源。
        scale: minHover.pressed ? 0.985 : 1.0
        Behavior on scale {
            enabled: tokens.motionScale > 0
            NumberAnimation { duration: tokens.motionDur1; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
        }
        Behavior on color {
            enabled: tokens.motionScale > 0
            ColorAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
        }
        border.width: tokens.stroke
        border.color: row.plateBorderColor
        Rectangle {
            anchors.centerIn: parent
            width: row.iconSize
            height: tokens.stroke
            color: row.glyphColor
        }
        MouseArea {
            id: minHover
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: win.minimizeWindow()
        }
    }

    // 最大化 / 还原：1px 描边方框；最大化后画两个错位方框表示“还原”
    Rectangle {
        width: row.size
        height: row.size
        radius: width / 2
        color: maxHover.containsMouse ? row.plateHoverColor : row.plateColor
        scale: maxHover.pressed ? 0.985 : 1.0
        Behavior on scale {
            enabled: tokens.motionScale > 0
            NumberAnimation { duration: tokens.motionDur1; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
        }
        Behavior on color {
            enabled: tokens.motionScale > 0
            ColorAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
        }
        border.width: tokens.stroke
        border.color: row.plateBorderColor
        Item {
            anchors.centerIn: parent
            width: row.iconSize
            height: row.iconSize
            visible: !win.maximized
            Rectangle {
                anchors.fill: parent
                color: "transparent"
                border.width: tokens.stroke
                border.color: row.glyphColor
            }
        }
        Item {
            anchors.centerIn: parent
            width: row.iconSize
            height: row.iconSize
            visible: win.maximized
            Rectangle {
                x: 0
                y: 2
                width: row.iconSize - 2
                height: row.iconSize - 2
                color: "transparent"
                border.width: tokens.stroke
                border.color: row.glyphColor
            }
            Rectangle {
                x: 2
                y: 0
                width: row.iconSize - 2
                height: row.iconSize - 2
                color: "transparent"
                border.width: tokens.stroke
                border.color: row.glyphColor
            }
        }
        MouseArea {
            id: maxHover
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: win.toggleMaximize()
        }
    }

    // 关闭：两条等长线旋转 45°，与最小化横线同宽同粗
    Rectangle {
        width: row.size
        height: row.size
        radius: width / 2
        color: closeHover.containsMouse ? row.closeHoverPlate : row.plateColor
        scale: closeHover.pressed ? 0.985 : 1.0
        Behavior on scale {
            enabled: tokens.motionScale > 0
            NumberAnimation { duration: tokens.motionDur1; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
        }
        Behavior on color {
            enabled: tokens.motionScale > 0
            ColorAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
        }
        border.width: tokens.stroke
        border.color: closeHover.containsMouse ? row.closeHoverPlate : row.plateBorderColor
        Item {
            anchors.centerIn: parent
            width: row.iconSize
            height: row.iconSize
            Rectangle {
                anchors.centerIn: parent
                width: row.iconSize
                height: tokens.stroke
                rotation: 45
                color: closeHover.containsMouse ? row.closeHoverGlyph : row.glyphColor
            }
            Rectangle {
                anchors.centerIn: parent
                width: row.iconSize
                height: tokens.stroke
                rotation: -45
                color: closeHover.containsMouse ? row.closeHoverGlyph : row.glyphColor
            }
        }
        MouseArea {
            id: closeHover
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: win.action("exit")
        }
    }
}
