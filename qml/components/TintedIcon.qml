import QtQuick
import QtQuick.Window
import QtQuick.Effects
import "../tokens"

// 单色图标（resources/icons/*.svg 统一是 #e8eaee 描边）。
//
// 为什么不直接显示 Image：深色主题下 tokens.text 正是 #e8eaee，直接显示就对了；
// 一旦换成浅色主题，这批浅描边图标压在近白底板上就等于隐形（2026-12-21 实测：
// 控制条图标 1.0:1，肉眼只能看到一点灰影）。所以 Image 只当遮罩源，真正画出来的
// 是 MultiEffect——按 color 着色，深色主题取到 #e8eaee 时观感与改动前逐像素一致。
Item {
    id: icon

    property string source: ""
    property int size: 16
    property color color: tokens.text
    property real iconOpacity: 1.0

    implicitWidth: size
    implicitHeight: size

    readonly property QtObject tokens: Tokens

    Image {
        id: mask
        visible: false
        source: icon.source
        width: icon.size
        height: icon.size
        // SVG 的渲染尺寸 = 逻辑尺寸 × 设备像素比；只给 width/height 会在 2x 屏上
        // 先按逻辑像素栅格化再放大，边缘发灰（实测 18px 图标的 1px 描边糊成 2px 灰带）。
        sourceSize.width: Math.round(icon.size * Screen.devicePixelRatio)
        sourceSize.height: Math.round(icon.size * Screen.devicePixelRatio)
    }

    MultiEffect {
        anchors.fill: parent
        source: mask
        colorizationColor: icon.color
        colorization: 1.0
        opacity: icon.iconOpacity
    }
}
