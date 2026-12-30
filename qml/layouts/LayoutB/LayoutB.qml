import QtQuick
import QtQuick.Layouts
import "../../tokens"
import "../../components"
import "../../components/Dock.js" as Dock
import "../../components/LayoutMetrics.js" as Metrics

// 布局 B：专业工作台（设计稿 3.B）。
// U-01（1.2）结构合并后的骨架：顶栏 36（品牌 / 媒体库 / 队列 / 窗控）、右侧检查器 344
// （页签在检查器头部：当前媒体 / 最近打开）、底部技术信息条 34 + 控制条 52。
// 常驻合计 36 + 52 = 88，回到 900 高窗口 90 的预算内。拖拽与缩放由壳层统一接管。
Item {
    id: layoutB

    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    // 矮窗（1.8.0）：窗口高低于 tokens.bpShort(520) 时三套皮肤都切紧凑 chrome。
    // 以前 B 声明了一个 shortHeight 却没人读（写的是 height < bpNarrow 360，名字和语义都不对），
    // 660×500 实测顶栏 36 + 技术条 34 + 控制条 52 = 122，占掉窗口高的 24%，
    // 舞台只剩 378。矮窗里技术条让位、控制条压到紧凑档，舞台回到 420。
    readonly property bool shortLayout: layoutB.height < tokens.bpShort
    // 两种「压一档」共用一套判定：宽度紧凑（<560）或高度矮（<520）。
    readonly property bool denseChrome: layoutB.compact || layoutB.shortLayout
    // 拖动中的临时宽度；松手后写入 UiStateStore（按主题独立持久化）。
    property real dragWidth: 0
    readonly property int storedWidth: typeof uiState !== "undefined" ? uiState.panelWidth("B") : 344
    // 检查器宽度：宽窗用用户拖出来的宽度（持久化），窄窗按窗口宽度的 36% 夹取，下限 224。
    // 以前直接照用拖拽值，660 宽窗口下 320 的侧栏占掉近一半、画面只剩 326（U-05）。
    // 夹取只影响显示，不改用户存下的宽度：把窗口拉宽回去，仍是他自己那条宽度。
    readonly property int preferredDockWidth: Math.round(dragWidth > 0 ? dragWidth : storedWidth)
    readonly property int dockWidth: layoutB.compact
                                     ? 224
                                     : (layoutB.width >= tokens.bpWide
                                        ? preferredDockWidth
                                        : Math.max(224, Math.min(preferredDockWidth,
                                                                 layoutB.width * 0.36)))
    readonly property bool shortHeight: layoutB.height < tokens.bpNarrow
    readonly property bool hasFile: player.filePath !== ""
    readonly property bool overlayAny: typeof uiState !== "undefined" && uiState.overlayOpen
    property string inspectorTab: "media"

    // 高度一律取令牌：以前这里写死 52/82，和 Tokens.qml 的 topBarB/controlBarB 各存一份，
    // 改一处忘另一处就会出现「文档说 52、实机是 84」这种对不上的账（U-01 就这么来的）。
    readonly property int topBarHeight: tokens.topBarB
    // 技术条是纯信息条（解码/硬解/帧率），矮窗里第一个让位：它不承担任何操作。
    readonly property int techBarHeight: layoutB.denseChrome ? 0 : tokens.techBarB
    readonly property int controlBarHeight: layoutB.denseChrome ? tokens.controlBarBCompact : tokens.controlBarB
    // 右列几何的唯一定义处（4.2.0）。视频内缩、底条右端、顶栏右端、容量账本、
    // 空态卡居中全部从下面这几个值派生，任何一处都不许自己再算一遍。
    // 4.1.5 的病根就在这里：底条让位用的是 columnOpen（只在挤压档为真），而检查器是
    // 常驻列、默认 float 档，于是它恒 false，条一路压到列底上，同一条出现两截色。
    readonly property string overlayName: typeof uiState !== "undefined" ? uiState.overlayName : ""
    // 4.3.0：媒体库在 B 也是覆盖式大面板（9/10 窗宽、圆角浮起），打开时 chrome 全部让位——
    // 顶栏、右上三键、控制条整条退出。让位口径与 A 一致，差别只在面板的材料与边缘。
    readonly property bool libraryCover: layoutB.overlayName === "library"
    // 4.3.0：队列两档都让位（B 出厂走通高列），媒体库是覆盖面板不让位。
    readonly property string queueMode: Dock.queueMode(typeof prefs !== "undefined" ? prefs.panelDock : "auto",
                                                       "B")
    readonly property int columnWidth: Dock.panelColumn(tokens, layoutB.overlayName, layoutB.width, layoutB.compact)
    readonly property bool columnOpen: Dock.squeezePanel("B",
                                                          layoutB.queueMode,
                                                          layoutB.overlayName,
                                                          layoutB.overlayName === "queue") !== ""
    // 4.4.0：让位带宽统一读 LayoutMetrics（与 A / C / Main 同一个函数）。
    readonly property int columnReserve: Metrics.yieldWidth(tokens, layoutB.width, layoutB.compact,
                                                            layoutB.overlayName, layoutB.queueMode)
    // 面板盖住整页时右列让位归零；否则常驻检查器占 dockWidth，挤压档面板占 columnReserve。
    readonly property bool columnShown: !layoutB.overlayAny
    readonly property int columnW: layoutB.columnShown
                                   ? layoutB.dockWidth
                                   : (layoutB.columnOpen ? layoutB.columnReserve : 0)
    // 4.9.0-beta13（T-99）：「条与窗缘之间的缝」退场——控制条贴死窗缘，
    // 只按列宽让位，barGap 这个派生值已无人读，一并删掉，免得下次又从它算出一道理。
    // 视频右内缩 = 列占位：视频右缘正好贴住右列的分栏线；控制条同样贴到窗缘。
    readonly property int videoInsetRight: layoutB.columnW

    // 技术条按宽度分档：字段全摆出来时窗口一窄就互相挤，最后两个字直接被截掉
    // （实机表现为「时长 00:0…」「工作台」贴边）。宁可少显示两栏，也不要显示半截。
    readonly property bool techMid: layoutB.width >= tokens.bpWide
    readonly property bool techFull: layoutB.width >= tokens.bpRoomy
    // 技术条整体是否还有内容：一栏都填不出来时整条不出现，而不是显示一排横线。
    readonly property bool techHasAny: layoutB.hasTech(player.videoCodec) || layoutB.hasTech(player.hwdec)
                                       || player.videoFps > 0 || player.videoBitrate > 0
                                       || layoutB.hasTech(player.hdrMode)
                                       || player.audioTracks.length > 0 || player.subtitleTracks.length > 0
    Tokens { id: tokens }
    readonly property string iconBase: "qrc:/resources/icons/"
    // 走带行同样只有一行：进度条有最小宽度，行内放不下时必须按优先级收按钮，
    // 否则最后一个轨道图标会被窗口右边缘切掉（2026-12-18 实测 660 宽时复现）。
    // 容量规则与 A/C 共用一套（TransportCapacity），不再各自定阈值。
    readonly property bool showVolume: capacity.showVolume
    readonly property bool showSpeed: capacity.showSpeed
    readonly property bool showTracks: capacity.showTracks

    // B 的控制条横跨整窗、右侧检查器不占控制条那一行，所以只要扣两侧内边距、
    // 进度条最小宽度与常驻动作；不做「宽窗多给一点」的额外补偿。
    TransportCapacity {
        id: capacity
        compact: layoutB.compact
        // B 不摆状态带：右侧检查器已经常显音轨/字幕/解码，控制条不再说第二遍。
        chips: false
        freeWidth: Math.max(0, layoutB.width - layoutB.columnW
                               - (layoutB.compact ? tokens.spaceM : tokens.spaceXL) * 2
                               - (tokens.seekLabelW * 2 + tokens.spaceM * 2 + tokens.seekTrackMin)
                               - capacity.permanentCost)
    }

    EmptyState {
        // 面板打开时隐藏：布局槽位 z 高于覆盖面板，否则空态卡会浮在面板上。
        visible: player.filePath === "" && !layoutB.overlayAny
        // 居中范围是「视频区」而不是整窗：检查器常驻在右列，按整窗居中时卡片右半边
        // 会被检查器压住（660 宽实测「选择一种打开方式」被截、继续上次那行钻进栏里）。
        // 卡片宽度也跟着视频区收，窄窗下不至于溢出到栏下面。
        width: Math.min(tokens.emptyCardW,
                        layoutB.width - layoutB.videoInsetRight - tokens.space3XL * 2)
        x: Math.round((layoutB.width - layoutB.videoInsetRight - width) / 2)
        y: Math.round((layoutB.height - height) / 2)
        onOpenRequested: win.action("openFile")
    }

    // 4.2.0：右列自己就是「窗口的一块面」（chromeSurface、通高、不透明），
    // 4.1.3 那层单独的 sideBackdrop 垫子因此取消——它和检查器卡片叠成两层，
    // 卡片只有 5~6 行高、垫子却撑到底，下面那 675px 就成了「一张白纸垫在卡片下」。
    // 视频窗按 columnW 向右内缩，右列整片由 dock 自己铺满，不会再透出桌面壁纸。

    // 顶部扁平栏：U-01 合并后只留「品牌 + 面板入口」。
    // 4.2.0：窗控三键从这里搬出去，变成独立常驻的一层（windowZone），
    // 顶栏右端只负责给右列让位。
    Rectangle {
        id: topBar
        objectName: "chromeTopB"
        // T-106：顶带只跟 chromeTopReveal，指针进底带时顶栏不该一起淡进来。
        visible: uiState.chromeTopReveal > 0.004 && !layoutB.libraryCover
        opacity: uiState.chromeTopReveal
        transform: Translate { y: (1 - uiState.chromeTopReveal) * -6 }
        height: layoutB.topBarHeight
        // 4.2.0：顶栏止于右列左缘，整窗只剩一条竖线，不再有「顶栏与右列之间的 8px 缝」。
        anchors { top: parent.top; left: parent.left; right: parent.right
                  rightMargin: layoutB.columnW }
        // 4.1.3：顶栏是「窗口自己的面」，不是「压在画面上的控制条」。
        // 用 chromePlate 会跟着控制条不透明度一起变透明，浅色档下一透就露出视频黑场/桌面，
        // 整条变灰。表面恒定不透明（chromeSurface），控制条自己保留可调 alpha。
        color: tokens.chromeSurface

        ChromeSheen { anchors.fill: parent }

        RowLayout {
            // 4.9.0-beta14（T-100）：内容不再在 36 高的条里居中（那是「上下各 2」，也是
            // 用户说的「B 的间距太小」）。改由 chromeTopInset 定顶边，行高取 ctrlH，
            // 与 A 的品牌字/三键、C 的三键同一条窗顶线。
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                leftMargin: tokens.spaceXL
                rightMargin: tokens.spaceL
                topMargin: tokens.chromeTopInset
            }
            height: tokens.ctrlH
            spacing: tokens.spaceM

            Text {
                text: "PALUNE"
                color: tokens.accent
                font.pixelSize: tokens.fontS
                font.letterSpacing: tokens.trackingM
                font.weight: Font.DemiBold
            }
            Rectangle { width: 1; height: 18; color: tokens.border }

            // 面板入口留在这里而不是控制条：B 的检查器本身是面板容器，库与队列都是
            // 「换一块内容看」，属于导航；控制条留给播放与全站动作（设置/全屏）。
            // 也因此不必走 capacity.showPanels 收放——顶栏 36 高、宽度富余，一直可见。
            // 两枚同进同退：以前「媒体库」多带一个 !compact，紧凑模式下库消失、队列还在，
            // 同一个导航组一半有一半没有（560×470 实机）。A/C 在紧凑下两枚都收，是因为
            // 它们的入口长在控制条上、要过容量账本；B 的入口在顶栏，不参与那本账。
            IconButton {
                visible: win.libraryEnabled
                label: qsTr("媒体库")
                icon: layoutB.iconBase + "library.svg"
                actionId: "openLibrary"
                onClicked: win.action("openLibrary")
            }
            IconButton {
                // 4.9.0 T-105：与 A/C 同一个开关位（prefs.queuePinned），点亮 = 自动显示开着。
                label: (typeof prefs !== "undefined" && prefs.queuePinned)
                       ? qsTr("播放队列（自动显示已开，点此隐藏）")
                       : qsTr("播放队列（点此显示）")
                icon: layoutB.iconBase + "queue.svg"
                actionId: "openQueue"
                active: typeof prefs !== "undefined" && prefs.queuePinned
                onClicked: win.action("openQueue")
            }

            Item { Layout.fillWidth: true }
        }
    }

    // 4.2.0：窗控常驻层。三个键锚的是**窗口右上角**，不是顶栏右端：
    // 右列开合、拖宽、挤压动画都不会移动它，列收起时它落在顶栏上、列展开时落在列头上，
    // 两种状态下像素位置完全一致（右 12、上 2、112×32）。
    // 这样也避免「列一开合三键就横移」这种看起来像 bug 的行为。
    WindowButtons {
        id: windowZone
        anchors {
            right: parent.right
            top: parent.top
            rightMargin: tokens.spaceL
            // 4.9.0-beta14（T-100）：顶栏 48 高、按钮 32，若还按「居中」算就是上下各 8——
            // 恰好等于 chromeTopInset，但那是巧合。直接取令牌，顶栏高度以后变也不会再漂。
            topMargin: tokens.chromeTopInset
        }
        // 顶栏与右列都是界面色的面，不是压画面，取界面色描边与字形。
        overVideo: false
        compact: layoutB.compact
        // T-106：窗控三键是顶带（4.2.0 从顶栏搬出来但没离开带）。
        opacity: uiState.chromeTopReveal
        visible: uiState.chromeTopReveal > 0.004 && !layoutB.libraryCover
        // 压在右列（z 2）之上，列表页签与列内容不会盖住它。
        z: 6
    }

    // 右侧检查器
    // 右侧检查器：设计稿里是浮在视频之上的独立卡片（四周留 12px，圆角 8），
    // 不是贴死窗口右缘/底缘的实心栏。
    Rectangle {
        id: dock
        objectName: "dockB"
        // 覆盖面板打开时让位：布局槽位 z 高于面板，检查器与它的不透明底会压住面板右侧。
        // T-106：这一列通高（窗顶到窗底），不属于顶带也不属于底带，因此仍读聚合值——
        // 两条带任一在场它就跟着在，任一收起它才收。它归谁拆带是 T-104（B 主题去留）的事。
        visible: !layoutB.overlayAny && uiState.chromeReveal > 0.004
        opacity: uiState.chromeReveal
        // 检查器是从右边收进来的那一列，所以位移走 x（+8）而不是 y。
        transform: Translate { x: (1 - uiState.chromeReveal) * 8 }
        width: layoutB.dockWidth
        // 4.2.0：右列是通高的一条竖带（从窗口顶到底），不再是「浮在画面上的卡片」。
        // 去掉圆角、描边与内缩：卡片 + 垫子两层叠在一起，就是「右上留 8px 缝、下面垫一整片
        // 同色空带」的来源。现在列自己铺满，只留左缘一条 1px 分栏线。
        radius: 0
        anchors {
            right: parent.right
            top: parent.top
            bottom: parent.bottom
            rightMargin: 0
        }
        // 不透明底：alpha 0xf2 会让视频透上来，实机表现为「点击后右栏变透明」。
        // 与顶栏同一种材料（chromeSurface）：两者在 x 处分栏，交接处不做第二块颜色。
        color: tokens.chromeSurface
        border.width: 0
        // 内容再多也不许画到列外：矮窗口里宁可列表短一截，也不要半行字压在列边外。
        clip: true
        // 显式压在控制条之上、且留 16px 安全间距，避免任何状态（主题切换/紧凑切换）
        // 下与控制条重叠（alpha10 问题 4）。
        z: 2

        // 左缘分栏线：整窗只有这一条竖线，从窗口顶一直到窗口底。
        Rectangle {
            objectName: "dockDividerB"
            width: tokens.stroke
            height: parent.height
            anchors.left: parent.left
            color: tokens.border
        }

        // 列头 36：与顶栏同高，左边是列内页签，右边让给常驻窗控层。
        // 全高等高不等于多一条空带——这 36px 就是页签的位置，原来它们挤在卡片内距里。
        Item {
            id: columnHeader
            height: layoutB.topBarHeight
            anchors { left: parent.left; right: parent.right; top: parent.top }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: tokens.spaceM
                // 让位给 windowZone（112 + 12），列头内容不会钻到三键底下。
                anchors.rightMargin: tokens.spaceL + tokens.windowButtonsReserve
                spacing: tokens.spaceXS

                IconButton {
                    // 用「画面」而不是播放三角：控制条里已经有一个播放键，
                    // 同一个窗口出现两个三角会让人分不清哪个是播放。
                    label: qsTr("当前媒体")
                    icon: layoutB.iconBase + "media.svg"
                    active: layoutB.inspectorTab === "media"
                    onClicked: layoutB.inspectorTab = "media"
                }
                IconButton {
                    // 时钟 + 指针：「最近」是时间语义，别再复用书签（chapters）那枚。
                    label: qsTr("最近打开")
                    icon: layoutB.iconBase + "recent.svg"
                    active: layoutB.inspectorTab === "recent"
                    onClicked: layoutB.inspectorTab = "recent"
                }
                Item { Layout.fillWidth: true }
            }
        }

        ColumnLayout {
            id: contentColumn
            anchors {
                left: parent.left
                right: parent.right
                top: columnHeader.bottom
                margins: tokens.spaceM
            }
            spacing: tokens.spaceS

            // 媒体页
            ColumnLayout {
                visible: layoutB.inspectorTab === "media"
                Layout.fillWidth: true
                spacing: tokens.spaceS

                // 「媒体信息」这一行标题删掉了：页签组就在上面，选中态已经说明这是哪一页，
                // 再印一遍是同一个信息说两次。
                Text {
                    Layout.fillWidth: true
                    text: layoutB.hasFile ? player.title : "—"
                    color: tokens.text
                    font.pixelSize: tokens.fontTitle
                    font.weight: Font.DemiBold
                    // 矮窗里标题只占一行：WrapAnywhere 在 224～237 宽的检查器里
                    // 会把「…long60s.mp4」折成第二行，白吃 26px 高度（660×420 实测）。
                    wrapMode: layoutB.shortLayout ? Text.NoWrap : Text.WrapAnywhere
                    elide: layoutB.shortLayout ? Text.ElideMiddle : Text.ElideNone
                }
                Text {
                    Layout.fillWidth: true
                    text: layoutB.hasFile ? player.filePath : ""
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                    elide: Text.ElideMiddle
                }
                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }
                // 四行技术信息：常规一列一行；矮窗里两列两行（Grid 只换 columns，文案只有一份，
                // 不复制一份「矮窗专用」的文本——同一条信息两个表达式就是改一处忘一处的源头）。
                // 660×420 实测：四行 96 + 行距把检查器撑到 337，可画区只有 198，末行「速度 1x」被裁半行。
                Grid {
                    id: techGrid
                    Layout.fillWidth: true
                    columns: layoutB.shortLayout ? 2 : 1
                    columnSpacing: tokens.spaceL
                    rowSpacing: layoutB.shortLayout ? tokens.spaceXS : tokens.spaceS

                    Text {
                        text: layoutB.hasFile ? qsTr("时长 ") + fmt(player.duration) : qsTr("时长 —")
                        color: tokens.textMuted
                        font.pixelSize: tokens.fontS
                    }
                    Text {
                        text: layoutB.hasFile
                              ? qsTr("音轨 ") + player.audioTracks.length + qsTr(" · 字幕 ") + player.subtitleTracks.length
                              : qsTr("音轨 — · 字幕 —")
                        color: tokens.textMuted
                        font.pixelSize: tokens.fontS
                    }
                    Text {
                        text: layoutB.hasFile
                              ? qsTr("解码 ") + layoutB.codecShort(player.videoCodec)
                              : qsTr("解码 —")
                        color: tokens.textMuted
                        font.pixelSize: tokens.fontS
                        elide: Text.ElideRight
                        width: techGrid.columns === 1 ? techGrid.width
                                                       : Math.round((techGrid.width - techGrid.columnSpacing) / 2)
                    }
                    Text {
                        text: layoutB.hasFile
                              ? qsTr("速度 ") + (Math.round(player.speed * 100) / 100) + "x"
                              : qsTr("速度 —")
                        color: tokens.textMuted
                        font.pixelSize: tokens.fontS
                    }
                }
            }

            // 最近打开页：队列搬去壳层浮窗之后（UI-02），这一页只留「最近打开」。
            // 保留这条独立列表而不是并进媒体库：媒体库可以被用户关掉，而「上次看到哪儿」
            // 是本地播放器最常用的一条路，不能跟着媒体库一起消失。
            ColumnLayout {
                visible: layoutB.inspectorTab === "recent"
                Layout.fillWidth: true
                spacing: tokens.spaceS

                // 同一页签在头上已经选了「最近打开」，这行标题不再重复。
                Text {
                    visible: recentList.count === 0
                    Layout.fillWidth: true
                    text: qsTr("还没有打开过文件：打开一个文件后会出现在这里")
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontS
                    wrapMode: Text.Wrap
                }
                ListView {
                    id: recentList
                    objectName: "recentListB"
                    Layout.fillWidth: true
                    // 自适应高度下面没有可撑的父高度，列表得自己报高度：
                    // 按内容长，最多 320（约 10 条），空态也留 90 免得塌成一条缝。
                    // 矮窗里封到 150（5 条）：320 会把页签行与列表一起顶出可画区，底部被裁。
                    Layout.preferredHeight: Math.max(90, Math.min(layoutB.shortLayout ? 150 : 320, recentList.count * 30
                                                                            + Math.max(0, recentList.count - 1) * tokens.spaceHair))
                    clip: true
                    model: win.recentFiles
                    spacing: tokens.spaceHair
                    currentIndex: typeof uiState !== "undefined" ? uiState.scrollIndex : -1
                    onCurrentIndexChanged: {
                        if (typeof uiState !== "undefined" && currentIndex >= 0
                                && recentList.count > 0)
                            uiState.scrollIndex = currentIndex
                    }

                    delegate: Rectangle {
                        id: recentRow
                        required property var modelData
                        required property int index
                        width: recentList.width
                        height: 30
                        radius: tokens.radiusS
                        readonly property bool selected: typeof uiState !== "undefined"
                                                          && uiState.selectedItemId === modelData.path
                        color: selected ? tokens.accentSoft
                                        : (recentHover.containsMouse ? tokens.stateRow : "transparent")

                        Text {
                            anchors.fill: parent
                            anchors.leftMargin: tokens.spaceM
                            anchors.rightMargin: tokens.spaceM
                            verticalAlignment: Text.AlignVCenter
                            text: modelData.name
                            color: selected ? tokens.accent : tokens.text
                            font.pixelSize: tokens.fontS
                            elide: Text.ElideMiddle
                        }
                        MouseArea {
                            id: recentHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                recentList.currentIndex = recentRow.index
                                if (typeof uiState !== "undefined")
                                    uiState.selectedItemId = recentRow.modelData.path
                                win.action("openRecent", recentRow.modelData.path)
                            }
                        }
                    }
                }
            }
        }
        // 左边缘拖拽改检查器宽度（紧凑模式固定宽度）
        Rectangle {
            id: resizeHandle
            visible: !layoutB.compact
            width: 6
            anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
            color: "transparent"

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.SizeHorCursor
                property real startMouseX: 0
                property int startWidth: 0
                property bool dragging: false
                onPressed: function (mouse) {
                    dragging = true
                    startWidth = dock.width
                    startMouseX = mapToItem(layoutB, mouse.x, 0).x
                }
                onPositionChanged: function (mouse) {
                    if (!dragging)
                        return
                    const globalX = mapToItem(layoutB, mouse.x, 0).x
                    // 上限跟着「窄窗夹取」走：还能拖的区间必须等于实际能显示的区间，
                    // 否则窄窗里往左拖却没变化，看着像拖动坏了。
                    const ceiling = layoutB.width >= tokens.bpWide
                                    ? 720
                                    : Math.max(240, layoutB.width * 0.36)
                    layoutB.dragWidth = Math.max(240, Math.min(ceiling,
                        startWidth + startMouseX - globalX))
                }
                onReleased: {
                    dragging = false
                    // 松手后清掉临时宽度，让显示回到「持久值 + 窄窗夹取」这一条规则。
                    // 只在宽窗落盘：窄窗的宽度是夹取出来的，存下去等于把宽窗的侧栏也缩了。
                    if (typeof uiState !== "undefined" && layoutB.dragWidth > 0
                            && layoutB.width >= tokens.bpWide)
                        uiState.setPanelWidth("B", layoutB.dragWidth)
                    layoutB.dragWidth = 0
                }
                onCanceled: dragging = false
            }
        }
    }

    // 底部：技术行 + 控制行合成**一块**底板（4.2.0）。
    // 4.1.4/4.1.5 是上下两个 Rectangle：技术条 chromeSurface（恒不透明）、
    // 控制条 chromePlate（可调 alpha），两条紧贴时差 19~29 阶，加上中间 6px 黑缝，
    // 一条底边看起来有三种底色。现在一块底板、一条分隔线、一种材料。
    Rectangle {
        id: controlBar
        objectName: "chromeBottomB"
        // 媒体库覆盖面板打开时整条退出（与 A 同一口径）。
        // T-106：底带只看 chromeBottomReveal。
        visible: uiState.chromeBottomReveal > 0.004 && !layoutB.libraryCover
        opacity: uiState.chromeBottomReveal
        transform: Translate { y: (1 - uiState.chromeBottomReveal) * 6 }

        // 技术行是否在场：纯信息条（解码/帧率/时长），矮窗或没有数据时整行不占高度。
        readonly property bool techVisible: !layoutB.denseChrome && layoutB.hasFile
                                            && layoutB.techHasAny && !layoutB.overlayAny
        // 技术行占的那一段（行高 + 行后间距），没有技术行时为 0。
        readonly property int techBand: controlBar.techVisible ? layoutB.techBarHeight + tokens.spaceS : 0
        height: techBand + layoutB.controlBarHeight

        // 4.2.0：左 12、右 = 列占位 + 12（列收起时 = 12）。宽度随视频区自适应，
        // 与顶栏、视频内缩共用 layoutB.columnW 这一个来源。
        // 4.9.0-beta13（T-99）：贴窗通条贴死窗缘——左、下贴 0，右端只让列宽。
        // 原先左右各留 barGap（12）、底部留 barGap，缝里露出窗清屏色，深色档实测
        // 窗底 26 设备像素的黑带（12 逻辑 + 1 边框），是三套里最粗的一条。
        anchors {
            left: parent.left
            right: parent.right
            bottom: parent.bottom
            leftMargin: 0
            rightMargin: layoutB.columnW
            bottomMargin: 0
        }
        color: tokens.chromePlate
        // 4.9.0-beta10（T-95）：圆角取窗口圆角本身，不再做「窗口圆角 − 缝」的减法。
        // 4.9.0-beta13（T-99）：缝归零后四周描边会在窗口三边画出一圈轮廓，改为上缘一条 1px 线。
        radius: win.windowRadius
        border.width: 0

        Rectangle {
            objectName: "chromeBottomBHairline"
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                leftMargin: controlBar.radius
                rightMargin: controlBar.radius
            }
            height: tokens.stroke
            color: tokens.border
            z: 1
        }

        // 4.1.4：底板有了圆角，玻璃档那道光必须跟着圆，否则四个角上会露出直角高光
        ChromeSheen { anchors.fill: parent; cornerRadius: parent.radius; reach: 0.22 }

        // 技术行（原 techBar，4.2.0 收进底板，不再单独成条）
        Item {
            id: techRow
            visible: controlBar.techVisible
            height: layoutB.techBarHeight
            anchors { left: parent.left; right: parent.right; top: parent.top }

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: tokens.spaceXL
                anchors.rightMargin: tokens.spaceXL
                spacing: tokens.spaceXL
                // 每栏只在真有值时才出现：以前没数据也照样摆一排「—」，整条 34px 的信息条
                // 实际信息量为零，还混着 ASCII「-」和「—」两种横线（2026-12-18 截图复现）。
                Text {
                    visible: layoutB.hasTech(player.videoCodec)
                    text: qsTr("解码 ") + layoutB.codecShort(player.videoCodec)
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontS
                    // 整条信息栏都用等宽：栏内既有代号（H.264/d3d11va）也有数字（25.000 fps），
                    // 混着两族字体时同一行的基线宽窄不一，看起来像两套字号。
                    font.family: tokens.fontMono
                    // 显式均分：条宽 1256 时五栏靠左挤成一段反而失衡；均分后每栏等宽，窄窗自动收。
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    elide: Text.ElideRight
                    Layout.maximumWidth: 260
                }
                Text {
                    visible: layoutB.hasTech(player.hwdec)
                    text: qsTr("硬解 ") + player.hwdec
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontS
                    font.family: tokens.fontMono
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                }
                Text {
                    visible: layoutB.techMid && player.videoFps > 0
                    text: player.videoFps.toFixed(3) + " fps"
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontS
                    font.family: tokens.fontMono
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                }
                Text {
                    visible: layoutB.techMid && player.videoBitrate > 0
                    text: layoutB.bitrateText(player.videoBitrate)
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontS
                    font.family: tokens.fontMono
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                }
                // 宽屏才摆 HDR / 音轨数 / 字幕数：这三栏是补充信息，挤掉时长与状态更不划算。
                Text {
                    visible: layoutB.techFull && layoutB.hasTech(player.hdrMode)
                    text: qsTr("HDR ") + player.hdrMode
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontS
                    font.family: tokens.fontMono
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                }
                Text {
                    visible: layoutB.techFull && player.audioTracks.length > 0
                    text: qsTr("音轨 ") + player.audioTracks.length
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontS
                    font.family: tokens.fontMono
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                }
                Text {
                    visible: layoutB.techFull && player.subtitleTracks.length > 0
                    text: qsTr("字幕 ") + player.subtitleTracks.length
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontS
                    font.family: tokens.fontMono
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                }
            }
        }

        // 技术行与控制行之间的一条分隔线：同一块底板内部的分界，不再靠两种材料分。
        Rectangle {
            visible: controlBar.techVisible
            height: tokens.stroke
            anchors {
                left: parent.left
                right: parent.right
                leftMargin: tokens.spaceXL
                rightMargin: tokens.spaceXL
                top: techRow.bottom
            }
            color: tokens.border
        }

        // 4.1.3：底条本体上报悬停，走 uiState（C++ 单例），Main.qml 的 chromeHideTimer 取
        // 「底部热区 ∪ 本条」并集。4.1.2 写的 `Window.window.chromeBarHovered` 落在 QQuickView
        // 窗口对象上，属性不在那里，赋值被静默丢弃，判定恒 false，闪烁照旧。
        HoverHandler {
            // 不消费 hover：条内的按钮/滑杆还要各自拿悬停态。
            blocking: false
            onHoveredChanged: {
                if (typeof uiState !== "undefined")
                    uiState.barHovered = hovered
            }
        }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: layoutB.denseChrome ? tokens.spaceM : tokens.spaceXL
            anchors.rightMargin: layoutB.denseChrome ? tokens.spaceM : tokens.spaceXL
            // 条高 52 是照着「播放键 40 + 上下各 6」定的：这里的内距必须跟着条高走，
            // 继续用 spaceM(8) 会把 40 高的播放键挤出条外（被裁掉上下各 2px）。
            // 4.2.0：上面可能还压着技术行，整行必须再让出 techBand 那一段。
            anchors.topMargin: controlBar.techBand + (layoutB.denseChrome ? tokens.spaceXS : tokens.spaceS)
            anchors.bottomMargin: layoutB.denseChrome ? tokens.spaceXS : tokens.spaceS
            spacing: tokens.spaceM

            // 三段解剖（DESIGN-SYSTEM §13.4）：左=传输族（播放→-10s→+10s→音量→静音），
            // 中=进度与时间（吃掉剩余宽度），右=视图与窗口。
            // 以前进度条摆在这一行的最左、播放键在它右边：同一套控件 A/C 都是播放键打头，
            // 只有 B 把时间码顶到屏幕左边缘，切皮肤要重新找一遍播放键在哪。
            IconButton {
                buttonSize: tokens.ctrlH + 8
                iconSize: tokens.iconXL
                label: player.paused ? qsTr("播放") : qsTr("暂停")
                icon: layoutB.iconBase + (player.paused ? "play.svg" : "pause.svg")
                actionId: "playPause"
                onClicked: win.action("playPause")
            }
            IconButton {
                label: qsTr("后退 10 秒")
                icon: layoutB.iconBase + "seek-back.svg"
                actionId: "seekBack10"
                onClicked: win.action("seekBack10")
            }
            IconButton {
                label: qsTr("前进 10 秒")
                icon: layoutB.iconBase + "seek-forward.svg"
                actionId: "seekForward10"
                onClicked: win.action("seekForward10")
            }
            // 追剧动线（4.6.0 / T-53）：播放 → 前后 10 秒 → 上一集 → 下一集 → 跳片头。
            IconButton {
                label: qsTr("上一集")
                icon: layoutB.iconBase + "prev-episode.svg"
                actionId: "prevEpisode"
                onClicked: win.action("prevEpisode")
            }
            IconButton {
                label: qsTr("下一集")
                icon: layoutB.iconBase + "next-episode.svg"
                actionId: "nextEpisode"
                onClicked: win.action("nextEpisode")
            }
            // 跳片头：判据是设置里的片头秒数（skipIntro 走 introSkipSeconds 定点跳转），
            // 没配就压暗但仍可点，点开由回执说明原因。
            IconButton {
                label: qsTr("跳过片头")
                icon: layoutB.iconBase + "skip-intro.svg"
                opacity: (typeof prefs !== "undefined" && prefs.introSkipSeconds > 0) ? 1 : 0.55
                actionId: "skipIntro"
                onClicked: win.action("skipIntro")
            }
            VolumeBar {
                visible: layoutB.showVolume
                Layout.preferredWidth: tokens.transportVolumeW
                value: player.muted ? 0 : player.volume
                onVolumeSet: function (v) { win.action("volumeSet", v) }
            }
            IconButton {
                label: player.muted ? qsTr("取消静音") : qsTr("静音")
                icon: layoutB.iconBase + (player.muted ? "volume-mute.svg" : "volume.svg")
                active: player.muted
                actionId: "toggleMute"
                onClicked: win.action("toggleMute")
            }
            SeekBar {
                Layout.fillWidth: true
                position: player.position
                duration: player.duration
                live: player.live
                chapters: player.chapters
                abA: player.abLoopA
                abB: player.abLoopB
                previewEnabled: typeof prefs !== "undefined" ? prefs.seekPreview : true
                onSeekRequested: function (value) { win.action("seekTo", value) }
            }
            SpeedMenu { visible: layoutB.showSpeed }
            // 低频动作进溢出菜单（4.6.0 / T-53）。B 的右侧检查器已经常显章节与音轨，
            // 菜单里不再重复列章节一行（showChapters: false）。
            TransportOverflow {
                iconBase: layoutB.iconBase
                visibleWhen: true
                showChapters: false
                // 菜单要越过整条技术条：只抬 -height-spaceS 会压在码率/帧率那一行上。
                riseExtra: controlBar.techVisible ? layoutB.techBarHeight + tokens.spaceS : 0
            }
            IconButton {
                visible: layoutB.showTracks
                label: qsTr("音轨：%1 条").arg(player.audioTracks.length)
                icon: layoutB.iconBase + "audio-track.svg"
                actionId: "showAudioMenu"
                onClicked: win.action("showAudioMenu")
            }
            IconButton {
                visible: layoutB.showTracks
                label: qsTr("字幕：%1 条").arg(player.subtitleTracks.length)
                icon: layoutB.iconBase + "subtitle.svg"
                active: player.subtitleTracks.length > 0
                actionId: "showSubtitleMenu"
                onClicked: win.action("showSubtitleMenu")
            }
            // 章节入口搬进溢出菜单（4.6.0 / T-53），B 由检查器常显，菜单里不重复。
            // 设置与全屏（U-01）：从顶栏搬到控制条右端，和 A/C 同一位置——
            // 同一个动作在三套皮肤里不该一个在顶、一个在底。
            IconButton {
                label: qsTr("设置")
                icon: layoutB.iconBase + "settings.svg"
                actionId: "openSettings"
                onClicked: win.action("openSettings")
            }
            IconButton {
                label: win.fullscreen ? qsTr("退出全屏") : qsTr("全屏")
                icon: layoutB.iconBase + (win.fullscreen ? "fullscreen-exit.svg" : "fullscreen.svg")
                actionId: "toggleFullscreen"
                onClicked: win.action("toggleFullscreen")
            }
        }
    }

    // 视频区让位给右侧常驻检查器；布局切换时新布局会重新下发自己的内缩值。
    function syncVideoInsets() {
        if (typeof win === "undefined")
            return
        win.setVideoInsets(0, 0, layoutB.videoInsetRight, 0)
    }

    // 队列已经不在这里落地了（UI-02：三个皮肤统一由壳层开右侧浮窗），
    // 所以这里不再监听 openQueue，也不再往检查器切页签——避免同一次点击开两个队列。

    Component.onCompleted: layoutB.syncVideoInsets()
    Component.onDestruction: if (typeof win !== "undefined") win.setVideoInsets(0, 0, 0, 0)

    Connections {
        target: dock
        function onWidthChanged() { layoutB.syncVideoInsets() }
        function onVisibleChanged() { layoutB.syncVideoInsets() }
    }

    // 技术条的空值判定：空串和两种占位横线（— / -）都算「没有」，对应字段直接不占位。
    function hasTech(value) {
        if (value === undefined || value === null)
            return false
        const s = String(value).trim()
        return s !== "" && s !== "—" && s !== "-"
    }

    // player.videoCodec 会给出完整描述（H.264 / AVC / MPEG-4 AVC / ...），
    // 技术条只显示第一段，避免把其余字段挤出可视区。
    function codecShort(value) {
        if (!value || value === "")
            return "—"
        return String(value).split(" / ")[0]
    }

    function bitrateText(value) {
        if (!value || value <= 0)
            return "—"
        return (value / 1000000).toFixed(2) + " Mbps"
    }

    function fmt(seconds) {
        if (!seconds || seconds <= 0)
            return "00:00"
        var total = Math.floor(seconds)
        var h = Math.floor(total / 3600)
        var m = Math.floor((total % 3600) / 60)
        var s = total % 60
        function pad(v) { return v < 10 ? "0" + v : "" + v }
        return (h > 0 ? h + ":" : "") + pad(m) + ":" + pad(s)
    }
}
