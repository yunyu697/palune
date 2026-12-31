import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "shell"
import "tokens"
import "components"
import "components/NameText.js" as NameText
import "components/Dock.js" as Dock
import "components/LayoutMetrics.js" as Metrics
import "components/QueueDock.js" as QueueDock
import "components/ShowModel.js" as ShowModel
import "components/WheelAction.js" as WheelAction

// shell：视频承载 + 布局槽位 + 覆盖层。
// 布局由 C++ LayoutHost 挂到 layoutSlot；VideoHost 永远在布局树外。
Item {
    id: root
    objectName: "shellRoot"
    focus: true

    // 探针用：焦点是否落在媒体库面板里。面板收起后 Loader 只是不可见（active 仍为真），
    // 所以「面板关了」不等于「键盘回来了」——只查 overlayName 会漏掉焦点卡在面板里的情况。
    // 注意取的是窗口的 activeFocusItem（`win` 是 C++ 的 WindowController，没有这个属性）。
    readonly property bool focusInLibrary: {
        const w = Window.window
        let item = w ? w.activeFocusItem : null
        while (item) {
            if (item === libraryLoader.item)
                return true
            item = item.parent
        }
        return false
    }

    // 唯一的面板状态位（T-120）："" / "library" / "settings" / "queue"。
    // 队列不再单独养一个 queueDockOpen：它是同一枚举里的一个值，queueDockOpen 降为
    // 派生只读属性（C++ 探针仍按这个名字读）。uiState.overlayName 在 onOverlayPanelChanged
    // 里同步，布局照旧读 uiState，但两边不可能再各写各的。
    property string overlayPanel: ""
    readonly property string panelName: ShowModel.normalizePanel(root.overlayPanel)
    onOverlayPanelChanged: {
        const p = ShowModel.normalizePanel(root.overlayPanel)
        if (typeof uiState !== "undefined" && uiState.overlayName !== p)
            uiState.overlayName = p
    }
    readonly property bool queueDockOpen: root.panelName === "queue"
    property string toastText: ""
    // 截图基线用静态背景；正常运行时为空，画面由 VideoHost 下方的原生窗口提供。
    property url backdrop: ""
    property bool errorDismissed: false

    readonly property string errorMessage: typeof player !== "undefined" ? player.errorMessage : ""
    readonly property string themeId: typeof themeRegistry !== "undefined" ? themeRegistry.currentTheme : "A"
    readonly property bool hasFile: typeof player !== "undefined" && player.filePath !== ""
    // 正在打开的文件名（只取末段）：首帧慢时遮罩上要报出到底在等哪一个文件。
    readonly property string currentFileName: {
        const path = typeof player !== "undefined" ? player.filePath : ""
        if (!path)
            return ""
        const parts = path.split(/[\\/]/)
        return parts[parts.length - 1]
    }
    // 播放大缓冲/网络卡顿：mpv 的 paused-for-cache 事件，供「正在缓冲」提示用。
    readonly property bool cacheBuffering: typeof player !== "undefined" && player.cacheBuffering
    readonly property int bufferingPercent: typeof player !== "undefined" ? player.bufferingPercent : 0
    readonly property bool compactUi: typeof compactMode !== "undefined" && compactMode.compact
    // 每个主题顶部可拖拽区的高度（A 浮动标题条 84 + 外边距，C 标题胶囊 40）。
    readonly property int dragStripHeight: root.themeId === "C" ? tokens.compactCapsuleH : tokens.dragStripA
    // 控制条所在整条区域的高度（含隐藏状态），用于悬停热区。
    readonly property int controlZoneHeight: root.themeId === "A" ? (root.compactUi ? tokens.compactBarH : tokens.transportHeight)
                                                                    : (root.compactUi ? tokens.compactCapsuleH : tokens.capsuleHeight)
    readonly property int controlZoneMargin: root.themeId === "A" ? tokens.spaceM
                                             : (root.compactUi ? tokens.spaceL : tokens.space3XL)
    // 4.2.0：底部「界面带」的实际高度——控制条本体 + 它的外边距。
    // 隐藏计时器到点时会用这个值做一次几何复核（见 chromeHideTimer），不再只信 hover 判定：
    // 底热区、顶热区、底条本体、条内按钮四方抢独占 hover，任何一方在某个子控件上失效，
    // 都会演出「隐藏 → 光标落回热区 → 再亮」的闪。几何判断不参与这场抢夺。
    // 4.9.0-beta21（T-110）：B 的「技术信息条」随 B 一起移除，这条不再有主题分支。
    readonly property int chromeBottomBand: root.controlZoneHeight + root.controlZoneMargin + tokens.spaceS
    // 顶部热区高度：A / C 的标题条与三键不在同一个位置，取各自的真实几何，不写一个通用值。
    // A 的浮动标题条自带外边距（8 + 84）；C 的三键在 16 边距里、圆钮 32（= spaceXL + ctrlH + spaceXL 的一半余量）。
    readonly property int chromeTopZoneHeight: root.themeId === "A" ? (tokens.topBarHeight + tokens.spaceM)
                                                                    : (tokens.spaceXL + tokens.ctrlH + tokens.spaceM)

    // ---------- 右侧队列列（设置项 ui.panelDock：auto / float / squeeze） ----------
    // 4.3.0 起**两档都让位**：队列一打开，顶栏与控制条右侧一律收窄，队列落在自己的列里。
    // 以前「悬浮」= 面板压在控制条上，同一块画面上并排两块不透明底，接缝处就是两种底色。
    // 档位只决定材料：float = 浮起卡片（四周 spaceM、圆角 L、描边）；squeeze = 贴窗通高列。
    // 「哪个面板能成列」只由 Dock.js 判一次：队列能，媒体库是 9/10 覆盖面板不让位。
    readonly property string queueMode: Dock.queueMode(typeof prefs !== "undefined" ? prefs.panelDock : "auto",
                                                       root.themeId)
    readonly property int dockColumnWidth: Dock.panelColumn(tokens, root.panelName, width, root.compactUi)
    readonly property bool dockColumnOpen: Dock.squeezePanel(root.themeId,
                                                             root.queueMode,
                                                             root.panelName,
                                                             root.queueDockOpen) !== ""
    readonly property bool dockSqueezing: root.dockColumnOpen
    // 视频让位宽度：两档都让位。卡片还要把自己的右侧外边距（spaceM）算进去，
    // 否则卡片右缘会伸到窗口外 8px、左边压住画面 8px（那 8px 正是「边距透底」的来源）。
    // chrome（顶栏/控制条/三键/C 胶囊）的让位：LayoutA/B/C 各自调 Dock.chromeReserve，
// 它算的就是「面板左缘到窗口右缘」，与本值同口径（4.3.4 起两处同值）。
    // 以前它比本值多一道 spaceM，那道缝落在画面里，深色下就是顶栏与控制条之间
    // 那条 8px 竖槽（用户批注：凹口）。
    // 4.4.0（T-38）：让位带宽不再在本文件里拼公式，统一读 components/LayoutMetrics.js，
    // 与三套布局的 `dockReserve` 同一个函数——两处同值不是靠"记得改成一样"，而是同一个调用。
    // 队列没开的那一档必须返回 0：`overlayPanel` 是覆盖面板的状态位，与队列开关不是一回事
    // （见上面 `queueDockOpen` 的注释），所以门还是由 `dockSqueezing` 把。
    readonly property int dockInsetRight: root.dockSqueezing
                                          ? Metrics.videoInsetRight(tokens, width, root.compactUi,
                                                                    root.panelName, root.queueMode)
                                          : 0
    // 让位带的不透明底：原生视频窗在覆盖窗**下方**，覆盖窗没被不透明元素盖住的像素会直接
    // 露出桌面。卡片四周的外边距、列左边的缝都属于这种像素，于是「面板边距变透明」。
    // 这里给整条让位带铺一层舞台底色（有片=黑边色，无片=空态色），边距区域不再是洞。
    function syncDockInsets() {
        if (typeof win === "undefined" || typeof win.setVideoInsets !== "function")
            return
        win.setVideoInsets(0, 0, root.dockInsetRight, 0)
    }
    onDockInsetRightChanged: syncDockInsets()
    Component.onCompleted: syncDockInsets()

    Tokens { id: tokens }

    // 窗口轮廓只由系统圆角决定，系统那圈 1px 边线已在 C++ 里关掉（DWMWA_COLOR_NONE），
    // QML 既不自绘窗口描边，也不再向 C++ 报边框色。

    // 面板首次打开计时：openPanel → Loader.onLoaded，回写 C++ 供 --panel-timing 取证。
    property string panelTimingName: ""
    property double panelTimingStart: 0

    // 截图/走查专用：打开设置并停在第 page 页，再把内容区滚到 scrollY。
    // 页切换会把 contentScrollY 复位到 0，所以滚动必须排在换页之后的下一帧。
    function openSettingsAt(page, scrollY) {
        root.openPanel("settings")
        const go = function () {
            const settings = settingsLoader.item as SettingsPanel
            if (!settings)
                return
            settings.page = page
            Qt.callLater(function () {
                const again = settingsLoader.item as SettingsPanel
                if (again)
                    again.contentScrollY = scrollY
            })
        }
        if (settingsLoader.item)
            go()
        else
            Qt.callLater(go)
    }

    // ---------- 播放队列：开关 + 抽屉（4.9.0 T-105）----------
    // 两个状态位，别混：
    //   开关位 = prefs.queuePinned（控制栏那个队列按钮点亮的就是它，持久化）
    //     「显示」= 面板可以自己出现：鼠标贴右缘弹出、指针离开就收
    //     「隐藏」= 不自动显示，面板只能由按钮/菜单显式打开
    //   显示位 = queueDockOpen（此刻在不在屏幕上；开关开着时它随指针进出收放）
    // 判定全在 components/QueueDock.js：组合有 16 面，写 here 的 binding 里只能靠开窗口试。
    readonly property bool queuePinned: typeof prefs !== "undefined" && prefs.queuePinned
    // 探针输入钉住（T-105）：hover 是真实指针事件，探针伪造不了。这里钉的只是「输入」，
    // 决策与计时器照常真跑——与 PALUNE_SHOT_PIN 同一路数，不是把结果写死。
    // queuePointerPinned 置真后只认钉住值、完全不看真实指针：无头机上指针位置不可控，
    // 它随时可能正压在面板或右缘上，不接管的话读数取决于「那台机器当时鼠标在哪」。
    property bool queuePointerPinned: false
    property bool queuePanelHoverPin: false
    property bool queueEdgeHoverPin: false
    readonly property bool queuePanelHovered: root.queuePointerPinned
                                             ? root.queuePanelHoverPin
                                             : (root.queuePanelHoverPin
                                                || (typeof uiState !== "undefined" && uiState.queuePanelHovered))
    readonly property bool queueEdgeHovered: root.queuePointerPinned
                                            ? root.queueEdgeHoverPin
                                            : (root.queueEdgeHoverPin
                                               || (typeof queueEdgeZone !== "undefined" && queueEdgeZone.hovered))
    // 最近一次唤出的时刻：保护窗读它（指针还在往面板里走的那几百毫秒不能收）。
    property double queueRevealedAt: 0
    // 显式打开后的停留窗截止时刻（ms）：见 QueueDock.shouldShow 的注释。
    // 指针一进面板就清零——「进过再离开」立刻回到跟指针走。
    property double queueStickyUntil: 0
    onQueuePanelHoveredChanged: {
        if (root.queuePanelHovered)
            root.queueStickyUntil = 0
    }
    // 键盘焦点是否在面板里：正在用键盘翻条目时不该因为「指针不在」被收掉。
    readonly property bool queueFocusIn: {
        const w = Window.window
        let item = w ? w.activeFocusItem : null
        while (item) {
            if (item === queueLoader.item)
                return true
            item = item.parent
        }
        return false
    }

    function queueScene(nowMs) {
        return {
            pinned: root.queuePinned,
            panelHovered: root.queuePanelHovered,
            edgeHovered: root.queueEdgeHovered,
            focusInPanel: root.queueFocusIn,
            revealedAt: root.queueRevealedAt,
            stickyUntil: root.queueStickyUntil,
            nowMs: nowMs
        }
    }

    // 队列的瞬时输入态清零：停留窗、保护窗、面板悬停。
    // 面板不可见时 HoverHandler 收不到 hoveredChanged，不主动清零的话下一次唤出会被
    // 上一轮残留的「指针在面板上」当成还在看。
    function clearQueueHeldState() {
        root.queueStickyUntil = 0
        root.queueRevealedAt = 0
        if (typeof uiState !== "undefined")
            uiState.queuePanelHovered = false
    }

    // 只把面板打开，不设停留窗——右缘唤出走这里（指针就在旁边，窗口反而多余）。
    function openQueueDrawer() {
        if (root.panelName !== "queue") {
            if (root.panelTimingName === "") {
                root.panelTimingName = "queue"
                root.panelTimingStart = Date.now()
            }
            // 从覆盖面板切到队列：覆盖面板的 Loader 随 want=false 退出，焦点收回壳层。
            const hadOverlay = ShowModel.isOverlayPanel(root.panelName)
            root.clearQueueHeldState()
            root.overlayPanel = "queue"
            if (hadOverlay)
                root.forceActiveFocus()
        }
        root.queueRevealedAt = Date.now()
    }

    // 显式打开（按钮、菜单、快捷键、截图）：面板出现并给一个停留窗。
    // 点按钮那一刻指针在底部的按钮上，不在面板也不在右缘；没有停留窗的话面板会被
    // 自己的收起规则在 700ms 后收掉，读起来就是「点了按钮，面板闪一下就没了」。
    function showQueuePanel() {
        root.openQueueDrawer()
        root.queueStickyUntil = Date.now() + tokens.queueOpenStickyMs
    }

    function closeQueueDrawer() {
        if (root.panelName === "queue")
            root.overlayPanel = ""
        root.clearQueueHeldState()
    }

    // 探针/内部直调用的纯粹开关翻转（--queue-dock-probe 按这个路径走）。
    // 用户入口（openPanel("queue")）走 ShowModel.queueButtonIntent，两者区别见那里。
    function toggleQueuePanel() {
        const next = QueueDock.toggled(root.queuePinned)
        if (typeof prefs !== "undefined")
            prefs.queuePinned = next
        if (next)
            root.showQueuePanel()
        else
            root.closeQueueDrawer()
    }

    // 抓图/自动化用（T-105）：无条件打开、不看开关位，并把停留窗设得很长——
    // 自动化里没有真实指针，面板会按「谁都不在它旁边」被收起，抓出来就是空的。
    // 走动作入口（openPanel("queue")）也不行：那个入口现在是开关语义，点一下是切换，
    // 拍出来的东西取决于上一位用户留下的开关状态。
    function showQueueForShot() {
        // 开关位也置上：图钉和三个布局的队列按钮点亮的是同一个开关位，
        // 不置的话照片里按钮是暗的、面板却开着，看图的人会以为两者脱钩了。
        if (typeof prefs !== "undefined")
            prefs.queuePinned = true
        root.openQueueDrawer()
        root.queueStickyUntil = Date.now() + 86400000
    }

    // Esc / 面板里的关闭键：收起并把开关关掉。只收不关开关的话，「按了 Esc 面板没了，
    // 鼠标蹭一下右缘它又出来」——用户读作「这东西关不掉」。
    function dismissQueuePanel() {
        if (typeof prefs !== "undefined")
            prefs.queuePinned = false
        root.closeQueueDrawer()
    }

    // 探针用（T-105）：只改开关位、不动面板，跑完把用户原来的开关状态放回去。
    // 单独一个函数而不是让探针直接写 prefs：探针不该知道偏好的属性名。
    function setQueuePinned(pinned) {
        if (typeof prefs !== "undefined")
            prefs.queuePinned = pinned
    }

    // 探针用（T-105）：接管三处指针输入。true = 只认钉住值（见上面 queuePointerPinned）。
    function setQueuePointerPinned(on) {
        root.queuePointerPinned = on
        if (!on) {
            root.queuePanelHoverPin = false
            root.queueEdgeHoverPin = false
        }
    }

    // 右缘唤出：开关开着、面板没开、指针进了右缘热区 → 弹出来。
    // 为什么挂在这里而不是塞进 HoverHandler：HoverHandler 只负责「指针在不在」这一个事实，
    // 唤出动作必须挂在 queueEdgeHovered 这个输入上——否则真实指针能唤出、钉住输入唤不出，
    // 两套行为（探针与单测量的就不是界面了）。
    onQueueEdgeHoveredChanged: {
        if (root.queueEdgeHovered)
            root.revealQueueFromEdge()
    }

    function revealQueueFromEdge() {
        if (!root.queuePinned || root.queueDockOpen)
            return
        root.openQueueDrawer()
    }

    function openPanel(name) {
        // 队列侧栏：用户入口按「当前看起来是什么」决定动作（T-120）：
        //   面板在屏幕上 → 收起并关掉自动显示；面板不在（开关开着也算）→ 显示并开自动显示。
        // 旧实现在开关开着、面板被自动收起时点一下只会把开关翻关，面板一动不动（要再点一次），
        // 用户读成「点了没反应」。开关位本身的持久语义仍由 prefs.queuePinned 承担。
        const want = ShowModel.normalizePanel(name)
        if (want === "queue") {
            const intent = ShowModel.queueButtonIntent(root.panelName, root.queuePinned)
            if (typeof prefs !== "undefined")
                prefs.queuePinned = intent.pinned
            if (intent.open)
                root.showQueuePanel()
            else
                root.closeQueueDrawer()
            return
        }
        if (want !== "" && root.panelTimingName === "") {
            root.panelTimingName = want
            root.panelTimingStart = Date.now()
        }
        // 覆盖面板与队列侧栏互斥：切走时把队列的停留窗/悬停残留一并清掉。
        if (root.panelName === "queue")
            root.clearQueueHeldState()
        root.overlayPanel = want
    }

    function closePanel() {
        if (root.panelName === "queue")
            root.clearQueueHeldState()
        root.overlayPanel = ""
        // 面板收起后把键盘焦点收回壳层。Loader 只是不可见（active 仍为真），
        // 焦点若留在面板里，快捷键全打在看不见的控件上——--library-gate-probe 抓到的就是这个。
        root.forceActiveFocus()
    }

    // 队列在三个皮肤里都是**壳层浮窗**（UI-02 收口）：B 不再把队列塞进检查器页签，
    // 也不再下发 setVideoInsets、不写 queueDockReserve，画面保持整幅
    // （1.0.1 试过"停靠挤压"，但面板不是全高，让位后画面右缘多出一条空带；
    // B 的检查器在浮窗开着时直接让位，不做叠层）。
    function showToast(text) {
        root.toastText = text
        toastTimer.restart()
    }

    Image {
        anchors.fill: parent
        visible: root.backdrop.toString() !== ""
        source: root.backdrop
        fillMode: Image.PreserveAspectCrop
        asynchronous: false
    }

    // 画面自己画（T-74）：窗口里不再有「视频窗」这一层，
    // 舞台底色与画面都在这一项里，界面各层叠在它上面。
    VideoHost {
        anchors.fill: parent
        anchors.rightMargin: root.dockInsetRight
        stageColor: root.hasFile ? tokens.stageVideo : tokens.stageIdle
    }

    // 队列让位带的不透明底（4.3.0）。原生视频窗只覆盖画面那部分，覆盖窗其余像素是透明的；
    // 卡片的外边距、列与画面之间的缝都落在这种像素上，实机就是「边距区域露出桌面」。
    // 只铺让位带这一条（不铺整窗：整窗铺一层会盖住下面的原生视频窗）。
    Rectangle {
        objectName: "dockBand"
        visible: root.dockInsetRight > 0
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: root.dockInsetRight
        color: root.hasFile ? tokens.stageVideo : tokens.stageIdle
    }

    // 视频区鼠标定义（docs/MOUSE-INTERACTION.md，2.10.0 起全部可配，见设置·鼠标）：
    // 单击 / 双击 / 滚轮 / 侧键 / 右键菜单五项各自读偏好，出厂值保持老行为。
    // 本层位于 layoutSlot **之下**：布局/控制条上的点击优先，不会穿透到视频。
    //
    // 单击必须延后：Qt 派发顺序是 clicked(#1) → doubleClicked(#2)，先执行单击再判双击，
    // 就成了「双击全屏顺带暂停一次」。所以单击先进闸门，等满系统双击间隔没有第二击才生效。
    property string pendingClickAction: ""
    property int clickGateMs: typeof prefs !== "undefined" ? prefs.doubleClickIntervalMs : 400

    function fireMouseAction(action) {
        if (!action || action === "none" || !root.hasFile)
            return
        win.action(action)
    }

    Timer {
        id: clickGate
        interval: root.clickGateMs
        repeat: false
        onTriggered: {
            const action = root.pendingClickAction
            root.pendingClickAction = ""
            root.fireMouseAction(action)
        }
    }

    MouseArea {
        anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.BackButton | Qt.ForwardButton
        enabled: !ShowModel.isOverlayPanel(root.panelName)
        onPressed: function (mouse) {
            if (mouse.button === Qt.BackButton || mouse.button === Qt.ForwardButton) {
                const side = typeof prefs !== "undefined" ? prefs.sideButtonAction : "prevEpisode"
                if (mouse.button === Qt.BackButton)
                    root.fireMouseAction(side)
                else
                    root.fireMouseAction(side === "prevEpisode" ? "nextEpisode" : "prevEpisode")
            }
        }
        onClicked: function (mouse) {
            if (mouse.button === Qt.RightButton) {
                const wantsMenu = typeof prefs === "undefined" || prefs.contextMenuOnRightClick
                if (wantsMenu && root.hasFile)
                    root.openContextMenu(mouse.x, mouse.y)
            } else if (mouse.button === Qt.LeftButton) {
                const clickAction = typeof prefs !== "undefined" ? prefs.clickAction : "playPause"
                if (clickAction === "none" || !root.hasFile)
                    return
                root.pendingClickAction = clickAction
                clickGate.restart()
            }
        }
        onDoubleClicked: function (mouse) {
            // 第二击一到就把挂起的单击撤掉——双击不该顺带产生一次单击的后果。
            clickGate.stop()
            root.pendingClickAction = ""
            if (mouse.button !== Qt.LeftButton)
                return
            // 面板打开时画面上的双击不做任何事：这一下本来是想点面板/关面板，
            // 顺手退出全屏是最容易被骂的那种「连锁反应」。
            if (root.panelName !== "")
                return
            const doubleAction = typeof prefs !== "undefined" ? prefs.doubleClickAction : "fullscreen"
            root.fireMouseAction(doubleAction === "fullscreen" ? "toggleFullscreen" : doubleAction)
        }
        onWheel: function (wheel) {
            // 语义在 WheelAction.js 里只有一份：媒体库打开时左缘露出的 1/10 也调它。
            WheelAction.apply(wheel, win, typeof prefs !== "undefined" ? prefs : null)
        }
    }

    // 右键菜单（T-82）：一张自绘表，内容在每次打开时按当前状态现算。
    //
    // 旧实现是 Controls 的 Menu：三皮肤下只有底板颜色跟着 palette 变，行高、内距、
    // 悬停、勾选位、分隔线、子菜单箭头全是 Basic 默认——所以用户的判断是「完全没做」。
    // 另有第二个问题：35 项全展开约 1100px，900 高的窗口里下半截（截图 / 设置 / 退出）
    // 落在窗外，而 Menu 自己不滚动。
    // 现在内容与外观分开：entries 只描述「有哪些行、点了做什么」，画法在
    // qml/components/ContextMenu.qml 里只有一份。
    readonly property string iconBase: "qrc:/resources/icons/"

    ContextMenu {
        id: contextMenu
        tokens: tokens
        iconBase: root.iconBase
        onActivated: function (entry) {
            if (entry && entry.run)
                entry.run()
        }
        onSubRequested: function (entry, at) {
            subMenu.entries = entry && entry.entries ? entry.entries : []
            subMenu.openAt(at.x, at.y)
        }
    }

    // 二级菜单单独一个实例：组件不实例化自己，嵌套只有一层且由调用方负责。
    ContextMenu {
        id: subMenu
        tokens: tokens
        iconBase: root.iconBase
        onActivated: function (entry) {
            if (entry && entry.run)
                entry.run()
        }
    }

    // 「打开最近」的二级内容：最近记录是数据，条目数随历史变，不能写死在表里。
    function recentEntries() {
        const list = []
        const files = win.recentFiles
        if (files.length === 0)
            list.push({ label: qsTr("（暂无最近记录）"), enabled: false })
        for (let i = 0; i < files.length; ++i) {
            const file = files[i]
            list.push({
                label: file.name,
                run: function () { win.openRecentFile(file.path) }
            })
        }
        return list
    }

    // 循环档位：三档直接列出来，比「点一下切一档」更快认出当前在哪档。
    function loopEntries() {
        const mode = typeof prefs !== "undefined" ? prefs.loopMode : "off"
        return [
            { label: qsTr("关"), checkable: true, checked: mode === "off",
              run: function () { win.action("toggleLoop", "off") } },
            { label: qsTr("单个文件"), checkable: true, checked: mode === "one",
              run: function () { win.action("toggleLoop", "one") } },
            { label: qsTr("整个队列"), checkable: true, checked: mode === "all",
              run: function () { win.action("toggleLoop", "all") } }
        ]
    }

    function contextEntries() {
        const list = []
        list.push({ label: qsTr("播放 / 暂停"), run: function () { win.action("playPause") } })
        // 续播之后的「反悔」出口：从上次位置接着放时，用户第一个想找的就是「从头开始」。
        list.push({ label: qsTr("从头播放"), visible: root.hasFile,
                    run: function () { win.action("seekToStart") } })
        list.push({ label: qsTr("全屏 / 还原"), run: function () { win.action("toggleFullscreen") } })
        // 4.5.0（T-33）：前六项按频次重排，要覆盖日常动线——播放/从头/全屏之后
        // 紧接着就是「换音轨、开关字幕、换片」。原来这两项排在第八位之后，
        // 「窗口置顶」「迷你模式」这种一天点一次的反而占了前六。
        list.push({ label: qsTr("音轨…"), run: function () { win.action("showAudioMenu") } })
        list.push({ label: qsTr("字幕…"), run: function () { win.action("showSubtitleMenu") } })
        list.push({ label: qsTr("打开文件…"), run: function () { win.action("openFile") } })
        list.push({ kind: "sep" })
        list.push({ label: qsTr("窗口置顶"), checkable: true, checked: win.alwaysOnTop,
                    run: function () { win.action("toggleAlwaysOnTop") } })
        list.push({ label: qsTr("迷你模式"), checkable: true, checked: win.miniMode,
                    run: function () { win.action("toggleMiniMode") } })
        list.push({ label: qsTr("打开文件夹…"), run: function () { win.action("openFolder") } })
        list.push({ label: qsTr("打开路径或地址…"), run: function () { win.action("openUrl") } })
        list.push({ label: qsTr("粘贴路径并打开"), run: function () { win.action("pastePath") } })
        // 「打开最近」留在播放器这一层：它曾经只挂在媒体库的页签里，
        // 关掉媒体库后本地用户就失去了唯一的「上次看到哪儿」。
        list.push({ kind: "sub", label: qsTr("打开最近"),
                    enabled: win.recentFiles.length > 0, entries: root.recentEntries() })
        list.push({ kind: "sep" })
        // 第二组：「换个片源」与内容层（低频）。窗口置顶 / 迷你模式一天点一次，已降到上一组。
        list.push({ label: qsTr("音色…"), run: function () { win.action("showToneMenu") } })
        list.push({ label: qsTr("章节…"), run: function () { win.action("showChapterMenu") } })
        // 书签紧跟在章节之后：都属于「按时间点定位」，放在一起比藏进设置页好找。
        list.push({ label: qsTr("加书签"), run: function () { win.action("addBookmark") } })
        list.push({ label: qsTr("书签…"), run: function () { win.action("showBookmarks") } })
        list.push({ kind: "sep" })
        list.push({ label: qsTr("添加到队列…"), run: function () { win.action("addToQueue") } })
        list.push({ label: qsTr("播放队列…"), run: function () { win.action("openQueue") } })
        // 4.5.0（T-33）：媒体库与播放队列都是「右侧面板入口」，放在一起。
        list.push({ label: qsTr("媒体库…"), visible: win.libraryEnabled,
                    run: function () { win.action("openLibrary") } })
        list.push({ kind: "sep" })
        // 专业播放器的两个高频动作：逐帧与 A-B 循环。快捷键之外必须能从菜单点到，
        // 否则用户只会「怀疑这播放器没有逐帧」。
        list.push({ label: qsTr("上一帧"), run: function () { win.action("frameStepBack") } })
        list.push({ label: qsTr("下一帧"), run: function () { win.action("frameStepForward") } })
        const looping = player.abLoopB >= 0
        list.push({ label: looping ? qsTr("取消 A-B 循环") : qsTr("A-B 循环"),
                    run: function () { win.action(looping ? "abLoopClear" : "abLoopCycle") } })
        list.push({ kind: "sub", label: qsTr("循环播放"), entries: root.loopEntries() })
        // 跳片头/片尾：只在设了秒数时才有意义，但菜单项常驻（隐藏入口比多点一下更糟），
        // 没设秒数时动作会给出「去设置里填」的提示。
        list.push({ label: qsTr("跳过片头"), visible: root.hasFile && !player.live,
                    run: function () { win.action("skipIntro") } })
        list.push({ label: qsTr("跳到片尾"), visible: root.hasFile && !player.live,
                    run: function () { win.action("skipOutro") } })
        list.push({ kind: "sep" })
        list.push({ label: qsTr("截图"), run: function () { win.action("screenshot") } })
        list.push({ label: qsTr("打开截图目录"),
                    run: function () { win.action("openScreenshotFolder") } })
        list.push({ label: qsTr("设置"), run: function () { win.action("openSettings") } })
        // 两主题共用一个「切换布局」入口：不在控制条上随主题增减，
        // 避免同一动作在某些主题里找不到。
        list.push({ label: qsTr("切换布局"), run: function () { win.action("cycleTheme") } })
        list.push({ kind: "sep" })
        // 退出是唯一致命项：红字 + 悬停红底，与队列「从队列移除」同一套危险口径。
        list.push({ label: qsTr("退出"), danger: true, run: function () { win.action("exit") } })
        return list
    }

    // 打开右键菜单（画面坐标 → 窗口坐标）：菜单挂在 Overlay 上，x/y 必须自己算，
    // 否则默认落在窗口左上角——用户右键点了右下角，菜单从左上角弹出来。
    function openContextMenu(mx, my) {
        const at = root.mapToItem(null, mx, my)
        contextMenu.entries = root.contextEntries()
        contextMenu.openAt(at.x, at.y)
    }

    // 走查钩子（T-82）：PALUNE_SHOT_PIN=context-menu / context-sub。
    // 弹出层不点开就拍不到，而菜单本体正是这一轮要检的对象。
    Timer {
        interval: 1500
        running: typeof win !== "undefined" && win.shotPin("context-menu")
        onTriggered: root.openContextMenu(root.width * 0.34, root.height * 0.28)
    }

    Timer {
        interval: 1500
        running: typeof win !== "undefined" && win.shotPin("context-sub")
        onTriggered: {
            subMenu.entries = root.loopEntries()
            subMenu.openAt(root.width * 0.46, root.height * 0.34)
        }
    }

    // 控制条唤出延迟（3.1）：鼠标进热区就立刻点亮，会让「只是路过底边」也闪一下控制条。
    // 档位 0 / 150 / 300 ms，默认 0 = 立刻，与旧行为一致；延迟期间离开热区则撤销。
    property int chromeRevealDelayMs: typeof prefs !== "undefined" ? prefs.chromeRevealDelayMs : 0

    // 控制条本体是否被悬停（4.1.3）：三套布局的底条各挂一个 HoverHandler，写 uiState.barHovered。
    // 为什么不能只靠底部的 controlZone：鼠标停在控制条上时，控制条是比热区更上层的
    // hover 目标，热区那一层一旦没收/hover 被上层 handler 吃掉，就会判定成「鼠标不在」，
    // 2500ms 后照常隐藏；隐藏后光标又落回热区里，于是再亮起来——用户看到的是
    // 「鼠标停在控制条上，控制条一直闪」。
    // 4.1.2 曾把这个值写到 `Window.window` 上：那是 QQuickView 窗口对象，而本属性定义在
    // 根 Item 上，赋值被静默丢弃，判定恒为 false，闪烁照旧。4.1.3 改走 uiState（C++ 单例，
    // 三套布局都可达），并在门禁里禁止再出现「往 Window 写状态」的写法。
    // 4.8.1 的 pointer-away 走查钩子只加一个前置条件，仍然读 uiState.barHovered（不自己养 bool）。
    readonly property bool chromeBarHovered: !root.shotPointerAway && typeof uiState !== "undefined" && uiState.barHovered

    // 走查钩子（T-65，4.8.1）：PALUNE_SHOT_PIN=pointer-away 把「指针在不在窗内」这一个输入
    // 整体钉成「不在」。为什么必须钉输入而不是直接写 chromeVisible=false：要拍的正是
    // 「静置到点后控制条自己隐藏」这条规则，动作与计时器都得真跑，只是那台机器的真实指针
    // 必然落在窗内（无头机窗口铺满屏幕），不钉这一项就永远进不了隐藏态。
    // 它只影响「指针位置」这一项输入，不代替任何点击/按键动作。
    readonly property bool shotPointerAway: typeof win !== "undefined" && win.shotPin("pointer-away")

    // 控件带的点亮请求（T-106 拆带）。band 取值："top" / "bottom" / 不传 = 两条都亮。
    // 不传的调用方都是「整窗控件一起亮」的场合（最小化恢复、全屏退出、截图钩子），
    // 热区自己的调用方永远只报自己那一条——这就是「各自热区独立唤醒」的落点：
    // 指针进顶带，底带那一位根本不会被写，控制栏也就不会凭空冒出来。
    function requestChromeReveal(band) {
        const wantTop = band === undefined || band === "top" || band === "all"
        const wantBottom = band === undefined || band === "bottom" || band === "all"
        const needTop = wantTop && !uiState.chromeTopVisible
        const needBottom = wantBottom && !uiState.chromeBottomVisible
        // 该亮的都已经亮着 → 不排队。以前这里判的是聚合 chromeVisible，
        // 拆带后必须逐带判，否则「顶栏已亮、底条灭」时进底带会被这条早退吞掉。
        if (!needTop && !needBottom)
            return
        if (root.chromeRevealDelayMs <= 0) {
            if (needTop)
                uiState.chromeTopVisible = true
            if (needBottom)
                uiState.chromeBottomVisible = true
            return
        }
        if (needTop)
            chromeTopRevealGate.restart()
        if (needBottom)
            chromeBottomRevealGate.restart()
    }

    // 延迟亮相两条带各一个计时器（T-106）。共用一个的话，指针从底带扫到顶带时，
    // 底带离开会 stop 掉整只计时器，把顶带刚排上的队一起取消——表现是「延迟档下
    // 顶栏偶尔不出现」。各自一只就不存在互相取消。
    Timer {
        id: chromeTopRevealGate
        interval: root.chromeRevealDelayMs
        repeat: false
        running: false
        // 到点时再确认一次指针还在顶带里：延迟窗口里可能已经出去了，
        // 那时补一次「亮」就是最难受的那种延迟闪。
        onTriggered: {
            if (topZone.hovered)
                uiState.chromeTopVisible = true
        }
    }

    Timer {
        id: chromeBottomRevealGate
        interval: root.chromeRevealDelayMs
        repeat: false
        running: false
        onTriggered: {
            if (controlZone.hovered)
                uiState.chromeBottomVisible = true
        }
    }

    // 控制条悬停热区：整条区域（含隐藏状态下该区域）进入即显示控制栏，
    // 离开后按 2500ms 延迟隐藏；暂停态不自动隐藏。
    // 用 HoverHandler 而不是 MouseArea：它只收悬停，不消费点击，隐藏态不会拦住视频点击。
    Item {
        id: controlZone
        // 探针用（T-106）：--chrome-band-probe 按这个名字去找它并钉住 hoverPin。
        // 以前这条热区没有名字，探针只能钉全局 chrome-hover（两条带一起），
        // 那样根本量不出「只亮底带」。
        objectName: "chromeBottomZone"
        anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
        height: root.controlZoneHeight + root.controlZoneMargin
        // 4.1.3 曾把它抬到布局槽位之上（z: 2），出发点是隐藏计时器只看热区会闪烁。
        // 4.9.0-beta27 实测：HoverHandler 即使 blocking: false、不拦点击，压在布局上面
        // 仍会独占整条底带的悬停投递——下层 SeekBar 的 MouseArea（hoverEnabled）拿不到
        // onEntered / onPositionChanged / onExited，纯悬停不出缩略图，只有按下/松手能
        // 落到 MouseArea（旧代码 onReleased 代写 hoverRatio，于是看起来像“点一下才出、
        // 移走也不消失”）。热区必须留在 layoutSlot（z: 1）之下：控制条隐藏时它接悬停
        // 负责唤出；控制条可见时由底条自己的 HoverHandler 上报 uiState.barHovered，
        // 条内控件也能正常收到悬停。隐藏判定同时有「热区 ∪ barHovered」与到点几何复核。
        z: 0
        // 「鼠标在这条热区里」只在这里算一次。下面 Timer 与亮相逻辑都读 controlZone.hovered，
        // 与 miniShell 同一形状——两处各读一次 HoverHandler.hovered，就会出现「一处钉得住、
        // 另一处照旧」的裂缝，而裂缝在截图上表现为"规则时灵时不灵"。
        readonly property bool hoverLocked: typeof win !== "undefined" && win.shotPin("chrome-hover")
        // 走查钩子（T-106）：只钉一条带。chrome-hover 把两条一起钉住（旧口径，改前就是它），
        // chrome-bottom-only / chrome-top-only 用来拍「只有这一条亮」的对照图——
        // 本批要证明的正是这个组合，全钉出来的图看不出拆没拆开。
        readonly property bool hoverBottomOnly: typeof win !== "undefined"
                                                && win.shotPin("chrome-bottom-only")
        // 探针钉（T-106）：--chrome-band-probe 按名字把它置真，代表「指针在底带里」。
        // 钉的是输入而不是判定结果，自动隐藏计时器照常真跑，量出来的是真规则。
        property bool hoverPin: false
        property bool hoveredRaw: false
        // pointer-away（T-65）在这里也生效：热区判的就是「指针在不在」，输入被钉成不在就没有热区。
        readonly property bool hovered: !root.shotPointerAway
                                        && (hoverLocked || hoverBottomOnly || hoverPin || hoveredRaw)
        HoverHandler {
            // 不消费 hover：这条热区在整个底部，压在控制条下面。4.1.2 起就算它漏了
            // 控制条本体也会经 uiState.barHovered 报上来，这里再 blocking 只会
            // 让控制条自己的按钮拿不到悬停态（图标 hover 变色会整条失效）。
            blocking: false
            // 4.1.3：控制条隐藏后光标仍停在这条带里，hovered 从头到尾是 true、不再变化，
            // 于是「鼠标在条上移动」唤不出控制条。带内一动就点亮，与主流播放器一致。
            onPointChanged: {
                if (hovered)
                    root.requestChromeReveal("bottom")
            }
            onHoveredChanged: {
                controlZone.hoveredRaw = hovered
                // T-106：只报底带。以前这里报的是「整窗 chrome」，鼠标扫过窗底会把标题栏
                // 一起点亮，用户读作「我只要控制栏，顶上那条凭什么跟着出来」。
                if (hovered)
                    root.requestChromeReveal("bottom")
                else
                    chromeBottomRevealGate.stop()
            }
        }
    }

    // 顶部热区（2.10.0；T-106 起只亮顶带）：标题条与右上三键看 chromeTopVisible。
    // 2.10.0 时它与底部共用同一个 chromeVisible——直达右上角关窗时三键会出现，
    // 代价是鼠标一进窗顶，窗底也冒出一条控制栏。T-106 把两位拆开，各自管自己那一条。
    Item {
        id: topZone
        // 探针用（2.10.0）：--m0-selftest 的 chromeZone 段按这个名字量热区几何。
        objectName: "chromeTopZone"
        anchors { left: parent.left; right: parent.right; top: parent.top }
        // 高度按主题取「标题条/三键所在那一条」的真实几何，见 root.chromeTopZoneHeight。
        height: root.chromeTopZoneHeight
        // 压在拖拽条与布局之上：只收悬停不消费点击，press 仍会落到下面的拖拽条/按钮。
        z: 2
        // 迷你模式没有标题条与三键，这条热区在 420px 的小窗里只会误点亮相。
        enabled: !win.miniMode
        // 与 controlZone 同形：截图时由 PALUNE_SHOT_PIN=chrome-hover 钉住；
        // chrome-top-only 只钉这一条（T-106 的对照图用）。
        readonly property bool hoverLocked: typeof win !== "undefined" && win.shotPin("chrome-hover")
        readonly property bool hoverTopOnly: typeof win !== "undefined" && win.shotPin("chrome-top-only")
        property bool hoverPin: false
        property bool hoveredRaw: false
        readonly property bool hovered: !root.shotPointerAway
                                        && (hoverLocked || hoverTopOnly || hoverPin || hoveredRaw)
        HoverHandler {
            // 不消费点击：这一条压在画面顶部，单击/双击仍要落到视频层。
            blocking: false
            // 与底带同形：光标停在顶带里不动时 hovered 不再变化，带内一动也要补亮。
            onPointChanged: {
                if (hovered)
                    root.requestChromeReveal("top")
            }
            onHoveredChanged: {
                topZone.hoveredRaw = hovered
                if (hovered)
                    root.requestChromeReveal("top")
                else
                    chromeTopRevealGate.stop()
            }
        }
    }

    // 右缘唤出热区（4.9.0 T-105）：开关在「显示」时，鼠标贴到右缘就弹出播放列表。
    // 上下两端让开标题栏与控制条两条带——那两条已经被 chrome 热区占着，右侧热区伸进去
    // 就会「鼠标想亮控制条、结果弹出播放列表」。这条排除是 T-106 的优先级要求在这里的落地：
    // 三条热区各管各的，靠几何互不重叠来分先后，不靠谁先抢到 hover。
    Item {
        id: queueEdgeZone
        objectName: "queueEdgeZone"
        readonly property var band: QueueDock.edgeBand(root.height, root.chromeTopZoneHeight,
                                                       root.chromeBottomBand)
        anchors.right: parent.right
        // 宽度取 space3XL(24)：再窄了贴不准（无边框窗右缘还压着 8px 的缩放热区），
        // 再宽就变成「在右半边乱晃也会弹」。
        width: tokens.space3XL
        y: band ? band.top : 0
        height: band ? band.height : 0
        // 与两条 chrome 热区同层：几何已互不重叠，同层不会互相抢。
        z: 2
        // 开关关着时这条热区必须彻底不存在——否则鼠标路过右缘会弹出一个用户已经关掉的面板。
        enabled: root.queuePinned && !win.miniMode
        visible: enabled && height > 0
        property bool hoveredRaw: false
        readonly property bool hovered: enabled && hoveredRaw
        HoverHandler {
            // 不消费 hover：面板展开后这一块被面板盖住，要让面板自己拿到悬停态。
            blocking: false
            // 带内移动也唤出：面板关着的时候指针可能一直贴着右缘、不再产生 hovered 变化，
            // 只在 onHoveredChanged 上唤出，移回来就再也不触发（controlZone 踩过同一个坑）。
            onPointChanged: {
                if (hovered)
                    root.revealQueueFromEdge()
            }
            onHoveredChanged: queueEdgeZone.hoveredRaw = hovered
        }
    }

    // 队列自动收起（4.9.0 T-105）：开关开着、面板开着，而指针既不在面板上、也不在右缘热区、
    // 键盘焦点也不在面板里——按队列延迟收起。本计时器只负责「到期再问一次」：
    // 到点时仍在唤出保护窗里就再等一拍，判定本身读 QueueDock.shouldShow（与单测同一份）。
    Timer {
        id: queueAutoHideTimer
        interval: tokens.queueAutoHideDelay
        repeat: false
        running: root.queueDockOpen && root.queuePinned
                 && !root.queuePanelHovered && !root.queueEdgeHovered && !root.queueFocusIn
        onTriggered: {
            if (QueueDock.shouldShow(root.queueScene(Date.now())))
                restart()
            else
                root.closeQueueDrawer()
        }
    }

    // 声明式驱动自动隐藏：只要「有文件 + 正在播放 + 该带可见 + 鼠标不在该带 + 无面板」
    // 条件成立就开始 2500ms 倒计时，任一条件变化自动重置。
    // 之前用 hoveredChanged 手动 restart，启动后从未进入热区时计时器根本不跑，
    // 实机表现为控制栏永不隐藏（alpha10 复验发现，差分仅 4.6%）。
    // 4.1.2：判定从「两条热区」扩到「热区 ∪ 控制条本体」。鼠标停在控制条上时，
    // 控制条是比热区更上层的 hover 目标，只让热区那一层作数就会出现
    // 「隐藏 → 光标落回热区 → 亮起 → 又被控制条抢走 hover → 再隐藏」的周期闪烁。
    // T-106：一个计时器拆成两条带各一个。共用一个的话，「指针在顶带、底条已亮」时
    // 到点无法只收底条——它只能整窗一起灭，这正是用户看到的「鼠标在顶上，底下那条
    // 迟迟不走 / 一走两条一起没」。
    Timer {
        id: chromeHideTimerTop
        // 档位在令牌层（tokens.chromeHideDelay）：0 = 用户选了「常显」，计时器根本不跑。
        interval: tokens.chromeHideDelay
        repeat: false
        running: ShowModel.chromeAutoHide(root.hasFile, player.paused, root.panelName, tokens.chromeHideDelay)
                 && uiState.chromeTopVisible && !topZone.hovered
        // 4.2.0：到点先做一次几何复核，光标还在顶带里就不隐藏（重新计时）。
        // 4.1.2~4.1.5 只信 hover 判定，四处 hover 逻辑互相抢独占，只要有一处在
        // 某个子控件上判成「不在」，就会 2.5s 一闪：条隐藏 → 光标落回热区 → 又亮。
        onTriggered: {
            if (typeof win !== "undefined" && win.cursorInTopBand(root.chromeTopZoneHeight)) {
                restart()
                return
            }
            uiState.chromeTopVisible = false
        }
    }

    Timer {
        id: chromeHideTimerBottom
        interval: tokens.chromeHideDelay
        repeat: false
        running: ShowModel.chromeAutoHide(root.hasFile, player.paused, root.panelName, tokens.chromeHideDelay)
                 && uiState.chromeBottomVisible
                 && !controlZone.hovered && !root.chromeBarHovered
        onTriggered: {
            if (typeof win !== "undefined" && win.cursorInBottomBand(root.chromeBottomBand)) {
                restart()
                return
            }
            uiState.chromeBottomVisible = false
        }
    }

    // 控件带亮相进度：*Visible 只表达「该不该在」，这里把它变成 0..1 的连续量。
    // 动画跑在 QML（Behavior），C++ 只存值给三套布局读——让每套布局自己养一份过渡状态，
    // 结果就是「A 主题淡出、B 主题硬切」这种同一样东西两套手感。
    // T-106 起一个 fader 拆两个（顶带 / 底带），各自写 uiState.chromeTopReveal /
    // chromeBottomReveal：只留一个的话，底条亮起来会顺带把标题栏一起淡进来。
    Item {
        id: chromeTopFader
        visible: false
        width: 0
        height: 0
        property real target: uiState.chromeTopVisible ? 1 : 0
        // 截图走查（PALUNE_SHOT_PIN=chrome-hover）把亮相量直接钉到 1，并关掉过渡。
        // 只钉 hovered 是不够的：可见位可能是启动初值、也可能正被计时器改口，
        // 20s 后截到的是 0.6~0.9 的过渡中间帧，彩色表面按绝对色值比对必误红（同一天内
        // 同一 exe 读出色值 208/236/247 三种，就是这么来的）。
        // T-106：只钉对侧那条带（chrome-bottom-only）时，这一条要钉到 0——
        // 否则「只有底条」的对照图里顶栏也会露出来，等于把要证明的东西抹掉。
        readonly property bool pinFull: typeof win !== "undefined"
                                        && (win.shotPin("chrome-hover") || win.shotPin("chrome-top-only"))
        readonly property bool pinEmpty: typeof win !== "undefined" && win.shotPin("chrome-bottom-only")
        property real progress: pinFull ? 1 : (pinEmpty ? 0 : target)
        Behavior on progress {
            enabled: tokens.motionScale > 0 && !chromeTopFader.pinFull && !chromeTopFader.pinEmpty
            NumberAnimation {
                duration: chromeTopFader.target > 0.5 ? tokens.motionDur3 : tokens.motionDur4
                easing.type: chromeTopFader.target > 0.5 ? tokens.easingEnter : tokens.easingExit
                easing.bezierCurve: chromeTopFader.target > 0.5 ? tokens.easingEnterCurve : tokens.easingExitCurve
            }
        }
        onProgressChanged: uiState.chromeTopReveal = progress
        Component.onCompleted: uiState.chromeTopReveal = progress
    }

    Item {
        id: chromeBottomFader
        visible: false
        width: 0
        height: 0
        property real target: uiState.chromeBottomVisible ? 1 : 0
        // 与顶带对称：chrome-top-only 时这一条钉 0，chrome-bottom-only 时钉 1。
        readonly property bool pinFull: typeof win !== "undefined"
                                        && (win.shotPin("chrome-hover") || win.shotPin("chrome-bottom-only"))
        readonly property bool pinEmpty: typeof win !== "undefined" && win.shotPin("chrome-top-only")
        property real progress: pinFull ? 1 : (pinEmpty ? 0 : target)
        Behavior on progress {
            enabled: tokens.motionScale > 0 && !chromeBottomFader.pinFull && !chromeBottomFader.pinEmpty
            NumberAnimation {
                duration: chromeBottomFader.target > 0.5 ? tokens.motionDur3 : tokens.motionDur4
                easing.type: chromeBottomFader.target > 0.5 ? tokens.easingEnter : tokens.easingExit
                easing.bezierCurve: chromeBottomFader.target > 0.5 ? tokens.easingEnterCurve : tokens.easingExitCurve
            }
        }
        onProgressChanged: uiState.chromeBottomReveal = progress
        Component.onCompleted: uiState.chromeBottomReveal = progress
    }

    // 无边框窗口拖拽：走系统移动循环（startSystemMove），保留 Aero Snap 与跨 DPI 行为。
    // 位于背景之上、布局之下：布局里的按钮优先接收点击，标题栏空白处落到这里。
    Item {
        id: dragStrip
        anchors { top: parent.top; left: parent.left; right: parent.right }
        height: root.dragStripHeight
        visible: !win.fullscreen
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            onPressed: win.startSystemMove()
            onDoubleClicked: win.toggleMaximize()
        }
    }

    // 布局槽位（LayoutHost 只接管这里）
    // z 高于覆盖面板：媒体库/队列/设置打开时，底部控制条与窗口按钮仍然可点，
    // 不会再被面板压住（体验走查 EX-01：A 主题控制条右侧被截、C 主题整条被抽屉盖住）。
    // 布局本身没有整屏 MouseArea，空白处的点击会落到下层面板，不影响「点空白关闭」。
    Item {
        objectName: "layoutSlot"
        anchors.fill: parent
        z: 1
        // 迷你模式下整块让位：控制条、检查器、标题条在 420px 的小窗里都摆不下，
        // 由下面的 miniShell 接管。视频层（VideoHost）不受影响，所以播放不会中断。
        visible: !win.miniMode
    }

    // 迷你模式壳层（1.6.0）：同一对原生窗换壳，只保留「播放/暂停 + 进度 + 退出」。
    // mpv 只有一个渲染目标窗，真开第二个顶层窗就得分两路 vo 并同步音频/字幕；
    // 这里选择换几何 + 换壳，换来的是进出迷你不重开文件、字幕与音轨原地不动。
    Item {
        id: miniShell
        objectName: "miniShell"
        anchors.fill: parent
        z: 1
        visible: win.miniMode
        // 鼠标是否停在这个小窗里。hoveredRaw 由底部 HoverHandler 写；走查时用
        // PALUNE_SHOT_PIN=mini-hover（旧名 PALUNE_SHOT_MINI_HOVER）把 hovered 钉成 true——
        // 只替换「鼠标在不在」这个输入，hideTimer 仍走真实规则，所以能拍到「悬停时不淡出」那一版。
        readonly property bool hoverLocked: typeof win !== "undefined" && win.shotMiniHoverPeek
        property bool hoveredRaw: false
        readonly property bool hovered: hoverLocked || hoveredRaw

        // 顶部拖拽区：迷你窗只有 236 高，沿用主题的 84/94 拖拽带会把画面中段也吃掉，
        // 所以固定压到 space3XL（24），剩余区域照常单击播放/暂停。
        Item {
            anchors { top: parent.top; left: parent.left; right: parent.right }
            height: tokens.space3XL
            MouseArea {
                anchors.fill: parent
                acceptedButtons: Qt.LeftButton
                onPressed: win.startSystemMove()
            }
        }

        // 顶部信息带（1.6.1）：迷你窗原来只有两条时间码，看不出在放什么。
        // 高 ctrlH（32）——再矮放不下 22 高的图标按钮，再高就白吃画面。
        // 默认 opacity 0：只在「刚进迷你」「换片/切集」「鼠标进窗」三个时机亮，
        // 静置 2.5s 淡出，所以该满的画面还是满的。
        // 底栏一个控件都没加：420 宽下 seek 条硬下限 240 + 两个 32 按钮 + 边距已经 336，
        // 再塞上一集/下一集就得把时间码压没（DPP §7.4 SP5 的 240 是最小值，不能再缩）。
        Item {
            id: miniHead
            objectName: "miniHead"
            anchors { top: parent.top; left: parent.left; right: parent.right }
            height: tokens.ctrlH
            opacity: 0
            // 没文件时不说废话：空态的迷你窗只有底栏（00:00 + 退出），没有"在放什么"可报。
            visible: miniHead.headTitle !== ""
            Behavior on opacity {
                NumberAnimation { duration: tokens.motionDur4; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
            }

            // 走查钩子：抓图时鼠标不在窗内，不钉住就永远拍到"没有信息"那一版。
            readonly property bool peek: typeof win !== "undefined" && win.shotMiniInfoPeek
            // 标题口径与队列行一致：只剥真正的视频扩展名（S01E01.1080p 里的点要留着）。
            readonly property string headTitle: {
                if (typeof player === "undefined")
                    return ""
                const title = String(player.title || "").trim()
                return NameText.displayName(title !== "" ? title : root.currentFileName)
            }
            readonly property var queueRef: typeof queue !== "undefined" ? queue : null
            readonly property int queueCount: queueRef && queueRef.items ? queueRef.items.length : 0
            readonly property int queueIndex: queueRef ? queueRef.currentIndex : -1
            // 队列为空时 currentIndex 是 -1，别报成「0 / 0」。
            readonly property bool multi: queueCount > 1
            readonly property int holdMs: 2500
            // 用户 2026-12-20 确认：进场与换片的亮相时长按 1.6s 走。
            readonly property int flashMs: 1600

            function reveal(ms) {
                hideTimer.stop()
                opacity = 1
                // 鼠标停在窗里就永不排淡出：切集键 enabled 绑 opacity，淡出即等于
                // 「看得见却点不到」，而鼠标不动时不会有下一帧来救它。
                if (ms > 0 && !miniShell.hovered) {
                    hideTimer.interval = ms
                    hideTimer.start()
                }
            }
            // 只在「鼠标进 / 出窗」这一刻改状态，不拿「鼠标有没有动」当续期信号。
            function stay() {
                if (peek) {
                    hideTimer.stop()
                    opacity = 1
                    return
                }
                if (miniShell.hovered) {
                    hideTimer.stop()
                    if (headTitle !== "")
                        opacity = 1
                } else {
                    reveal(headTitle !== "" ? holdMs : 0)
                }
            }
            // 进场/换片给一次短亮相：不用先摸鼠标也知道在放哪一集。
            function flash() {
                if (peek) {
                    hideTimer.stop()
                    opacity = 1
                    return
                }
                if (headTitle === "")
                    return
                if (miniShell.hovered) {
                    hideTimer.stop()
                    opacity = 1
                    return
                }
                reveal(flashMs)
            }

            Timer {
                id: hideTimer
                interval: miniHead.holdMs
                onTriggered: miniHead.opacity = 0
            }

            onHeadTitleChanged: {
                if (typeof win !== "undefined" && win.miniMode)
                    miniHead.flash()
            }

            Rectangle {
                anchors.fill: parent
                color: tokens.chromePlate
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: tokens.spaceM
                anchors.rightMargin: tokens.spaceS
                spacing: tokens.spaceS

                Text {
                    Layout.fillWidth: true
                    text: miniHead.headTitle
                    elide: Text.ElideRight
                    color: tokens.text
                    font.pixelSize: tokens.fontSmall
                }

                // 队列位置：与队列面板同一份 PlayQueue，只读。单文件时整段不出现。
                Text {
                    visible: miniHead.multi && miniHead.queueIndex >= 0
                    text: (miniHead.queueIndex + 1) + " / " + miniHead.queueCount
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                    font.family: tokens.fontMono
                }

                IconButton {
                    actionId: "prevEpisode"
                    visible: miniHead.multi
                    enabled: miniHead.opacity > 0.5
                    buttonSize: tokens.ctrlHS
                    iconSize: tokens.iconM
                    showToolTip: false
                    label: miniHead.multi ? qsTr("上一集") : ""
                    icon: "qrc:/resources/icons/prev-episode.svg"
                    onClicked: win.action("prevEpisode")
                }

                IconButton {
                    actionId: "nextEpisode"
                    visible: miniHead.multi
                    enabled: miniHead.opacity > 0.5
                    buttonSize: tokens.ctrlHS
                    iconSize: tokens.iconM
                    showToolTip: false
                    label: miniHead.multi ? qsTr("下一集") : ""
                    icon: "qrc:/resources/icons/next-episode.svg"
                    onClicked: win.action("nextEpisode")
                }
            }
        }

        // 悬停只认「鼠标进了这个小窗」，不是「进了顶部 32px」：窗一共 236 高，
        // 鼠标在画面上就是在看它，这时该报出在放什么。HoverHandler 不消费点击，
        // 所以不会把下面的「单击播放/暂停」和拖拽吃掉。
        HoverHandler {
            id: miniHover
            onHoveredChanged: {
                miniShell.hoveredRaw = hovered
                miniHead.stay()
            }
        }

        Rectangle {
            id: miniBar
            anchors { left: parent.left; right: parent.right; bottom: parent.bottom }
            height: tokens.ctrlH + tokens.spaceM * 2
            color: tokens.chromePlate
            border.width: tokens.stroke
            border.color: tokens.border

            ChromeSheen { anchors.fill: parent }

            // 迷你控制条空白处同样吞掉全部鼠标操作，不让任何点击 / 滚轮落到视频层；不启 hoverEnabled。
            MouseArea {
                objectName: "chromeBlankClickGuard"
                anchors.fill: parent
                acceptedButtons: Qt.AllButtons
                onClicked: {}
                onDoubleClicked: {}
                onWheel: function (wheel) { wheel.accepted = true }
            }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: tokens.spaceM
                anchors.rightMargin: tokens.spaceM
                spacing: tokens.spaceM

                IconButton {
                    actionId: "playPause"
                    label: player.paused ? qsTr("播放") : qsTr("暂停")
                    icon: "qrc:/resources/icons/" + (player.paused ? "play.svg" : "pause.svg")
                    onClicked: win.action("playPause")
                }

                SeekBar {
                    Layout.fillWidth: true
                    position: player.position
                    duration: player.duration
                    live: player.live
                    previewEnabled: typeof prefs !== "undefined" ? prefs.seekPreview : true
                    thumbEnabled: typeof prefs !== "undefined" ? prefs.seekThumb : true
                    onSeekRequested: function (value) { win.action("seekTo", value) }
                    onScrubStarted: win.action("seekScrubBegin")
                    onScrubMoved: function (value) { win.action("seekScrubTo", value) }
                    onScrubEnded: win.action("seekScrubEnd")
                }

                IconButton {
                    actionId: "toggleMiniMode"
                    label: qsTr("退出迷你模式")
                    icon: "qrc:/resources/icons/fullscreen-exit.svg"
                    onClicked: win.action("toggleMiniMode")
                }
            }
        }
    }

    // 队列浮窗的「点外面收起」层：未固定时铺满整窗，吃掉这一下点击并把面板收起。
    // 吃点击是有意的——浮窗语义下，第一下点空白只应该关掉浮窗，不该顺手把播放暂停掉。
    // z 在布局之上、浮窗之下；固定时直接 invisible，点击照常落到底下的布局/视频层。
    Item {
        id: queueDismissLayer
        objectName: "queueDismissLayer"
        anchors.fill: parent
        z: 2
        visible: root.queueDockOpen
                 && typeof prefs !== "undefined" && !prefs.queuePinned
        MouseArea {
            anchors.fill: parent
            onClicked: root.closePanel()
        }
    }

    // 无边框窗口缩放：四条边 + 四角，交给系统缩放循环。
    Item {
        anchors.fill: parent
        visible: !win.fullscreen
        MouseArea {
            width: 8
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.LeftEdge)
        }
        MouseArea {
            width: 8
            anchors { right: parent.right; top: parent.top; bottom: parent.bottom }
            cursorShape: Qt.SizeHorCursor
            onPressed: win.startSystemResize(Qt.RightEdge)
        }
        MouseArea {
            height: 8
            anchors { top: parent.top; left: parent.left; right: parent.right }
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.TopEdge)
        }
        MouseArea {
            height: 8
            anchors { bottom: parent.bottom; left: parent.left; right: parent.right }
            cursorShape: Qt.SizeVerCursor
            onPressed: win.startSystemResize(Qt.BottomEdge)
        }
        MouseArea {
            width: 12; height: 12
            anchors { left: parent.left; top: parent.top }
            cursorShape: Qt.SizeFDiagCursor
            onPressed: win.startSystemResize(Qt.LeftEdge | Qt.TopEdge)
        }
        MouseArea {
            width: 12; height: 12
            anchors { right: parent.right; top: parent.top }
            cursorShape: Qt.SizeBDiagCursor
            onPressed: win.startSystemResize(Qt.RightEdge | Qt.TopEdge)
        }
        MouseArea {
            width: 12; height: 12
            anchors { left: parent.left; bottom: parent.bottom }
            cursorShape: Qt.SizeBDiagCursor
            onPressed: win.startSystemResize(Qt.LeftEdge | Qt.BottomEdge)
        }
        MouseArea {
            width: 12; height: 12
            anchors { right: parent.right; bottom: parent.bottom }
            cursorShape: Qt.SizeFDiagCursor
            onPressed: win.startSystemResize(Qt.RightEdge | Qt.BottomEdge)
        }
    }

    // 窗口外框不再自绘：圆角与边框色都交给系统（DWMWA_WINDOW_CORNER_PREFERENCE /
    // DWMWA_BORDER_COLOR，见 src/window/SystemChrome.h）。这里原来是一条
    // `radius: win.windowRadius - 0.5` + 1px `#1affffff` 的发丝描边，
    // 在深色界面下就是四角/四边那圈很浅的白边，且与原生 Region 的裁切边界不重合。

    DropArea {
        id: dropArea
        anchors.fill: parent
        onDropped: function (drop) {
            if (drop.hasUrls && drop.urls.length > 0)
                win.handleDrop(drop.urls)
        }
    }

    // 拖动进入时的落点提示：以前把文件拖到窗口上完全没反应，用户不知道松手会做什么。
    // 提示只在拖动期间显示，不占布局；边框用 accent，和「可点击」的强调色同一口径。
    // 4.3.2：这圈边框离窗缘一个 spaceS，是贴窗缘的面，圆角必须与窗口同心（原来写死 radiusM，
    // A 上缝 6 却画 12 的角、B 的窗口只有 8 更歪），同心值 = 窗口圆角 − spaceS。
    Rectangle {
        anchors.fill: parent
        anchors.margins: tokens.spaceS
        visible: dropArea.containsDrag
        color: "transparent"
        radius: tokens.concentric(win.windowRadius, tokens.spaceS)
        border.width: tokens.strokeFocus
        border.color: tokens.accent

        Rectangle {
            anchors.centerIn: parent
            width: dropHint.implicitWidth + tokens.spaceXXL * 2
            height: dropHint.implicitHeight + tokens.spaceL * 2
            radius: tokens.radiusL
            color: tokens.layerSolid
            border.width: tokens.stroke
            border.color: tokens.borderStrong

            Text {
                id: dropHint
                anchors.centerIn: parent
                text: qsTr("松手加入播放队列")
                color: tokens.text
                font.pixelSize: tokens.fontBodyL
            }
        }
    }

    // ---------- OSD 调整提示（2.10.0） ----------
    // 只接连续量：音量 / 静音 / 倍速 / seek / 字幕延迟。离散结果（换轨、循环、全屏）继续走下方 toast，
    // 一个动作只出一条提示。停留时长与「换一条就重新计时」由 C++ 的 WindowController 管，
    // QML 只负责显隐、位置与尺寸——这样键鼠两条触发路径不会各计一套时间。
    property var osdData: ({})
    property bool osdVisible: false

    function osdAnchorY() {
        const pos = typeof prefs !== "undefined" ? prefs.osdPosition : "top"
        if (pos === "center")
            return Math.round((root.height - osdLayer.height) / 2)
        if (pos === "bottom")
            return Math.round(root.height - osdLayer.height - tokens.osdInset)
        return tokens.osdInset
    }

    Item {
        id: osdLayer
        z: 3
        objectName: "osdLayer"
        // 显隐走 reveal：进 dur-3 + enter，出 dur-4 + exit。出场比进场慢一档，
        // 「按一下就有、放一会儿才走」的节奏靠这个差；visible 只跟 reveal 走，
        // 直接绑 osdVisible 会把淡出帧整段吃掉（visible 一翻 false 就什么都不画了）。
        property real reveal: root.osdVisible ? 1 : 0
        visible: reveal > 0.004
        width: osdPlate.implicitWidth
        height: osdPlate.implicitHeight
        x: Math.round((parent.width - width) / 2)
        y: root.osdAnchorY()
        opacity: reveal
        Behavior on reveal {
            enabled: tokens.motionScale > 0
            NumberAnimation {
                duration: root.osdVisible ? tokens.motionDur3 : tokens.motionDur4
                easing.type: root.osdVisible ? tokens.easingEnter : tokens.easingExit
                easing.bezierCurve: root.osdVisible ? tokens.easingEnterCurve : tokens.easingExitCurve
            }
        }

        AdjustOsd {
            id: osdPlate
            anchors.fill: parent
            variant: root.osdData.kind === "action" ? "action" : "readout"
            capsule: root.themeId === "C"
            size: typeof prefs !== "undefined" ? prefs.osdSize : "standard"
            iconSource: root.osdData.icon !== undefined ? root.osdData.icon : ""
            value: root.osdData.value !== undefined ? root.osdData.value : ""
            unit: root.osdData.unit !== undefined ? root.osdData.unit : ""
            actionText: root.osdData.text !== undefined ? root.osdData.text : ""
            ratio: root.osdData.ratio !== undefined ? root.osdData.ratio : 0
        }

        SequentialAnimation {
            id: osdPop
            NumberAnimation { target: osdLayer; property: "scale"; to: 0.97; duration: 0 }
            NumberAnimation {
                target: osdLayer
                property: "scale"
                to: 1.0
                duration: tokens.motionDur3
                easing.type: tokens.easingEnter
                easing.bezierCurve: tokens.easingEnterCurve
            }
        }
    }

    Connections {
        target: typeof win !== "undefined" ? win : null
        function onOsdChanged() {
            const data = win.osd
            const enabled = typeof prefs === "undefined" || prefs.osdEnabled
            const valid = enabled && data && data.kind !== undefined && data.kind !== ""
            root.osdVisible = valid
            if (valid)
                root.osdData = data
        }
        function onOsdSerialChanged() {
            // 同一个值再按一次（已 100% 还按 +）也要有反应：重播一次缩放进场。
            if (root.osdVisible && tokens.motionScale > 0)
                osdPop.restart()
        }
    }

    // 提示条（z 高于布局槽位，面板打开时的提示也要可见）
    Rectangle {
        id: toast
        z: 2
        visible: root.toastText !== ""
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: tokens.toastInset
        width: toastLabel.implicitWidth + 36
        height: tokens.ctrlHXXL
        radius: tokens.radiusL
        color: tokens.layerPopover
        border.width: tokens.stroke
        border.color: tokens.borderStrong

        Text {
            id: toastLabel
            anchors.centerIn: parent
            text: root.toastText
            color: tokens.text
            font.pixelSize: tokens.fontBody
        }
    }
    Timer {
        id: toastTimer
        interval: 2600
        onTriggered: root.toastText = ""
    }

    // 播放中缓冲提示：mpv paused-for-cache（本地大文件切换、网络地址、NAS 抖动都会触发）。
    // 只报「正在缓冲」+ 百分比，不提供按钮——它自己会消失，加按钮反而多一次判断。
    Rectangle {
        id: bufferChip
        z: 2
        visible: root.cacheBuffering && root.hasFile
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: tokens.toastInset + tokens.ctrlHXXL + tokens.spaceM
        height: tokens.minHit
        width: bufferRow.implicitWidth + tokens.spaceXXL * 2
        radius: height / 2
        color: tokens.layerPopover
        border.width: tokens.stroke
        border.color: tokens.accentBorder

        Row {
            id: bufferRow
            anchors.centerIn: parent
            spacing: tokens.spaceM
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: root.bufferingPercent > 0
                      ? qsTr("正在缓冲 %1%").arg(root.bufferingPercent)
                      : qsTr("正在缓冲…")
                color: tokens.text
                font.pixelSize: tokens.fontSmall
            }
        }
    }

    // 续播提示：打开文件时若真的从上次位置接着放，给一条能撤销的提示。
    // 纵向位置必须让开 toast 整条高度（原来只让了 24，胶囊和 toast 压在一起，
    // 「已加入队列：3 个文件」会盖住「已从 00:07 继续」）；10 秒后自动收起。
    // 迷你模式不显示（1.6.1）：它的位置在画面正中，而迷你窗只有 236 高，
    // 会和「迷你模式：Esc 再按一次退出」那枚胶囊叠在一起，把画面中心整块吃掉。
    // 迷你窗也不是做「从头还是接着放」决策的地方——那件事回主窗做。
    Rectangle {
        id: resumeChip
        z: 2
        visible: win.resumeNoticePosition > 0 && !bufferChip.visible && !win.miniMode
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: tokens.toastInset + tokens.ctrlHXXL + tokens.spaceM
        height: tokens.minHit
        width: resumeRow.implicitWidth + tokens.spaceXXL * 2
        radius: height / 2
        color: tokens.layerPopover
        border.width: tokens.stroke
        border.color: tokens.accentBorder

        Row {
            id: resumeRow
            anchors.centerIn: parent
            spacing: tokens.spaceM
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("已从 %1 继续").arg(win.resumeNoticeText)
                color: tokens.text
                font.pixelSize: tokens.fontSmall
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                width: resumeActionLabel.implicitWidth + tokens.spaceL * 2
                height: tokens.ctrlHS
                radius: height / 2
                color: resumeHover.hovered ? tokens.stateHover : "transparent"
                border.width: tokens.stroke
                border.color: tokens.accentBorder
                Text {
                    id: resumeActionLabel
                    anchors.centerIn: parent
                    text: qsTr("从头播放")
                    color: tokens.accent
                    font.pixelSize: tokens.fontSmall
                }
                HoverHandler { id: resumeHover }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: win.action("seekToStart")
                }
            }
        }
        Timer {
            interval: 10000
            running: resumeChip.visible
            onTriggered: win.dismissResumeNotice()
        }
    }

    // 播放错误页：真实绑定 player.errorMessage（播放器门面），不让失败静默。
    Rectangle {
        id: errorCard
        z: 3
        visible: root.errorMessage !== "" && !root.errorDismissed
        anchors.centerIn: parent
        width: 520
        height: 168
        radius: tokens.radiusL
        color: tokens.layerDanger
        border.width: tokens.stroke
        border.color: tokens.accentBorder

        Column {
            anchors.centerIn: parent
            width: parent.width - 48
            spacing: tokens.spaceM

            Text {
                text: qsTr("播放失败")
                color: tokens.accent
                font.pixelSize: tokens.fontTitle
                font.weight: Font.DemiBold
            }
            Text {
                width: parent.width
                text: root.errorMessage
                color: tokens.text
                font.pixelSize: tokens.fontBody
                wrapMode: Text.WordWrap
            }
            Row {
                spacing: tokens.spaceM
                PillButton {
                    label: qsTr("打开其他文件")
                    highlighted: true
                    actionId: "openFile"
                    onClicked: win.action("openFile")
                }
                PillButton {
                    label: qsTr("知道了")
                    onClicked: root.errorDismissed = true
                }
            }
        }
    }

    Connections {
        target: typeof player !== "undefined" ? player : null
        function onErrorMessageChanged() { root.errorDismissed = false }
    }

    // 覆盖面板存在时屏蔽窗口热区：面板背景是普通 Rectangle，本身不消费鼠标，
    // 之前点击设置/媒体库页面空白处会落到下层 dragStrip，把整个窗口拖走。
    // 这一层只吃事件、不画东西，位于 dragStrip 之上、各面板之下。
    Item {
        objectName: "overlayBlocker"
        anchors.fill: parent
        visible: ShowModel.isOverlayPanel(root.panelName)
        PanelInputShield {
            anchors.fill: parent
        }
    }

    // 面板延迟加载：设置/媒体库/队列都只在首次打开时实例化。
    // 三者合计 2000+ 行 QML，启动时全量编译会占掉冷启动最大的那一段；
    // Loader 首次激活后保持 Ready，不重复实例化。
    Loader {
        id: settingsLoader
        anchors.fill: parent
        // 整页覆盖：进 dur-5（淡入 + 上浮 10px），出 dur-4（淡出 + 下沉 6px）。
        // 位移只给 10px——整页滑动幅度一大，边缘抖动比"有过渡"本身更抢眼。
        readonly property bool want: root.panelName === "settings"
        // 4.4.0（T-47）：不要写成 `property real reveal: want ? 1 : 0` 这种 binding。
        // binding 每次重算都会把 reveal 重新赋成目标值，Behavior 于是从「当前动画值」
        // 再起跑，目标恒不可达——实测队列面板入场 20s 后仍差 3.7px，三次读数
        // 0.7 / 2.6 / 3.7 无收敛趋势，面板永远比终位偏左几像素。
        // 改成只在 want 变化（与首次完成）时赋一次值，动画才能真正落到 0 / 1。
        property real reveal: 0
        onWantChanged: reveal = want ? 1 : 0
        Component.onCompleted: reveal = want ? 1 : 0
        visible: reveal > 0.004
        opacity: reveal
        transform: Translate { y: (1 - settingsLoader.reveal) * (settingsLoader.want ? 10 : 6) }
        Behavior on reveal {
            NumberAnimation {
                duration: settingsLoader.want ? tokens.motionDur5 : tokens.motionDur4
                easing.type: settingsLoader.want ? tokens.easingEnter : tokens.easingExit
                easing.bezierCurve: settingsLoader.want ? tokens.easingEnterCurve : tokens.easingExitCurve
            }
        }
        active: root.panelName === "settings" || status === Loader.Ready
        asynchronous: false
        source: "SettingsPanel.qml"
        onLoaded: {
            if (root.panelTimingName === "settings") {
                win.panelOpenMeasured("settings", Date.now() - root.panelTimingStart)
                root.panelTimingName = ""
            }
        }
    }
    // Loader.item 是 QObject，不能直接引用未注册类型的信号；用 Connections 按信号名连接。
    Connections {
        target: settingsLoader.item
        function onCloseRequested() { root.closePanel() }
    }

    Loader {
        id: libraryLoader
        anchors.fill: parent
        // 4.3.0：媒体库与设置面板分家——媒体库在 A 是「从右侧滑出的 9/10 通高面板」，
        // 所以 A 走横向位移（面板自己按 sheetProgress 滑），不再叠一层整页淡入；
        // B（居中浮层）/ C（抽屉）维持原来的整页淡入 + 10/6px 纵向位移。
        readonly property bool want: root.panelName === "library"
        readonly property bool slideFromRight: root.themeId === "A"
        // 同上（T-47）：只赋一次值，别用 binding 驱动 Behavior。
        property real reveal: 0
        onWantChanged: reveal = want ? 1 : 0
        Component.onCompleted: reveal = want ? 1 : 0
        visible: reveal > 0.004
        opacity: slideFromRight ? 1 : reveal
        transform: Translate { y: libraryLoader.slideFromRight ? 0 : (1 - libraryLoader.reveal) * (libraryLoader.want ? 10 : 6) }
        Behavior on reveal {
            NumberAnimation {
                duration: libraryLoader.want ? tokens.motionDur5 : tokens.motionDur4
                easing.type: libraryLoader.want ? tokens.easingEnter : tokens.easingExit
                easing.bezierCurve: libraryLoader.want ? tokens.easingEnterCurve : tokens.easingExitCurve
            }
        }
        active: root.panelName === "library" || status === Loader.Ready
        asynchronous: false
        source: "LibraryPanel.qml"
        onLoaded: {
            if (root.panelTimingName === "library") {
                win.panelOpenMeasured("library", Date.now() - root.panelTimingStart)
                root.panelTimingName = ""
            }
            // 面板的滑出进度跟着 loader 的 reveal 走：一次绑定，之后每次开关都联动。
            // Loader.item 是 QQuickItem，取自定义属性必须先转成 LibraryPanel（qmllint 会拦）。
            const loaded = libraryLoader.item as LibraryPanel
            if (loaded)
                loaded.sheetProgress = Qt.binding(function () { return libraryLoader.reveal })
        }
    }
    Connections {
        target: libraryLoader.item
        function onCloseRequested() { root.closePanel() }
        function onFileSelected(path) {
            // 剧集钻取里点任何一集（含「继续第 N 集」）都按整部剧的顺序播，
            // 这一集演完自动接下一集；其它条目还是单条打开。
            const panel = libraryLoader.item as LibraryPanel
            const sequence = panel ? panel.episodeSequence(path) : []
            root.closePanel()
            if (sequence.length > 1) {
                // 队列在这条路上是「这一串」的镜像：4.6.1 起队列可编辑，同剧换集只挪当前项，
                // 用户在队列里拖过的顺序与加进来的条目不会被冲掉（见 openSeries）。
                const title = panel && panel.seriesTitle ? String(panel.seriesTitle) : ""
                win.openSeries(sequence, sequence.indexOf(path), title)
            } else {
                win.openPath(path)
            }
        }
        function onSettingsRequested() {
            root.closePanel()
            win.action("openSettings")
        }
    }

    // 播放队列：三个皮肤同一形态——壳层右侧浮窗（盖在画面上，不挤压视频）。
    // z=3：必须压在 queueDismissLayer(z=2) 之上，否则"点面板内部"会被当成"点外面"而收起。
    Loader {
        id: queueLoader
        anchors.fill: parent
        z: 3
        // 队列侧栏从右边滑入 14px：既表明"它从右边来"，又不至于把画面挤得晃。
        // 出场压到 dur-3，随手一按就收敛。
        readonly property bool want: root.queueDockOpen
        // 同上（T-47）：只赋一次值，别用 binding 驱动 Behavior。这条就是
        // 「队列面板永远差几像素、与画面的缝忽宽忽窄」的根因所在。
        property real reveal: 0
        onWantChanged: reveal = want ? 1 : 0
        Component.onCompleted: reveal = want ? 1 : 0
        visible: reveal > 0.004
        opacity: reveal
        transform: Translate { x: (1 - queueLoader.reveal) * 14 }
        Behavior on reveal {
            NumberAnimation {
                duration: queueLoader.want ? tokens.motionDur4 : tokens.motionDur3
                easing.type: queueLoader.want ? tokens.easingEnter : tokens.easingExit
                easing.bezierCurve: queueLoader.want ? tokens.easingEnterCurve : tokens.easingExitCurve
            }
        }
        active: root.queueDockOpen || status === Loader.Ready
        asynchronous: false
        source: "QueuePanel.qml"
        onLoaded: {
            if (root.panelTimingName === "queue") {
                win.panelOpenMeasured("queue", Date.now() - root.panelTimingStart)
                root.panelTimingName = ""
            }
        }
    }
    Connections {
        target: queueLoader.item
        // 面板里的关闭键 = 用户明确不想看它了：与 Esc 同一出口。
        function onCloseRequested() { root.dismissQueuePanel() }
    }

    // 进迷你时把覆盖面板收回：420×236 的小窗里，设置/媒体库面板会挤成一团，
    // 而且面板本来就要占整窗，留在迷你里等于什么都看不见。
    Connections {
        target: win
        // 从最小化/托盘回到窗口（4.3.3）：恢复瞬间光标还在任务栏那侧，没有 hover 事件，
        // 只等鼠标进来的话用户看到的是「窗口回来了但控制条一直不出现」。
        // 这里主动亮一次 chrome，与「窗口刚出现」这个事实对齐；之后的自动隐藏照常走计时器。
        function onRestoredFromMinimize() {
            // T-120：两条带各写自己的可见位，不再借聚合属性整窗翻（聚合已是派生，只读语义）。
            uiState.chromeTopVisible = true
            uiState.chromeBottomVisible = true
            if (root.hasFile)
                root.requestChromeReveal()
        }
        function onMiniModeChanged() {
            if (win.miniMode && root.panelName !== "")
                root.closePanel()
            // 刚进迷你给一次短亮相：小窗里第一时间就能看到在放哪一集（1.6.1 信息带）。
            if (win.miniMode)
                miniHead.flash()
        }
    }

    // 快捷键统一走 C++ ActionRegistry（40 个 P0 动作、平台键位、冲突检测）。
    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Escape) {
            // 迷你模式优先：小窗里唯一显眼的出口是底栏那个按钮，Esc 是肌肉记忆的备用出口。
            if (win.miniMode) {
                win.action("toggleMiniMode")
                event.accepted = true
                return
            }
            // 队列侧栏不再走 overlayPanel，Esc 必须显式认它，否则会直接跳去退全屏。
            // 队列这一档连开关一起关（见 dismissQueuePanel）：只收面板的话，鼠标蹭回右缘
            // 它又出来，用户读作「Esc 关不掉」。
            if (root.panelName === "queue")
                root.dismissQueuePanel()
            else if (root.panelName !== "")
                root.closePanel()
            else if (win.fullscreen)
                win.action("toggleFullscreen")
            event.accepted = true
            return
        }
        if (typeof actions !== "undefined" && actions.handleKey(event.key, event.modifiers))
            event.accepted = true
    }

    Connections {
        target: win
        function onUiActionRequested(name, value) {
            if (name === "openSettings") {
                root.openPanel("settings")
            } else if (name === "openLibrary") {
                root.openPanel("library")
            } else if (name === "closeLibrary") {
                // 媒体库被关闭时收回面板：留一个关掉的面板比不给入口更糟。
                if (root.panelName === "library")
                    root.closePanel()
            } else if (name === "openSeries") {
                // 截图用：进媒体库并钻到第一部剧，拍续播按钮。
                root.openPanel("library")
                const drill = function () {
                    const panel = libraryLoader.item as LibraryPanel
                    if (panel)
                        panel.openShotSeries()
                }
                if (libraryLoader.item)
                    drill()
                else
                    Qt.callLater(drill)
            } else if (name === "queueSourceShot") {
                // 截图用：把队列标成「来自媒体库的剧集」，拍只读来源条与接管出口。
                // 真实的剧集序列要连媒体服务器才有（本地单集不成序列），这台机上只能注入状态——
                // 拍的是形态与文案，不是「序列识别逻辑」的证据（那部分由 tst_playqueue 与 C++ 负责）。
                if (typeof queue !== "undefined")
                    queue.setSource("library", String(value || qsTr("示例剧集")))
                // 截图要的是「面板在屏幕上」这一稳定态，不能走开关（开关此刻可能是关的，
                // 一翻就成了「关面板」）。显式打开 + 把开关摆到「显示」，与真实用法一致。
                if (typeof prefs !== "undefined")
                    prefs.queuePinned = true
                root.showQueuePanel()
            } else if (name === "openSeason") {
                // 截图用：打开季菜单，拍下拉形态。
                const seasonPanel = libraryLoader.item as LibraryPanel
                if (seasonPanel)
                    seasonPanel.openShotSeasonMenu()
            } else if (name === "metaFilter" || name === "metaMenu") {
                // 截图用：value 形如 "genre=动画" / "genre" —— 停到「筛选生效中」或「下拉展开」那一屏。
                const metaPanel = libraryLoader.item as LibraryPanel
                if (!metaPanel) {
                    root.openPanel("library")
                }
                const applyMeta = function () {
                    const panel = libraryLoader.item as LibraryPanel
                    if (!panel)
                        return
                    const text = String(value || "")
                    const split = text.indexOf("=")
                    if (name === "metaFilter")
                        panel.openShotMetaFilter(split > 0 ? text.slice(0, split) : "", split > 0 ? text.slice(split + 1) : text)
                    else
                        panel.openShotMetaMenu(text)
                }
                if (libraryLoader.item)
                    applyMeta()
                else
                    Qt.callLater(applyMeta)
            } else if (name === "openStoragePage") {
                // 截图用：打开设置并翻到「存储」页，再把内容区滚到 value 指定的位置。
                root.openSettingsAt(6, Number(value || 0))
            } else if (name === "openSettingsPage") {
                // 截图用：value 形如 "2:220"（页号:滚动位置），页号见 SettingsPanel.pageKeys。
                const parts = String(value || "0").split(":")
                root.openSettingsAt(Number(parts[0] || 0), Number(parts[1] || 0))
            } else if (name === "openQueue") {
                root.openPanel("queue")
            } else if (name === "showQueue") {
                // 抓图/自动化专用：不看开关位，打开并钉住（见 showQueueForShot 的注释）。
                root.showQueueForShot()
            } else if (name === "importEqCurves") {
                // 走查用：按路径导入一份曲线文件并停在音频页，取「已导入 N 条」那行提示。
                prefs.importAudioEqCurvesFile(String(value))
                root.openSettingsAt(4, 360)
            } else if (name === "notice") {
                root.showToast(String(value))
            } else if (name === "openUrlDialog") {
                urlDialog.open()
            } else if (name === "showTrackMenu") {
                trackMenu.openFor(String(value))
            } else if (name === "showAspectMenu") {
                // 画面比例档位：三个布局的控制条都调这一个弹层，
                // 与音轨/字幕/章节菜单同一条路径（布局只发动作，不自己持有弹层）。
                aspectPopup.open()
            } else if (name === "searchSubtitles") {
                // 字幕搜索也走全局单件：布局与字幕菜单只发动作，自动化也能直接打开取图。
                subtitleSearch.open()
            } else if (name === "toggleCommandPalette") {
                // 命令面板：键位入口来自声明表（Ctrl+K），value 是可选初始查询。
                commandPalette.openWith(value === undefined ? "" : String(value))
            } else if (name === "paletteProbe") {
                // 取证探针（internal）：走面板自己的 move()/run()，拍选中移动与执行两态。
                commandPalette.probe(String(value))
            } else if (name === "checkUpdate") {
                // 走查钩子：直接触发一轮更新检查，取证时不必手点「检查更新」。
                if (typeof updater !== "undefined")
                    updater.checkForUpdates()
            } else if (name === "selectUpdateMirror") {
                // 走查钩子：按序号切换下载通道，验证代理镜像是否真的被用于下载。
                if (typeof updater !== "undefined")
                    updater.selectMirror(Number(value || 0))
            }
        }
        function onFullscreenChanged() {
            if (win.fullscreen) {
                // T-120：全屏时两条带各自收起，写分带位而不是聚合位。
                uiState.chromeTopVisible = false
                uiState.chromeBottomVisible = false
            }
        }
    }

    // 首帧前的不透明底色覆盖层：视频首帧就绪前，透明叠加层不会透出下层窗口（瞬态闪烁）。
    // 有文件时等 C++ 的 firstFrameReady（fileLoaded 后短延迟，或 1.5s 超时）再淡出；
    // 无文件时 150ms 后直接淡出露出界面（短到不会先闪一下空窗，又不会把冷启动拖长）。截图基线（backdrop 非空）不启用，避免影响取图。
    // 底色必须跟「遮罩底下是什么」一致（1.7 补）：遮罩压的是舞台，舞台无画面时跟界面明暗、
    // 有画面时黑场（见 Tokens.stageIdle / stageVideo 与 C++ 的 WindowController::updateStageColor）。
    // 以前这里固定 layerSolid，浅色主题冷启动是先闪一屏白再落到黑窗口。
    Rectangle {
        id: startupCover
        anchors.fill: parent
        color: root.hasFile ? tokens.stageVideo : tokens.stageIdle
        z: 1000000
        visible: root.backdrop.toString() === ""
        // 启动确定态：纯色遮罩本身让人不知道在等什么，120ms 后补一行状态文案。
        // 启动很快时这行还没来得及出现就已经淡出了，不会造成「闪一下字」。
        property bool showStatus: false
        // 慢启动：1.5s 还没露界面就不再只说「正在打开视频…」，而是报出文件名 + 一条不确定进度，
        // 让人知道程序在干活、等的是哪个文件（大文件/网络地址时尤其需要）。
        property bool slowOpen: false
        // 走查钩子（PALUNE_SHOT_HOLD_COVER）：冻住覆盖层，取证才拍得到首帧前那一屏。
        readonly property bool hold: typeof win !== "undefined" && win.holdStartupCover
        // 走查钩子（PALUNE_SHOT_PIN=no-cover）：取证时直接不要覆盖层。
        // 遮罩是启动过渡，像素基线判的是稳态配色；它在窗口被遮挡时靠渲染循环推进，
        // 连跑多场景时会停在半透明（实测夹 15.8% 黑幕，浅色面板读成 214 而不是 255）。
        readonly property bool pinSkip: typeof win !== "undefined" && win.shotPin("no-cover")
        function fadeOut() {
            // 一进这里就报告「界面要露出来了」：冷启动时长以这一下为准。
            if (typeof win !== "undefined")
                win.startupRevealStarted()
            if (hold) {
                // 取证时冻住遮罩，但仍标记「可抓图」，否则脚本会一直等下去。
                if (typeof win !== "undefined")
                    win.markStartupFaded()
                return
            }
            if (!visible || opacity <= 0)
                return
            fadeAnim.start()
            // 兜底收尾：淡出动画由渲染循环推进，窗口在后台或被完全遮挡时一帧都不走，
            // 遮罩就永久停在半透明（实测停在 0.158，整窗蒙灰 15.8%，浅色右栏底色读成 208
            // 而不是 247，被当成「配色回归」查了半天）。正常前台 240ms 就 onFinished 收过了，
            // 这条只在动画没跑起来时补一刀，遮罩不该是能永久挂在界面上的东西。
            coverGuard.restart()
        }
        Timer {
            id: coverGuard
            interval: 400
            repeat: false
            onTriggered: {
                if (!startupCover.visible)
                    return
                startupCover.opacity = 0
                startupCover.visible = false
                if (typeof win !== "undefined")
                    win.markStartupFaded()
            }
        }
        Column {
            anchors.centerIn: parent
            width: Math.min(tokens.emptyCardW, startupCover.width - tokens.space3XL * 4)
            spacing: tokens.spaceM
            opacity: startupCover.showStatus ? 1 : 0
            visible: opacity > 0
            Behavior on opacity {
                NumberAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "PALUNE"
                // 字色随遮罩底色走：遮罩压在黑场上（有文件）用浮层色，压在界面底色上
                // 用主题 accent——浅色主题下后者才是深字压浅底。
                color: root.hasFile ? tokens.floatAccent : tokens.accent
                font.pixelSize: tokens.fontBodyL
                font.letterSpacing: tokens.trackingL
                font.weight: Font.DemiBold
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                text: root.hasFile ? qsTr("正在打开视频…") : qsTr("正在准备…")
                color: root.hasFile ? tokens.floatOnMuted : tokens.textMuted
                font.pixelSize: tokens.fontSmall
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width
                visible: startupCover.slowOpen && root.currentFileName !== ""
                text: root.currentFileName
                color: root.hasFile ? tokens.floatOn : tokens.text
                font.pixelSize: tokens.fontSmall
                elide: Text.ElideMiddle
                horizontalAlignment: Text.AlignHCenter
            }
            // 不确定进度：从 0 到 1 的短条循环，不承诺百分比（首帧时间无法预估）。
            Item {
                anchors.horizontalCenter: parent.horizontalCenter
                width: parent.width * 0.7
                height: tokens.stroke * 2
                visible: startupCover.slowOpen
                clip: true
                Rectangle {
                    anchors.fill: parent
                    color: root.hasFile ? tokens.floatOnMuted : tokens.track
                    opacity: 0.22
                }
                Rectangle {
                    id: slowBar
                    height: parent.height
                    width: parent.width * 0.18
                    color: root.hasFile ? tokens.floatAccent : tokens.accent
                    NumberAnimation on x {
                        from: -slowBar.width
                        to: slowBar.parent.width
                        duration: tokens.durationSweep
                        loops: Animation.Infinite
                        running: startupCover.slowOpen
                        easing.type: tokens.easingSweep
                    }
                }
            }
        }
        Timer {
            interval: 120
            repeat: false
            running: startupCover.visible
            onTriggered: startupCover.showStatus = true
        }
        Timer {
            // 慢启动判定走「进程时钟 + 200ms 轮询」，不用 1500ms 一次性定时器。
            // 一次性长定时器在这条路径上不稳定：遮罩在离屏/不重绘的窗口里，QML 定时器与
            // 绑定重算会被压后，判定要么迟到要么干脆不生效（实测 300ms 会、1500ms 不会）。
            // 改用 StartupClock（main() 里 mark，只此一处）的进程时钟轮询后判定可靠；
            // 取证时抓图必须晚于 1500ms（见 run_experience_audit.ps1 的 K1 场景 delay）。
            // 轮询也顺带避开了把 root.hasFile 写进 running 绑定（那个绑定同样不重算）。
            interval: 200
            repeat: true
            running: startupCover.visible && !startupCover.slowOpen
            onTriggered: {
                if (typeof win !== "undefined" && win.startupElapsedMs() >= 1500)
                    startupCover.slowOpen = true
            }
        }
        NumberAnimation {
            id: fadeAnim
            target: startupCover
            property: "opacity"
            from: 1; to: 0
            duration: tokens.motionDur2
            easing.type: tokens.easingStandard
            easing.bezierCurve: tokens.easingStandardCurve
            onFinished: {
                startupCover.visible = false
                // 走查抓图要等这一下：半透明黑幕在的时候拍，整张图会蒙灰。
                if (typeof win !== "undefined")
                    win.markStartupFaded()
            }
        }
        // 截图基线（backdrop 非空）不启用覆盖层，直接标记就绪。
        Component.onCompleted: {
            if (root.backdrop.toString() !== "" && typeof win !== "undefined")
                win.markStartupFaded()
            if (pinSkip && typeof win !== "undefined") {
                opacity = 0
                visible = false
                win.markStartupFaded()
            }
        }
    }
    Timer {
        // 兜底轮询：C++ 侧 1.5s 就 emit firstFrameReady，但那一发可能在 QML 还没加载完时就发出
        // （窗口被遮挡 / 慢机时 QML 起得比 mpv 晚），Connections 挂上时信号已经过去，遮罩就永久
        // 停在首帧前的样子——实测 20s 时整窗仍蒙 15.8% 黑幕，浅色右栏底色读成 208 而不是 247，
        // 被当成「配色回归」查了两轮。所以这里按进程时钟再兜一层，遮罩不许永久挂着。
        // 用重复轮询而不是一次性定时器：遮罩的 visible 依赖 backdrop（设置项异步落地），
        // 一次性定时器会早退，之后遮罩又被重新挂上就永远不再淡出。
        interval: 150
        repeat: true
        running: startupCover.visible
        onTriggered: {
            if (typeof win === "undefined") {
                startupCover.fadeOut()
                return
            }
            const elapsed = win.startupElapsedMs()
            // 无文件：1.5s 露界面（那时还没文件就是空态）。有文件：2.5s 仍没收到首帧就自己收。
            if (!root.hasFile ? elapsed >= 1500 : elapsed >= 2500)
                startupCover.fadeOut()
        }
    }
    Connections {
        target: typeof win !== "undefined" ? win : null
        function onFirstFrameReady() { startupCover.fadeOut() }
    }

    // 设置独立窗打开时主窗压暗一档（2.2 窗口边界 C）。
    // 视频区是原生子窗，QML 压不住它——那一块由 C++ 走 mpv brightness（WindowController::applyBackdropDim），
    // 这层只压 QML 自己画的部分（顶栏、控制条、面板），两处合起来才是「整窗暗一档」。
    // 没有输入处理器：事件继续落到下面，不改变任何可达性。
    Rectangle {
        anchors.fill: parent
        z: 20
        visible: typeof win !== "undefined" && win.backdropDimmed
        color: tokens.backdropDim
    }

    // 播放内二级菜单：音轨 / 字幕 / 章节。布局按钮与右键菜单都走 showTrackMenu。
    TrackMenu {
        id: trackMenu
        // 菜单只发话，怎么显示归主窗：与其它提示共用同一条 toast（位置/时长都不用再对一遍）。
        onToast: function(text) { root.showToast(text) }
    }

    // 画面比例档位弹层：控制条按钮 → win.action("showAspectMenu") → 这里打开。
    AspectPopup {
        id: aspectPopup
    }

    // 字幕搜索：字幕菜单里的「在线搜索…」打开（本地目录 + OpenSubtitles）。
    SubtitleSearch {
        id: subtitleSearch
    }

    // 命令面板：Ctrl+K（动作 toggleCommandPalette）打开。
    // value 可带一段初始查询，取证时用 --ui-actions "toggleCommandPalette:字幕" 直接拍筛选态。
    CommandPalette {
        id: commandPalette
        solidBackdrop: !root.hasFile
    }

    // 打开路径或地址：Ctrl+U 或右键菜单进入。既收网络地址，也收本地文件/文件夹路径
    // （一行一个，可以用资源管理器「复制为路径」直接粘进来）。
    Dialog {
        id: urlDialog
        parent: Overlay.overlay
        anchors.centerIn: parent
        modal: true
        width: 520
        padding: tokens.spaceXXL
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
        background: Rectangle {
            color: tokens.layerPopover
            radius: tokens.radiusL
            border.width: tokens.stroke
            border.color: tokens.statePressed
        }
        contentItem: Column {
            spacing: tokens.spaceL
            Text {
                text: qsTr("打开路径或地址")
                color: tokens.text
                font.pixelSize: tokens.fontSubtitle
                font.weight: Font.DemiBold
            }
            TextField {
                id: urlField
                width: parent.width
                placeholderText: qsTr("文件夹路径或网络地址…")
                color: tokens.text
                placeholderTextColor: tokens.borderStrong
                selectByMouse: true
                font.pixelSize: tokens.fontBodyL
                background: Rectangle {
                    color: tokens.stateRest
                    radius: tokens.radiusS
                    border.width: tokens.stroke
                    border.color: urlField.activeFocus ? tokens.accentBorder : tokens.stateHover
                }
                onAccepted: {
                    win.openPathOrUrl(text)
                    urlDialog.close()
                }
            }
            Text {
                width: parent.width
                text: qsTr("本地文件、文件夹或网络地址都可以；一行一个。文件夹会连同子文件夹一起收进队列。")
                color: tokens.textMuted
                font.pixelSize: tokens.fontCaption
                wrapMode: Text.Wrap
            }
            Row {
                spacing: tokens.spaceM
                anchors.right: parent.right
                PillButton {
                    label: qsTr("取消")
                    onClicked: urlDialog.close()
                }
                PillButton {
                    label: qsTr("打开")
                    highlighted: true
                    enabled: urlField.text.trim() !== ""
                    onClicked: {
                        win.openPathOrUrl(urlField.text)
                        urlDialog.close()
                    }
                }
            }
        }
        onOpened: {
            urlField.text = ""
            urlField.forceActiveFocus()
        }
    }

    // 走查钩子（PALUNE_SHOT_PIN=abloop）：A-B 循环「循环中」那一屏没法靠一次按键拍到——
    // 一键三段，第二次按键要求终点在起点之后，所以必须先把位置拉开再按下一次。
    // 这里替人做三步：设起点 → 跳到 45 秒 → 设终点，之后状态带与控制条溢出菜单都会报「循环中」。
    Timer {
        interval: 2500
        running: typeof win !== "undefined" && win.shotPin("abloop")
        onTriggered: {
            win.action("abLoopCycle")
            abLoopSeek.restart()
        }
    }
    Timer {
        id: abLoopSeek
        interval: 600
        running: false
        onTriggered: {
            win.action("seekTo", 45)
            abLoopSetEnd.restart()
        }
    }
    Timer {
        id: abLoopSetEnd
        interval: 600
        running: false
        onTriggered: win.action("abLoopCycle")
    }
}
