import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import QtQuick.Window
import "tokens"
import "components"
import "components/NameText.js" as NameText
import "components/Dock.js" as Dock
import "components/TimeText.js" as TimeText

// 播放队列（shell 层，不属于任何布局）。
// A/B/C 共用同一个入口：右键菜单「播放队列…」、Ctrl+Shift+Q、A/C 工具栏「队列」按钮。
// 数据源：PlayQueue（configDir/queue.json 自动持久化）。
//
// 形态（4.3.0）：右侧**浮起卡片**或**贴右缘通高列**，两档**都让位**——
// 打开时顶栏与控制条右侧一律收窄，队列永远落在自己的列里，不再压在播放控制上。
// 档位判定在 components/Dock.js（`ui.panelDock`：auto / float / squeeze）。
    // 悬浮时盖在画面之上、不挤压视频；挤压时列宽由壳层统一下发，视频与控制条一起左收。
// 演进记录：1.0.0 是"整窗 scrim + 居中 760×620 卡"（用户：弹窗挡在视频前面，坏设计）；
// 1.0.1 改成"停靠侧栏 + 挤压画面"，但面板本身不是全高，让位之后画面右缘多出一条
// 与画面内容无关的空带，读起来别扭（用户 2026-12-17 反馈）。最终形态是浮窗：
// 面板只占自己那块，画面保持整幅；固定(pin)后常驻，未固定时点面板以外任意处收起。
Item {
    id: queuePanel
    objectName: "queuePanel"
    signal closeRequested()

    readonly property QtObject tokens: Tokens

    // 图标统一从这里取，避免 20 处重复写 qrc 前缀。
    readonly property string iconBase: "qrc:/resources/icons/"

    readonly property bool hasItems: typeof queue !== "undefined" && queue.items.length > 0
    property bool confirmClear: false
    readonly property bool pinned: typeof prefs !== "undefined" && prefs.queuePinned
    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    readonly property bool watchEnabled: typeof prefs !== "undefined" && prefs.queueWatchEnabled
    readonly property int watchFolders: typeof prefs !== "undefined" && prefs.queueWatchFolders
                                       ? prefs.queueWatchFolders.length : 0

    // 列宽一律走令牌（不在这里夹窗口比）：chrome 让位、画面内缩、面板宽度三处
    // 必须用同一个数，任何一处自己夹就会在列边上多出一条错位带。
    readonly property string themeId: typeof themeRegistry !== "undefined" ? themeRegistry.currentTheme : "A"
    readonly property string dockMode: Dock.queueMode(typeof prefs !== "undefined" ? prefs.panelDock : "auto",
                                                      queuePanel.themeId)
    readonly property bool cardMode: queuePanel.dockMode === "float"
    // 来源标记（4.6.1 起只是标记，不再锁编辑）：从媒体库的剧集序列起播时，
    // 队列会自称「来自 X」。4.3.0 时它同时锁掉增删排序，理由是「两份顺序会打架」，
    // 代价是「想挪一集、删条花絮都做不到」——那比两份顺序更碍事，所以 4.6.1 起放行编辑，
    // 标记留在条上说明「这份顺序最初从哪来」，按钮只负责把标记摘掉。
    readonly property bool fromLibrary: typeof queue !== "undefined" && queue.readOnly
    readonly property string sourceTitle: typeof queue !== "undefined" ? queue.sourceTitle : ""

    // ---- 多选与拖拽（4.6.1 / T-28）----
    // 选中集合用 path 当键：index 会随增删整体前移，用 index 存选中会在删一条后选错行。
    property var selection: ({})
    property int selectionAnchor: -1
    property int dragFrom: -1
    property int dropTo: -1

    function isSelected(path) {
        return queuePanel.selection[String(path)] === true
    }

    function selectedIndexes() {
        const items = (typeof queue !== "undefined") ? queue.items : []
        const indexes = []
        for (let i = 0; i < items.length; ++i) {
            if (queuePanel.selection[String(items[i].path)] === true)
                indexes.push(i)
        }
        return indexes
    }

    function selectionCount() {
        return queuePanel.selectedIndexes().length
    }

    function selectOnly(index) {
        const items = (typeof queue !== "undefined") ? queue.items : []
        if (index < 0 || index >= items.length)
            return
        const next = ({})
        next[String(items[index].path)] = true
        queuePanel.selection = next
        queuePanel.selectionAnchor = index
    }

    function toggleSelect(index) {
        const items = (typeof queue !== "undefined") ? queue.items : []
        if (index < 0 || index >= items.length)
            return
        const next = ({})
        for (const key in queuePanel.selection) {
            if (queuePanel.selection[key] === true)
                next[key] = true
        }
        const key = String(items[index].path)
        if (next[key] === true)
            delete next[key]
        else
            next[key] = true
        queuePanel.selection = next
        queuePanel.selectionAnchor = index
    }

    function selectRange(index) {
        const items = (typeof queue !== "undefined") ? queue.items : []
        if (index < 0 || index >= items.length)
            return
        const from = queuePanel.selectionAnchor >= 0 ? queuePanel.selectionAnchor : index
        const lo = Math.min(from, index)
        const hi = Math.max(from, index)
        const next = ({})
        for (let i = lo; i <= hi; ++i)
            next[String(items[i].path)] = true
        queuePanel.selection = next
    }

    function clearSelection() {
        if (queuePanel.selectionCount() === 0 && queuePanel.selectionAnchor === -1)
            return
        queuePanel.selection = ({})
        queuePanel.selectionAnchor = -1
    }

    function deleteSelected() {
        const indexes = queuePanel.selectedIndexes()
        if (indexes.length === 0)
            return
        queuePanel.clearSelection()
        queue.removeMany(indexes)
    }

    // 落点换算：把列表内的 y 换成「插入到 items 的第几个下标之前」。
    // 组头也占行，所以按 rows 逐行累计高度，遇到组头只推进累计值、不推进 items 下标。
    function dropIndexAt(listY) {
        if (typeof queue === "undefined")
            return -1
        const rowsData = queuePanel.rows
        let itemsIdx = 0
        let acc = 0
        for (let r = 0; r < rowsData.length; ++r) {
            const h = rowsData[r].kind === "header" ? tokens.rowH : tokens.rowHL
            const mid = acc + h / 2
            if (listY < mid)
                return { index: rowsData[r].kind === "item" ? rowsData[r].index : itemsIdx,
                         lineY: acc }
            if (rowsData[r].kind === "item")
                itemsIdx = rowsData[r].index + 1
            acc += h + queueList.spacing
        }
        return { index: itemsIdx, lineY: acc }
    }

    function beginDrag(index, listY) {
        queuePanel.dragFrom = index
        queuePanel.updateDrop(listY)
    }

    function updateDrop(listY) {
        const hit = queuePanel.dropIndexAt(listY)
        if (!hit)
            return
        queuePanel.dropTo = hit.index
    }

    function endDrag(commit) {
        const from = queuePanel.dragFrom
        const to = queuePanel.dropTo
        queuePanel.dragFrom = -1
        queuePanel.dropTo = -1
        if (!commit || from < 0 || to < 0)
            return
        // dropTo 是「插到第 to 个之前」；落点在自身之后时，移走后原位置空出来，目标要减 1。
        const target = to > from ? to - 1 : to
        if (target !== from)
            queue.moveTo(from, target)
    }

    // 走查钩子（PALUNE_SHOT_QUEUE_SELECT / _DRAG）：把「选中了哪几行、插入线在哪」钉住，
    // 否则多选态和拖动中态只能人手进入，截图通道永远拍不到。
    // 依赖 items 数量变化重跑：队列在这一轮里可能刚被灌进条目。
    readonly property int shotItemCount: (typeof queue !== "undefined") ? queue.count : 0
    Component.onCompleted: queuePanel.applyShotHooks()
    onShotItemCountChanged: queuePanel.applyShotHooks()

    function applyShotHooks() {
        if (typeof win === "undefined" || typeof queue === "undefined")
            return
        const sel = win.shotQueueSelect()
        if (sel !== "") {
            const next = ({})
            const parts = String(sel).split(",")
            for (let i = 0; i < parts.length; ++i) {
                const idx = parseInt(parts[i], 10)
                if (!isNaN(idx) && idx >= 0 && idx < queue.count)
                    next[String(queue.items[idx].path)] = true
            }
            queuePanel.selection = next
            if (parts.length > 0)
                queuePanel.selectionAnchor = parseInt(parts[0], 10)
        }
        const drag = win.shotQueueDrag()
        if (drag !== "") {
            const parts = String(drag).split(",")
            const from = parseInt(parts[0], 10)
            const to = parseInt(parts[1], 10)
            if (!isNaN(from) && !isNaN(to) && from >= 0 && from < queue.count) {
                queuePanel.dragFrom = from
                queuePanel.dropTo = Math.max(0, Math.min(to, queue.count))
            }
        }
    }
    readonly property int columnWidth: Dock.columnWidth(tokens, width, queuePanel.compact)
    // 卡片档离开窗缘的那条缝。**唯一来源**：rightMargin / y / usableHeight 三处都读它。
    //
    // T-101：扣的缝必须与 `dock.y` 用的是同一个。以前这里是 `spaceM * 2`
    // 而定位用的是 `spaceXS`——T-79 把卡片缝从 8 收到 4 时只改了定位，扣减没跟上，
    // 于是 A（卡片档）上缝 4、下缝 12，用户一眼看出「底部间距明显不一样」。
    //
    // T-108：缝还要看**有没有画面**。空态时舞台是 `stageIdle`（浅色 #eceef2），
    // 面板面是 `layerPopover`（#ffffff），缝里露出那条浅灰与面板只差 18 级——
    // 实机读作「描边外面还有一圈白底」（空态 A 右缘逐像素：白 255 → 描边 177 → 缝 236,238,242×8）。
    // 有画面时缝里是 `stageVideo`（#0b0c10），面板浮在黑边上才对。
    // 所以：没有画面可浮的时候不浮——缝收 0，面板就是窗口的一部分，没有"外面"可露。
    //
    // 同一批把有画面时的缝从 spaceXS 恢复到 spaceM：T-79 为了「有画面时也看见弧」
    // 把缝一路收到 4，卡片贴得离窗缘太近，读起来就是「控制栏、面板的间距全被去掉了」。
    // 缝与弧本来就是两件事（T-95 已定弧只取窗口圆角），缝该给回 8。
    readonly property int dockInset: queuePanel.cardMode && root.hasFile ? tokens.spaceM : 0
    // 两档都通高（chrome 已让开，队列不再需要躲顶栏与控制条）；卡片档再扣掉上下两条缝。
    readonly property int usableHeight: Math.max(0, height - queuePanel.dockInset * 2)
    // 矮窗口里「最近打开」会把队列本体挤没：低于 520（≈4 行队列 + 组头 + 最近区标题）
    // 就先让位给队列条目。320 / 420 两档都实测过：640 高的窗口里队列只剩三行多，
    // 末行被裁成半截、还多出一条几乎不动的滑块，比看不到"最近打开"更难看。
    readonly property bool showRecent: usableHeight >= tokens.bpShort

    // ---- 按文件夹分组 ----
    // 条目在 queue.json 里的顺序是"加入顺序"，用户真正想按片源找片（一部剧一个目录），
    // 所以列表按来源文件夹切段；分组只影响展示，播放/上移下移/移除仍用原始 index。
    function folderKey(path) {
        const value = String(path || "")
        if (value.indexOf("://") >= 0) {
            const cut = value.indexOf("://")
            const rest = value.slice(cut + 3)
            const slash = rest.indexOf("/")
            return "net:" + (slash > 0 ? rest.slice(0, slash) : rest)
        }
        const normalized = value.replace(/\\/g, "/")
        const pos = normalized.lastIndexOf("/")
        return pos > 0 ? normalized.slice(0, pos) : "local:"
    }

    function folderLabel(key) {
        if (key.indexOf("net:") === 0)
            return qsTr("网络地址 · %1").arg(key.slice(4))
        if (key === "local:")
            return qsTr("本地文件")
        const name = key.slice(key.lastIndexOf("/") + 1)
        return name === "" ? key : name
    }

    // 列表里显示的名字：去掉视频容器后缀。
    // 队列条目的 name 是原始文件名（队列数据源只存路径），带 .mp4 / .mkv 上屏等于把
    // 「这是文件」而不是「这是哪一集」先说了一遍；同一部剧在媒体库有缩略图与标题、
    // 到队列只剩一串带后缀的文件名，两处读起来不像同一个产品。
    // 规则收在 components/NameText.js：空态的「继续上次」也要用同一口径，
    // 两处各写一份迟早会走岔（同屏一个带 .mkv、一个不带）。
    function displayName(value) {
        return NameText.displayName(value)
    }

    // 这一条的时长：只认本机观看历史里记过的那个值（播过才有），没播过留空。
    // 不为了填一列去挨个打开 40 个文件——那是拖一次目录就要预扫全片的代价。
    // 读一次 watchHistoryCount 是为了让绑定挂上依赖：某个文件第一次被记进历史
    // （或时长从无到有）时这一列要自己补上，不能等下次重开面板。
    function durationLabel(path) {
        if (typeof library === "undefined")
            return ""
        const revision = library.watchHistoryCount
        return revision >= 0 ? TimeText.clockOrEmpty(library.localKnownDuration(path)) : ""
    }

    readonly property var rows: {
        // 依赖：queue.items / queue.count（PlayQueue 变更只发 changed）。
        const items = (typeof queue !== "undefined") ? queue.items : []
        const buckets = ({})
        const order = []
        for (let i = 0; i < items.length; ++i) {
            const key = folderKey(items[i].path)
            if (!buckets[key]) {
                buckets[key] = []
                order.push(key)
            }
            buckets[key].push(i)
        }
        // T-81：只有一个来源目录时不切段。
        // 组头是 30px 的一整行，只为说一句「这些文件都在同一个目录」——单目录队列
        // （最常见的形态：打开一个目录、点「+」加几个片）等于白吃一行，还让第一集
        // 不在列表顶端。多目录才值得分段，那时它才是导航而不是噪声。
        const grouped = order.length > 1
        const list = []
        for (let g = 0; g < order.length; ++g) {
            const key = order[g]
            if (grouped)
                list.push({ kind: "header", folder: key, label: folderLabel(key),
                            count: buckets[key].length, index: -1, name: "", path: "",
                            display: "", current: false })
            for (let k = 0; k < buckets[key].length; ++k) {
                const index = buckets[key][k]
                // 两种行都带齐全部字段：缺字段会让 Text 拿到 undefined，
                // qmllint 不报、运行时表现为空字符串或 "undefined" 上屏（老账）。
                list.push({ kind: "item", folder: key, label: "", count: 0, index: index,
                            name: items[index].name, path: items[index].path,
                            display: queuePanel.displayName(items[index].name),
                            current: queue.currentIndex === index })
            }
        }
        return list
    }

    // 当前项在展示列表里的行号（组头占行，不能直接用队列 index 去定位）。
    function rowIndexOfQueue(index) {
        const list = queuePanel.rows
        for (let i = 0; i < list.length; ++i) {
            if (list[i].kind === "item" && list[i].index === index)
                return i
        }
        return -1
    }

    // T-81：当前项换人就把列表跟过去。
    // 之前只有人手滚动才有机会看到当前行：自动下一集、点「下一集」、从媒体库开片之后，
    // 高亮行不在视口里，用户的第一反应是「没切过去」。positionViewAtIndex(Contain)
    // 只在行完全出界时才滚，行已可见时不抖动。
    function followCurrent() {
        if (typeof queue === "undefined" || typeof queueList === "undefined" || !queueList)
            return
        const row = rowIndexOfQueue(queue.currentIndex)
        if (row >= 0)
            queueList.positionViewAtIndex(row, ListView.Contain)
    }

    Connections {
        target: typeof queue !== "undefined" ? queue : null
        function onChanged() { queuePanel.followCurrent() }
    }

    // 两档都是「通高的列」，差的只是材料：卡片 = 四周留一条缝的浮起卡片，
    // 通高列 = 贴死窗缘。**外框口径两档一致**（1px 环，颜色 borderStrong，与控制条同源）。
    //
    // T-79：卡片档的「缝」与「圆角」是一对，不能各自取值——同心要求
    //     卡片圆角 = 窗口圆角 − 缝
    // 以前缝取 spaceM(8)，A 皮肤（窗口圆角 12）只剩 4px 弧：屏上读作直角，
    // 用户实测「描边的圆角呢？」。现在卡片档的缝取 spaceXS(4)，圆角随之成为
    // A=8 / B=4 / C=14，圆心仍然重合（间隙处处等于 4）。通高列内缩 0，圆角即窗口圆角。
    //
    // T-108：缝还要看有没有画面（见 `dockInset` 的说明）——空态舞台是浅色，
    // 缝里那条浅灰在实机上就是「描边外面还有一圈白底」，所以空态不浮、缝收 0。
    //
    // 卡片档是浮在画面上的独立卡：四角都取窗口圆角，左右一致。
    // 4.3.5 的「左缘两角必须是直角」只适用于贴窗通高列（画面与列是同一条连续表面），
    // 但旧实现把 clip 与左移一刀切到两档，导致浮起卡片左侧永远露出直角。
    // 现在只对 squeeze 档裁掉左半弧；float 档外框留在容器内，四个角都画完整圆弧。
    //
    // T-78：改成「外框色矩形 + 内面矩形」的嵌套画法，而不是给卡面加 border。
    // 为什么：border 只画在卡面自己的矩形上，卡面左移一个 radius 被裁之后左缘那 1px 一起没了，
    // 于是 beta1 我补了一条独立左线（T-76）——结果是四条边颜色/宽度的来源不统一，
    // 用户一眼看出「右侧面板的描边和控制条不一样」。嵌套法只有一条口径：
    // 外层那圈 1px 就是描边，左缘被裁剩的那一列 1px 也来自同一层，四边天然同色同宽。
    Item {
        id: dock
        objectName: "queueDock"
        width: queuePanel.columnWidth
        height: queuePanel.usableHeight
        anchors.right: parent.right
        anchors.rightMargin: queuePanel.dockInset
        y: queuePanel.dockInset
        // 贴窗通高列要裁掉左半弧；浮起卡片四角完整圆角，不裁。
        clip: true

        // 外框层：整块填 borderStrong，内面盖在它上面留出 1px，露出来的那圈就是描边。
        // 卡片档留在容器内四角全圆；只有通高列向左多移一个 radius 再由容器裁掉。
        Rectangle {
            id: dockRing
            objectName: "queueDockRing"
            x: queuePanel.cardMode ? 0 : -radius
            width: dock.width + (queuePanel.cardMode ? 0 : radius)
            height: dock.height
            // 圆角取窗口圆角本身（4.9.0-beta10 T-95）：面板贴着窗缘，弧就该跟窗口同大小。
            // 旧算式「窗口圆角 − 缝」在两档都给不出能看见的弧——通高列是 8 − 0 = 8（对），
            // 卡片档是 8 − 4 = 4，2x 屏上只有 8 个设备像素，读出来就是直角
            // （用户原话「右侧面板的圆角，现在都变成直角了」）。缝只决定面板离窗缘多远，
            // 不参与弧的大小；也不再会出现「缝一大、弧被夹成 0」的塌陷。
            radius: win.windowRadius
            color: tokens.borderStrong
        }

        // 内面：**相对容器**四边各让出 stroke，而不是相对外框。
        // 为什么：外框整体左移了 radius，若内面跟着外框算坐标，内面会盖住被裁剩的那一列，
        // 左缘的 1px 就又没了（T-76 当初补独立竖线正是这个原因）。按容器算，左缘那列就
        // 稳稳是外框色，四边同源。
        Rectangle {
            objectName: "queueDockFace"
            x: tokens.stroke
            y: tokens.stroke
            width: dock.width - tokens.stroke * 2
            height: dock.height - tokens.stroke * 2
            // 内圆角跟着外框减 stroke，1px 环才等宽（含右上/右下两段弧）。
            radius: Math.max(0, dockRing.radius - tokens.stroke)
            // 必须不透明：layerCard 带 95% 透明度，视频亮部会从下面透上来，
            // 实机表现为条目文字后面有影子、长列表整体发花。队列走 layerPopover（不透明）。
            color: tokens.layerPopover
        }

        // 卡片自身吃掉全部鼠标操作（左/右/中/侧键、双击、滚轮）：不吃的话会落到下层视频层，
        // 变成"点队列却暂停了播放"或"在面板上滚轮调了音量"。
        PanelInputShield { anchors.fill: parent }

        // 面板本体悬停（4.9.0 T-105）：开关开着时，指针离开这一块矩形就按队列延迟收起。
        // 这里只上报事实，不收不收由 QueueDock.shouldShow 判——面板自己决定「我该不该关」
        // 就会出现「面板以为该关、壳层以为该留」的两份判断。
        HoverHandler {
            blocking: false
            onHoveredChanged: {
                if (typeof uiState !== "undefined")
                    uiState.queuePanelHovered = hovered
            }
        }

        ColumnLayout {
            anchors.fill: parent
            // 两档同一套内距（chrome 已让位，不再需要躲顶栏）。
            anchors.topMargin: tokens.spaceL
            anchors.leftMargin: tokens.spaceL
            anchors.rightMargin: tokens.spaceL
            anchors.bottomMargin: tokens.spaceL
            spacing: tokens.spaceM

            // 标题行：标题 + 自动显示开关 + 关闭（4.9.0 T-105 改了这两个按钮的语义）。
            // 图钉现在是「自动显示」开关，与控制栏那个队列按钮是同一个开关位，两处同步；
            // 以前它表达的是「钉住常驻」，而面板现在开着也会自己收，那个说法已经不准了。
            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceXS

                Text {
                    Layout.fillWidth: true
                    text: qsTr("播放队列 %1").arg(queue.count)
                    color: tokens.accent
                    font.pixelSize: tokens.fontSubtitle
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                IconButton {
                    objectName: "queuePin"
                    label: queuePanel.pinned ? qsTr("自动显示已开（点此关闭）")
                                             : qsTr("开启自动显示（鼠标到右缘弹出）")
                    icon: queuePanel.iconBase + "pin.svg"
                    active: queuePanel.pinned
                    actionId: "queuePin"
                    onClicked: prefs.queuePinned = !prefs.queuePinned
                }
                IconButton {
                    objectName: "queueClose"
                    label: qsTr("关闭")
                    icon: queuePanel.iconBase + "close.svg"
                    actionId: "closeQueue"
                    onClicked: queuePanel.closeRequested()
                }
            }

            // 来源条（4.6.1 起只是标记）：说清这份顺序从哪来，并留一个带字的出口。
            // 4.3.0 时这条同时是「为什么不能改」的解释条；既然不再锁编辑，
            // 文案就从「只读」改成「仍可编辑」，否则界面在骗人。
            Rectangle {
                objectName: "queueSourceBar"
                visible: queuePanel.fromLibrary
                Layout.fillWidth: true
                implicitHeight: sourceRow.implicitHeight + tokens.spaceS * 2
                radius: tokens.radiusM
                color: tokens.stateRow

                RowLayout {
                    id: sourceRow
                    anchors.fill: parent
                    anchors.leftMargin: tokens.spaceS
                    anchors.rightMargin: tokens.spaceS
                    spacing: tokens.spaceS

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 0
                        Text {
                            Layout.fillWidth: true
                            text: queuePanel.sourceTitle.length > 0
                                  ? qsTr("来自媒体库 · %1").arg(queuePanel.sourceTitle)
                                  : qsTr("来自媒体库")
                            color: tokens.text
                            font.pixelSize: tokens.fontS
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("顺序最初按剧集排，现在可以随意增删和拖动")
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontSmall
                            elide: Text.ElideRight
                        }
                    }
                    PillButton {
                        objectName: "queueAdopt"
                        // 4.8.0（T-14）：出口从纯图标换成带字胶囊。它换的是「队列的来源语义」，
                        // 一个 edit 图标加悬停提示太轻，不悬停没人知道点下去会发生什么；
                        // 文案说人话，不用「摘掉来源标记」这种内部术语。
                        label: qsTr("改为我的顺序")
                        actionId: "queueAdopt"
                        onClicked: queue.adoptManual()
                    }
                }
            }

            // 动作行：加/排序/存/取 + （启用监控时）同步 +（多选时）删除选中。
            // 4.6.1 起不再因来源是媒体库而整行隐掉——队列处处可编辑，动作行必须一直在。
            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceXS

                IconButton {
                    label: qsTr("添加文件到队列")
                    icon: queuePanel.iconBase + "plus.svg"
                    actionId: "addToQueue"
                    onClicked: win.action("addToQueue")
                }
                IconButton {
                    label: qsTr("按名称排序")
                    icon: queuePanel.iconBase + "sort.svg"
                    onClicked: queue.sortByName()
                }
                IconButton {
                    label: qsTr("保存队列…（m3u8 可给别的播放器用）")
                    icon: queuePanel.iconBase + "save.svg"
                    actionId: "saveQueue"
                    onClicked: win.action("saveQueue")
                }
                IconButton {
                    label: qsTr("载入队列…（m3u8 / m3u / json）")
                    icon: queuePanel.iconBase + "load.svg"
                    actionId: "loadQueue"
                    onClicked: win.action("loadQueue")
                }
                Item { Layout.fillWidth: true }
                IconButton {
                    visible: queuePanel.watchEnabled
                    label: qsTr("立即同步监控目录（%1 个）").arg(queuePanel.watchFolders)
                    icon: queuePanel.iconBase + "sync.svg"
                    onClicked: win.syncQueueFolders()
                }
                IconButton {
                    visible: queuePanel.hasItems && !queuePanel.confirmClear
                    label: qsTr("清空队列")
                    icon: queuePanel.iconBase + "trash.svg"
                    danger: true
                    onClicked: queuePanel.confirmClear = true
                }
            }

            // 多选条：选中了就单独占一条，写明选了几项 + 删除 + 取消。
            // 不放回动作行：那里已经有一个「清空队列」的垃圾桶，两个同款图标并排，
            // 点错一个是不可逆的（删 3 条 vs 清全队）。文案在这里比图标明确。
            Rectangle {
                objectName: "queueSelectionBar"
                visible: queuePanel.selectionCount() > 0
                Layout.fillWidth: true
                implicitHeight: selRow.implicitHeight + tokens.spaceS * 2
                radius: tokens.radiusM
                color: tokens.stateRow

                RowLayout {
                    id: selRow
                    anchors.fill: parent
                    anchors.leftMargin: tokens.spaceS
                    anchors.rightMargin: tokens.spaceXS
                    spacing: tokens.spaceXS

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("已选 %1 项").arg(queuePanel.selectionCount())
                        color: tokens.text
                        font.pixelSize: tokens.fontS
                        elide: Text.ElideRight
                    }
                    PillButton {
                        objectName: "queueDeleteSelected"
                        label: qsTr("删除")
                        danger: true
                        onClicked: queuePanel.deleteSelected()
                    }
                    PillButton {
                        objectName: "queueClearSelection"
                        label: qsTr("取消选择")
                        onClicked: queuePanel.clearSelection()
                    }
                }
            }

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }

            Text {
                visible: !queuePanel.hasItems
                Layout.fillWidth: true
                text: qsTr("队列为空：打开文件、拖入多个文件，或点「+」添加")
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                wrapMode: Text.Wrap
            }

            // 列表：外面这层 Item 只负责把「至少 3 行高」的 Layout 约束传给 ListView，
            // 不画任何东西（插入线在行内画，见 delegate 里的 queueDropLine）。
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true
                // 队列本体不许被下面的「监控中 / 最近打开」挤没：至少留 3 行高度，
                // 否则 1000×640 下最后一行被裁成半截、而且没有任何"这里还能滚"的线索。
                Layout.minimumHeight: tokens.rowH * 3

                ListView {
                    id: queueList
                    objectName: "queueList"
                    anchors.fill: parent
                    clip: true
                    model: queuePanel.rows
                    spacing: tokens.spaceHair

                    // 可滚动必须有可见线索：浮窗没有滚动条时，用户会以为列表就是这么短。
                    // Basic 样式的默认滑块在深色底上几乎看不见，这里自己给 contentItem 上色。
                    ScrollBar.vertical: ScrollBar {
                        id: queueScroll
                        width: tokens.spaceM
                        policy: queueList.contentHeight > queueList.height
                                ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                        contentItem: Rectangle {
                            implicitWidth: tokens.spaceXS
                            radius: tokens.spaceXS / 2
                            color: queueScroll.pressed ? tokens.textMuted : tokens.borderStrong
                        }
                    }

                    delegate: Item {
                    id: rowItem
                    required property var modelData
                    required property int index
                    // 有滚动条时把行宽让出那条 8px，否则组头的条目数会被滑块压住（实测）。
                    width: queueList.width - (queueList.contentHeight > queueList.height
                                              ? tokens.spaceM : 0)
                    height: modelData.kind === "header" ? tokens.rowH : tokens.rowHL

                    // 文件夹组头：目录名 + 条目数，右侧一条细线把组与组分开。
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: tokens.spaceXS
                        anchors.rightMargin: tokens.spaceXS
                        spacing: tokens.spaceXS
                        visible: rowItem.modelData.kind === "header"

                        TintedIcon {
                            // 组头在 RowLayout 里：尺寸必须走 Layout.preferred*，直接写 width/height
                            // 会和定位器打架（qmllint Quick.layout-positioning）。
                            Layout.preferredWidth: tokens.iconM
                            Layout.preferredHeight: tokens.iconM
                            size: tokens.iconM
                            source: queuePanel.iconBase + "folder.svg"
                            iconOpacity: 0.6
                        }
                        Text {
                            Layout.fillWidth: true
                            // 条目行没有 label：按 kind 取，避免 undefined 赋给 QString。
                            text: rowItem.modelData.kind === "header" ? rowItem.modelData.label : ""
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontCaption
                            font.letterSpacing: tokens.trackingS
                            // T-81：组头是目录名，尾巴才是区分点（同一部剧的
                            // 「Season 1 / Season 2」），省略中段等于默认它们同名。
                            elide: Text.ElideRight
                        }
                        Text {
                            text: rowItem.modelData.kind === "header" ? rowItem.modelData.count : ""
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                        }
                    }

                    Rectangle {
                        id: queueRow
                        anchors.fill: parent
                        visible: rowItem.modelData.kind === "item"
                        radius: tokens.radiusS
                        color: rowItem.modelData.current ? tokens.selFill
                                                         : (queueHover.containsMouse ? tokens.stateRow : "transparent")
                        // 多选：选中的行加一圈细描边。不能用 selFill——那是「正在播」的底色，
                        // 两者叠在同一行就分不清「选中要删」和「正在播」。
                        border.width: queuePanel.isSelected(rowItem.modelData.path) ? tokens.stroke : 0
                        border.color: tokens.accent
                        opacity: queuePanel.dragFrom === rowItem.modelData.index ? 0.45 : 1.0

                        // 当前项左侧标记条：靠一条 2px 的边标，而不是在标题里塞「▶ 」。
                        // 塞进文字会让当前行整行右移十几像素，扫列表时行首参差。
                        Rectangle {
                            id: currentBar
                            visible: rowItem.modelData.current
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceXS
                            anchors.verticalCenter: parent.verticalCenter
                            width: tokens.spaceHair
                            height: parent.height - tokens.spaceM
                            color: tokens.accent
                        }

                        // 播放态图标槽位：常驻占位（不论当前与否），文字起点因此对齐。
                        Item {
                            id: playSlot
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            width: tokens.iconM
                            height: tokens.iconM

                            TintedIcon {
                                anchors.centerIn: parent
                                visible: rowItem.modelData.current
                                size: tokens.iconS
                                source: queuePanel.iconBase + "play.svg"
                            }
                        }

                        Text {
                            id: rowTitle
                            anchors.left: playSlot.right
                            anchors.leftMargin: tokens.spaceS
                            anchors.right: rowDuration.visible ? rowDuration.left : parent.right
                            anchors.rightMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            // 组头行没有 name：按 kind 取，避免 undefined 赋给 QString。
                            text: rowItem.modelData.kind === "item" ? rowItem.modelData.display : ""
                            color: rowItem.modelData.current ? tokens.accent : tokens.text
                            font.pixelSize: tokens.fontS
                            // T-81：文件名右省略。之前用 ElideMiddle，长名变成
                            // 「Incr...overing Hidden Gems」——被吞掉的正好是中间的集号与关键词，
                            // 而剧集文件恰恰靠尾部（S01E07 / 第 7 集）区分。右边省略保住开头，
                            // 尾号另有悬停提示兜底。
                            elide: Text.ElideRight
                            // 真的被截了才出提示：没截还弹一遍全文是噪声。
                            ToolTip.visible: queueHover.containsMouse && rowTitle.truncated
                            ToolTip.delay: 600
                            ToolTip.text: rowTitle.text
                        }

                        // 时长列：定宽右对齐，行首行尾因此齐成一条线。
                        // 悬停时动作组占住右端，这一格让开（不叠在按钮底下）。
                        Text {
                            id: rowDuration
                            anchors.right: actions.visible ? actions.left : parent.right
                            anchors.rightMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            width: 44
                            horizontalAlignment: Text.AlignRight
                            visible: text !== ""
                            text: rowItem.modelData.kind === "item"
                                  ? queuePanel.durationLabel(rowItem.modelData.path) : ""
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                            elide: Text.ElideRight
                        }

                        // 点击 = 播这一条；Ctrl+点击 = 加/减选；Shift+点击 = 从锚点连选；
                        // 按住上下拖 = 换序（超过 8px 才算拖，略动一下不改变顺序）。
                        MouseArea {
                            id: queueHover
                            anchors.fill: parent
                            hoverEnabled: true
                            // T-82：右键也要进来（行级菜单），默认只收左键会把右键整块吞掉。
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: Qt.PointingHandCursor
                            property real pressY: 0
                            property bool dragging: false
                            // 只有左键能起拖：右键按下后手抖两像素不该换序。
                            property int pressedButton: Qt.NoButton

                            function listYOf(mouseY) {
                                // queueRow 在 contentItem 里，mapFromItem 得到的是视口坐标；
                                // 落点换算按内容从头累计，所以要补回 contentY，否则滚过一屏就错位。
                                const p = queueList.mapFromItem(queueRow, 0, mouseY)
                                return p.y + queueList.contentY
                            }

                            onPressed: (mouse) => {
                                pressY = mouse.y
                                dragging = false
                                pressedButton = mouse.button
                            }
                            onPositionChanged: (mouse) => {
                                if (!pressed || pressedButton !== Qt.LeftButton)
                                    return
                                if (rowItem.modelData.kind !== "item")
                                    return
                                if (!dragging && Math.abs(mouse.y - pressY) > 8) {
                                    dragging = true
                                    queuePanel.beginDrag(rowItem.modelData.index, listYOf(mouse.y))
                                }
                                if (dragging)
                                    queuePanel.updateDrop(listYOf(mouse.y))
                            }
                            onReleased: {
                                if (dragging) {
                                    dragging = false
                                    queuePanel.endDrag(true)
                                }
                            }
                            onCanceled: {
                                if (dragging) {
                                    dragging = false
                                    queuePanel.endDrag(false)
                                }
                            }
                            onClicked: (mouse) => {
                                const index = rowItem.modelData.index
                                if (rowItem.modelData.kind !== "item")
                                    return
                                if (mouse.button === Qt.RightButton) {
                                    // T-82：行级菜单落在被点的那一行上（不是面板默认位置）。
                                    const at = queueHover.mapToItem(null, mouse.x, mouse.y)
                                    queuePanel.openRowMenu(index, at.x, at.y)
                                    return
                                }
                                if (mouse.modifiers & Qt.ControlModifier) {
                                    queuePanel.toggleSelect(index)
                                } else if (mouse.modifiers & Qt.ShiftModifier) {
                                    queuePanel.selectRange(index)
                                } else {
                                    queuePanel.clearSelection()
                                    queue.setCurrentIndex(index)
                                }
                            }
                        }

                        Row {
                            id: actions
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceXS
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: tokens.spaceHair
                            // 4.6.1：悬停动作不再因来源是媒体库而隐藏（队列处处可编辑）。
                            // T-120：统一悬停揭示规范——鼠标悬停显示；键盘操作（列表有焦点且当前行）
                            // 同样显示，次要动作不得只对指针可达；右键菜单与快捷键始终是另一条入口。
                            visible: (queueHover.containsMouse
                                      || (queueList.activeFocus && rowItem.ListView.isCurrentItem))
                                     && rowItem.modelData.kind === "item"

                            IconButton {
                                buttonSize: tokens.ctrlHS
                                iconSize: tokens.iconM
                                label: qsTr("上移")
                                icon: queuePanel.iconBase + "chevron-up.svg"
                                onClicked: queue.moveUp(rowItem.modelData.index)
                            }
                            IconButton {
                                buttonSize: tokens.ctrlHS
                                iconSize: tokens.iconM
                                label: qsTr("下移")
                                icon: queuePanel.iconBase + "chevron-down.svg"
                                onClicked: queue.moveDown(rowItem.modelData.index)
                            }
                            IconButton {
                                buttonSize: tokens.ctrlHS
                                iconSize: tokens.iconM
                                label: qsTr("从队列移除")
                                icon: queuePanel.iconBase + "close.svg"
                                onClicked: queue.removeAt(rowItem.modelData.index)
                            }
                        }
                    }

                    // 插入线：画在行自身里，位置只由 dropTo 决定。
                    // 早前放在 ListView 外层并拿「内容坐标 − contentY」算 y，两次都拍不到线：
                    // 只要有一层 clip 或布局接管它的 x/y，整条线就消失，而截图不会告诉你为什么。
                    Rectangle {
                        objectName: "queueDropLine"
                        property bool atEnd: queuePanel.dropTo >= queue.count
                                              && rowItem.modelData.index === queue.count - 1
                        visible: queuePanel.dragFrom >= 0
                                 && rowItem.modelData.kind === "item"
                                 && (queuePanel.dropTo === rowItem.modelData.index || atEnd)
                        x: 0
                        width: parent.width
                        height: tokens.spaceHair
                        color: tokens.accent
                        y: atEnd ? parent.height - height : 0
                    }
                }
                }
            }

            // 清空不可撤销，二次确认。浮窗不宽，确认文案与按钮上下排，不做一行硬塞。
            ColumnLayout {
                Layout.fillWidth: true
                visible: queuePanel.confirmClear
                spacing: tokens.spaceXS
                Text {
                    Layout.fillWidth: true
                    text: qsTr("确认清空整个播放队列？此操作不可撤销。")
                    color: tokens.dangerDim
                    font.pixelSize: tokens.fontS
                    wrapMode: Text.WordWrap
                }
                RowLayout {
                    Layout.fillWidth: true
                    spacing: tokens.spaceXS
                    Item { Layout.fillWidth: true }
                    PillButton {
                        label: qsTr("取消")
                        onClicked: queuePanel.confirmClear = false
                    }
                    PillButton {
                        label: qsTr("清空")
                        highlighted: true
                        onClicked: {
                            queuePanel.confirmClear = false
                            // 4.5.0（T-33）：走动作而不是直连 queue.clear()。
                            // 键盘快捷键 clearQueue 与这个按钮原来是两条路：动作那条还会
                            // 更新 OSD 回执、刷新队列来源态，按钮这条什么都不做，于是
                            // 「用按钮清空后界面还显示旧的当前项」。同源同路。
                            win.action("clearQueue")
                        }
                    }
                }
            }

            // 监控状态：开着才显示。给"新增/移除"一个可见的出处，否则用户会以为队列自己长条目。
            Text {
                Layout.fillWidth: true
                Layout.topMargin: tokens.spaceXS
                visible: queuePanel.watchEnabled
                text: qsTr("监控中：%1 个文件夹，新文件自动入队、失效文件自动移除")
                          .arg(queuePanel.watchFolders)
                color: tokens.textFaint
                font.pixelSize: tokens.fontCaption
                wrapMode: Text.WordWrap
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                visible: queuePanel.showRecent
                color: tokens.border
            }

            RowLayout {
                Layout.fillWidth: true
                visible: queuePanel.showRecent
                spacing: tokens.spaceXS
                Text {
                    Layout.fillWidth: true
                    text: qsTr("最近打开")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                    font.letterSpacing: tokens.trackingS
                }
                IconButton {
                    visible: win.recentFiles.length > 0
                    buttonSize: tokens.ctrlHS
                    iconSize: tokens.iconM
                    label: qsTr("清空最近打开")
                    icon: queuePanel.iconBase + "trash.svg"
                    danger: true
                    onClicked: win.clearRecentFiles()
                }
            }

            Text {
                visible: queuePanel.showRecent && win.recentFiles.length === 0
                Layout.fillWidth: true
                text: qsTr("暂无最近记录")
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
            }

            ListView {
                id: recentList
                Layout.fillWidth: true
                visible: queuePanel.showRecent
                // 自适应：按条目数收缩，最多 4 行。行高跟队列行同一个令牌，改一处不会漏这里。
                Layout.preferredHeight: recentList.count === 0 ? 0
                                                                : Math.min(tokens.rowH * 4,
                                                                           recentList.count * tokens.rowH)
                clip: true
                model: win.recentFiles
                spacing: tokens.spaceHair

                delegate: Rectangle {
                    id: recentRow
                    required property var modelData
                    required property int index
                    width: recentList.width
                    height: tokens.rowH
                    radius: tokens.radiusS
                    color: recentHover.containsMouse ? tokens.stateRow : "transparent"

                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: tokens.spaceM
                        anchors.rightMargin: tokens.spaceM
                        verticalAlignment: Text.AlignVCenter
                        text: queuePanel.displayName(recentRow.modelData.name)
                        color: tokens.text
                        font.pixelSize: tokens.fontS
                        // T-81：与队列行同口径（右省略）。
                        elide: Text.ElideRight
                    }
                    MouseArea {
                        id: recentHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            queuePanel.closeRequested()
                            win.action("openRecent", recentRow.modelData.path)
                        }
                    }
                }
            }
        }
    }

    // 行级右键菜单（T-82）：队列行是「这一条片子」的操作面，右键就落在这一行上。
    // 四个动作全部复用已有队列 API（setCurrentIndex / moveUp / moveDown / removeAt），
    // 不新增 C++ 能力，也不会出现「菜单里有、别处没有」的第二份实现。
    ContextMenu {
        id: rowMenu
        tokens: queuePanel.tokens
        iconBase: queuePanel.iconBase
        onActivated: function (entry) {
            if (entry && entry.run)
                entry.run()
        }
    }

    function openRowMenu(index, sceneX, sceneY) {
        const total = queue.count
        rowMenu.entries = [
            { label: qsTr("播放此项"), run: function () { queue.setCurrentIndex(index) } },
            // 首行不能上移、末行不能下移：置灰比点了没反应更容易看懂。
            { label: qsTr("上移"), enabled: index > 0,
              run: function () { queue.moveUp(index) } },
            { label: qsTr("下移"), enabled: index < total - 1,
              run: function () { queue.moveDown(index) } },
            { kind: "sep" },
            // 移除是不可撤销的破坏性动作：红字 + 悬停红底，与主菜单「退出」同一口径。
            { label: qsTr("从队列移除"), danger: true,
              run: function () { queue.removeAt(index) } }
        ]
        rowMenu.openAt(sceneX, sceneY)
    }

    // 走查钩子（T-82）：PALUNE_SHOT_PIN=queue-row-menu 时在第一行钉一张行级菜单。
    Timer {
        interval: 1500
        running: typeof win !== "undefined" && win.shotPin("queue-row-menu")
        onTriggered: {
            // 钉在第一行右端：行级菜单必须从被右击的那一行旁边长出来，
            // 否则取证帧看不出它挂在谁身上（第一版钉在面板 35% 处，看着像浮在画面上）。
            const row = queueList.itemAtIndex(0)
            if (!row)
                return
            const at = row.mapToItem(null, row.width * 0.62, row.height * 0.5)
            queuePanel.openRowMenu(0, at.x, at.y)
        }
    }
}
