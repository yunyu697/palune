import QtQuick
import QtQuick.Layouts
import "../../tokens"
import "../../components"
import "../../components/Dock.js" as Dock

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
    // 视频区右侧让给常驻检查器的宽度（含 12 的安全间距）。空态卡居中与视频内缩
    // 都从这里取，避免两处各算一遍、改一处忘另一处。
    // 检查器让位时（面板打开）若走挤压档，右缘让给队列列宽；悬浮档画面回到整幅。
    // 判定与 A/C 同一份（components/Dock.js）：B 的队列也是同一张浮窗，能成列。
    readonly property string overlayName: typeof uiState !== "undefined" ? uiState.overlayName : ""
    readonly property int columnWidth: Dock.panelColumn(tokens, layoutB.overlayName, layoutB.width, layoutB.compact)
    readonly property bool columnOpen: Dock.squeezePanel("B",
                                                          typeof prefs !== "undefined" ? prefs.panelDock : "float",
                                                          layoutB.overlayName,
                                                          layoutB.overlayName === "queue",
                                                          layoutB.columnWidth,
                                                          layoutB.width) !== ""
    readonly property int columnReserve: Dock.chromeReserve(tokens, layoutB.width, layoutB.compact, layoutB.overlayName)
    readonly property int videoInsetRight: dock.visible ? dock.width + 12
                                                         : (layoutB.columnOpen ? layoutB.columnWidth : 0)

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
    readonly property bool showAspect: capacity.showAspect

    // B 的控制条横跨整窗、右侧检查器不占控制条那一行，所以只要扣两侧内边距、
    // 进度条最小宽度与常驻动作；不做「宽窗多给一点」的额外补偿。
    TransportCapacity {
        id: capacity
        compact: layoutB.compact
        freeWidth: Math.max(0, layoutB.width - (layoutB.columnOpen ? layoutB.columnReserve : 0)
                               - (layoutB.compact ? tokens.spaceM : tokens.spaceXL) * 2
                               - (tokens.seekLabelW * 2 + tokens.spaceM * 2 + tokens.seekTrackMin)
                               - ((tokens.ctrlH + 8) + tokens.ctrlH * 5 + tokens.spaceM * 6))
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

    // 右列不透明底：B 的视频窗按检查器宽度向右内缩（dockWidth + 12），检查器上下留白
    // 与底部的右列区域没有视频；而 topBar/techBar/controlBar 都是半透明玻璃，
    // 桌面/上一个窗口会直接透上来（实机表现为「右侧变透明」）。
    // 先在整个右列铺一层不透明底，宽度与 WindowController::setVideoInsets 的右内缩完全一致。
    Rectangle {
        id: sideBackdrop
        // 与 dock 同步让位：这层是不透明底，留在面板之上会把面板右侧整块盖住。
        // 这层刻意保持硬切：它是垫子不是控件，跟着淡入淡出会在过渡里露出半透的洞，
        // 真正在动的是压在它上面的 topBar 与 dock。
        visible: uiState.chromeVisible && !layoutB.overlayAny
        anchors { top: parent.top; right: parent.right; bottom: parent.bottom }
        anchors.topMargin: layoutB.topBarHeight + 8
        width: layoutB.dockWidth + 12
        // 4.1.3：这层必须**撑到窗口底**，不能跟着 dock 的高度走。
        // 原来写 `height: dock.height`，而 dock 是内容自适应高（满高时只有 5～6 行），
        // 于是面板下方那一整片右列没有任何底——主窗是透明 QQuickView、视频窗只盖视频区，
        // 那块就直接透出桌面壁纸。浅色主题下壁纸是蓝灰的，整窗看起来又脏又泛蓝。
        color: tokens.layerSolidAlt
    }

    // 顶部扁平栏：U-01 合并后只留「品牌 + 面板入口 + 窗控」。
    // 三枚页签搬进检查器头部（它们切的是面板自己的页），设置与全屏搬进控制条右端
    // （与 A/C 同位置）。顶栏因此从 52 收到 36，只做导航归属、不再承担播放动作。
    Rectangle {
        id: topBar
        visible: uiState.chromeReveal > 0.004
        opacity: uiState.chromeReveal
        transform: Translate { y: (1 - uiState.chromeReveal) * -6 }
        height: layoutB.topBarHeight
        // 挤压档：右端让出队列列宽，窗控停在画面右缘（否则系统控件会画在面板底色上）。
        anchors { top: parent.top; left: parent.left; right: parent.right
                  rightMargin: layoutB.columnOpen ? layoutB.columnReserve : 0 }
        // 4.1.3：顶栏是「窗口自己的面」，不是「压在画面上的控制条」。
        // 用 chromePlate 会跟着控制条不透明度一起变透明，浅色档下一透就露出视频黑场/桌面，
        // 整条变灰。表面恒定不透明（chromeSurface），控制条自己保留可调 alpha。
        color: tokens.chromeSurface

        ChromeSheen { anchors.fill: parent }

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: tokens.spaceXL
            anchors.rightMargin: tokens.spaceL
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
                label: qsTr("播放队列")
                icon: layoutB.iconBase + "queue.svg"
                actionId: "openQueue"
                onClicked: win.action("openQueue")
            }

            Item { Layout.fillWidth: true }

            WindowButtons {
                Layout.alignment: Qt.AlignVCenter
                // 顶栏有 glass 底板，不是直接压画面：走界面色，浅色下才是深字浅底。
                overVideo: false
                compact: layoutB.compact
            }
        }
    }

    // 右侧检查器
    // 右侧检查器：设计稿里是浮在视频之上的独立卡片（四周留 12px，圆角 8），
    // 不是贴死窗口右缘/底缘的实心栏。
    Rectangle {
        id: dock
        objectName: "dockB"
        // 覆盖面板打开时让位：布局槽位 z 高于面板，检查器与它的不透明底会压住面板右侧。
        visible: !layoutB.overlayAny && uiState.chromeReveal > 0.004
        opacity: uiState.chromeReveal
        // 检查器是从右边收进来的那一列，所以位移走 x（+8）而不是 y。
        transform: Translate { x: (1 - uiState.chromeReveal) * 8 }
        width: layoutB.dockWidth
        radius: tokens.radiusS
        anchors {
            right: parent.right
            top: parent.top
            rightMargin: tokens.spaceL
            topMargin: layoutB.topBarHeight + 8
        }
        // 高按内容自适应（方案 A）：满高时只有 5～6 行内容，下面整片是空壳，
        // 看起来像「没加载完」。内容再多也只长到技术条之上的安全线。
        readonly property real maxDockHeight: parent.height - (layoutB.topBarHeight + 8)
                                             - (layoutB.techBarHeight + layoutB.controlBarHeight + 16)
        height: Math.min(maxDockHeight, contentColumn.implicitHeight + tokens.spaceM * 2)
        // 不透明底：alpha 0xf2 会让视频透上来，实机表现为「点击后右栏变透明」。
        color: tokens.layerSolidAlt
        border.width: tokens.stroke
        border.color: tokens.border
        // 内容再多也不许画到卡片外：矮窗口里宁可列表短一截，也不要半行字压在卡片边缘外。
        clip: true
        // 显式压在控制条之上、且留 16px 安全间距，避免任何状态（主题切换/紧凑切换）
        // 下与控制条重叠（alpha10 问题 4）。
        z: 2

        ColumnLayout {
            id: contentColumn
            anchors {
                left: parent.left
                right: parent.right
                top: parent.top
                margins: tokens.spaceM
            }
            spacing: tokens.spaceS

            // 页签组（U-01）：原来在顶栏，现在收进检查器头部——它们切的是这个面板里的页，
            // 是面板自身状态，不该占窗口那层常驻高度。选中态仍用图标底色，不加粗文字。
            RowLayout {
                Layout.fillWidth: true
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

    // 底部技术信息条（设计稿 §4：字段来自播放器门面 player 暴露的技术属性；空态隐藏）
    Rectangle {
        id: techBar
        // 面板打开时收起：这层是纯信息条（解码/帧率/时长），留在面板上会糊住面板底部，
        // 而底部控制条属于可操作控件，必须留着。
        visible: !layoutB.denseChrome && layoutB.hasFile
                 && layoutB.techHasAny && !layoutB.overlayAny
                 && uiState.chromeReveal > 0.004
        opacity: uiState.chromeReveal
        transform: Translate { y: (1 - uiState.chromeReveal) * 6 }
        height: layoutB.techBarHeight
        // 4.1.4：跟控制条成一纵列（同宽、同左缘），不再横贯整幅。
        // 这条是实色表面，铺到右列上时与右列同色粘成一片，等于把右列底部「吃掉」一块，
        // 加上下面那条半宽的控制条，底部就出现两套宽度、两种底色的错位。
        width: controlBar.width
        anchors {
            left: parent.left
            leftMargin: controlBar.barGap
            bottom: controlBar.top
            bottomMargin: tokens.spaceS
        }
        radius: tokens.radiusM
        // 4.1.3：技术条与顶栏同属「窗口表面」，不透明；layerOverlay 的 0xF2 也在黑场上
        // 掉一档，浅色主题下会跟画面糊成一层灰。
        color: tokens.chromeSurface
        border.width: tokens.stroke
        border.color: tokens.border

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
                elide: Text.ElideRight
                Layout.maximumWidth: 260
            }
            Text {
                visible: layoutB.hasTech(player.hwdec)
                text: qsTr("硬解 ") + player.hwdec
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.family: tokens.fontMono
            }
            Text {
                visible: layoutB.techMid && player.videoFps > 0
                text: player.videoFps.toFixed(3) + " fps"
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.family: tokens.fontMono
            }
            Text {
                visible: layoutB.techMid && player.videoBitrate > 0
                text: layoutB.bitrateText(player.videoBitrate)
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.family: tokens.fontMono
            }
            // 宽屏才摆 HDR / 音轨数 / 字幕数：这三栏是补充信息，挤掉时长与状态更不划算。
            Text {
                visible: layoutB.techFull && layoutB.hasTech(player.hdrMode)
                text: qsTr("HDR ") + player.hdrMode
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.family: tokens.fontMono
            }
            Text {
                visible: layoutB.techFull && player.audioTracks.length > 0
                text: qsTr("音轨 ") + player.audioTracks.length
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.family: tokens.fontMono
            }
            Text {
                visible: layoutB.techFull && player.subtitleTracks.length > 0
                text: qsTr("字幕 ") + player.subtitleTracks.length
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                font.family: tokens.fontMono
            }
        }
    }

    // 底部控制条
    Rectangle {
        id: controlBar
        visible: uiState.chromeReveal > 0.004
        opacity: uiState.chromeReveal
        transform: Translate { y: (1 - uiState.chromeReveal) * 6 }
        height: layoutB.controlBarHeight
        // 4.1.4：底部条改成靠左的浮动短条，不再横贯整幅。
        // 原来它铺满到窗口右缘（列开时收到列左缘），于是同一条水平带上出现两种底色：
        // 左段是 chromePlate 压黑场（0.8 白 → #dadbde），右段是同一层压在不透明的右列上
        // （更白），两者在列边界处硬接；右列本身是一根到底的白柱，条又被它截断，
        // 看起来就是「控制栏底下有两种底」。压成短条后两段都在黑场上，单色，右列保持完整。
        readonly property int barGap: layoutB.denseChrome ? tokens.spaceM : tokens.spaceL
        readonly property int barMaxWidth: 720
        width: layoutB.denseChrome
               ? Math.max(0, parent.width - barGap * 2)
               : Math.min(barMaxWidth,
                          Math.max(320, parent.width - (layoutB.columnOpen ? layoutB.columnReserve : 0) - barGap * 2))
        anchors { left: parent.left; bottom: parent.bottom
                  leftMargin: barGap; bottomMargin: barGap }
        color: tokens.chromePlate
        radius: tokens.radiusM
        border.width: tokens.stroke
        border.color: tokens.border

        // 4.1.4：底板有了圆角，玻璃档那道光必须跟着圆，否则四个角上会露出直角高光
        ChromeSheen { anchors.fill: parent; cornerRadius: tokens.radiusM; reach: 0.22 }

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
            anchors.topMargin: layoutB.denseChrome ? tokens.spaceXS : tokens.spaceS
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
            // 画面比例：非自动档点亮，提示画面已被改过。
            IconButton {
                visible: layoutB.showAspect
                label: qsTr("画面比例")
                icon: layoutB.iconBase + "aspect.svg"
                active: player.aspectRatio !== "" && player.aspectRatio !== "auto"
                actionId: "showAspectMenu"
                onClicked: win.action("showAspectMenu")
            }
            IconButton {
                visible: layoutB.showTracks
                label: qsTr("音轨：%1 条").arg(player.audioTracks.length)
                icon: layoutB.iconBase + "audio-track.svg"
                actionId: "showAudioMenu"
                onClicked: win.action("showTrackMenu", "audio")
            }
            IconButton {
                visible: layoutB.showTracks
                label: qsTr("字幕：%1 条").arg(player.subtitleTracks.length)
                icon: layoutB.iconBase + "subtitle.svg"
                active: player.subtitleTracks.length > 0
                actionId: "showSubtitleMenu"
                onClicked: win.action("showTrackMenu", "subtitle")
            }
            // A7：无章节也保留入口，只在视觉上压暗；点开由菜单空态文案解释。
            IconButton {
                visible: layoutB.showTracks
                label: qsTr("章节：%1 个").arg(player.chapters.length)
                icon: layoutB.iconBase + "chapters.svg"
                opacity: player.chapters.length > 0 ? 1 : 0.55
                actionId: "showChapterMenu"
                onClicked: win.action("showTrackMenu", "chapters")
            }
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
