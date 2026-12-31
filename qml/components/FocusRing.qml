import QtQuick
import "../tokens"

// 键盘焦点环（4.9.0 / T-80）：全仓唯一的焦点高亮口径。
//
// 起因：每个组件各自拿 `activeFocus` 改自己的 `border.width`，而 MouseArea 的
// `onClicked` 里又 `forceActiveFocus()`——鼠标点一下就把 2px 强调色环永久留在按钮上，
// 用户原话「按键高亮做得很粗糙」。
//
// 三条口径：
// 1) 只在「最近一次输入是键盘」时出现（`uiState.focusRingArmed`，由窗口事件过滤器写：
//    指针按下 → false，按键 → true）。鼠标点过不留环，键盘走到才亮。
// 2) 环是独立一层、淡入淡出（dur-2），不参与布局、不改控件自己的描边——
//    所以控件静息态永远只有它本身那一层线，不会出现「1px 线被 2px 环盖住、颜色打架」。
// 3) 只在自己父项内绘制（`anchors.fill`），不越界、不被外层 clip 切掉。
Item {
    id: ring

    // 焦点真身。默认取父项；控件把焦点放在内部 Item 上时显式传（如 SettingSelect / SettingSwitch）。
    property Item target: parent
    // 环半径：由调用方按控件形状给（正方形 → 全圆端头、方角形态 → 控件自身圆角）。
    // 默认方形小圆角，不设「-1 表示自动」这类哨兵值——圆角属性只许取 tokens（D1）。
    property int ringRadius: tokens.radiusS
    // 环向内收缩量：控件边缘本身有描边时用它把环压进来一点，避免两圈线贴在一起。
    property int ringInset: 0

    readonly property bool keyboardFocus: ring.target ? ring.target.activeFocus : false
    readonly property bool armed: typeof uiState === "undefined" ? false : uiState.focusRingArmed
    readonly property bool shown: ring.keyboardFocus && ring.armed

    anchors.fill: parent
    visible: opacity > 0
    opacity: shown ? 1 : 0
    Behavior on opacity {
        enabled: tokens.motionScale > 0
        NumberAnimation {
            duration: tokens.motionDur2
            easing.type: tokens.easingStandard
            easing.bezierCurve: tokens.easingStandardCurve
        }
    }

    readonly property QtObject tokens: Tokens

    Rectangle {
        anchors.fill: parent
        anchors.margins: ring.ringInset
        radius: ring.ringRadius
        color: "transparent"
        border.width: tokens.strokeFocus
        border.color: tokens.accent
    }
}
