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
    // 与 Tokens.stageVideo / stageIdle 同一口径；组件自己不去猜主题，也不写死颜色
    // （裸色归设计令牌管，见 qml/tokens/Tokens.qml 与 D15 门禁）。
    // 默认取全透明：这一层只是「壳」，真正铺底色的是调用方（Main.qml 传 tokens.stageVideo
    // 或 tokens.stageIdle），以及无片时 mpv 自己按同一底色填输出面
    // （MpvClient::setStageBackground）。壳不抢先画一块颜色，才不会与主题抢跑一帧。
    property color stageColor: "transparent"

    Rectangle {
        objectName: "videoStage"
        anchors.fill: parent
        color: host.stageColor
    }
}