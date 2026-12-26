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

    Tokens { id: tokens }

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
    // 只读来源（4.3.0）：从媒体库的剧集/夹序列起播时队列就是「这一串」，顺序归剧集所有，
    // 队列只当镜像，不许在这里增删排序；要改顺序得点「转为可编辑队列」显式接管。
    readonly property bool locked: typeof queue !== "undefined" && queue.readOnly
    readonly property string lockedTitle: typeof queue !== "undefined" ? queue.sourceTitle : ""
    readonly property int columnWidth: Dock.columnWidth(tokens, width, queuePanel.compact)
    // 两档都通高（chrome 已让开，队列不再需要躲顶栏与控制条）；卡片再扣掉自己上下各 8。
    readonly property int usableHeight: Math.max(0, height - (queuePanel.cardMode ? tokens.spaceM * 2 : 0))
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
        const list = []
        for (let g = 0; g < order.length; ++g) {
            const key = order[g]
            list.push({ kind: "header", folder: key,
                        label: folderLabel(key), count: buckets[key].length })
            for (let k = 0; k < buckets[key].length; ++k) {
                const index = buckets[key][k]
                list.push({ kind: "item", index: index,
                            name: items[index].name, path: items[index].path,
                            display: queuePanel.displayName(items[index].name),
                            current: queue.currentIndex === index })
            }
        }
        return list
    }

    // 两档都是「通高的列」：卡片 = 四周留 spaceM 的浮起卡片（圆角 + 描边），
    // 通高列 = 贴死窗缘（直角 + 左缘一条分隔线）。让位口径两档相同，差的只是材料。
    //
    // 4.3.5：卡片的**左缘两角改直角**——画面与队列列是同一条连续表面，交界处不能再有
    // 圆角。以前卡片四角都圆，左缘那两段弧正好落在视频画面上，深色桌面下接缝上下各被
    // 抠掉一个亮缺口（用户批注图的红箭头所指；缺口是窗口外的桌面，不是卡片漏色）。
    // Rectangle 只有单一 radius，做不到「左直右圆」，所以拆成「容器 + 卡面」：
    // 卡面向左多画一个 radius，由容器方框把左半段的圆弧裁掉，只剩右两角是圆的。
    Item {
        id: dock
        objectName: "queueDock"
        width: queuePanel.columnWidth
        height: queuePanel.usableHeight
        anchors.right: parent.right
        anchors.rightMargin: queuePanel.cardMode ? tokens.spaceM : 0
        y: queuePanel.cardMode ? tokens.spaceM : 0
        // 只有卡片档需要裁（左弧越出容器）。通高列不裁，省一层离屏。
        clip: queuePanel.cardMode

        Rectangle {
            id: dockFace
            // 左缘：把圆角矩形整体左移一个 radius，多出来的那段弧在容器外，被裁掉。
            x: queuePanel.cardMode ? -radius : 0
            width: dock.width + (queuePanel.cardMode ? radius : 0)
            height: dock.height
            // 4.3.1：卡片四周的缝是 spaceM，圆角取「窗口圆角 − 缝」，与主窗口同心；
            // 写 radiusL 时卡片比窗口更圆，卡片角与窗角之间那点缝忽宽忽窄。
            radius: queuePanel.cardMode ? tokens.concentric(win.windowRadius, tokens.spaceM) : 0
            // 必须不透明：layerCard 带 95% 透明度，视频亮部会从下面透上来，
            // 实机表现为条目文字后面有影子、长列表整体发花。队列走 layerPopover（不透明）。
            color: tokens.layerPopover
            // 贴窗沿的列画外框会多出一条贴边的线，只在左缘留一条分隔。
            border.width: queuePanel.cardMode ? tokens.stroke : 0
            border.color: tokens.borderStrong
            // 左缘那段描边也一起被容器裁掉，避免在接缝上多画一条竖线。
        }

        // 卡片自身吃掉点击：不吃的话单击会落到下层视频层，变成"点队列却暂停了播放"。
        MouseArea { anchors.fill: parent }

        Rectangle {
            // 通高列与画面之间的分隔线：面板没有描边时靠它把两层分开。
            visible: !queuePanel.cardMode
            width: tokens.stroke
            height: parent.height
            color: tokens.border
        }

        ColumnLayout {
            anchors.fill: parent
            // 两档同一套内距（chrome 已让位，不再需要躲顶栏）。
            anchors.topMargin: tokens.spaceL
            anchors.leftMargin: tokens.spaceL
            anchors.rightMargin: tokens.spaceL
            anchors.bottomMargin: tokens.spaceL
            spacing: tokens.spaceM

            // 标题行：标题 + 固定 + 关闭。固定后点面板以外不再收起。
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
                    label: queuePanel.pinned ? qsTr("取消固定（点面板外收起）")
                                             : qsTr("固定（常驻，不随点击收起）")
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

            // 来源条（只读态）：队列是哪来的、为什么改不了、从哪儿接管，都写在这一条里。
            // 从媒体库逐集看剧时用户要的是「下一集是什么」，不是「编辑播放队列」。
            Rectangle {
                objectName: "queueSourceBar"
                visible: queuePanel.locked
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
                            text: queuePanel.lockedTitle.length > 0
                                  ? qsTr("来自媒体库 · %1").arg(queuePanel.lockedTitle)
                                  : qsTr("来自媒体库")
                            color: tokens.text
                            font.pixelSize: tokens.fontS
                            font.weight: Font.DemiBold
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("顺序由剧集决定，队列只读")
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontSmall
                            elide: Text.ElideRight
                        }
                    }
                    IconButton {
                        objectName: "queueAdopt"
                        label: qsTr("转为可编辑队列（顺序交给队列，之后可以增删排序）")
                        icon: queuePanel.iconBase + "edit.svg"
                        actionId: "queueAdopt"
                        onClicked: queue.adoptManual()
                    }
                }
            }

            // 动作行：加/排序/存/取 + （启用监控时）同步。只读来源下增删排序整行隐掉，
            // 不留灰按钮——灰按钮既不能点也没告诉人「为什么不能点」，来源条已经把出口说明白了。
            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceXS
                visible: !queuePanel.locked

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
                    label: qsTr("保存队列…")
                    icon: queuePanel.iconBase + "save.svg"
                    actionId: "saveQueue"
                    onClicked: win.action("saveQueue")
                }
                IconButton {
                    label: qsTr("载入队列…")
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

            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }

            Text {
                visible: !queuePanel.hasItems
                Layout.fillWidth: true
                text: qsTr("队列为空：打开文件、拖入多个文件，或点「+」添加")
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                wrapMode: Text.Wrap
            }

            ListView {
                id: queueList
                objectName: "queueList"
                Layout.fillWidth: true
                Layout.fillHeight: true
                // 队列本体不许被下面的「监控中 / 最近打开」挤没：至少留 3 行高度，
                // 否则 1000×640 下最后一行被裁成半截、而且没有任何"这里还能滚"的线索。
                Layout.minimumHeight: tokens.rowH * 3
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
                            elide: Text.ElideMiddle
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
                            elide: Text.ElideMiddle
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

                        MouseArea {
                            id: queueHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: queue.setCurrentIndex(rowItem.modelData.index)
                        }

                        Row {
                            id: actions
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceXS
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: tokens.spaceHair
                            visible: queueHover.containsMouse && !queuePanel.locked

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
                        elide: Text.ElideMiddle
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
}