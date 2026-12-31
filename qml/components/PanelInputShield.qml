import QtQuick

// 面板/浮层的整面输入拦截层（4.9.0 / T-118）。
//
// 为什么单独收成组件：控制条、媒体库、播放队列都压在视频层上方，每一处都手写一个
// `MouseArea { anchors.fill: parent }` 时，默认只收左键、也不收滚轮——于是中键/右键/
// 双击/滚轮总会从空白处漏到下层视频区（暂停、右键菜单、调音量各来一次）。
// 这里把口径固定成一份：全部按键 + 按下/单击/双击/松开 + 滚轮都在这一层被吞掉，
// 不启 hoverEnabled（否则会抢子控件的悬停），也不画任何东西。
MouseArea {
    objectName: "panelInputShield"
    anchors.fill: parent
    acceptedButtons: Qt.AllButtons
    onPressed: function (mouse) { mouse.accepted = true }
    onReleased: function (mouse) { mouse.accepted = true }
    onClicked: function (mouse) { mouse.accepted = true }
    onDoubleClicked: function (mouse) { mouse.accepted = true }
    onWheel: function (wheel) { wheel.accepted = true }
}
