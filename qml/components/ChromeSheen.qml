import QtQuick
import "../tokens"

// L1：控制条「顶接受光」（2.2 控制条玻璃档）。
// mpv 走 wid 原生子窗，QML 采不到视频像素——真模糊要把整条渲染路径换成 QML 纹理，
// 那是另一件事。所以玻璃档是伪玻璃：半透明底板 + 顶边向下衰减的一道光。
// 不给底板加描边线：用户要的是「看得出有厚度」，不是「框一圈」。
// 只在玻璃档出现；实色/着色档没有这层，否则等于凭空多一条亮边。
Rectangle {
    id: sheen

    // 底板圆角：底板是胶囊就传 height / 2，是方角就传 0，别在这里再猜一套圆角。
    property real cornerRadius: 0
    // 光衰减到 0 的位置（占底板高度的比例）。0.18 在 64 高的条上约 12 像素。
    property real reach: 0.18

    readonly property QtObject tokens: Tokens

    visible: tokens.chromeStyleTier === "glass"
    radius: cornerRadius
    gradient: Gradient {
        GradientStop { position: 0.0; color: tokens.panelTopLight }
        GradientStop { position: sheen.reach; color: "transparent" }
    }
}
