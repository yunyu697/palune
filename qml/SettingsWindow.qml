import QtQuick
import "components"
import "tokens"

// 设置窗根项：作为独立顶层窗口的内容，铺满自身窗口。
// 不再绘制压暗层（那是主窗内弹层的形态），保留主题圆角与外框由 SettingsPanel 的卡片承担。
Item {
    id: root
    focus: true

    readonly property QtObject tokens: Tokens

    // 窗口轮廓只由系统圆角决定，系统那圈 1px 边线已在 C++ 里关掉（DWMWA_COLOR_NONE）。
    // 换主题时不需要再向 C++ 报边框色，面板自身跟随 Tokens 换色即可。
    property int panelRadius: typeof settingsPanelRadius !== "undefined" ? settingsPanelRadius : tokens.radiusL
    // 自动化/截图：转发到内容面板的页码（0 通用 … 5 关于）。
    property alias page: panel.page
    // 截图取证用的滚动位置也必须转发：SettingsWindow::scrollContentTo 是往根项写
    // contentScrollY 的，根项没有这个属性时 setProperty 静默失败——2026-12-17 实测
    // 「滚到底再截一张」根本没滚动，图却是"正常"的，属于假绿。
    property alias contentScrollY: panel.contentScrollY
    // 命令面板要的对外口子（C++ 侧 SettingsWindow 用 JSON 转发，避免 JS 数组↔QVariantList 的类型坑）。
    // 返回字符串而不是数组：QMetaObject::invokeMethod 用 Q_RETURN_ARG(QVariant) 接 JS 数组时
    // 拿到的是 QJSValue，转换不可靠；JSON 是两边都稳的边界形状。
    function settingEntriesJson() {
        return JSON.stringify(panel.paletteEntries)
    }
    function activateSetting(key) {
        return panel.activateEntry(key)
    }

    SettingsPanel {
        id: panel
        anchors.fill: parent
        windowMode: true
        panelRadius: root.panelRadius
        onCloseRequested: settingsWindow.requestClose()
    }

    // 拖动热区：只覆盖标题行（右侧让出关闭按钮），命中后交给系统移动循环。
    // 根因：设置窗是 FramelessWindowHint + 无 WS_THICKFRAME 的顶层 Tool 窗，
    // 没有系统标题栏可拖；QML 卡片内容又铺满整窗，鼠标事件全被内容吃掉。
    // 设计决定：设置窗是固定尺寸对话框，双击标题不做最大化（会破坏跟随主窗的锚点规则）。
    Item {
        anchors { top: parent.top; left: parent.left; right: parent.right }
        height: Math.min(56, root.height / 4)
        MouseArea {
            anchors.fill: parent
            anchors.rightMargin: tokens.windowButtonsReserve
            acceptedButtons: Qt.LeftButton
            onPressed: settingsWindow.startMove()
        }
    }

    // 改键捕获：设置页点「改键」后，下一次按键写入 [keys] 并即时重建绑定。
    Keys.onPressed: function (event) {
        if (panel.captureActionId === "") {
            if (event.key === Qt.Key_Escape) {
                // Esc 分四级：先收起窄窗展开的搜索条 → 再清全局搜索 → 再清快捷键页筛选 → 最后才关窗。
                // 搜索框有焦点时 Esc 已由 TextField 吃掉，走不到这里。
                if (panel.collapseSearch()) {
                    event.accepted = true
                    return
                }
                if (panel.clearSearch()) {
                    event.accepted = true
                    return
                }
                if (panel.clearKeyFilter()) {
                    event.accepted = true
                    return
                }
                settingsWindow.requestClose()
                event.accepted = true
                return
            }
            // Ctrl+F（macOS 上是 Command+F，Qt 映射为 ControlModifier）落到全局搜索框；
            // 3.5 起窄窗与 C 胶囊弹窗也能收（顶栏展开成输入条），所以这条不再退回页内筛选——
            // 快捷键页的长表本来就能被全局搜索搜到。
            if (event.key === Qt.Key_F && (event.modifiers & Qt.ControlModifier)) {
                if (panel.focusSearch())
                    event.accepted = true
                return
            }
            return
        }
        if (event.key === Qt.Key_Escape) {
            panel.captureActionId = ""
            event.accepted = true
            return
        }
        var spec = prefs.specForKey(event.key, event.modifiers)
        if (spec !== "") {
            prefs.setKeyBinding(panel.captureActionId, spec)
            panel.captureActionId = ""
            event.accepted = true
        }
    }
}
