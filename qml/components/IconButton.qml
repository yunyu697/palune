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
    // 不可用语义（T-120）：统一的禁用态——不接鼠标/键盘、图标压到 0.4、不出现悬停底与提示。
    property bool enabled: true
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

    // 按压只缩 0.985：够看出"按下去了"，又不会让图标在控制条里跳（dur-1 = 80ms，
    // 这个量级的速度读作"手感"而不是"动画"）。transformOrigin 默认居中，缩放不占布局。
    scale: hoverArea.pressed ? 0.985 : 1.0
    Behavior on scale {
        enabled: tokens.motionScale > 0
        NumberAnimation { duration: tokens.motionDur1; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
    }

    readonly property QtObject tokens: Tokens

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
        // 高亮底必须是正圆：控制条胶囊是圆的、图标也是圆的，中间夹一块圆角矩形
        // 读起来像"贴错了形状"（2.2.3 用户实测口径）。32 的按钮 → 半径 16。
        radius: width / 2
        color: btn.active
               ? tokens.accentSoft
               : ((btn.enabled && (hoverArea.containsMouse || focusRing.shown)) ? tokens.stateHover : "transparent")
        // 悬停/点亮的底色走 dur-2：120ms 是"跟上手"与"看得出过渡"的分界，
        // 再慢就会读成按钮反应迟钝。透明 ↔ 有色的插值是 rgba 逐通道，不会闪黑。
        Behavior on color {
            enabled: tokens.motionScale > 0
            ColorAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
        }
    }

    // 键盘焦点环（4.9.0 T-80）：独立一层、只在键盘操作时出现。
    // 以前这圈是 plate 自己的 border，鼠标点一下（onClicked 里 forceActiveFocus）
    // 就永久留下一个 2px 强调色圆环——「按键高亮做得很粗糙」的直接来源。
    FocusRing {
        id: focusRing
        ringRadius: Math.round(width / 2)
    }

    // 图标源是统一的 #e8eaee 单色 SVG（resources/icons）。着色交给 TintedIcon：
// 深色主题取到同一个 #e8eaee，观感与直接显示一致；浅色主题按 tokens.text 变深。
    TintedIcon {
        anchors.centerIn: parent
        size: btn.iconSize
        source: btn.icon
        color: tokens.text
        iconOpacity: !btn.enabled ? 0.4 : (btn.active ? 1.0 : (hoverArea.containsMouse ? 1.0 : 0.78))
        Behavior on iconOpacity {
            NumberAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
        }
    }

    // 热区：默认铺满控件；buttonSize 小于 32 时向外扩到 32（视觉不变，热区达标）。
    MouseArea {
        id: hoverArea
        anchors.fill: parent
        anchors.margins: -Math.max(0, (tokens.ctrlH - btn.buttonSize) / 2)
        enabled: btn.enabled
        hoverEnabled: true
        cursorShape: btn.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: {
            btn.forceActiveFocus()
            btn.clicked()
        }
    }

    ToolTip.visible: btn.enabled && hoverArea.containsMouse && btn.label !== "" && btn.showToolTip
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
        if (!btn.enabled)
            return

        if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                || event.key === Qt.Key_Space) {
            btn.clicked()
            event.accepted = true
        }
    }
}
