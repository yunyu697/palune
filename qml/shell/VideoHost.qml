import QtQuick

// 视频承载（T-74 单窗渲染管线）：
// mpv 不再自己开一个原生输出窗，画面由 C++ 侧的渲染项直接画进场景图。
// 于是「画面」和「界面」是同一个窗口、同一帧：拖窗时不会一半先动一半后动。
//
// 这个组件必须由 shell 持有，布局树里不允许出现（静态检查会拦住）。
// 渲染项由 WindowController 创建并挂到这个 objectName="videoHost" 的宿主上：
// QML 里不出现 C++ 类型，静态门禁（qmllint）就不会因为外部类型的 .qmltypes 缺失去判红。
Item {
    id: host
    objectName: "videoHost"
    anchors.fill: parent

    // 舞台底色由调用方给（有片=黑场，无片=界面明暗对应的空态色），
    // 与 Tokens.stageVideo / stageIdle 同一口径；组件自己不去猜主题。
    // 渲染项挂在下面，无片时 mpv 用同一底色（MpvClient::setStageBackground）填满输出面。
    property color stageColor: "#0b0c10"

    Rectangle {
        objectName: "videoStage"
        anchors.fill: parent
        color: host.stageColor
    }
}