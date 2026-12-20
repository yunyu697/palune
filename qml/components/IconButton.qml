import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Window
import "../tokens"

// 图标按钮：只发 clicked，不碰播放器。
// - 图标一律是 resources/icons/*.svg：矢量源 + 按设备像素比取 sourceSize，
//   在 2x/1.5x 屏上也是按实际像素渲染，不会出现位图放大后的糊边；
// - 命中区固定 ctrlH（32，DPP §7.4 SP5 下限），图标与命中区都取偶数尺寸并居中，
//   避免奇数尺寸在 1.5x 屏上落到半像素、看起来"差半个像素没对齐"；
// - actionId 与 PillButton 同义：跨主题重建后按同一 ID 恢复焦点。
Item {
    id: btn

    property string label: ""          // 无障碍名 + 悬停提示（图标按钮没有文字，必须有它）
    property string icon: ""
    property string actionId: ""
    property bool active: false        // 常驻/已选中的状态（例如「已固定」）
    property bool danger: false
    // 悬停提示默认开；迷你窗这类 420×236 的小壳里 tooltip 会直接盖住画面，
    // 且那两枚图标是通用语义（上一集/下一集），没有歧义可解释。
    property bool showToolTip: true
    // 默认按控件高度走；紧凑场景可传更小的 24 档（热区仍是 32，靠 hitPad 外扩）。
    property int buttonSize: tokens.ctrlH
    // 图标尺寸走 Tokens 既有阶梯（iconS 10 / iconM 14 / iconL 20 / iconXL 24）：
    // 32 高按钮配 iconL 20，22 高的行内小动作配 iconM 14。
    property int iconSize: tokens.iconL
    signal clicked()

    readonly property bool restorable: actionId !== ""
    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact

    Tokens { id: tokens }

    implicitWidth: buttonSize
    implicitHeight: buttonSize
    // 与 PillButton 同一口径：带动作 ID 的控件必须进 Tab 链。之前漏了这一行，
    // 结果键盘只能 Tab 到少数 PillButton，控制条的图标按钮（播放/静音/全屏…）
    // 只有鼠标点得到——自动化 `--m2-actions` 的「Tab 到控件再回车」用例就是被它卡住的。
    activeFocusOnTab: btn.restorable

    Rectangle {
        anchors.centerIn: parent
        width: Math.round(btn.width / 2) * 2
        height: width
        radius: tokens.radiusS
        color: btn.active
               ? tokens.accentSoft
               : (hoverArea.containsMouse ? tokens.stateHover : "transparent")
        border.width: btn.activeFocus ? tokens.strokeFocus : 0
        border.color: tokens.accent
    }

    Image {
        id: glyph
        anchors.centerIn: parent
        width: btn.iconSize
        height: btn.iconSize
        source: btn.icon
        // SVG 的渲染尺寸 = 逻辑尺寸 × 设备像素比；只给 width/height 会在 2x 屏上
        // 先按逻辑像素栅格化再放大，边缘发灰（实测 18px 图标的 1px 描边糊成 2px 灰带）。
        sourceSize.width: Math.round(btn.iconSize * Screen.devicePixelRatio)
        sourceSize.height: Math.round(btn.iconSize * Screen.devicePixelRatio)
        fillMode: Image.PreserveAspectFit
        smooth: true
        opacity: btn.active ? 1.0 : (hoverArea.containsMouse ? 1.0 : 0.78)
        Behavior on opacity {
            NumberAnimation { duration: tokens.durationFast; easing.type: tokens.easingStandard }
        }
    }

    // 热区：默认铺满控件；buttonSize 小于 32 时向外扩到 32（视觉不变，热区达标）。
    MouseArea {
        id: hoverArea
        anchors.fill: parent
        anchors.margins: -Math.max(0, (tokens.ctrlH - btn.buttonSize) / 2)
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: {
            btn.forceActiveFocus()
            btn.clicked()
        }
    }

    ToolTip.visible: hoverArea.containsMouse && btn.label !== "" && btn.showToolTip
    ToolTip.delay: 500
    ToolTip.text: btn.label

    Accessible.role: Accessible.Button
    Accessible.name: btn.label

    onActiveFocusChanged: {
        if (btn.activeFocus && btn.restorable && typeof uiState !== "undefined")
            uiState.focusActionId = btn.actionId
    }

    Component.onCompleted: {
        if (btn.restorable && btn.visible && typeof uiState !== "undefined"
                && uiState.focusActionId === btn.actionId)
            Qt.callLater(function () { btn.forceActiveFocus() })
    }

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                || event.key === Qt.Key_Space) {
            btn.clicked()
            event.accepted = true
        }
    }
}