import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "components"
import "components/Dock.js" as Dock
import "tokens"

// 设置面板（6 页）：通用 / 播放 / 字幕 / 音频 / 快捷键 / 关于。
// 截图模式通过 page 属性直接定位到某一页。
Item {
    id: panelRoot
    objectName: "settingsPanel"
    signal closeRequested()

    property bool shotMode: false
    property int page: 0
    // 改键捕获：非空时，设置窗口根节点把下一次按键写入该动作。
    property string captureActionId: ""
    // 独立顶层窗口模式：隐藏压暗层，卡片铺满自身窗口，圆角与原生 Region 共用 panelRadius。
    property bool windowMode: false
    property int panelRadius: tokens.radiusL
    // 4.8.0（T-20）：内容块的宽度基准 = 该主题设计宽（C++ 经 settingsDesignWidth 下发）。
    // 窗口上限是设计宽 ×1.25，多出来的部分只变成两侧留白——内容块自己也按设计宽居中，
    // 所以放宽窗口不会把行内弹簧拉成「一行横跳半屏」（4.3.4 的原始缺陷）。
    // 值缺失（浮层态/独立预览）时退化为 0，即「不居中，铺满」。
    readonly property int designWidth: typeof settingsDesignWidth !== "undefined"
                                       ? settingsDesignWidth : 0
    // 卡片内边距：竖向沿用原值；横向在宽窗里均分多出来的宽度，让内容块恒为设计宽。
    readonly property int padV: panelRoot.narrow ? tokens.spaceL : tokens.space3XL
    readonly property int padH: {
        const base = panelRoot.padV
        if (!panelRoot.windowMode || panelRoot.designWidth <= 0)
            return base
        const extra = Math.max(0, panelRoot.width - panelRoot.designWidth)
        return base + Math.round(extra / 2)
    }

    Tokens { id: tokens }

    readonly property color accent: tokens.accent
    readonly property color textColor: tokens.text
    readonly property color mutedColor: tokens.textMuted
    readonly property color lineColor: tokens.border
    // 内容视口背后那一层（滚动收边用的就是它）：独立窗口是 panelElevated，
    // 浮层态是卡片的 layerCard。渐变两端必须是「视口真正压住的那个底色」，
    // 换成别的色阶会在上下缘留下一条比卡片更亮/更暗的带。
    readonly property color viewportBase: panelRoot.windowMode ? tokens.panelElevated : tokens.layerCard

    // 换页即回顶：各页共用同一个 Flickable，contentY 不复位就会把新页首标题裁在视口外。
    onPageChanged: contentScrollY = 0

    // 快捷键页筛选框的键盘入口（设置窗 Keys.onPressed 调这两个）：
    // Ctrl+F 落到筛选框并全选，Esc 先清筛选、再按一次才关窗——长表里翻的时候不该把窗关掉。
    readonly property bool keyFilterHasText: shortcutsPage.keyFilter !== ""
    function focusKeyFilter() {
        if (page !== pageIndex("shortcuts") || captureActionId !== "")
            return false
        keyFilterField.forceActiveFocus()
        keyFilterField.selectAll()
        return true
    }
    function clearKeyFilter() {
        if (!keyFilterHasText)
            return false
        keyFilterField.text = ""
        shortcutsPage.keyFilter = ""
        return true
    }

    // ---------- 对外索引（4.5.0 命令面板要搜设置项） ----------
    // 设置行文案的唯一真身就是各页里的 SettingRow（label / tech / hint），
    // 命令面板运行期向这里要索引，**不把行抄进 specs/capabilities.tsv**——
    // 抄一份就多一份清单，改一处不改另一处，正是本批要消灭的东西。
    // key 用「页 + 标签」而不是序号：行序变动不会让已记住的 key 失效。
    readonly property var paletteEntries: panelRoot.searchIndex.map(function (it) {
        return { "key": it.pageKey + "|" + it.label,
                 "page": it.pageKey,
                 "pageTitle": panelRoot.pageTitleOf(it.pageKey),
                 "label": it.label,
                 "tech": it.tech }
    })
    // 面板选中一条设置项后：切页 → 滚到该行 → 高亮 1.6s，出口仍是原来那个控件。
    function activateEntry(key) {
        const idx = panelRoot.searchIndex
        for (let i = 0; i < idx.length; ++i) {
            if (idx[i].pageKey + "|" + idx[i].label === key) {
                panelRoot.activateSearchResult(idx[i])
                return true
            }
        }
        return false
    }

    // ---------- 设置页全局搜索（3.4） ----------
    // 十页一百多行，「记不住在哪项在哪页」是这一页最实际的问题。搜索只做定位，不改任何设置：
    // 点结果为「切到那一页 + 滚到该行 + 标签短暂变色」，出口仍是原来的控件。
    // 索引在一次 Component.onCompleted 里建好（行是静态的），之后只有查询词变化才重算。
    property string searchText: ""
    property var searchIndex: []
    property int searchSelected: -1
    property Item highlightedRow: null
    property Item pendingScrollRow: null
    readonly property bool searchActive: panelRoot.searchText.trim() !== ""
    // 3.5：窄窗（宽 < 720 或高 < 520）与 C 胶囊弹窗的顶栏塞不进 260 宽输入框
    // （480 宽时标题 + 关闭就只剩几十像素），所以收成放大镜；
    // 点开后顶栏整行交给输入条 + 「取消」，标题与「关闭」暂时让位。
    // 入口位置始终在顶栏右侧，宽窗是框、窄窗是同一个位置的放大镜，语义只有一种。
    property bool searchExpanded: false
    readonly property bool searchInline: !panelRoot.narrow && !panelRoot.capsulePopup
    // 真正「展开成整行输入条」的状态，只有两种来源：
    //   ① 窄窗/胶囊点了放大镜；② 窄窗下正在搜索（窄窗没别的地方能显示查询词）。
    // 宽窗永远不展开：窗口从窄拖宽时 searchExpanded 可能残留 true，
    // 若直接用 searchExpanded 控可见性，宽窗会莫名其妙变成整行输入条并把「关闭」藏起来
    // （--settings-query 首帧 narrow 尚未定型，实测就是这么踩到的）。
    readonly property bool searchExpandedNow: !panelRoot.searchInline
                                              && (panelRoot.searchExpanded || panelRoot.searchActive)
    readonly property bool searchShown: panelRoot.searchInline || panelRoot.searchExpandedNow
    // 结果行高：3.5 起固定两行（标签 + 说明摘要），键盘跳行与滚动定位都按它算。
    readonly property int searchRowH: 56

    function focusSearch() {
        if (typeof searchField === "undefined")
            return false
        // 窄窗/胶囊第一次 Ctrl+F 或点放大镜：先把顶栏展开成输入条，下一帧再抢焦点
        // （对象刚 visible 时 forceActiveFocus 会落空）。
        if (!panelRoot.searchShown)
            panelRoot.searchExpanded = true
        searchFocusTimer.restart()
        return true
    }
    // 收起展开态输入条：顶栏还给标题与「关闭」，同时清空搜索。
    function collapseSearch() {
        if (!panelRoot.searchExpandedNow)
            return false
        panelRoot.searchExpanded = false
        panelRoot.clearSearch()
        return true
    }
    function clearSearch() {
        if (panelRoot.searchText === "" && panelRoot.searchSelected === -1)
            return false
        panelRoot.searchText = ""
        panelRoot.searchSelected = -1
        // 用户敲过字之后 TextField.text 的绑定就被 Qt 断开了，只改 searchText
        // 输入框里会留着旧文字，所以清搜索要连输入框一起抹掉。
        if (typeof searchField !== "undefined")
            searchField.text = ""
        return true
    }
    function pageTitleOf(key) {
        const i = panelRoot.pageIndex(key)
        return i >= 0 ? panelRoot.pageTitles[i] : key
    }
    // 递归收集页内所有的 SettingRow。认 isSettingRow 而不认「有没有 label」：
    // PillButton 也有 label，会把「改键 / 解绑 / 默认」当设置项收进来。
    function collectSettingRows(item, pageKey, out) {
        const kids = item.children
        for (let i = 0; i < kids.length; ++i) {
            const c = kids[i]
            if (c === null || c === undefined)
                continue
            if (c.isSettingRow === true && String(c.label) !== "") {
                out.push({ "obj": c, "pageKey": pageKey, "label": String(c.label),
                           "tech": String(c.tech), "hint": String(c.hint) })
            }
            if (c.children !== undefined)
                panelRoot.collectSettingRows(c, pageKey, out)
        }
    }
    function buildSearchIndex() {
        const defs = [[generalPage, "general"], [associationsPage, "associations"],
                      [playbackPage, "playback"], [mousePage, "mouse"],
                      [subtitlePage, "subtitle"], [audioPage, "audio"],
                      [shortcutsPage, "shortcuts"], [serverForm, "library"],
                      [storagePage, "storage"], [aboutPage, "about"]]
        const out = []
        for (let i = 0; i < defs.length; ++i) {
            if (defs[i][0] !== null && defs[i][0] !== undefined)
                panelRoot.collectSettingRows(defs[i][0], defs[i][1], out)
        }
        panelRoot.searchIndex = out
    }
    // 匹配口径与快捷键页筛选一致：按词拆、「与」关系、空格与 + 都当分隔符。
    // 干草堆里放标签 / 配置键 / 说明 / 页名——搜「osd」能靠配置键命中，搜「鼠标」能整页列出。
    function searchMatches() {
        const needle = panelRoot.searchText.trim().toLowerCase()
        if (needle === "")
            return []
        const words = needle.split(/[\s+]+/).filter(function (t) { return t !== "" })
        if (words.length === 0)
            return []
        const idx = panelRoot.searchIndex
        const scored = []
        for (let i = 0; i < idx.length; ++i) {
            const it = idx[i]
            const strip = function (s) { return String(s).toLowerCase().replace(/[\s+、·]/g, "") }
            const label = strip(it.label)
            const tech = strip(it.tech)
            const hint = strip(it.hint)
            const page = strip(panelRoot.pageTitleOf(it.pageKey))
            let hit = true
            // 相关度按「命中的是哪一段」加权：标签 > 页名 > 配置键 > 说明。
            // 不加权的话搜「字幕」时播放页里仅仅在说明中提到字幕的几行会排到
            // 字幕页真正叫「字号 / 颜色 / 字体」的那批前面，看着像搜错了。
            let score = 0
            for (let w = 0; w < words.length; ++w) {
                const t = words[w].replace(/[\s+、·]/g, "")
                if (label.indexOf(t) >= 0)
                    score += 4
                else if (page.indexOf(t) >= 0)
                    score += 3
                else if (tech.indexOf(t) >= 0)
                    score += 2
                else if (hint.indexOf(t) >= 0)
                    score += 1
                else { hit = false; break }
            }
            if (hit)
                scored.push({ "item": it, "score": score, "order": i })
        }
        // 同分保持页序与行序（稳定排序），否则同一页里的行会自己换位。
        scored.sort(function (a, b) {
            return b.score !== a.score ? b.score - a.score : a.order - b.order
        })
        const out = []
        for (let s = 0; s < scored.length; ++s)
            out.push(scored[s].item)
        return out
    }
    function activateSearchResult(item) {
        if (item === null || item === undefined)
            return
        panelRoot.clearSearch()
        panelRoot.page = panelRoot.pageIndex(item.pageKey)
        panelRoot.pendingScrollRow = item.obj
        panelRoot.highlightRow(item.obj)
        // 页切换会把 contentY 复位到 0；滚到行必须等这一帧的布局算完，所以走一次短延时。
        scrollToRowTimer.restart()
    }
    function highlightRow(row) {
        if (panelRoot.highlightedRow !== null && panelRoot.highlightedRow !== row)
            panelRoot.highlightedRow.highlighted = false
        panelRoot.highlightedRow = row
        if (row !== null && row !== undefined)
            row.highlighted = true
        highlightTimer.restart()
    }
    function scrollToRow(row) {
        if (row === null || row === undefined)
            return
        const y = row.mapToItem(contentColumn, 0, 0).y
        const maxY = Math.max(0, contentFlick.contentHeight - contentFlick.height)
        contentFlick.contentY = Math.min(Math.max(0, y - tokens.space3XL), maxY)
    }

    Timer {
        id: highlightTimer
        interval: 1600
        onTriggered: {
            if (panelRoot.highlightedRow !== null) {
                panelRoot.highlightedRow.highlighted = false
                panelRoot.highlightedRow = null
            }
        }
    }
    Timer {
        id: scrollToRowTimer
        interval: 90
        onTriggered: {
            panelRoot.scrollToRow(panelRoot.pendingScrollRow)
            panelRoot.pendingScrollRow = null
        }
    }
    // 展开顶栏输入条的那一帧之后再抢焦点：TextField 刚 visible 时 forceActiveFocus 会落空。
    Timer {
        id: searchFocusTimer
        interval: 0
        onTriggered: {
            if (typeof searchField === "undefined")
                return
            searchField.forceActiveFocus()
            searchField.selectAll()
        }
    }
    // 走查钩子 --settings-search-select 的落地时机：设选中项必须等结果列表把高度算出来，
    // 否则 contentHeight 还是 0，滚动跟随会算不出该滚到哪（Component.onCompleted 那一帧测到过）。
    Timer {
        id: searchSelectPreset
        interval: 200
        property int value: -1
        onTriggered: {
            if (value >= 0)
                panelRoot.searchSelected = value
        }
    }

    // 键盘 ↑↓ 挪选中项时把那一行滚进视野（3.5 前只改底色不滚动：
    // 结果多于可见条数时按到第 12 条就看不见选中项了）。只做最小滚动，不把列表拉回顶部。
    onSearchSelectedChanged: panelRoot.ensureSearchRowVisible()

    function ensureSearchRowVisible() {
        if (typeof searchFlick === "undefined" || panelRoot.searchSelected < 0)
            return
        // 视口还没成型（高度 0）时算不出该滚到哪，直接跳过——
        // 钩子落地/结果刚出来那一帧会遇到。
        if (searchFlick.height <= 0)
            return
        const h = panelRoot.searchRowH
        const top = panelRoot.searchSelected * h
        const bottom = top + h
        const view = searchFlick.height
        const maxY = Math.max(0, searchFlick.contentHeight - view)
        let y = searchFlick.contentY
        if (top < y)
            y = top
        else if (bottom > y + view)
            y = bottom - view
        searchFlick.contentY = Math.min(Math.max(0, y), maxY)
    }

    readonly property bool hasWindow: typeof win !== "undefined"
    readonly property string appVersion: hasWindow ? win.version
                                                    : (typeof updater !== "undefined" ? updater.currentVersion : "")
    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact
    // Plex 适配器只走直连 Play（playbackUrl 固定 DirectPlay），播放方式对它无意义。
    readonly property bool plexPrimary: typeof library !== "undefined"
                                        && library.serverKind === "plex"
    // 设置形态跟随布局（设计稿 §1.3）：A 居中 1020×660 双栏、B 居中 1080×660 三栏、
    // C 右下 560×452 弹出卡（两栏：导航 + 表单）。
    readonly property string layoutMode: typeof themeRegistry !== "undefined"
                                         ? themeRegistry.currentTheme : "A"
    readonly property bool capsulePopup: panelRoot.layoutMode === "C"
    // 设计稿 a-settings / b-settings 均为「导航 + 表单 + 字幕预览」三栏；A 旧实现只有两栏，
    // 右侧留出大片空白，与原型不一致。C 保持两栏弹出卡。
    readonly property bool threeColumn: (panelRoot.layoutMode === "A"
                                         || panelRoot.layoutMode === "B")
                                        && !panelRoot.narrow
    // 第三栏是「字幕预览 + BT.2390」，只跟播放/字幕两页有关。
    // 之前它对所有页面常驻，在「媒体库」这类页上既是无关内容又白占 1/3 宽（体验走查 EX-14）。
    readonly property bool previewColumn: panelRoot.threeColumn
                                          && !panelRoot.searchActive
                                          && (panelRoot.page === panelRoot.pageIndex("playback")
                                              || panelRoot.page === panelRoot.pageIndex("subtitle"))
    readonly property int cardWidth: panelRoot.windowMode
                                     ? panelRoot.width
                                     : (panelRoot.capsulePopup
                                        ? Math.min(tokens.settingsCardCW, parent.width - tokens.space3XL)
                                        : Math.min(panelRoot.layoutMode === "B" ? tokens.settingsCardWB
                                                                                : tokens.settingsCardW,
                                                   parent.width - (panelRoot.narrow ? tokens.spaceXL
                                                                                    : tokens.settingsGutter)))
    // 浮层形态下，标题栏是压在面板上面的一层（它不是面板的一部分）。
    // 窗口一矮，卡片几乎填满高度、y 就被居中到很小，面板自己的「设置 / 关闭」整行钻到
    // 标题栏底下（660×500 实测：标题被 PALU 标题条裁掉一半，「关闭」和窗口按钮叠在一起）。
    // 所以浮层要先让出标题栏高度，再在剩下的区域里居中。
    readonly property int overlayTop: panelRoot.windowMode || panelRoot.capsulePopup
                                      ? 0
                                      : (panelRoot.layoutMode === "B" ? tokens.topBarB
                                                                      : tokens.topBarHeight)
    // 底部同理：控制条也是压在浮层上面的常驻 chrome，卡片伸进去就会被它盖掉最后一屏内容
    // （660×500 实测：新加的「观看历史」说明与「导出配置…」整行都落在控制条底下）。
    readonly property int overlayBottom: panelRoot.windowMode || panelRoot.capsulePopup
                                         ? 0
                                         : (panelRoot.layoutMode === "B" ? tokens.controlBarB
                                                                        : tokens.transportHeight)
    readonly property int overlayAvailable: Math.max(0, parent.height - panelRoot.overlayTop
                                                        - panelRoot.overlayBottom)
    readonly property int cardHeight: panelRoot.windowMode
                                      ? panelRoot.height
                                      : (panelRoot.capsulePopup
                                         ? Math.min(tokens.settingsCardCH, parent.height - tokens.space3XL)
                                         : Math.min(tokens.settingsCardH,
                                                    panelRoot.overlayAvailable
                                                    - (panelRoot.narrow ? tokens.spaceL
                                                                        : tokens.settingsGutter)))
    // 窄/矮窗口（480×270 及紧凑断点附近）：页签改横向、内容区可滚动，
    // 避免设置卡片超出窗口造成截断（M2 缩放基线判据）。
    // 独立窗口（windowMode）同样要判：小屏上 Windows 会把 1020×660 压到屏幕尺寸，
    // 这时仍按「宽栏 + 固定宽度卡片」排版，就会出现标题被裁、卡片钻到滚动条下面的问题。
    readonly property bool narrow: !panelRoot.capsulePopup
                                   && (panelRoot.width < tokens.bpCompact
                                       || panelRoot.height < tokens.bpShort)

    // 滚动位置：截图/走查通过 alias 读写，页签切换时必须回到顶部，
    // 否则从长页（存储/关于）滚下来再切到短页，新页的第一个标题就贴在裁切边上。
    property alias contentScrollY: contentFlick.contentY

    // 走查钩子（PALUNE_SHOT_PIN=settings-scroll）：视口上缘的收边只在「滚到中间」时
    // 才看得见，抓图通道没有滚动这类输入。落地 1.2s（内容高度已定型）后滚到正中间，
    // 上下两侧都还有余量，一张图能把上下两条收边同时拍进来。
    readonly property bool shotScrollPin: typeof win !== "undefined"
                                         && (win.shotPin("settings-scroll")
                                             || win.shotPin("settings-scroll-deep")
                                             || win.shotPin("settings-scroll-end"))
    // 三档落点：0.36 落在「外观」页的布局卡带上（最容易切出半张卡的深度），0.62 落在长页中段
    // （切在正文行中间），0.95 落在页尾（长页最下面几行只有到这儿才看得到）。
    // 只拍一档永远可能正好落在两行之间的空隙，那种图"很干净"，但那不是判据成立，只是没切到东西。
    readonly property bool shotScrollDeep: typeof win !== "undefined" && win.shotPin("settings-scroll-deep")
    readonly property bool shotScrollEnd: typeof win !== "undefined" && win.shotPin("settings-scroll-end")
    readonly property real shotScrollFactor: shotScrollEnd ? 0.95 : (shotScrollDeep ? 0.62 : 0.36)
    // 对照钩子（PALUNE_SHOT_PIN=settings-scroll,settings-nofade）：把收边关掉，
    // 用同一个滚动位置拍"修前"那一张。判据要能被证伪——拿不出"没有收边就露残片"的
    // 同位置对照图，就没法证明这条判据在管什么（只能证明"看起来还行"）。
    readonly property bool shotFadeOff: typeof win !== "undefined" && win.shotPin("settings-nofade")
    Timer {
        running: panelRoot.shotScrollPin
                 && contentFlick.contentHeight > contentFlick.height + 0.5
        interval: 1200
        onTriggered: contentScrollY = Math.round(Math.max(0, contentFlick.contentHeight
                                                              - contentFlick.height)
                                                  * panelRoot.shotScrollFactor)
    }

    // 截图/自检用：翻到「关于」页并打开下载通道下拉，取证看得到展开态。
    function openUpdateChannels() {
        panelRoot.page = panelRoot.pageIndex("about")
        updateSection.openChannelMenu()
    }

    // 页签 = 稳定 key + 内部页号。页签索引不等于内部页号：媒体库关掉时整项从
    // 页签里摘掉，但内容页仍按自己的 key 判断，所以每项自带 page。
    // 按 index 直接切页的老写法在「动态少一页」时必然错位（点存储会开媒体库）。
    readonly property var pageKeys: ["general", "associations", "playback", "mouse", "subtitle",
                                     "audio", "shortcuts", "library", "storage", "about"]
    readonly property var pageTitles: [qsTr("通用"), qsTr("文件关联"), qsTr("播放"), qsTr("鼠标"),
                                       qsTr("字幕"), qsTr("音频"), qsTr("快捷键"), qsTr("媒体库"),
                                       qsTr("存储"), qsTr("关于")]
    // 页身份只认 key，不认序号：`page === 3` 这种写法在中间插一页就会整排错位
    // （1.6.0 的「选存储打开媒体库」就是这么来的）。要判某页，用 pageIndex("storage")。
    function pageIndex(key) {
        return panelRoot.pageKeys.indexOf(key)
    }
    // 媒体库总开关：关掉时页签与内容页一起消失，不留「点进去是空页」的页签。
    readonly property bool libraryEnabled: typeof win !== "undefined" ? win.libraryEnabled : true
    // 左栏分组导航：九页平铺已是列表极限，按「常用 / 内容与文件 / 系统」分区。
    // 分组只决定显示顺序，页身份仍是 pageKeys 的索引（PALUNE_SETTINGS_PAGE 口径不变）。
    readonly property var pageGroups: [
        { "title": qsTr("常用"), "keys": ["general", "playback", "mouse", "subtitle", "audio"] },
        { "title": qsTr("内容与文件"), "keys": ["library", "associations"] },
        { "title": qsTr("系统"), "keys": ["shortcuts", "storage", "about"] }
    ]
    // 一组里的可见页签：媒体库关掉时整项摘掉（组内少一项，组不消失）。
    function groupTabs(group) {
        const out = []
        for (let i = 0; i < group.keys.length; ++i) {
            const key = group.keys[i]
            if (key === "library" && !panelRoot.libraryEnabled)
                continue
            out.push({ "key": key, "title": panelRoot.pageTitles[panelRoot.pageIndex(key)],
                       "page": panelRoot.pageIndex(key) })
        }
        return out
    }
    // 窄窗口的横向页签按分组顺序摊平，保证宽窄两种形态顺序一致（左栏有组标题，横向没有）。
    readonly property var tabModel: {
        const out = []
        for (let g = 0; g < panelRoot.pageGroups.length; ++g) {
            const tabs = panelRoot.groupTabs(panelRoot.pageGroups[g])
            for (let i = 0; i < tabs.length; ++i)
                out.push(tabs[i])
        }
        return out
    }
    // 窄窗横向页签的宽度。不按「项数均分」：560 宽下 9 项均分只剩 55px，
    // 英文「Associations」被截成「Associ…」，而 88px 上限又放不下 9 项 → 8+1 孤行。
    // 规则：单行放得下（中文）就统一用最宽标签宽；放不下（英文）就按两行均分，
    // 让 Flow 排出 5+4，而不是 8+1。
    //
    // 这两个宽度**必须由函数算、不能写成绑定**：绑定里给共享的 TextMetrics 赋 text
    // 是副作用，QML 会把它当成「读了又改了 advanceWidth」，每次求值都自触发，
    // 日志刷 `Binding loop detected for property "compactTabWidth"/"tabWidth"`（2026-12-22 修）。
    // 现在改成 `recomputeTabWidths()` 里顺序测量后一次性赋值，量一次用一次，无环。
    property real compactTabWidth: 52
    // 左栏导航宽度：跟着最长标签走。中文最长「文件关联」4 字仍在 118 内，但英文
    // 「File associations」按 118 会溢出 79px——Text 不裁剪，会直接压到分隔线上。
    property real navTabWidth: 118

    function recomputeTabWidths() {
        // —— 窄窗横向页签 ——
        // 可用宽度取卡片内容宽（卡片宽 − 两侧 narrow 边距），不读 compactTabs.width：
        // 那是布局管着的宽度，拿它反算子项宽度就绕回自己了。
        // tabModel / pageGroups 在 Component.onCompleted 阶段可能还没算出值（依赖 pageTitles），
        // 这里必须兜住：早先直接读 .length 抛 TypeError，后面的日志与赋值全被跳过。
        const tabs = panelRoot.tabModel
        const n = tabs ? tabs.length : 0
        const avail = Math.max(1, card.width - tokens.spaceL * 2)
        const sp = compactTabs ? compactTabs.spacing : tokens.spaceXS
        let widest = 52
        for (let i = 0; i < n; ++i) {
            compactMeasure.text = tabs[i].title
            const w = Math.max(52, Math.min(88, Math.ceil(compactMeasure.advanceWidth) + tokens.spaceM * 2))
            widest = Math.max(widest, w)
        }
        if (n === 0) {
            panelRoot.compactTabWidth = 52
        } else if (n * widest + (n - 1) * sp <= avail) {
            // 一行是否真放得下，按「统一用最宽那一项的宽度」算：各自宽度能塞下、
            // 但统一后反而溢出，就会出现 8+1 那种孤行（560 中文 9 项踩过）。
            panelRoot.compactTabWidth = widest
        } else {
            const perRow = Math.ceil(n / 2)
            panelRoot.compactTabWidth = Math.max(52, Math.min(88, Math.floor((avail - (perRow - 1) * sp) / perRow)))
        }

        // —— 左栏分组导航 ——
        let w = 118
        const groups = panelRoot.pageGroups
        for (let g = 0; groups && g < groups.length; ++g) {
            const groupTabs = panelRoot.groupTabs(groups[g])
            for (let i = 0; groupTabs && i < groupTabs.length; ++i) {
                navMeasure.text = groupTabs[i].title
                w = Math.max(w, Math.ceil(navMeasure.advanceWidth) + tokens.spaceL * 2)
            }
        }
        panelRoot.navTabWidth = w
    }

    // 测量字体必须与渲染字体一致：原来横向页签按默认字号量、按 fontSmall 画，
    // 英文长标签会量短 1–2px，刚好卡在溢出边缘。
    TextMetrics {
        id: compactMeasure
        font.pixelSize: tokens.fontSmall
    }
    TextMetrics {
        id: navMeasure
        font.pixelSize: tokens.fontBodyL
    }

    onNarrowChanged: recomputeTabWidths()
    onPageGroupsChanged: recomputeTabWidths()
    onWidthChanged: recomputeTabWidths()
    // 搜索索引只在这里建一次：行是静态的，之后只有查询词变化才重算。
    // 走查钩子 --settings-query <词>：取证时预置搜索词，才拍得到搜索态与结果列表。
    Component.onCompleted: {
        recomputeTabWidths()
        buildSearchIndex()
        const argv = Qt.application.arguments || []
        const qi = argv.indexOf("--settings-query")
        if (qi >= 0 && qi + 1 < argv.length) {
            panelRoot.searchText = argv[qi + 1]
            if (typeof searchField !== "undefined")
                searchField.text = argv[qi + 1]
            // 窄窗/胶囊的输入框只在展开态可见：预置搜索词时一并把顶栏展开，
            // 否则取证会拍到「放大镜还在、结果列表已经出来」的不一致画面。
            if (!panelRoot.searchInline)
                panelRoot.searchExpanded = true
        }
        // 走查钩子 --settings-search-select <n>：预置键盘选中项。
        // 键盘 ↑↓ 的滚动跟随（ensureSearchRowVisible）没法靠静态抓图验证，
        // 这个钩子让取证能直接拍到「选中第 12 条时列表已经跟着滚动」。
        const si = argv.indexOf("--settings-search-select")
        if (si >= 0 && si + 1 < argv.length) {
            const n = parseInt(argv[si + 1], 10)
            if (!isNaN(n) && n >= 0) {
                searchSelectPreset.value = n
                // Timer 只赋 value 不会自己跑：必须显式 start，否则钩子静默无效
                // （2026-12-24 实测：加完钩子却没 start，抓出来两张图一模一样）。
                searchSelectPreset.start()
            }
        }
        // 走查钩子 --settings-preset <id> [--settings-preset-dirty]：预置应用某套键位预设，
        // 用来拍「下拉当前值 + 共改 N 项」。带 -dirty 时先手改一项再应用，
        // 拍「这次切换覆盖了你手工改过的 1 项」的回执——这条只能靠预置状态取证，
        // 键盘/鼠标注入在本机会话里不可用（见台账 WT-701）。
        // 会写配置文件，取证时必须配合 PALUNE_CONFIG_DIR 指向临时目录。
        const pi = argv.indexOf("--settings-preset")
        if (pi >= 0 && pi + 1 < argv.length) {
            if (argv.indexOf("--settings-preset-dirty") >= 0)
                prefs.setKeyBinding("seekForward10", "F5")
            prefs.applyKeyPreset(argv[pi + 1])
        }
    }
    // 停在媒体库页时被关掉：退回首页，否则内容区整片空白。
    onLibraryEnabledChanged: {
        recomputeTabWidths()
        if (!panelRoot.libraryEnabled && panelRoot.page === panelRoot.pageIndex("library"))
            panelRoot.page = panelRoot.pageIndex("general")
    }

    // 服务器类型展示名（配置里存的是稳定 id）。
    function serverKindLabel(kind) {
        if (kind === "plex")
            return "Plex"
        if (kind === "emby")
            return "Emby"
        if (kind === "jellyfin-compat")
            return qsTr("其他 Jellyfin")
        return "Jellyfin"
    }

    // 勾选/取消某个格式：只写「打开方式」关联，不抢默认。
    function toggleAssociation(suffix) {
        var list = prefs.associationFormats.slice()
        var index = list.indexOf(suffix)
        if (index >= 0)
            list.splice(index, 1)
        else
            list.push(suffix)
        win.setAssociationFormats(list)
    }

    Rectangle {
        anchors.fill: parent
        visible: !panelRoot.windowMode
        color: panelRoot.shotMode ? tokens.bg : tokens.scrim
    }

    Rectangle {
        id: card
        width: panelRoot.cardWidth
        height: panelRoot.cardHeight
        x: panelRoot.windowMode ? 0
           : (panelRoot.capsulePopup ? parent.width - width - 16 : (parent.width - width) / 2)
        y: panelRoot.windowMode ? 0
           : (panelRoot.capsulePopup ? parent.height - height - 16
                                     : panelRoot.overlayTop
                                       + Math.max(0, (panelRoot.overlayAvailable - height) / 2))
        // 独立窗口模式不给卡片切角：轮廓统一交给系统窗框（DWM 圆角）。
        // 以前这里用 panelRadius（A 12 / B 8 / C 18），DWM 自己按系统半径（约 8）再裁一次，
        // 两套半径不重合，两者之间那块被 QML 挖掉、又没被 DWM 裁掉的楔形区就露出桌面，
        // 加上 DWM 那条 1px 边框正好穿过这块空隙 —— 四个圆角看起来就是一圈"白边"。
        radius: panelRoot.windowMode ? 0 : (panelRoot.narrow ? tokens.radiusS : tokens.radiusL)
        // 独立窗口模式下必须完全不透明：窗口本身是透明的，卡片用 0xf2 会让桌面/视频透上来。
        // 2.2 起换成 panelElevated：比主窗 bg 亮/暗一档，两窗叠在一起靠底色差读前后关系（不画轮廓线）。
        color: panelRoot.windowMode ? tokens.panelElevated : tokens.layerCard
        // 独立窗口模式下窗口外框由系统负责（圆角 + 边框色，见 SettingsWindow::setFrameColor），
        // 卡片不再自绘描边，否则会在系统边框里面再叠一条线。
        border.width: panelRoot.windowMode ? 0 : tokens.stroke
        border.color: panelRoot.lineColor

        ColumnLayout {
            anchors.fill: parent
            // 4.8.0（T-20）：横向内边距单独算（padH），宽窗里内容块恒为设计宽并居中。
            anchors.topMargin: panelRoot.padV
            anchors.bottomMargin: panelRoot.padV
            anchors.leftMargin: panelRoot.padH
            anchors.rightMargin: panelRoot.padH
            spacing: panelRoot.narrow ? tokens.spaceM : tokens.spaceL

            RowLayout {
                Layout.fillWidth: true

                Column {
                    // 窄窗展开搜索时整行交给输入条：480 宽里标题、输入框、关闭塞不下，
                    // 让位的是标题与关闭（出口改成输入条右侧的「取消」）。
                    visible: !panelRoot.searchExpandedNow
                    spacing: tokens.spaceXS
                    Text {
                        text: qsTr("设置")
                        color: panelRoot.textColor
                        font.pixelSize: panelRoot.narrow ? tokens.fontTitle : tokens.fontDisplay
                        font.weight: Font.DemiBold
                    }
                    Text {
                        visible: !panelRoot.narrow || panelRoot.height >= tokens.bpTiny
                        text: "Palune " + panelRoot.appVersion
                        color: panelRoot.mutedColor
                        font.pixelSize: panelRoot.narrow ? tokens.fontCaption : tokens.fontSmall
                    }
                }

                Item {
                    // 展开态让输入条独占剩余宽度，弹簧退到 0，
                    // 否则两个 fillWidth 会按比例分，输入条只拿到一半。
                    Layout.fillWidth: !panelRoot.searchExpandedNow
                    Layout.preferredWidth: 0
                }

                // 全局搜索（3.4 常驻宽窗顶栏 / 3.5 窄窗点开放大镜后展开成整行输入条）。
                TextField {
                    id: searchField
                    visible: panelRoot.searchShown
                    Layout.fillWidth: panelRoot.searchExpandedNow
                    Layout.minimumWidth: 0
                    Layout.preferredWidth: panelRoot.searchExpandedNow ? 0 : 260
                    Layout.preferredHeight: 30
                    placeholderText: qsTr("搜索设置项")
                    placeholderTextColor: panelRoot.mutedColor
                    color: panelRoot.textColor
                    font.pixelSize: tokens.fontBody
                    selectByMouse: true
                    // 左侧让出放大镜：图标是叠在输入框上的两笔自绘（不引图标字体）。
                    leftPadding: tokens.spaceXL + tokens.spaceS
                    rightPadding: tokens.spaceM
                    text: panelRoot.searchText
                    background: Rectangle {
                        radius: tokens.radiusS
                        color: tokens.stateRest
                        border.width: tokens.stroke
                        border.color: searchField.activeFocus ? panelRoot.accent : panelRoot.lineColor
                    }
                    Item {
                        anchors.left: parent.left
                        anchors.leftMargin: tokens.spaceM
                        anchors.verticalCenter: parent.verticalCenter
                        width: 13
                        height: 13
                        Rectangle {
                            width: 8
                            height: 8
                            radius: tokens.radiusXS
                            color: "transparent"
                            border.width: tokens.stroke
                            border.color: panelRoot.mutedColor
                        }
                        Rectangle {
                            x: 7
                            y: 7
                            width: 5
                            height: tokens.stroke
                            color: panelRoot.mutedColor
                            rotation: 45
                        }
                    }
                    onTextChanged: {
                        if (text !== panelRoot.searchText)
                            panelRoot.searchText = text
                        panelRoot.searchSelected = -1
                    }
                    // Enter 跳选中项（没选就跳第一条），↑↓ 在结果里挪，Esc 清空。
                    onAccepted: {
                        const rows = panelRoot.searchMatches()
                        if (rows.length === 0)
                            return
                        const i = panelRoot.searchSelected >= 0 && panelRoot.searchSelected < rows.length
                                  ? panelRoot.searchSelected : 0
                        panelRoot.activateSearchResult(rows[i])
                    }
                    Keys.onUpPressed: function (event) {
                        const rows = panelRoot.searchMatches()
                        if (rows.length > 0)
                            panelRoot.searchSelected = Math.max(0, panelRoot.searchSelected - 1)
                        event.accepted = true
                    }
                    Keys.onDownPressed: function (event) {
                        const rows = panelRoot.searchMatches()
                        if (rows.length > 0)
                            panelRoot.searchSelected = Math.min(rows.length - 1,
                                                               panelRoot.searchSelected + 1)
                        event.accepted = true
                    }
                    // 输入条有焦点时的 Esc：先收起展开态（窄窗），宽窗只清空；
                    // 没内容也没展开就把事件让回窗口，走窗级的三级 Esc（最后一级才是关窗）。
                    Keys.onEscapePressed: function (event) {
                        if (panelRoot.collapseSearch() || panelRoot.clearSearch())
                            event.accepted = true
                    }
                }

                // 窄窗 / C 胶囊弹窗的搜索入口（3.5）：顶栏同一个位置的放大镜。
                // 宽窗是框、窄窗是放大镜，位置一致；点开后顶栏整行换成输入条 + 「取消」。
                Rectangle {
                    id: searchIconBtn
                    visible: !panelRoot.searchInline && !panelRoot.searchExpandedNow
                    implicitWidth: 30
                    implicitHeight: 30
                    radius: tokens.radiusS
                    color: searchIconHover.containsMouse ? tokens.stateHover : "transparent"
                    border.width: tokens.stroke
                    border.color: panelRoot.lineColor

                    Item {
                        anchors.centerIn: parent
                        width: 13
                        height: 13
                        Rectangle {
                            width: 8
                            height: 8
                            radius: tokens.radiusXS
                            color: "transparent"
                            border.width: tokens.stroke
                            border.color: panelRoot.mutedColor
                        }
                        Rectangle {
                            x: 7
                            y: 7
                            width: 5
                            height: tokens.stroke
                            color: panelRoot.mutedColor
                            rotation: 45
                        }
                    }
                    MouseArea {
                        id: searchIconHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: panelRoot.focusSearch()
                    }
                }

                // 展开态的唯一出口。窄窗里「关闭」让位给了它，所以它既是取消搜索、
                // 也是回到常态的唯一一口——不建议把两件事塞进一个按钮。
                Rectangle {
                    id: cancelBtn
                    visible: panelRoot.searchExpandedNow
                    implicitWidth: cancelLabel.implicitWidth + tokens.spaceL * 2
                    implicitHeight: 30
                    radius: tokens.radiusS
                    color: cancelHover.containsMouse ? tokens.stateRow : tokens.stateRest
                    Text {
                        id: cancelLabel
                        anchors.centerIn: parent
                        text: qsTr("取消")
                        color: panelRoot.textColor
                        font.pixelSize: tokens.fontBody
                    }
                    MouseArea {
                        id: cancelHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: panelRoot.collapseSearch()
                    }
                }

                Rectangle {
                    id: closeBtn
                    visible: !panelRoot.searchExpandedNow
                    implicitWidth: 64
                    implicitHeight: 30
                    radius: tokens.radiusS
                    color: closeHover.containsMouse ? tokens.stateRow : tokens.stateRest
                    Text {
                        anchors.centerIn: parent
                        text: qsTr("关闭")
                        color: panelRoot.textColor
                        font.pixelSize: tokens.fontBody
                    }
                    MouseArea {
                        id: closeHover
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: panelRoot.closeRequested()
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 1
                color: panelRoot.lineColor
            }

            // 窄窗口下页签横向排列，省出垂直空间给内容区
            Flow {
                id: compactTabs
                visible: panelRoot.narrow && !panelRoot.capsulePopup
                Layout.fillWidth: true
                // 用内容自身高度：8 个页签在 560 宽窗口里会换到第二行，
                // 写死 26 会把第二行裁在下面、压到内容区标题上（2026-12-16 实机截图）。
                Layout.preferredHeight: Math.max(26, implicitHeight)
                spacing: tokens.spaceXS

                Repeater {
                    model: panelRoot.tabModel
                    delegate: Rectangle {
                        required property int index
                        required property var modelData
                        // 宽度由 compactTabWidth 统一给（单行统一最宽 / 两行均分），
                        // 一行放不下时 Flow 自动换行（高度已按内容算）。
                        width: panelRoot.compactTabWidth
                        height: 26
                        radius: tokens.radiusS
                        color: panelRoot.page === modelData.page ? tokens.selFill
                                                        : (compactTabHover.containsMouse ? tokens.stateHover : "transparent")
                        border.width: tokens.stroke
                        border.color: panelRoot.page === modelData.page ? tokens.chipActiveBorder : "transparent"

                        Text {
                            anchors.centerIn: parent
                            // 窄窗页签只有 52–64 宽，英文「File associations」这类长标签必须省略，
                            // 否则文字不裁剪、直接压到旁边那一项上。
                            width: parent.width - tokens.spaceXS * 2
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: modelData.title
                            color: panelRoot.page === modelData.page ? tokens.text : panelRoot.textColor
                            font.pixelSize: tokens.fontSmall
                        }
                        MouseArea {
                            id: compactTabHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { panelRoot.clearSearch(); panelRoot.page = modelData.page }
                        }
                    }
                }
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: tokens.spaceXL

                // 左侧分组导航（窄窗口下隐藏，改用上方横向页签；C 的 560×452 弹出卡保留两栏）
                // 分组只加一条组标题行，页签本身是同一形态，点哪项都是切 page。
                // 宽度跟着最长标签走：中文最长「文件关联」4 字仍在 118 内，但英文
                // 「File associations」按 118 会溢出 79px——Text 不裁剪，会直接压到分隔线上。
                Column {
                    id: navColumn
                    visible: !panelRoot.narrow || panelRoot.capsulePopup
                    // 分组后导航总高不再等于内容高（原来 9 项凑巧撑满，看着像顶对齐），
                    // 交给 RowLayout 垂直居中会让首项离标题栏很远。改成顶对齐：
                    // 导航首项与右侧各页第一个段标题同一基线。
                    Layout.alignment: Qt.AlignTop
                    spacing: tokens.spaceXS

                    // 宽度由 panelRoot.recomputeTabWidths() 预算（见文件头部说明），
                    // 不在绑定里量文字——那会把共享 TextMetrics 写进依赖，形成绑定环。
                    readonly property real tabWidth: panelRoot.navTabWidth

                    Repeater {
                        model: panelRoot.pageGroups
                        delegate: Column {
                            id: tabGroup
                            required property int index
                            required property var modelData
                            spacing: tokens.spaceXS

                            Text {
                                width: navColumn.tabWidth
                                leftPadding: tokens.spaceL
                                // 组标题上方留 spaceL（项间距只有 spaceXS）：原来用 spaceM 时
                                // 「音频 | 内容与文件」和两个页项之间的间隙只差 4px，分组看不出来。
                                topPadding: tabGroup.index === 0 ? 0 : tokens.spaceL
                                text: modelData.title
                                color: panelRoot.mutedColor
                                font.pixelSize: tokens.fontCaption
                            }
                            Repeater {
                                model: panelRoot.groupTabs(tabGroup.modelData)
                                delegate: Rectangle {
                                    required property int index
                                    required property var modelData
                                    width: navColumn.tabWidth
                                    height: 34
                                    radius: tokens.radiusS
                                    color: panelRoot.page === modelData.page ? tokens.selFill
                                                                    : (tabHover.containsMouse ? tokens.stateHover : "transparent")
                                    // 4.0.0 面线分离：当前页不再「淡底 + 描边 + 强调字」三件套，
                                    // 只留一处记号——左边一条 2px 竖条。竖条贴容器左内缘、上下各让 8。
                                    border.width: 0

                                    Rectangle {
                                        visible: panelRoot.page === modelData.page
                                        anchors.left: parent.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: tokens.selMarkerW
                                        height: parent.height - tokens.selMarkerInset * 2
                                        radius: tokens.selMarkerW / 2
                                        color: tokens.accent
                                    }

                                    Text {
                                        anchors.fill: parent
                                        anchors.leftMargin: tokens.spaceL
                                        verticalAlignment: Text.AlignVCenter
                                        text: modelData.title
                                        color: panelRoot.page === modelData.page ? tokens.text : panelRoot.textColor
                                        font.pixelSize: tokens.fontBodyL
                                        font.weight: panelRoot.page === modelData.page ? Font.DemiBold : Font.Normal
                                    }
                                    MouseArea {
                                        id: tabHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: { panelRoot.clearSearch(); panelRoot.page = modelData.page }
                                    }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    visible: !panelRoot.narrow || panelRoot.capsulePopup
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    color: panelRoot.lineColor
                }

                // 内容区：窄窗口下高度可能不足，用 Flickable 保证可滚动、不截断
                Flickable {
                    id: contentFlick
                    Layout.fillWidth: true
                    // 搜索态下内容区整体让给结果列表（同一块位置，不叠不压）：
                    // 结果与页内容互斥，两套都留着会出现「上结果下表单」的错位滚动。
                    visible: !panelRoot.searchActive
                    // 有第三栏时 RowLayout 会按 preferredWidth 分剩余空间，这里给出基准宽度，
                    // 否则内容区会被压到 0（实机表现为「表单空白、第三栏占满」）。
                    Layout.preferredWidth: 420
                    Layout.fillHeight: true
                    contentWidth: width
                    contentHeight: contentColumn.implicitHeight
                    clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    ScrollBar.vertical: ScrollBar {
                        width: 8
                        policy: contentFlick.contentHeight > contentFlick.height
                                ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                    }

                    ColumnLayout {
                        id: contentColumn
                        // 滚动条是浮在右边缘的 overlay（不参与 Flickable 布局），
                        // 内容若铺满 width 会被它压住最右侧 8px（下拉框/开关/说明文字尾部）。
                        // 让出「滚动条 8 + 间隙 8」，滚动条出现与否都不遮挡内容。
                        //
                        // 4.3.4：去掉「封顶 660」这一层。顶到 660 时设计宽（A 1020 / B 1080）
                        // 的内容区还有 160–220px 用不上，那一截空白在窗口右侧连成一块，
                        // 读起来像「表单只画了三分之二」（用户批注）。
                        // 行内弹簧会随宽变长这件事，改由「设置窗不能再被拖得比设计宽」来兜
                        // （见 SettingsWindow.cpp 的 maximumWidth）：宽度的上限由设计宽决定，
                        // 不是由内容列自己写一个像素值决定。
                        width: Math.max(0, contentFlick.width - 16)
                        spacing: 0

                    // 0 通用
                    ColumnLayout {
                        id: generalPage
                        Layout.fillWidth: true
                        // 页容器的宽上下限钉在内容区上：ColumnLayout 会把自己的「内容最小宽」
                        // 当成 Layout.minimumWidth 往上抛，窄窗（560）时算成 642/1061，
                        // 结果整页比卡片还宽、hint 不换行、右侧「参数」被推出窗口
                        // （2026-12-22 实测 panel=560 flick=536 column=520 但页宽 642）。
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        visible: panelRoot.page === panelRoot.pageIndex("general")
                        spacing: tokens.spaceL

                        Text {
                            text: qsTr("外观")
                            color: panelRoot.textColor
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }
                        SettingRow {
                            label: qsTr("明暗")
                            hint: qsTr("跟随系统＝随系统的深色/浅色自动切换。浅色只换界面配色：压在画面上的控制条、窗口三键与封面徽标保持深色底板，白底素材上也看得清")
                            tech: "[ui] appearance = auto / light / dark"
                            SettingSegments {
                                // 3.10.0：每档前面画一块 12×12 色样（底/字/主色，取自该档真实令牌）。
                                // 「跟随系统」给两色（左浅右深）——不能跟「深色」一个样，否则三档里
                                // 有两块完全相同的色板，等于用一个新歧义换掉旧的字面描述。
                                options: [
                                    { label: qsTr("跟随系统"), value: "auto",
                                      swatch: [tokens.swatchLightBg, tokens.swatchDarkBg] },
                                    { label: qsTr("浅色"), value: "light",
                                      swatch: [tokens.swatchLightBg, tokens.swatchLightInk,
                                               tokens.swatchLightAccent] },
                                    { label: qsTr("深色"), value: "dark",
                                      swatch: [tokens.swatchDarkBg, tokens.swatchDarkInk,
                                               tokens.swatchDarkAccent] }
                                ]
                                current: prefs.appearance
                                onPicked: function (value) { prefs.appearance = value }
                            }
                        }
                        Text {
                            text: qsTr("布局")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontBody
                        }
                        Item {
                            // 三张布局卡按内容区等分（上限 300）：早先钉死 108×66，1080 宽的
                            // 设置窗里三张窄卡挤在左边、右侧空出大半行，示意图里的控制条与
                            // 检查器条只有几像素高，A/B/C 的差别根本看不出来。
                            // 窄内容区（560 窗）仍留 72 下限，再窄就整体不缩、交给后面的滚动。
                            Layout.fillWidth: true
                            Layout.preferredHeight: themeRow.height
                            Row {
                            id: themeRow
                            readonly property real cardW: Math.min(300,
                                Math.max(72, (parent.width - 2 * tokens.spaceM - 2 * spacing) / 3))
                            // 示意图按设计尺寸 108×66 画，再按卡宽等比放大（不拉扁：
                            // 高宽比固定 66:108，卡变宽时高度一起长，才是真实窗口的形状）。
                            readonly property real previewH: Math.round(cardW * 66 / 108)
                            x: tokens.spaceM
                            spacing: tokens.spaceL
                            width: 3 * cardW + 2 * spacing
                            height: previewH + tokens.spaceXS + Math.round(tokens.fontBody * 1.6)
                            Repeater {
                                model: typeof themeRegistry !== "undefined" ? themeRegistry.themes : []
                                // 用 Item 包住「示意图 + 名称」，再让 MouseArea 铺满整块。
                                // 之前 delegate 直接是 Column，MouseArea 作为 Column 子项写 anchors.fill: parent，
                                // 位置器与锚点冲突导致命中区被算成 0 尺寸——点卡片完全不响应，
                                // 这也是“布局 B/C 点了没反应”的直接原因。
                                delegate: Item {
                                    id: themeCardItem
                                    required property string modelData
                                    width: themeRow.cardW
                                    height: themeRow.height
                                    readonly property bool selected: typeof themeRegistry !== "undefined"
                                                                  && themeRegistry.currentTheme === modelData
                                    Column {
                                        anchors.fill: parent
                                        spacing: tokens.spaceXS
                                    // 布局示意图：必须与实际布局一致（控制条位置、侧栏形态、信息密度）。
                                    Rectangle {
                                        id: themePreview
                                        width: parent.width
                                        height: themeRow.previewH
                                        radius: tokens.radiusS
                                        color: tokens.bg
                                        // 选中态用 strokeFocus（2px）：108 宽的时候 1px 描边换个色
                                        // 还不够显眼，卡一放大更容易被当成普通卡片边框。
                                        border.width: selected ? tokens.strokeFocus : tokens.stroke
                                        border.color: selected ? panelRoot.accent : panelRoot.lineColor
                                        // 示意图按设计稿 108×66 的比例画，再按卡宽等比放大：
                                        // 尺寸常量都过一遍 k，否则卡变宽后控制条只剩几像素高。
                                        readonly property real k: width / 108
                                        readonly property real pad: Math.max(3, Math.round(4 * k))

                                        // A：悬浮标题条 + 底部双行控制栏，无侧栏，信息密度低
                                        Rectangle {
                                            visible: modelData === "A"
                                            anchors { top: parent.top; left: parent.left; right: parent.right; margins: themePreview.pad }
                                            height: Math.round(7 * themePreview.k); radius: tokens.radiusXS; color: tokens.border
                                        }
                                        Rectangle {
                                            visible: modelData === "A"
                                            anchors { bottom: parent.bottom; left: parent.left; right: parent.right; margins: themePreview.pad }
                                            height: Math.round(15 * themePreview.k); radius: tokens.radiusXS; color: tokens.stateRest
                                            Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top; margins: themePreview.pad } height: tokens.trackThickness; radius: tokens.radiusXS; color: panelRoot.accent }
                                        }

                                        // B：顶部扁平栏 + 右侧常驻检查器 + 底部技术条/控制条，信息密度高
                                        // 面板一律用 bgElevated 而不是 border/borderStrong：这两个灰
                                        // 在 66px 高的缩略图里是「细条」，放大到 165 就成了三块亮灰板，
                                        // 看着不像界面反而像占位块。真实 B 的检查器是比画面浅一档的板。
                                        // B 的三块占位各贴一条卡边，必须自己让开卡片的圆角：
                                        // 之前在示意图里画出的是「圆角卡里塞了三个直角块」，
                                        // 右上角那颗直角正好压在卡的弧上（2026-12-30 实测指出）。
                                        // 只给与卡角重合的那个角半径，重叠关系由绘制顺序决定：
                                        // 顶栏在最下 → 只留左上角；检查器其次 → 留右上角；
                                        // 底条最后 → 右下角归它。
                                        Rectangle {
                                            visible: modelData === "B"
                                            anchors { top: parent.top; left: parent.left; right: parent.right }
                                            height: Math.round(9 * themePreview.k); color: tokens.stateRest
                                            topLeftRadius: themePreview.radius
                                        }
                                        Rectangle {
                                            visible: modelData === "B"
                                            anchors { top: parent.top; right: parent.right; bottom: parent.bottom }
                                            width: Math.round(28 * themePreview.k); color: tokens.stateRest
                                            topRightRadius: themePreview.radius
                                            // 左缘补一条 hairline，否则同色的顶栏与检查器会连成一块。
                                            Rectangle {
                                                anchors { left: parent.left; top: parent.top; bottom: parent.bottom }
                                                width: tokens.stroke; color: tokens.border
                                            }
                                        }
                                        Rectangle {
                                            visible: modelData === "B"
                                            anchors { bottom: parent.bottom; left: parent.left; right: parent.right }
                                            height: Math.round(13 * themePreview.k); color: tokens.stateRest
                                            bottomLeftRadius: themePreview.radius
                                            bottomRightRadius: themePreview.radius
                                        }

                                        // C：左上标题胶囊 + 右上窗口按钮 + 底部悬浮胶囊，无侧栏，信息密度最低
                                        Rectangle {
                                            visible: modelData === "C"
                                            anchors { top: parent.top; left: parent.left; margins: themePreview.pad }
                                            width: Math.round(30 * themePreview.k); height: Math.round(7 * themePreview.k); radius: height / 2; color: tokens.border
                                        }
                                        Row {
                                            visible: modelData === "C"
                                            anchors { top: parent.top; right: parent.right; margins: themePreview.pad }
                                            spacing: Math.max(2, Math.round(tokens.spaceHair * themePreview.k))
                                            Repeater {
                                                model: 3
                                                Rectangle {
                                                    width: Math.round(5 * themePreview.k); height: width
                                                    radius: width / 2; color: tokens.border
                                                }
                                            }
                                        }
                                        Rectangle {
                                            visible: modelData === "C"
                                            anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: themePreview.pad }
                                            width: Math.round(68 * themePreview.k); height: Math.round(9 * themePreview.k); radius: height / 2; color: tokens.stateRest
                                        }
                                    }
                                    Text {
                                        id: themeLabel
                                        anchors.horizontalCenter: parent.horizontalCenter
                                        // 名称就是唯一标识。A/B/C 只是内部枚举（ThemeRegistry、
                                        // ui.theme、currentTheme 仍是 A/B/C），不该出现在界面上——
                                        // 用户要选的是「经典/工作台/沉浸」，那个字母对他们没有信息量。
                                        text: modelData === "A" ? qsTr("经典")
                                              : modelData === "B" ? qsTr("工作台")
                                              : qsTr("沉浸")
                                        color: selected ? panelRoot.accent : panelRoot.textColor
                                        // 卡放大后名称也跟着长一档（11 → 12），否则标签比卡小得太多。
                                        font.pixelSize: tokens.fontBody
                                        font.weight: selected ? Font.DemiBold : Font.Normal
                                    }
                                    } // Column
                                    MouseArea {
                                        id: themeCardHit
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: {
                                            if (panelRoot.hasWindow)
                                                win.action("setTheme", modelData)
                                        }
                                        ToolTip.visible: themeCardHit.containsMouse
                                        ToolTip.delay: 600
                                        ToolTip.text: modelData === "A"
                                                      ? qsTr("经典：顶部悬浮标题条 + 底部双行控制栏，无侧栏")
                                                      : modelData === "B"
                                                        ? qsTr("工作台：顶部扁平栏 + 右侧常驻检查器，信息密度最高")
                                                        : qsTr("沉浸：左上标题胶囊 + 底部悬浮胶囊，最少干扰")
                                    }
                                }
                            }
                            }
                        }
                        Text {
                            visible: typeof themeRegistry !== "undefined"
                                     && themeRegistry.fallbackReason !== ""
                            text: typeof themeRegistry !== "undefined" ? themeRegistry.fallbackReason : ""
                            color: panelRoot.accent
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        Text {
                            text: qsTr("配色只有深色 / 浅色两套，与布局无关；布局只有经典 / 工作台 / 沉浸三套，不设皮肤或主题包入口。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }

                        // 其余页每个分区前都有一条 hairline；这一页原来只在「媒体库」前有，
                        // 于是「外观 → 界面自定义」这一刀切得比别处浅，看着像同一段的副标题。
                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text {
                            text: qsTr("界面自定义")
                            color: panelRoot.textColor
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }
                        SettingRow {
                            label: qsTr("界面字号")
                            hint: qsTr("小＝0.92 倍、大＝1.10 倍，只缩字号与配套行高，间距与控件高度不动；大档在 560 窄窗里也不换行")
                            tech: "[ui] fontTier = small / standard / large"
                            SettingSegments {
                                current: prefs.fontTier
                                options: [
                                    { label: qsTr("小"), value: "small" },
                                    { label: qsTr("标准"), value: "standard" },
                                    { label: qsTr("大"), value: "large" }
                                ]
                                onPicked: function (v) { prefs.fontTier = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("界面动效")
                            hint: qsTr("精简＝过渡压到 55%，无动效＝状态切换零时长；骨架脉冲与进度横扫保留最慢一档，压到 0 会变成满核空转。系统里关掉动画效果时，这里按精简执行")
                            tech: "[ui] motionTier = full / reduced / off"
                            SettingSegments {
                                current: prefs.motionTier
                                options: [
                                    { label: qsTr("完整"), value: "full" },
                                    { label: qsTr("精简"), value: "reduced" },
                                    // 不写「关闭」：SettingsPanel 里「关闭」已有译文 Close（按钮语义），
                                    // ts 只按 source 串查表，同一串两义会让英文界面把动效档显示成 Close。
                                    { label: qsTr("无动效"), value: "off" }
                                ]
                                onPicked: function (v) { prefs.motionTier = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("强调色")
                            hint: qsTr("只选一个种子色，对比度分两档收敛：选中块、开关轨道这类大色块与底色至少 3:1，文字与图标至少 4.5:1。色块是种子，界面里的实际色是收敛后的结果，所以深色下会比色块亮一档")
                            tech: "[ui] accentSeed = #rrggbb (empty = default amber)"
                            Row {
                                spacing: tokens.spaceXS
                                Repeater {
                                    // 0 号是「默认」（种子为空），1..8 是候选种子。
                                    model: tokens.accentPresets.length + 1
                                    delegate: Item {
                                        id: swatch
                                        width: tokens.minHit
                                        height: tokens.minHit
                                        readonly property bool isDefault: index === 0
                                        readonly property color seedColor: isDefault
                                            ? tokens.accentDefault : tokens.accentPresets[index - 1]
                                        readonly property string seedValue: isDefault
                                            ? "" : seedColor.toString().toLowerCase()
                                        readonly property bool selected: isDefault
                                            ? prefs.accentSeed === ""
                                            : prefs.accentSeed.toLowerCase() === seedValue

                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: tokens.spaceXXL
                                            height: tokens.spaceXXL
                                            radius: width / 2
                                            color: swatch.seedColor
                                            border.width: tokens.stroke
                                            border.color: tokens.border

                                            Rectangle {
                                                anchors.centerIn: parent
                                                width: parent.width + tokens.spaceXS * 2
                                                height: width
                                                radius: width / 2
                                                color: "transparent"
                                                border.width: tokens.stroke
                                                border.color: tokens.text
                                                visible: swatch.selected
                                            }
                                        }
                                        // 默认档加一道斜线：它不是「第九个颜色」，是「不选」。
                                        Rectangle {
                                            visible: swatch.isDefault
                                            anchors.centerIn: parent
                                            width: tokens.spaceXXL - tokens.spaceM
                                            height: tokens.stroke
                                            rotation: -45
                                            color: tokens.bg
                                        }
                                        MouseArea {
                                            anchors.fill: parent
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: prefs.accentSeed = swatch.seedValue
                                        }
                                    }
                                }
                            }
                        }
                        SettingRow {
                            label: qsTr("控制条样式")
                            hint: qsTr("实色＝不透明底板；着色＝单色半透明；玻璃＝半透明加顶边受光。玻璃是伪玻璃：控制条压在原生视频子窗上，拿不到视频像素，真模糊要换整条渲染路径")
                            tech: "[ui] chromeStyle = solid / tinted / glass"
                            SettingSegments {
                                current: prefs.chromeStyle
                                options: [
                                    { label: qsTr("实色"), value: "solid" },
                                    { label: qsTr("着色"), value: "tinted" },
                                    { label: qsTr("玻璃"), value: "glass" }
                                ]
                                onPicked: function (v) { prefs.chromeStyle = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("控制条背景不透明度")
                            // 4.1.2：这一项只改「底板」的 alpha（tokens.chromePlate），
                            // 按钮、图标与文字始终是实色，不跟着变淡。
                            hint: qsTr("只改控制条底板的透明度，按钮、图标与文字保持实色。下限由对比度决定（深色 75%、浅色 55%）：再透下去，控制条压在白画面上就分不清字和画面，所以滑杆从下限起步。实色样式恒为 100%，这一项在实色下不可调，切到着色或玻璃才有行程")
                            tech: "[ui] chromeOpacity = floor(tokens.chromeOpacityFloor)–1.00"
                            Row {
                                spacing: tokens.spaceS
                                opacity: tokens.chromeStyleTier === "solid" ? 0.45 : 1
                                SettingSlider {
                                    anchors.verticalCenter: parent.verticalCenter
                                    // 读用户值而不是夹取后的值：读 tokens.chromeOpacity 时，
                                    // 拖到下限以下松手会「弹回 floor」，看起来像滑杆失灵。
                                    value: tokens.chromeOpacityPref
                                    minValue: tokens.chromeOpacityFloor
                                    enabled: tokens.chromeStyleTier !== "solid"
                                    onValuePicked: function (v) { prefs.chromeOpacity = v }
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: tokens.minHit
                                    text: Math.round(tokens.chromeOpacity * 100) + "%"
                                    color: panelRoot.mutedColor
                                    font.pixelSize: tokens.fontCaption
                                    horizontalAlignment: Text.AlignRight
                                }
                            }
                        }
                        SettingRow {
                            label: qsTr("进度条悬停预览")
                            hint: qsTr("鼠标停在进度条上先浮出目标时间和落点线，按下才真正跳转。关掉后只有拖动时才出气泡。预览只给时间，不给画面缩略图：控制条压在原生视频子窗上，拿不到帧像素")
                            tech: "[ui] seekPreview = true / false"
                            SettingSwitch {
                                checked: prefs.seekPreview
                                onToggled: function (v) { prefs.seekPreview = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("播放队列宽度")
                            hint: qsTr("窄 300 / 标准 360 / 宽 420；窗口窄时仍先保画面，列宽会被 %1 与「画面至少 %2」两道夹取")
                                      .arg(Math.round(tokens.queueDockMaxRatio * 100) + "%")
                                      .arg(tokens.queueDockMinVideo)
                            tech: "[ui] queueDockWidthTier = narrow / standard / wide"
                            SettingSegments {
                                current: prefs.queueDockWidthTier
                                options: [
                                    { label: qsTr("窄"), value: "narrow" },
                                    { label: qsTr("标准"), value: "standard" },
                                    { label: qsTr("宽"), value: "wide" }
                                ]
                                onPicked: function (v) { prefs.queueDockWidthTier = v }
                            }
                        }
                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text {
                            text: qsTr("媒体库（可选）")
                            color: panelRoot.textColor
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }
                        SettingRow {
                            label: qsTr("启用媒体库")
                            hint: qsTr("关掉后不再扫描本地目录、不再连接服务器，界面里也不再出现媒体库入口；已保存的服务器与凭据保留，随时可以再打开")
                            tech: "[library] enabled"
                            SettingSwitch {
                                checked: win.libraryEnabled
                                onToggled: function (v) {
                                    win.libraryEnabled = v;
                                    // 2026-12-17 决策：关闭媒体库不做二次确认（不是破坏性操作），
                                    // 但必须当场说清「发生了什么、东西还在不在」，否则用户会以为服务器被删了。
                                    if (typeof win !== "undefined" && typeof win.showToast === "function") {
                                        win.showToast(v
                                            ? qsTr("媒体库已开启：入口会重新出现，服务器配置沿用之前的")
                                            : qsTr("已切回纯本地播放器，服务器配置与凭据都保留，随时可以再打开"));
                                    }
                                }
                            }
                        }
                        Text {
                            // 只当本地播放器也要好用：这句话是给「我不用 NAS」的人看的，不是免责声明。
                            text: qsTr("只想要一个本地播放器时，可以一直关着它：打开文件、拖放、最近记录、字幕与音轨都不受影响。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text {
                            text: qsTr("紧凑模式")
                            color: panelRoot.textColor
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: qsTr("当前：") + (panelRoot.compact ? qsTr("紧凑") : qsTr("常规"))
                                  + qsTr(" · 滞回 ±") + (typeof compactMode !== "undefined" ? compactMode.hysteresis : "-") + qsTr("px")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontBody
                        }
                        SettingRow {
                            label: qsTr("紧凑断点")
                            hint: qsTr("窗口宽度低于该值切到紧凑布局，即时生效（360–1600）")
                            tech: "[ui.layout.<theme>] compactBelow"
                            SettingStepper {
                                value: prefs.compactBreakpoint
                                minimum: 360
                                maximum: 1600
                                step: 20
                                suffix: "px"
                                onChanged: function (v) { prefs.compactBreakpoint = v }
                            }
                        }
                        Text {
                            visible: typeof compactMode !== "undefined" && compactMode.configNotice !== ""
                            text: typeof compactMode !== "undefined" ? compactMode.configNotice : ""
                            color: panelRoot.accent
                            font.pixelSize: tokens.fontSmall
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text {
                            text: qsTr("启动与系统")
                            color: panelRoot.textColor
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }
                        // 「系统集成」原本是独立一段，段里只剩「系统媒体控制」一行（mac/Linux 上
                        // 不可用时连这一行都没有，只留个空标题）。媒体键、托盘、退出确认同属
                        // 「与系统外壳打交道」，合到一段，通用页少一个孤立标题。
                        SettingRow {
                            visible: win.systemMediaControlsSupported
                            label: qsTr("系统媒体控制")
                            hint: qsTr("播放/暂停、上一集、下一集键，以及系统媒体面板与锁屏卡片都接管本进程；关掉即交还其它播放器")
                            tech: "[integration] mediaControls"
                            SettingSwitch {
                                checked: prefs.systemMediaControls
                                onToggled: function (v) { prefs.systemMediaControls = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("恢复上次会话")
                            hint: qsTr("启动时自动打开最近播放的文件，默认关")
                            tech: "[ui] restoreLastSession"
                            SettingSwitch {
                                checked: prefs.restoreLastSession
                                onToggled: function (v) { prefs.restoreLastSession = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("启动时显示媒体库")
                            hint: win.libraryEnabled
                                  ? qsTr("默认关；打开软件直接进海报墙（需已连接服务器或有目录）")
                                  : qsTr("默认关；媒体库当前已关闭，先在「通用 → 媒体库（可选）」里启用")
                            tech: "[ui] startupShowLibrary"
                            SettingSwitch {
                                checked: prefs.startupShowLibrary
                                enabled: win.libraryEnabled
                                onToggled: function (v) { prefs.startupShowLibrary = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("打开文件后自动播放")
                            hint: qsTr("默认开")
                            tech: "[ui] autoPlay"
                            SettingSwitch {
                                checked: prefs.autoPlay
                                onToggled: function (v) { prefs.autoPlay = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("贴合视频比例")
                            hint: qsTr("默认开；宽度不变，按视频宽高比调整窗口高度（最大化/全屏时不生效）")
                            tech: "[ui] fitWindowToVideo"
                            SettingSwitch {
                                checked: prefs.fitWindowToVideo
                                onToggled: function (v) { prefs.fitWindowToVideo = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("启动时最大化")
                            hint: qsTr("默认关（下次启动生效）")
                            tech: "[ui] startMaximized"
                            SettingSwitch {
                                checked: prefs.startMaximized
                                onToggled: function (v) { prefs.startMaximized = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("关闭窗口时留在托盘")
                            hint: qsTr("默认关；托盘菜单「退出」始终真正退出")
                            tech: "[ui] closeToTray"
                            SettingSwitch {
                                checked: prefs.closeToTray
                                onToggled: function (v) { prefs.closeToTray = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("最小化时隐藏到托盘")
                            hint: qsTr("最小化到托盘，默认关")
                            tech: "[ui] minimizeToTray"
                            SettingSwitch {
                                checked: prefs.minimizeToTray
                                onToggled: function (v) { prefs.minimizeToTray = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("退出前确认")
                            hint: qsTr("退出前二次确认，默认关")
                            tech: "[ui] confirmExit"
                            SettingSwitch {
                                checked: prefs.confirmExit
                                onToggled: function (v) { prefs.confirmExit = v }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text {
                            text: qsTr("诊断")
                            color: panelRoot.textColor
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }
                        SettingRow {
                            label: qsTr("日志级别")
                            hint: qsTr("即时生效；debug 仅用于排查，会产生大量日志")
                            tech: "[diag] logLevel"
                            SettingSegments {
                                current: prefs.logLevel
                                options: [
                                    { label: qsTr("调试"), value: "debug" },
                                    { label: qsTr("信息"), value: "info" },
                                    { label: qsTr("警告"), value: "warn" },
                                    { label: qsTr("错误"), value: "error" }
                                ]
                                onPicked: function (v) { prefs.logLevel = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("界面语言")
                            hint: qsTr("可选 system / zh_CN / en_US，默认跟随系统，重启后生效")
                            tech: "[ui] language"
                            SettingSegments {
                                current: prefs.language
                                options: [
                                    { label: qsTr("跟随系统"), value: "system" },
                                    { label: qsTr("简体中文"), value: "zh_CN" },
                                    { label: "English", value: "en_US" }
                                ]
                                onPicked: function (v) { prefs.language = v }
                            }
                        }
                        Text {
                            text: qsTr("当前生效：") + (prefs.language === "en_US" ? "English"
                                                  : prefs.language === "zh_CN" ? qsTr("简体中文")
                                                  : qsTr("跟随系统（当前界面文案）"))
                                  + qsTr(" · 切换语言需重启 Palune")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 1 文件关联（从「通用 → 系统集成」拆出：格式清单是一次性设定，
                    // 不该和每次启动都要看的开关挤在同一页）
                    ColumnLayout {
                        id: associationsPage
                        Layout.fillWidth: true
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        visible: panelRoot.page === panelRoot.pageIndex("associations")
                        spacing: tokens.spaceL

                        Text {
                            text: qsTr("设为默认播放器")
                            color: panelRoot.textColor
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: qsTr("只写入 Palune 自己的 ProgID 与 RegisteredApplications，不伪造 Windows UserChoice；默认程序由你在系统设置里确认。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        // 动作按钮一律贴右：整页的「值/动作」都在同一条右缘上，
                        // 左对齐的单颗按钮会像漏排了一项（2.2.4）。
                        RowLayout {
                            Layout.fillWidth: true
                            Item { Layout.fillWidth: true }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("设为默认播放器…")
                                onClicked: win.useAsDefaultPlayer()
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

ColumnLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceS
                            Text {
                                text: qsTr("关联格式（视频）")
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontSubtitle
                                font.weight: Font.DemiBold
                            }
                            Repeater {
                                model: win.associationFormatRows("video")
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: tokens.ctrlH
                                    color: "transparent"
                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: tokens.spaceS
                                        Text {
                                            text: "." + modelData.suffix
                                            color: panelRoot.textColor
                                            font.pixelSize: tokens.fontSmall
                                            Layout.preferredWidth: 56
                                        }
                                        Text {
                                            text: modelData.handler !== ""
                                                  ? qsTr("当前默认：") + (modelData.handlerLabel !== ""
                                                                          ? modelData.handlerLabel
                                                                          : modelData.handler)
                                                  : qsTr("当前默认：未设置")
                                            color: panelRoot.mutedColor
                                            font.pixelSize: tokens.fontCaption
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                            // 原始 ProgID 只放进 tooltip：长串 AppX 标识直接铺在行里
                                            // 会把按钮挤走，看起来也像坏数据。
                                            ToolTip.visible: handlerHover.containsMouse && modelData.handler !== ""
                                            ToolTip.delay: 600
                                            ToolTip.text: modelData.handler
                                            MouseArea {
                                                id: handlerHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                acceptedButtons: Qt.NoButton
                                            }
                                        }
                                        PillButton {
                                            height: tokens.ctrlH
                                            Layout.preferredHeight: tokens.ctrlH
                                            // 固定宽度：二十来个格式在「关联/已关联」两种字数之间切换，
                                            // 不定宽会让右缘参差成一排锯齿。
                                            width: 84
                                            label: prefs.associationFormats.indexOf(modelData.suffix) >= 0
                                                   ? qsTr("已关联") : qsTr("关联")
                                            onClicked: panelRoot.toggleAssociation(modelData.suffix)
                                        }
                                    }
                                }
                            }
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceS
                            Text {
                                text: qsTr("关联格式（音频）")
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontSubtitle
                                font.weight: Font.DemiBold
                            }
                            Repeater {
                                model: win.associationFormatRows("audio")
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: tokens.ctrlH
                                    color: "transparent"
                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: tokens.spaceS
                                        Text {
                                            text: "." + modelData.suffix
                                            color: panelRoot.textColor
                                            font.pixelSize: tokens.fontSmall
                                            Layout.preferredWidth: 56
                                        }
                                        Text {
                                            text: modelData.handler !== ""
                                                  ? qsTr("当前默认：") + (modelData.handlerLabel !== ""
                                                                          ? modelData.handlerLabel
                                                                          : modelData.handler)
                                                  : qsTr("当前默认：未设置")
                                            color: panelRoot.mutedColor
                                            font.pixelSize: tokens.fontCaption
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                            // 原始 ProgID 只放进 tooltip：长串 AppX 标识直接铺在行里
                                            // 会把按钮挤走，看起来也像坏数据。
                                            ToolTip.visible: handlerHoverAudio.containsMouse && modelData.handler !== ""
                                            ToolTip.delay: 600
                                            ToolTip.text: modelData.handler
                                            MouseArea {
                                                id: handlerHoverAudio
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                acceptedButtons: Qt.NoButton
                                            }
                                        }
                                        PillButton {
                                            height: tokens.ctrlH
                                            Layout.preferredHeight: tokens.ctrlH
                                            width: 84
                                            label: prefs.associationFormats.indexOf(modelData.suffix) >= 0
                                                   ? qsTr("已关联") : qsTr("关联")
                                            onClicked: panelRoot.toggleAssociation(modelData.suffix)
                                        }
                                    }
                                }
                            }
                        }

                        Text {
                            text: qsTr("只写「打开方式」候选；不修改 .ext 默认值与 UserChoice。取消勾选会撤销已写的键。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 2 播放
                    ColumnLayout {
                        id: playbackPage
                        Layout.fillWidth: true
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        visible: panelRoot.page === panelRoot.pageIndex("playback")
                        spacing: tokens.spaceM

                        Text { text: qsTr("当前播放"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        Text { text: qsTr("文件：") + (player.filePath === "" ? qsTr("未打开") : player.filePath)
                               color: panelRoot.mutedColor; font.pixelSize: tokens.fontBody; elide: Text.ElideMiddle; Layout.fillWidth: true }
                        Text { text: qsTr("标题：") + (player.title === "" ? qsTr("未打开") : player.title)
                               color: panelRoot.mutedColor; font.pixelSize: tokens.fontBody; elide: Text.ElideMiddle; Layout.fillWidth: true }
                        Text { text: qsTr("状态：") + (player.paused ? qsTr("暂停") : qsTr("播放中"))
                               color: panelRoot.mutedColor; font.pixelSize: tokens.fontBody }
                        Text { text: qsTr("时长：") + Math.round(player.duration) + qsTr("s · 速度：") + player.speed + "x"
                               color: panelRoot.mutedColor; font.pixelSize: tokens.fontBody }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text { text: qsTr("解码与渲染"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        Text { text: qsTr("渲染：libmpv（动态加载）· 输出：") + Qt.platform.os + qsTr(" 原生窗口")
                               color: panelRoot.mutedColor; font.pixelSize: tokens.fontBody; wrapMode: Text.WordWrap; Layout.fillWidth: true; Layout.minimumWidth: 0 }
                        SettingRow {
                            label: qsTr("硬件解码")
                            hint: qsTr("可选 auto / hardware / off，即时生效（切文件后重新初始化解码器）")
                            tech: "[playback] hwdec"
                            SettingSegments {
                                current: prefs.hwdecMode
                                options: [
                                    { label: qsTr("自动"), value: "auto" },
                                    { label: qsTr("强制硬解"), value: "hardware" },
                                    { label: qsTr("关闭（软解）"), value: "off" }
                                ]
                                onPicked: function (v) { prefs.hwdecMode = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("缓存时长")
                            hint: qsTr("可选 0 / 30 / 60 秒；0 表示 mpv 默认，下次打开文件生效")
                            tech: "[playback] cacheSeconds"
                            SettingSegments {
                                current: prefs.cacheSeconds
                                options: [
                                    { label: qsTr("默认"), value: 0 },
                                    { label: qsTr("30 秒"), value: 30 },
                                    { label: qsTr("60 秒"), value: 60 }
                                ]
                                onPicked: function (v) { prefs.cacheSeconds = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("HDR 色调映射（BT.2390）")
                            hint: qsTr("默认开；关闭时交给 mpv 选映射算法")
                            tech: "[playback] toneMapping"
                            SettingSwitch {
                                checked: prefs.toneMapping
                                onToggled: function (v) { prefs.toneMapping = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("映射目标峰值")
                            hint: qsTr("默认 1000 nits，即时生效；开了下面的「自动计算峰值」时本行不参与")
                            tech: "[playback] targetPeakNits"
                            SettingSegments {
                                current: prefs.targetPeakNits
                                options: [
                                    { label: "600 nits", value: 600 },
                                    { label: "800 nits", value: 800 },
                                    { label: "1000 nits", value: 1000 }
                                ]
                                onPicked: function (v) { prefs.targetPeakNits = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("HDR 直通")
                            hint: qsTr("开启后把 HDR 原始信号交给显示链，不做色调映射；显示器不支持 HDR 时不生效，画面仍按上面的映射参数处理")
                            tech: "[playback] hdrPassthrough"
                            SettingSwitch {
                                checked: prefs.hdrPassthrough
                                onToggled: function (v) { prefs.hdrPassthrough = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("自动计算峰值")
                            hint: qsTr("按画面实时亮度算峰值，比固定值准、多耗一点显卡；关闭时用上面的「映射目标峰值」")
                            tech: "[playback] hdrComputePeak"
                            SettingSwitch {
                                checked: prefs.hdrComputePeak
                                onToggled: function (v) { prefs.hdrComputePeak = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("去隔行")
                            hint: qsTr("可选 auto / on / off，即时生效")
                            tech: "[playback] deinterlace"
                            SettingSegments {
                                current: prefs.deinterlace
                                options: [
                                    { label: qsTr("自动"), value: "auto" },
                                    { label: qsTr("开启"), value: "on" },
                                    { label: qsTr("关闭"), value: "off" }
                                ]
                                onPicked: function (v) { prefs.deinterlace = v }
                            }
                        }

                        SettingRow {
                            label: qsTr("缩放算法")
                            hint: qsTr("可选 auto / bilinear / spline36 / lanczos / ewa_lanczos，即时生效")
                            tech: "[playback] scale"
                            SettingSelect {
                                shotKey: "scale"
                                current: prefs.scaleAlgorithm
                                options: [
                                    { label: qsTr("自动"), value: "auto" },
                                    { label: qsTr("Bilinear"), value: "bilinear" },
                                    { label: qsTr("Spline36"), value: "spline36" },
                                    { label: qsTr("Lanczos"), value: "lanczos" },
                                    { label: qsTr("EWA Lanczos"), value: "ewa_lanczos" }
                                ]
                                onPicked: function (v) { prefs.scaleAlgorithm = v }
                            }
                        }

                        SettingRow {
                            label: qsTr("画面比例")
                            hint: qsTr("「填充」会同时开启 panscan，即时生效")
                            tech: "[playback] video-aspect-override, panscan"
                            SettingSelect {
                                current: player.aspectRatio
                                options: [
                                    { label: qsTr("自动"), value: "auto" },
                                    { label: "16:9", value: "16:9" },
                                    { label: "4:3", value: "4:3" },
                                    { label: "21:9", value: "21:9" },
                                    { label: "1:1", value: "1:1" },
                                    { label: qsTr("填充"), value: "fill" }
                                ]
                                onPicked: function (v) { win.action("setAspectRatio", v) }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text { text: qsTr("画面"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("裁切上边")
                            hint: qsTr("按画面高度的百分比裁掉上边（0–40%），删黑边用；四边全 0 即不裁，换片自动沿用。")
                            tech: "[playback] cropTop → mpv video-crop"
                            SettingStepper {
                                value: prefs.cropTop
                                minimum: 0
                                maximum: 40
                                step: 1
                                decimals: 0
                                suffix: "%"
                                onChanged: function (v) { prefs.cropTop = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("裁切下边")
                            hint: qsTr("按画面高度的百分比裁掉下边；字幕在黑边里的片源别裁太多，字幕会一起没。")
                            tech: "[playback] cropBottom → mpv video-crop"
                            SettingStepper {
                                value: prefs.cropBottom
                                minimum: 0
                                maximum: 40
                                step: 1
                                decimals: 0
                                suffix: "%"
                                onChanged: function (v) { prefs.cropBottom = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("裁切左边")
                            hint: qsTr("按画面宽度的百分比裁掉左边，处理老片两侧毛边。")
                            tech: "[playback] cropLeft → mpv video-crop"
                            SettingStepper {
                                value: prefs.cropLeft
                                minimum: 0
                                maximum: 40
                                step: 1
                                decimals: 0
                                suffix: "%"
                                onChanged: function (v) { prefs.cropLeft = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("裁切右边")
                            hint: qsTr("按画面宽度的百分比裁掉右边；裁切不改变窗口比例，只重划画面内容。")
                            tech: "[playback] cropRight → mpv video-crop"
                            SettingStepper {
                                value: prefs.cropRight
                                minimum: 0
                                maximum: 40
                                step: 1
                                decimals: 0
                                suffix: "%"
                                onChanged: function (v) { prefs.cropRight = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("去色带")
                            hint: qsTr("默认关。渐变天空、暗场里出现一圈圈色阶时开；强度越高去得越狠，代价是细节略糊、耗一点显卡。")
                            tech: "[playback] deband / deband-iterations / deband-threshold / deband-grain"
                            SettingSegments {
                                current: prefs.debandStrength
                                options: [
                                    { label: qsTr("关闭"), value: 0 },
                                    { label: qsTr("轻"), value: 1 },
                                    { label: qsTr("中"), value: 2 },
                                    { label: qsTr("强"), value: 3 }
                                ]
                                onPicked: function (v) { prefs.debandStrength = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("亮度")
                            hint: qsTr("默认 0（原样），每格 5，范围 -100…100；播放中即时预览，调到看着不对就先归 0。")
                            tech: "[picture] brightness → mpv brightness"
                            SettingStepper {
                                value: prefs.videoBrightness
                                minimum: -100
                                maximum: 100
                                step: 5
                                decimals: 0
                                onChanged: function (v) { prefs.videoBrightness = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("对比度")
                            hint: qsTr("默认 0（原样），每格 5；和亮度一起调，单拉对比度容易把暗部压死。")
                            tech: "[picture] contrast → mpv contrast"
                            SettingStepper {
                                value: prefs.videoContrast
                                minimum: -100
                                maximum: 100
                                step: 5
                                decimals: 0
                                onChanged: function (v) { prefs.videoContrast = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("饱和度")
                            hint: qsTr("默认 0（原样），每格 5；拉到 -100 是黑白。只影响画面，不影响字幕颜色。")
                            tech: "[picture] saturation → mpv saturation"
                            SettingStepper {
                                value: prefs.videoSaturation
                                minimum: -100
                                maximum: 100
                                step: 5
                                decimals: 0
                                onChanged: function (v) { prefs.videoSaturation = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("伽马")
                            hint: qsTr("默认 0（原样），每格 5；只抬中间调，黑位和高光比「亮度」稳，暗场发灰时先动它。")
                            tech: "[picture] gamma → mpv gamma"
                            SettingStepper {
                                value: prefs.videoGamma
                                minimum: -100
                                maximum: 100
                                step: 5
                                decimals: 0
                                onChanged: function (v) { prefs.videoGamma = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("目标色域")
                            hint: qsTr("默认自动（按显示器和片源判断）。广色域屏上觉得红色过艳/偏橙时才手动指定，选错会整体偏色。")
                            tech: "[picture] targetPrim → mpv target-prim"
                            SettingSelect {
                                current: prefs.targetPrim
                                options: [
                                    { label: qsTr("自动"), value: "auto" },
                                    { label: qsTr("BT.709"), value: "bt.709" },
                                    { label: qsTr("BT.2020"), value: "bt.2020" },
                                    { label: qsTr("DCI-P3"), value: "dci-p3" },
                                    { label: qsTr("Display-P3"), value: "display-p3" }
                                ]
                                onPicked: function (v) { prefs.targetPrim = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("传输曲线")
                            hint: qsTr("默认自动。显示器做 HDR 但画面发灰时试 PQ / HLG，也只在这几种屏上才有意义。")
                            tech: "[picture] targetTrc → mpv target-trc"
                            SettingSelect {
                                current: prefs.targetTrc
                                options: [
                                    { label: qsTr("自动"), value: "auto" },
                                    { label: qsTr("BT.1886"), value: "bt.1886" },
                                    { label: qsTr("sRGB"), value: "srgb" },
                                    { label: qsTr("PQ (HDR10)"), value: "pq" },
                                    { label: qsTr("HLG"), value: "hlg" }
                                ]
                                onPicked: function (v) { prefs.targetTrc = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("锐化")
                            hint: qsTr("默认关。低码率片、上采样到 4K 时开一档找回边缘；强档在白字边缘会有白边，字幕多的片源别用。")
                            tech: "[picture] sharpenLevel → mpv sharpen（0 / 0.3 / 0.6 / 1.0）"
                            SettingSegments {
                                current: prefs.sharpenLevel
                                options: [
                                    { label: qsTr("关闭"), value: 0 },
                                    { label: qsTr("轻"), value: 1 },
                                    { label: qsTr("中"), value: 2 },
                                    { label: qsTr("强"), value: 3 }
                                ]
                                onPicked: function (v) { prefs.sharpenLevel = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("读取显示器配置")
                            hint: qsTr("默认开：mpv 读系统里给当前显示器关联的 ICC 配置，广色域屏上颜色才准。手动指定了配置文件时以文件为准。")
                            tech: "[picture] iccAuto → mpv icc-profile-auto"
                            SettingSwitch {
                                checked: prefs.iccAuto
                                onToggled: function (v) { prefs.iccAuto = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("ICC 配置文件")
                            hint: prefs.iccProfile !== ""
                                  ? qsTr("当前：%1。选错文件会整体偏色，改回「未指定」即恢复默认。").arg(prefs.iccProfile.split(/[\\/]/).pop())
                                  : qsTr("默认未指定，交给系统和显示器自己决定。校过色的屏、或想让画面按某个色彩空间解释时，指定自己那份 .icc/.icm。")
                            tech: "[picture] iccProfile → mpv icc-profile"
                            RowLayout {
                                spacing: tokens.spaceS
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    label: qsTr("选择…")
                                    onClicked: prefs.chooseIccProfile()
                                }
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    label: qsTr("清除")
                                    enabled: prefs.iccProfile !== ""
                                    opacity: enabled ? 1 : 0.5
                                    onClicked: prefs.iccProfile = ""
                                }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }
                        Text { text: qsTr("播放行为"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("断点续播")
                            hint: qsTr("默认开；关闭后不再自动跳回上次位置")
                            tech: "[playback] resume"
                            SettingSwitch {
                                checked: prefs.resumePlayback
                                onToggled: function (v) { prefs.resumePlayback = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("自动播放下一集")
                            hint: qsTr("默认关；播完当前文件后顺序播放下一个同目录文件")
                            tech: "[playback] autoNext"
                            SettingSwitch {
                                checked: prefs.autoNext
                                onToggled: function (v) { prefs.autoNext = v }
                            }
                        }
                        SettingRow {
                            // 4.6.1 / T-27：拖入的默认语义。两档都常用，所以做成可配而不是硬选一边；
                            // 另一档不必进设置——拖动时按住 Shift 就是取反，提示里写明。
                            label: qsTr("拖入文件时")
                            hint: qsTr("播放＝立刻播放拖进来的这批（队列换成它们）；只入队＝不打断正在看的。拖动时按住 Shift 取相反的一档。列表文件（m3u/m3u8）一律按条目展开")
                            tech: "[playback] dropAction"
                            SettingSegments {
                                current: prefs.dropAction
                                options: [
                                    { label: qsTr("播放"), value: "play" },
                                    { label: qsTr("只入队"), value: "append" }
                                ]
                                onPicked: function (v) { prefs.dropAction = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("循环播放")
                            hint: qsTr("关 / 单个文件 / 整个队列；整个队列在只有一项时等同单文件循环。快捷键 L")
                            tech: "[playback] loop"
                            SettingSegments {
                                current: prefs.loopMode
                                options: [
                                    { label: qsTr("关"), value: "off" },
                                    { label: qsTr("单个文件"), value: "one" },
                                    { label: qsTr("整个队列"), value: "all" }
                                ]
                                onPicked: function (v) { win.action("toggleLoop", v) }
                            }
                        }
                        SettingRow {
                            label: qsTr("跳过片头秒数")
                            hint: qsTr("0 = 不跳；按 I 或右键菜单「跳过片头」跳到这个位置，最长 600 秒")
                            tech: "[playback] introSkip"
                            SettingStepper {
                                value: prefs.introSkipSeconds
                                minimum: 0
                                maximum: 600
                                step: 15
                                suffix: qsTr(" 秒")
                                onChanged: function (v) { prefs.introSkipSeconds = Math.round(v) }
                            }
                        }
                        SettingRow {
                            label: qsTr("跳片尾秒数")
                            hint: qsTr("0 = 不跳；按 Shift+I 跳到「总时长 − 这个秒数」，用于跳过片尾字幕")
                            tech: "[playback] outroSkip"
                            SettingStepper {
                                value: prefs.outroSkipSeconds
                                minimum: 0
                                maximum: 600
                                step: 15
                                suffix: qsTr(" 秒")
                                onChanged: function (v) { prefs.outroSkipSeconds = Math.round(v) }
                            }
                        }
                        Text { text: qsTr("播放速度在退出时写入 [playback] speed，下次启动恢复。")
                               color: panelRoot.mutedColor; font.pixelSize: tokens.fontSmall; wrapMode: Text.WordWrap; Layout.fillWidth: true; Layout.minimumWidth: 0 }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        // 播放队列：队列本身是壳层浮窗（Ctrl+Shift+Q），这里只管"要不要自动维护它"。
                        // 监控默认关：不做任何事的默认值最省心，想看才开。
                        Text { text: qsTr("播放队列"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("监控播放文件夹")
                            hint: qsTr("开启后每分钟对齐一次：目录里新增的文件自动入队，已删除的文件自动出队")
                            tech: "[queue] watchEnabled"
                            SettingSwitch {
                                checked: prefs.queueWatchEnabled
                                onToggled: function (v) { prefs.queueWatchEnabled = v }
                            }
                        }
                        Text {
                            visible: prefs.queueWatchFolders.length === 0
                            text: qsTr("还没有监控目录。加一个之后，这个目录下的新片会自动进播放队列。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceXS
                            Repeater {
                                model: prefs.queueWatchFolders
                                delegate: RowLayout {
                                    required property string modelData
                                    Layout.fillWidth: true
                                    spacing: tokens.spaceS
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData
                                        color: panelRoot.mutedColor
                                        font.pixelSize: tokens.fontSmall
                                        elide: Text.ElideMiddle
                                    }
                                    PillButton {
                                        height: tokens.ctrlH
                                        Layout.preferredHeight: tokens.ctrlH
                                        label: qsTr("移除")
                                        onClicked: prefs.removeQueueWatchFolder(modelData)
                                    }
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceS
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("添加文件夹…")
                                onClicked: win.pickQueueWatchFolder()
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("立即同步")
                                visible: prefs.queueWatchEnabled && prefs.queueWatchFolders.length > 0
                                onClicked: win.syncQueueFolders()
                            }
                            Item { Layout.fillWidth: true }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        // —— 调整提示（OSD）：键鼠调节时的即时读数。三行都是「点一下就定」，不用循环切。
                        Text { text: qsTr("调整提示"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("显示调整提示")
                            hint: qsTr("音量和倍速变化时在画面上浮出一行读数（图标 + 轨道 + 数值）；关闭后这些操作不再有任何浮层提示")
                            tech: "[ui] osdEnabled"
                            SettingSwitch {
                                checked: prefs.osdEnabled
                                onToggled: function (v) { prefs.osdEnabled = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("出现位置")
                            hint: qsTr("默认顶部居中——中心位置最容易压在画面主体上；底部档贴控制条上缘")
                            tech: "[ui] osdPosition"
                            SettingSegments {
                                current: prefs.osdPosition
                                options: [
                                    { label: qsTr("顶部居中"), value: "top" },
                                    { label: qsTr("正中"), value: "center" },
                                    { label: qsTr("底部居中"), value: "bottom" }
                                ]
                                onPicked: function (v) { prefs.osdPosition = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("宽度")
                            hint: qsTr("小 / 标准 / 大；只影响读数型（带轨道的那种），动作型按文字自适应")
                            tech: "[ui] osdSize"
                            SettingSegments {
                                current: prefs.osdSize
                                options: [
                                    { label: qsTr("小"), value: "narrow" },
                                    { label: qsTr("标准"), value: "standard" },
                                    { label: qsTr("大"), value: "wide" }
                                ]
                                onPicked: function (v) { prefs.osdSize = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("边距")
                            hint: qsTr("顶部档离窗口上缘、底部档离下缘的距离；贴边最省画面，宽松不压字幕。正中档垂直居中，不受这一项影响")
                            tech: "[ui] osdMargin = tight / standard / loose"
                            SettingSegments {
                                slotWidth: 280
                                current: prefs.osdMargin
                                options: [
                                    { label: qsTr("贴边"), value: "tight" },
                                    { label: qsTr("标准"), value: "standard" },
                                    { label: qsTr("宽松"), value: "loose" }
                                ]
                                onPicked: function (v) { prefs.osdMargin = v }
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 3 鼠标
                    ColumnLayout {
                        id: mousePage
                        Layout.fillWidth: true
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        visible: panelRoot.page === panelRoot.pageIndex("mouse")
                        spacing: tokens.spaceM

                        Text { text: qsTr("鼠标"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        Text {
                            text: qsTr("作用在画面上（控制条与面板上的点击不受影响）。每一项都是点一下即生效，不需要确认。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        // 3.1：十行平铺改成四段（点击 / 滚轮 / 侧键与菜单 / 控制条）。
                        // 页级标题之下再分一层小组标题，找「滚轮方向」不用从头数。
                        SettingGroupHead { title: qsTr("点击") }
                        SettingRow {
                            label: qsTr("单击")
                            hint: qsTr("会等满系统的双击间隔（本机约 %1 ms）再执行，这样双击不会被当成两次单击")
                                  .arg(prefs.doubleClickIntervalMs)
                            tech: "[mouse] clickAction"
                            SettingSegments {
                                slotWidth: 280
                                current: prefs.clickAction
                                options: [
                                    { label: qsTr("播放 / 暂停"), value: "playPause" },
                                    { label: qsTr("不响应"), value: "none" }
                                ]
                                onPicked: function (v) { prefs.clickAction = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("双击")
                            hint: qsTr("双击会撤销挂起的单击，只执行这里选的动作")
                            tech: "[mouse] doubleClickAction"
                            SettingSegments {
                                slotWidth: 280
                                current: prefs.doubleClickAction
                                options: [
                                    { label: qsTr("全屏 / 还原"), value: "fullscreen" },
                                    { label: qsTr("播放 / 暂停"), value: "playPause" },
                                    { label: qsTr("不响应"), value: "none" }
                                ]
                                onPicked: function (v) { prefs.doubleClickAction = v }
                            }
                        }

                        SettingGroupHead { title: qsTr("滚轮") }
                        SettingRow {
                            label: qsTr("滚轮")
                            hint: qsTr("Ctrl + 滚轮始终是前后跳 10 秒，方向与步长都不受本页影响")
                            tech: "[mouse] wheelAction"
                            SettingSegments {
                                slotWidth: 280
                                current: prefs.wheelAction
                                options: [
                                    { label: qsTr("音量"), value: "volume" },
                                    { label: qsTr("进度"), value: "seek" }
                                ]
                                onPicked: function (v) { prefs.wheelAction = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("滚轮方向")
                            hint: qsTr("反向＝上滚减小、下滚增大。只改画面上的滚轮，不碰系统设置")
                            tech: "[mouse] wheelInverted"
                            SettingSegments {
                                slotWidth: 280
                                current: prefs.wheelInverted
                                options: [
                                    { label: qsTr("标准"), value: false },
                                    { label: qsTr("反向"), value: true }
                                ]
                                onPicked: function (v) { prefs.wheelInverted = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("滚轮音量步长")
                            visible: prefs.wheelAction === "volume"
                            hint: qsTr("每一格滚轮改变的音量百分比")
                            tech: "[mouse] wheelVolumeStep"
                            SettingSegments {
                                slotWidth: 280
                                current: prefs.wheelVolumeStep
                                options: [
                                    { label: "1%", value: 1 },
                                    { label: "2%", value: 2 },
                                    { label: "5%", value: 5 }
                                ]
                                onPicked: function (v) { prefs.wheelVolumeStep = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("滚轮进度步长")
                            visible: prefs.wheelAction === "seek"
                            hint: qsTr("每一格滚轮跳多少秒；Ctrl + 滚轮不受这一项影响，固定 10 秒")
                            tech: "[mouse] wheelSeekStepSec"
                            SettingSegments {
                                slotWidth: 280
                                current: prefs.wheelSeekStepSec
                                options: [
                                    { label: qsTr("3 秒"), value: 3 },
                                    { label: qsTr("5 秒"), value: 5 },
                                    { label: qsTr("10 秒"), value: 10 }
                                ]
                                onPicked: function (v) { prefs.wheelSeekStepSec = v }
                            }
                        }

                        SettingGroupHead { title: qsTr("侧键与菜单") }
                        SettingRow {
                            label: qsTr("鼠标侧键")
                            hint: qsTr("后退键执行所选动作，前进键执行相反的那个（上一集 / 下一集互换）")
                            tech: "[mouse] sideButtonAction"
                            SettingSegments {
                                slotWidth: 280
                                current: prefs.sideButtonAction
                                options: [
                                    { label: qsTr("上一集 / 下一集"), value: "prevEpisode" },
                                    { label: qsTr("不响应"), value: "none" }
                                ]
                                onPicked: function (v) { prefs.sideButtonAction = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("右键打开菜单")
                            hint: qsTr("关闭后右键不弹菜单，适合把右键留给系统手势或录制工具")
                            tech: "[mouse] contextMenuOnRightClick"
                            SettingSwitch {
                                checked: prefs.contextMenuOnRightClick
                                onToggled: function (v) { prefs.contextMenuOnRightClick = v }
                            }
                        }

                        // 控制条两项跟「鼠标划到哪、停多久」直接相关，从通用页搬到这里：
                        // 原来按外观归类，结果「鼠标划上去控制条不出现」要去外观页找答案。
                        SettingGroupHead { title: qsTr("控制条") }
                        SettingRow {
                            label: qsTr("唤出")
                            hint: qsTr("鼠标进底部热区或顶部那一条后，等这么久再点亮控制条与右上三键。调长可以避免路过时闪一下；0＝立刻")
                            tech: "[ui] chromeRevealDelayMs = 0 / 150 / 300"
                            SettingSegments {
                                slotWidth: 280
                                current: prefs.chromeRevealDelayMs
                                options: [
                                    { label: qsTr("立刻"), value: 0 },
                                    { label: qsTr("150 ms"), value: 150 },
                                    { label: qsTr("300 ms"), value: 300 }
                                ]
                                onPicked: function (v) { prefs.chromeRevealDelayMs = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("自动隐藏")
                            hint: qsTr("播放中鼠标离开热区后多久收起控制条；常显＝一直留着（暂停时本来就常显）")
                            tech: "[ui] chromeAutoHide = 2.5s / 5s / 10s / never"
                            SettingSegments {
                                slotWidth: 280
                                current: prefs.chromeAutoHide
                                options: [
                                    { label: qsTr("2.5 秒"), value: "2.5s" },
                                    { label: qsTr("5 秒"), value: "5s" },
                                    { label: qsTr("10 秒"), value: "10s" },
                                    { label: qsTr("常显"), value: "never" }
                                ]
                                onPicked: function (v) { prefs.chromeAutoHide = v }
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 4 字幕
                    ColumnLayout {
                        id: subtitlePage
                        Layout.fillWidth: true
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        visible: panelRoot.page === panelRoot.pageIndex("subtitle")
                        spacing: tokens.spaceM

                        // 表单草稿单独放一份：直接绑 prefs 的话，用户一边打字一边被写回，
                        // 光标会被拽到末尾；也让「保存」按钮能表达「有没有改动」。
                        property string keyDraft: ""
                        function syncKeyDraft() { keyDraft = prefs.openSubtitleApiKey }
                        function saveKey() {
                            prefs.openSubtitleApiKey = subtitlePage.keyDraft.trim()
                            subtitlePage.syncKeyDraft()
                        }
                        Component.onCompleted: subtitlePage.syncKeyDraft()
                        onVisibleChanged: if (visible) subtitlePage.syncKeyDraft()

                        Text { text: qsTr("字幕轨道"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceXS
                            Repeater {
                                model: player.subtitleTracks
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 24
                                    radius: tokens.radiusS
                                    color: modelData.selected ? tokens.accentFaint : "transparent"
                                    border.width: tokens.stroke
                                    border.color: modelData.selected ? panelRoot.accent : panelRoot.lineColor
                                    Text {
                                        anchors.fill: parent
                                        anchors.leftMargin: tokens.spaceM
                                        verticalAlignment: Text.AlignVCenter
                                        text: (modelData.selected ? "● " : "○ ") + win.trackLabel(modelData)
                                        color: modelData.selected ? panelRoot.accent : panelRoot.mutedColor
                                        font.pixelSize: tokens.fontSmall
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.action("subtitleSet", modelData.id)
                                    }
                                }
                            }
                        }
                        Text {
                            visible: player.subtitleTracks.length === 0
                            text: qsTr("当前文件没有内嵌字幕轨道。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontBody
                        }
                        PillButton {
                            height: tokens.ctrlH
                            Layout.preferredHeight: tokens.ctrlH
                            visible: player.subtitleTracks.length > 0
                            label: qsTr("关闭字幕")
                            onClicked: win.action("subtitleSet", -1)
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text { text: qsTr("字幕样式"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("字号")
                            hint: qsTr("默认 15，即时生效")
                            tech: "[sub] fontSize"
                            SettingStepper {
                                value: prefs.subtitleFontSize
                                minimum: 8
                                maximum: 64
                                step: 1
                                onChanged: function (v) { prefs.subtitleFontSize = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("颜色")
                            hint: qsTr("默认白，即时生效")
                            tech: "[sub] color"
                            SettingSegments {
                                current: prefs.subtitleColor
                                options: [
                                    { label: qsTr("白色"), value: "#ffffff" },
                                    { label: qsTr("黄色"), value: "#ffe082" },
                                    { label: qsTr("青色"), value: "#a5f3fc" },
                                    { label: qsTr("绿色"), value: "#bbf7d0" }
                                ]
                                onPicked: function (v) { prefs.subtitleColor = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("字体")
                            hint: qsTr("默认跟随系统；纯文本字幕生效，ASS 看下一条")
                            tech: "[sub] fontFamily"
                            SettingSelect {
                                current: prefs.subtitleFontFamily
                                options: [
                                    { label: qsTr("默认"), value: "" },
                                    { label: qsTr("微软雅黑"), value: "Microsoft YaHei" },
                                    { label: qsTr("宋体"), value: "SimSun" },
                                    { label: qsTr("楷体"), value: "KaiTi" },
                                    { label: qsTr("Arial"), value: "Arial" },
                                    { label: qsTr("Segoe UI"), value: "Segoe UI" }
                                ]
                                onPicked: function (v) { prefs.subtitleFontFamily = v }
                            }
                        }
                        // ASS/SSA 自带排版（字体、位置、特效）与上面的样式谁说了算。
                        // 默认跟随文件：字幕组的排版（双语、OP、特效）原样保留；
                        // 嫌某部片字幕太小时才切「统一我的样式」。
                        SettingRow {
                            label: qsTr("ASS 样式")
                            hint: qsTr("默认跟随文件（字幕组的排版与特效原样保留）；「统一我的样式」用上面的字号/颜色/描边盖掉文件样式表，但位置仍按文件；「只要文字」连位置一并丢")
                            tech: "[sub] assOverride → sub-ass-override"
                            SettingSegments {
                                current: prefs.subtitleAssOverride
                                options: [
                                    { label: qsTr("跟随文件"), value: "no" },
                                    { label: qsTr("统一我的样式"), value: "force" },
                                    { label: qsTr("只要文字"), value: "strip" }
                                ]
                                onPicked: function (v) { prefs.subtitleAssOverride = v }
                            }
                        }
                        // libass 的 VSFilter 颜色近似档：默认 1080p；广色域/高分辨率片源的 ASS 颜色跟画面
// 明显对不上时换「完整」档；反而偏色时可以关掉（no）。四档是 mpv 0.42 的实测枚举。
                        SettingRow {
                            label: qsTr("ASS 颜色换算")
                            hint: qsTr("默认 1080p（按 1080p 矩阵换算）；ASS 的 \\c 颜色与画面明显不符时试「完整」，仍偏色可关掉")
                            tech: "[sub] assColorCompat → sub-ass-vsfilter-color-compat"
                            SettingSegments {
                                current: prefs.subtitleAssColorCompat
                                options: [
                                    { label: qsTr("不做换算"), value: "no" },
                                    { label: qsTr("1080p"), value: "basic" },
                                    { label: qsTr("完整"), value: "full" },
                                    { label: qsTr("强制 601"), value: "force-601" }
                                ]
                                onPicked: function (v) { prefs.subtitleAssColorCompat = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("字重")
                            hint: qsTr("默认常规")
                            tech: "[sub] weight, sub-bold=yes"
                            SettingSegments {
                                current: prefs.subtitleWeight
                                options: [
                                    { label: qsTr("常规"), value: "normal" },
                                    { label: qsTr("粗体"), value: "bold" }
                                ]
                                onPicked: function (v) { prefs.subtitleWeight = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("背景")
                            hint: qsTr("默认透明")
                            tech: "[sub] background, #RRGGBBAA"
                            SettingSegments {
                                current: prefs.subtitleBackground
                                options: [
                                    { label: qsTr("透明"), value: "#00000000" },
                                    { label: qsTr("半透明黑"), value: "#00000099" },
                                    { label: qsTr("不透明黑"), value: "#000000ff" }
                                ]
                                onPicked: function (v) { prefs.subtitleBackground = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("阴影")
                            hint: qsTr("默认 0")
                            tech: "[sub] shadow, written as shadow × 2 px"
                            SettingStepper {
                                value: prefs.subtitleShadow
                                minimum: 0
                                maximum: 6
                                step: 0.5
                                decimals: 1
                                suffix: "px"
                                onChanged: function (v) { prefs.subtitleShadow = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("行距")
                            hint: qsTr("默认 0.5，即时生效")
                            tech: "[sub] spacing"
                            SettingStepper {
                                value: prefs.subtitleSpacing
                                minimum: 0
                                maximum: 10
                                step: 0.5
                                decimals: 1
                                onChanged: function (v) { prefs.subtitleSpacing = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("描边")
                            hint: qsTr("默认 1.0，即时生效；画面上的实际描边按 ×2 绘制")
                            tech: "[sub] outline, rendered at outline × 2"
                            SettingStepper {
                                value: prefs.subtitleOutline
                                minimum: 0
                                maximum: 6
                                step: 0.5
                                decimals: 1
                                suffix: "px"
                                onChanged: function (v) { prefs.subtitleOutline = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("延迟")
                            hint: qsTr("默认 0.0s，即时生效；正值为字幕推迟")
                            tech: "[sub] delay"
                            SettingStepper {
                                value: prefs.subtitleDelay
                                minimum: -10
                                maximum: 10
                                step: 0.1
                                decimals: 1
                                suffix: "s"
                                onChanged: function (v) { prefs.subtitleDelay = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("底部位置")
                            hint: qsTr("默认贴底 8%，即时生效")
                            tech: "[sub] position"
                            SettingStepper {
                                value: prefs.subtitlePosition
                                minimum: 0
                                maximum: 40
                                step: 2
                                suffix: "%"
                                onChanged: function (v) { prefs.subtitlePosition = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("第二字幕位置")
                            hint: qsTr("默认 18%；第二字幕挂在字幕菜单里，这里只调高度")
                            tech: "[sub] secondaryPos → mpv secondary-sub-pos"
                            SettingStepper {
                                value: prefs.secondarySubtitlePos
                                minimum: 0
                                maximum: 60
                                step: 2
                                suffix: "%"
                                onChanged: function (v) { prefs.secondarySubtitlePos = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("第二字幕延迟")
                            hint: qsTr("默认 0.0s；第二条轨（通常是另一套译文或听障轨）与主字幕不同步时单独校时，不动主字幕")
                            tech: "[sub] secondaryDelay → mpv secondary-sub-delay"
                            SettingStepper {
                                value: prefs.secondarySubtitleDelay
                                minimum: -10
                                maximum: 10
                                step: 0.1
                                decimals: 1
                                suffix: "s"
                                onChanged: function (v) { prefs.secondarySubtitleDelay = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("自动加载外挂字幕")
                            hint: qsTr("默认开（模糊匹配同名字幕）")
                            tech: "[sub] autoLoad"
                            SettingSwitch {
                                checked: prefs.autoLoadSubtitles
                                onToggled: function (v) { prefs.autoLoadSubtitles = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("字幕编码")
                            hint: qsTr("默认自动检测；乱码时手动指定")
                            tech: "[sub] encoding"
                            SettingSegments {
                                current: prefs.subtitleEncoding
                                options: [
                                    { label: qsTr("自动"), value: "auto" },
                                    { label: "UTF-8", value: "utf-8" },
                                    { label: "GB18030", value: "gb18030" }
                                ]
                                onPicked: function (v) { prefs.subtitleEncoding = v }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            Item { Layout.fillWidth: true }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("加载外挂字幕…")
                                onClicked: prefs.chooseSubtitleFile()
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        // 在线字幕源：以前只能进字幕弹层里填 Key，设置页没有入口，
                        // 关掉弹层就找不到了。这里给一份同样写给 [sub] openSubtitlesApiKey 的表单。
                        Text { text: qsTr("在线字幕源"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceM
                            TextField {
                                id: subKeyField
                                Layout.fillWidth: true
                                Layout.preferredHeight: tokens.ctrlH
                                placeholderText: qsTr("OpenSubtitles API Key（留空则只用本地字幕）")
                                placeholderTextColor: tokens.textFaint
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontBody
                                selectByMouse: true
                                leftPadding: tokens.spaceM
                                rightPadding: tokens.spaceM
                                text: subtitlePage.keyDraft
                                onTextEdited: subtitlePage.keyDraft = text
                                onAccepted: subtitlePage.saveKey()
                                background: Rectangle {
                                    radius: tokens.radiusS
                                    color: tokens.stateRest
                                    border.width: tokens.stroke
                                    border.color: subKeyField.activeFocus ? panelRoot.accent : panelRoot.lineColor
                                }
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("保存")
                                enabled: subtitlePage.keyDraft.trim() !== prefs.openSubtitleApiKey
                                opacity: enabled ? 1 : 0.5
                                onClicked: subtitlePage.saveKey()
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: prefs.openSubtitleApiKey !== ""
                                  ? qsTr("已配置 Key：字幕弹层里可以直接搜在线字幕")
                                  : qsTr("还没有配 Key：现在只能搜本地字幕。Key 在 opensubtitles.com 免费注册")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTr("Key 明文保存在设置文件的 [sub] openSubtitlesApiKey 里；这里与字幕弹层填的是同一个值")
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                        }

                        Rectangle {
                            Layout.fillWidth: true
                            Layout.preferredHeight: 84
                            radius: tokens.radiusS
                            // 同右栏预览：底板固定舞台深色，字幕是压在画面上，不跟设置页底色。
                            color: tokens.stageVideo
                            border.width: tokens.stroke
                            border.color: panelRoot.lineColor
                            clip: true
                            // 预览与实际设置联动：字号、颜色、描边、底部位置。
                            // 注意单位换算：播放器拿到的 sub-border-size = outline × 2（见播放器适配层），
                            // 预览必须用同一个「实际描边像素」值，否则设置 2.0 时实机 4px、预览只有 2px。
                            OutlinedText {
                                width: parent.width - 24
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: parent.height - height - Math.max(4, parent.height * (prefs.subtitlePosition / 100))
                                text: qsTr("字幕预览：字号、颜色、描边、位置按左侧设置实时变化")
                                pixelSize: prefs.subtitleFontSize
                                textColor: prefs.subtitleColor
                                outline: prefs.subtitleOutline * 2
                                fontFamily: prefs.subtitleFontFamily
                                fontWeight: prefs.subtitleWeight === "bold" ? Font.Bold : Font.Normal
                                horizontalAlignment: Text.AlignHCenter
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 5 音频
                    ColumnLayout {
                        id: audioPage
                        Layout.fillWidth: true
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        visible: panelRoot.page === panelRoot.pageIndex("audio")
                        spacing: tokens.spaceL

                        // 音量段以前是「跨宽滑块 + 另起一行的静音按钮 + 常驻说明」，
                        // 与全站「标签在左、值在右」的两列制度不是一套：滑块顶到左缘、
                        // 按钮单独一行、说明又占一行，进这页要重新学一遍排版（2.2.4）。
                        Text { text: qsTr("音量与静音"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("音量")
                            hint: qsTr("退出时写入 [audio] volume，下次启动恢复；静音状态下拖动只改音量、不自动取消静音")
                            tech: "[audio] volume, 0–100"
                            VolumeBar {
                                value: player.muted ? 0 : player.volume
                                onVolumeSet: function (v) { win.action("volumeSet", v) }
                            }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: Math.round(player.volume) + "%" + (player.muted ? qsTr("（静音）") : "")
                                color: panelRoot.mutedColor
                                font.pixelSize: tokens.fontM
                            }
                        }
                        SettingRow {
                            label: qsTr("静音")
                            hint: qsTr("等同于按 M；与音量一起写入 [audio] muted，下次启动恢复")
                            tech: "[audio] muted"
                            SettingSwitch {
                                checked: player.muted
                                onToggled: function (v) {
                                    if (v !== player.muted)
                                        win.action("toggleMute")
                                }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text { text: qsTr("音频轨道"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceXS
                            Repeater {
                                model: player.audioTracks
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: 24
                                    radius: tokens.radiusS
                                    color: modelData.selected ? tokens.accentFaint : "transparent"
                                    border.width: tokens.stroke
                                    border.color: modelData.selected ? panelRoot.accent : panelRoot.lineColor
                                    Text {
                                        anchors.fill: parent
                                        anchors.leftMargin: tokens.spaceM
                                        verticalAlignment: Text.AlignVCenter
                                        text: (modelData.selected ? "● " : "○ ") + win.trackLabel(modelData)
                                        color: modelData.selected ? panelRoot.accent : panelRoot.mutedColor
                                        font.pixelSize: tokens.fontSmall
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.action("audioSet", modelData.id)
                                    }
                                }
                            }
                        }
                        Text {
                            visible: player.audioTracks.length === 0
                            text: qsTr("当前文件没有音频轨道。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontBody
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text { text: qsTr("输出"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("输出设备")
                            hint: qsTr("默认跟随系统，即时生效；列表由 mpv 提供")
                            tech: "[audio] device, audio-device-list"
                            SettingSelect {
                                current: prefs.audioDevice
                                options: {
                                    var list = [{ label: qsTr("自动（系统默认）"), value: "auto" }]
                                    var devices = prefs.audioDevices()
                                    for (var i = 0; i < devices.length; ++i)
                                        list.push({ label: devices[i].label, value: devices[i].value })
                                    return list
                                }
                                onPicked: function (v) { prefs.audioDevice = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("声道")
                            hint: qsTr("默认原样输出。耳机用「立体声」，接功放或回音壁按实际摆位选；把 5.1 压成立体声会丢环绕信息，反过来把立体声拆成 5.1 只是把声音分到更多喇叭。列表只含本机 mpv 认的布局，全景声高度声道（5.1.2 / 7.1.4）这一版不支持。")
                            tech: "[audio] channels → mpv audio-channels"
                            SettingSelect {
                                shotKey: "channels"
                                current: prefs.audioChannels
                                options: [
                                    { label: qsTr("自动（原样）"), value: "auto" },
                                    { label: qsTr("单声道"), value: "mono" },
                                    { label: qsTr("立体声"), value: "stereo" },
                                    { label: "2.1", value: "2.1" },
                                    { label: "3.0", value: "3.0" },
                                    { label: "4.0", value: "4.0" },
                                    { label: qsTr("四方声（quad）"), value: "quad" },
                                    { label: "5.0", value: "5.0" },
                                    { label: "5.1", value: "5.1" },
                                    { label: qsTr("5.1（侧环绕）"), value: "5.1(side)" },
                                    { label: "6.1", value: "6.1" },
                                    { label: "7.0", value: "7.0" },
                                    { label: "7.1", value: "7.1" },
                                    { label: qsTr("7.1（宽）"), value: "7.1(wide)" }
                                ]
                                onPicked: function (v) { prefs.audioChannels = v }
                            }
                        }
                        // 4.1.0：声道图。放在行下、右缘与控件列对齐——
                        // 控件列只有 320 宽，声场要读角度，塞进控件槽里会和下拉抢地方；
                        // 跨整行又会被标签列截断，所以挂在行下、右对齐，视觉上仍属于这一行。
                        Item {
                            Layout.fillWidth: true
                            Layout.preferredHeight: tokens.audioFieldH
                            // 收紧一档：图属于上面那一行，不该按「两个独立行」的间距摆开。
                            Layout.topMargin: -tokens.spaceXS
                            ChannelField {
                                width: Math.min(tokens.audioFigureW, parent.width)
                                height: tokens.audioFieldH
                                anchors.right: parent.right
                                layout: prefs.audioChannels
                            }
                        }
                        SettingRow {
                            label: qsTr("下混归一化")
                            hint: qsTr("默认关。把 5.1 / 7.1 压成立体声耳机听时打开，mpv 会按功率归一而不是直接相加，避免人声一起就爆音；上混和原样直出不受影响。图左为处理前、右为开启后。")
                            tech: "[audio] normalizeDownmix → mpv audio-normalize-downmix"
                            SettingSwitch {
                                checked: prefs.audioNormalizeDownmix
                                onToggled: function (v) { prefs.audioNormalizeDownmix = v }
                            }
                        }
                        Item {
                            Layout.fillWidth: true
                            Layout.preferredHeight: tokens.audioDynH
                            Layout.topMargin: -tokens.spaceXS
                            DynamicsPreview {
                                width: Math.min(tokens.audioFigureW, parent.width)
                                height: tokens.audioDynH
                                anchors.right: parent.right
                                mode: "downmix"
                                active: prefs.audioNormalizeDownmix
                            }
                        }
                        SettingRow {
                            label: qsTr("音频直通（SPDIF / HDMI）")
                            hint: qsTr("默认关。开给功放或回音壁上：AC3 / E-AC3 / DTS 的原码流交给它解，本机不再解码。耳机和普通音箱听不出区别，别为它们打开；切换后从下一个文件开始算。")
                            tech: "[audio] spdif → mpv audio-spdif"
                            SettingSwitch {
                                checked: prefs.audioSpdif
                                onToggled: function (v) { prefs.audioSpdif = v }
                            }
                        }
                        Item {
                            Layout.fillWidth: true
                            Layout.preferredHeight: tokens.audioChainH
                            Layout.topMargin: -tokens.spaceXS
                            BypassChain {
                                width: Math.min(tokens.audioFigureW, parent.width)
                                height: tokens.audioChainH
                                anchors.right: parent.right
                                active: prefs.audioSpdif
                            }
                        }
                        SettingRow {
                            label: qsTr("音频延迟")
                            hint: qsTr("默认 0.0s；音画不同步时微调，即时生效")
                            tech: "[audio] delay"
                            SettingStepper {
                                value: prefs.audioDelay
                                minimum: -10
                                maximum: 10
                                step: 0.05
                                decimals: 2
                                suffix: "s"
                                onChanged: function (v) { prefs.audioDelay = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("音频增益")
                            hint: qsTr("单位 dB（-20…+20），即时生效；关闭时写盘")
                            tech: "[audio] gain"
                            SettingStepper {
                                value: prefs.audioGain
                                minimum: -20
                                maximum: 20
                                step: 0.5
                                decimals: 1
                                suffix: " dB"
                                onChanged: function (v) { prefs.audioGain = v }
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text { text: qsTr("响度"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("音量归一化")
                            hint: qsTr("默认关。把忽大忽小的响度拉到同一水平，连播和混装片源时不用来回调音量；代价是极安静处的细节会被抬起来一点。图左为片源原样、右为开启后。")
                            tech: "[audio] normalize → mpv af lavfi dynaudnorm"
                            SettingSwitch {
                                checked: prefs.audioNormalize
                                onToggled: function (v) { prefs.audioNormalize = v }
                            }
                        }
                        Item {
                            Layout.fillWidth: true
                            Layout.preferredHeight: tokens.audioDynLoudH
                            Layout.topMargin: -tokens.spaceXS
                            DynamicsPreview {
                                width: Math.min(tokens.audioFigureW, parent.width)
                                height: tokens.audioDynLoudH
                                anchors.right: parent.right
                                mode: "loudness"
                                active: prefs.audioNormalize
                            }
                        }
                        SettingRow {
                            label: qsTr("夜间模式")
                            hint: qsTr("默认关。压缩动态范围：突发巨响被压低、对白相对抬起，夜里看片不吵人；音乐片和讲究原味动态的片源别开。与归一化同开时先归一化再压缩。图左为原始动态、右为开启后。")
                            tech: "[audio] night → mpv af lavfi acompressor"
                            SettingSwitch {
                                checked: prefs.audioNightMode
                                onToggled: function (v) { prefs.audioNightMode = v }
                            }
                        }
                        Item {
                            Layout.fillWidth: true
                            Layout.preferredHeight: tokens.audioDynLoudH
                            Layout.topMargin: -tokens.spaceXS
                            DynamicsPreview {
                                width: Math.min(tokens.audioFigureW, parent.width)
                                height: tokens.audioDynLoudH
                                anchors.right: parent.right
                                mode: "night"
                                active: prefs.audioNightMode
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text { text: qsTr("均衡器"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("音色预设")
                            hint: qsTr("默认不使用。前四条是固定曲线，一键换音色：「人声清晰」削低频抬齿音区，对白听不清时用；「低音增强」抬下潜；「影院」低频厚、高频亮；「清亮」收低频染色。选「自定义」后下面出现十段滑杆，逐段 ±12 dB，从 31 Hz 到 16 kHz")
                            tech: "[audio] eq = off / vocal / bass / cinema / bright / custom"
                            SettingSelect {
                                current: prefs.audioEq
                                options: [
                                    // 「关闭」读起来像关闭按钮（同一屏右上角就有个「关闭」），
                                    // 而这里是「不用任何预设曲线」，不是关掉这一页（2.2.5）。
                                    { label: qsTr("不使用"), value: "off" },
                                    { label: qsTr("人声清晰"), value: "vocal" },
                                    { label: qsTr("低音增强"), value: "bass" },
                                    { label: qsTr("影院"), value: "cinema" },
                                    { label: qsTr("清亮"), value: "bright" },
                                    { label: qsTr("自定义"), value: "custom" }
                                ]
                                onPicked: function (v) { prefs.audioEq = v }
                            }
                        }

                        // 十段滑杆：只在「自定义」出现。频段表来自 prefs.audioEqBandCenters()
                        // （与拼链同一份），界面不另抄频率；值域 ±12 dB、步进 0.5。
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: prefs.audioEq === "custom"
                            spacing: tokens.spaceXS

                            RowLayout {
                                id: eqHeaderRow
                                Layout.fillWidth: true
                                spacing: tokens.spaceM
                                Text {
                                    text: qsTr("十段增益")
                                    color: panelRoot.textColor
                                    font.pixelSize: tokens.fontM
                                }
                                Item {
                                    id: eqHeaderBadge
                                    Layout.alignment: Qt.AlignVCenter
                                    implicitWidth: tokens.fontCaption + tokens.spaceS
                                    implicitHeight: implicitWidth
                                    width: implicitWidth
                                    height: implicitHeight

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: width / 2
                                        color: "transparent"
                                        border.width: tokens.stroke
                                        border.color: eqHeaderHover.containsMouse ? tokens.accent : tokens.border
                                    }
                                    Text {
                                        anchors.centerIn: parent
                                        text: "?"
                                        color: eqHeaderHover.containsMouse ? tokens.accent : tokens.textFaint
                                        font.pixelSize: tokens.fontCaption
                                    }
                                    MouseArea {
                                        id: eqHeaderHover
                                        anchors.fill: parent
                                        anchors.margins: -Math.max(0, (tokens.minHit - eqHeaderBadge.width) / 2)
                                        hoverEnabled: true
                                        cursorShape: Qt.ArrowCursor
                                    }
                                    ToolTip {
                                        visible: eqHeaderHover.containsMouse
                                        delay: 250
                                        padding: tokens.spaceL
                                        contentItem: Text {
                                            width: Math.max(220, Math.min(380, panelRoot.width - 2 * tokens.spaceXL))
                                            text: qsTr("拖动调该段增益，步进 0.5 dB；双击某一段直接归零（其余段不动）。「全部归零」清掉十段，「存为曲线」把当前十段记下来，之后可在下面点回来；▲▼ 调整曲线的先后，× 删除。「旁通」只让试听回到原声，十段值与当前档位都不动，关掉立刻恢复")
                                            color: panelRoot.textColor
                                            font.pixelSize: tokens.fontSmall
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                }
                                Item { Layout.fillWidth: true }
                                // 旁通：只听不改。开着的状态只能靠按钮自身的高亮看出来，不加说明行。
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    label: qsTr("旁通")
                                    highlighted: prefs.audioEqBypass
                                    onClicked: prefs.setAudioEqBypass(!prefs.audioEqBypass)
                                }
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    label: qsTr("全部归零")
                                    onClicked: prefs.resetAudioEqBands()
                                }
                            }

                            // 存曲线：名字输入 + 保存。同名覆盖，最多 16 条（上限在偏好层管）。
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.preferredHeight: tokens.ctrlH
                                spacing: tokens.spaceM

                                TextField {
                                    id: eqCurveName
                                    Layout.fillWidth: true
                                    Layout.maximumWidth: 240
                                    Layout.preferredHeight: tokens.ctrlH
                                    placeholderText: qsTr("给这组十段起个名字")
                                    placeholderTextColor: tokens.textFaint
                                    color: panelRoot.textColor
                                    font.pixelSize: tokens.fontBody
                                    selectByMouse: true
                                    leftPadding: tokens.spaceM
                                    rightPadding: tokens.spaceM
                                    maximumLength: prefs.audioEqCurveNameLimit
                                    onAccepted: eqCurveSave.clicked()
                                    background: Rectangle {
                                        radius: tokens.radiusS
                                        color: tokens.stateRest
                                        border.width: tokens.stroke
                                        border.color: eqCurveName.activeFocus ? panelRoot.accent : panelRoot.lineColor
                                    }
                                }
                                PillButton {
                                    id: eqCurveSave
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    // 按钮文案就是这一次点击的后果：同名改叫「覆盖」，新名字才叫「存为新曲线」。
                                    // 否则用户改个名字再点，会以为改名了，其实多了一条一模一样的曲线。
                                    readonly property string trimmedName: eqCurveName.text.trim()
                                    readonly property bool overwrites: {
                                        const list = prefs.audioEqCurves
                                        for (let i = 0; i < list.length; ++i) {
                                            if (list[i].name === trimmedName)
                                                return true
                                        }
                                        return false
                                    }
                                    label: overwrites ? qsTr("覆盖") : qsTr("存为新曲线")
                                    // 存满之后只放过「覆盖」：新名字存不进去，按钮就别亮着。
                                    enabled: trimmedName !== ""
                                             && (overwrites
                                                 || prefs.audioEqCurves.length < prefs.audioEqCurveLimit)
                                    onClicked: {
                                        if (prefs.saveAudioEqCurve(eqCurveName.text))
                                            eqCurveName.text = ""
                                    }
                                }
                                Item { Layout.fillWidth: true }
                            }

                            // 导出/导入：只搬曲线（名字 + 十段），一份 JSON 拿去换机器或发给别人。
                            // 结果就地写成一行，不弹窗——导入最常见的结局是「几条」而不是「成功」。
                            RowLayout {
                                Layout.fillWidth: true
                                Layout.preferredHeight: tokens.ctrlH
                                spacing: tokens.spaceM

                                Item { Layout.fillWidth: true }
                                // 导出/导入的分寸收进「?」：常态不给这一行加说明文字。
                                Item {
                                    id: eqTransferBadge
                                    Layout.alignment: Qt.AlignVCenter
                                    implicitWidth: tokens.fontCaption + tokens.spaceS
                                    implicitHeight: implicitWidth
                                    width: implicitWidth
                                    height: implicitHeight

                                    Rectangle {
                                        anchors.fill: parent
                                        radius: width / 2
                                        color: "transparent"
                                        border.width: tokens.stroke
                                        border.color: eqTransferHover.containsMouse ? tokens.accent : tokens.border
                                    }
                                    Text {
                                        anchors.centerIn: parent
                                        text: "?"
                                        color: eqTransferHover.containsMouse ? tokens.accent : tokens.textFaint
                                        font.pixelSize: tokens.fontCaption
                                    }
                                    MouseArea {
                                        id: eqTransferHover
                                        anchors.fill: parent
                                        anchors.margins: -Math.max(0, (tokens.minHit - eqTransferBadge.width) / 2)
                                        hoverEnabled: true
                                        cursorShape: Qt.ArrowCursor
                                    }
                                    ToolTip {
                                        visible: eqTransferHover.containsMouse
                                        delay: 250
                                        padding: tokens.spaceL
                                        contentItem: Text {
                                            width: Math.max(220, Math.min(380, panelRoot.width - 2 * tokens.spaceXL))
                                            text: qsTr("曲线可以存成一份 JSON 带走：导出曲线把已存的全部写成文件，导入曲线读回来（同名覆盖，总数仍最多 16 条）。只搬名字与十段，不带本机路径，也不动其它设置")
                                            color: panelRoot.textColor
                                            font.pixelSize: tokens.fontSmall
                                            wrapMode: Text.WordWrap
                                        }
                                    }
                                }
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    label: qsTr("导出曲线…")
                                    enabled: prefs.audioEqCurves.length > 0
                                    onClicked: prefs.chooseExportAudioEqCurves()
                                }
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    label: qsTr("导入曲线…")
                                    onClicked: prefs.chooseImportAudioEqCurves()
                                }
                            }
                            Text {
                                visible: prefs.audioEqNotice !== ""
                                text: prefs.audioEqNotice
                                color: panelRoot.accent
                                font.pixelSize: tokens.fontSmall
                                wrapMode: Text.WordWrap
                                Layout.minimumWidth: 0
                                Layout.fillWidth: true
                            }

                            // 已存曲线：点名字应用（会顺带把音色预设切到「自定义」），▲▼ 调整顺序，× 删除。
                            Flow {
                                Layout.fillWidth: true
                                spacing: tokens.spaceXS
                                visible: prefs.audioEqCurves.length > 0

                                Repeater {
                                    model: prefs.audioEqCurves

                                    delegate: RowLayout {
                                        id: eqCurveChip
                                        required property var modelData
                                        required property int index
                                        spacing: tokens.spaceXS

                                        // 一组曲线内部的间距用 spaceXS，组与组之间靠行尾这段留白拉开：
                                        // Flow 的 spacing 是均一的，只能这样区分「同一组的按钮」与「下一条曲线」。
                                        readonly property bool canMoveUp: eqCurveChip.index > 0
                                        readonly property bool canMoveDown: eqCurveChip.index < prefs.audioEqCurves.length - 1

                                        PillButton {
                                            height: tokens.ctrlH
                                            Layout.preferredHeight: tokens.ctrlH
                                            label: eqCurveChip.modelData.name
                                            highlighted: prefs.audioEq === "custom"
                                                         && prefs.audioEqBands === eqCurveChip.modelData.bands
                                            onClicked: prefs.applyAudioEqCurve(eqCurveChip.modelData.name)
                                        }
                                        // 排序与删除都不做成胶囊：一排曲线后面挂两三个红圈会把这一页最静的地方弄成警告墙。
                                        // 常态只是淡色字形，悬停才提亮（删除转红，同窗口控制钮的处理方式）。
                                        Item {
                                            Layout.preferredWidth: tokens.ctrlH
                                            Layout.preferredHeight: tokens.ctrlH
                                            opacity: eqCurveChip.canMoveUp ? 1.0 : 0.3

                                            Text {
                                                anchors.centerIn: parent
                                                text: qsTr("▲")
                                                color: eqCurveArrowUp.containsMouse ? tokens.text : tokens.textFaint
                                                font.pixelSize: tokens.fontSmall
                                            }
                                            MouseArea {
                                                id: eqCurveArrowUp
                                                anchors.fill: parent
                                                enabled: eqCurveChip.canMoveUp
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: prefs.moveAudioEqCurve(eqCurveChip.modelData.name, -1)
                                            }
                                        }
                                        Item {
                                            Layout.preferredWidth: tokens.ctrlH
                                            Layout.preferredHeight: tokens.ctrlH
                                            opacity: eqCurveChip.canMoveDown ? 1.0 : 0.3

                                            Text {
                                                anchors.centerIn: parent
                                                text: qsTr("▼")
                                                color: eqCurveArrowDown.containsMouse ? tokens.text : tokens.textFaint
                                                font.pixelSize: tokens.fontSmall
                                            }
                                            MouseArea {
                                                id: eqCurveArrowDown
                                                anchors.fill: parent
                                                enabled: eqCurveChip.canMoveDown
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: prefs.moveAudioEqCurve(eqCurveChip.modelData.name, 1)
                                            }
                                        }
                                        Item {
                                            Layout.preferredWidth: tokens.ctrlH
                                            Layout.preferredHeight: tokens.ctrlH

                                            Text {
                                                anchors.centerIn: parent
                                                text: qsTr("×")
                                                color: eqCurveDeleteHover.containsMouse ? tokens.danger : tokens.textFaint
                                                font.pixelSize: tokens.fontM
                                            }
                                            MouseArea {
                                                id: eqCurveDeleteHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: prefs.removeAudioEqCurve(eqCurveChip.modelData.name)
                                            }
                                        }
                                        Item {
                                            Layout.preferredWidth: tokens.spaceM
                                            Layout.preferredHeight: 1
                                        }
                                    }
                                }
                            }

                            Repeater {
                                model: prefs.audioEqBandCenters

                                delegate: RowLayout {
                                    id: eqBandRow
                                    required property int index
                                    required property var modelData
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    Layout.preferredHeight: tokens.ctrlH
                                    spacing: tokens.spaceM

                                    // 读数从同一个字符串里取，避免"滑杆一个值、右侧数字另一个值"。
                                    readonly property real gain: {
                                        const parts = (prefs.audioEqBands || "").split(",")
                                        const raw = parts.length > eqBandRow.index ? Number(parts[eqBandRow.index]) : 0
                                        return isNaN(raw) ? 0 : raw
                                    }

                                    Text {
                                        text: eqBandRow.modelData >= 1000
                                              ? (eqBandRow.modelData / 1000) + qsTr(" kHz")
                                              : eqBandRow.modelData + qsTr(" Hz")
                                        color: tokens.textMuted
                                        font.pixelSize: tokens.fontCaption
                                        Layout.preferredWidth: 56
                                    }
                                    SettingSlider {
                                        Layout.fillWidth: true
                                        Layout.minimumWidth: 80
                                        Layout.alignment: Qt.AlignVCenter
                                        // 十段行程 ±12 dB：48 段落点正好 0.5 dB 一档。
                                        steps: 48
                                        value: (eqBandRow.gain + 12) / 24
                                        // 双击单段归零：调乱了想回到 0 不用先把滑杆拖准。
                                        onDoublePicked: prefs.setAudioEqBand(eqBandRow.index, 0)
                                        onValuePicked: function (v) {
                                            // 0..1 → −12..+12，步进 0.5 dB（与滑块步数对齐）
                                            const gain = Math.round((v * 24 - 12) * 2) / 2
                                            prefs.setAudioEqBand(eqBandRow.index, gain)
                                        }
                                    }
                                    Text {
                                        text: (eqBandRow.gain > 0 ? "+" : "") + eqBandRow.gain.toFixed(1) + qsTr(" dB")
                                        color: eqBandRow.gain === 0 ? tokens.textFaint : tokens.text
                                        font.pixelSize: tokens.fontCaption
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: 56
                                    }
                                }
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 6 快捷键
                    ColumnLayout {
                        id: shortcutsPage
                        Layout.fillWidth: true
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        visible: panelRoot.page === panelRoot.pageIndex("shortcuts")
                        spacing: tokens.spaceM

                        // 动作表已经四十多条：一张平铺长表找人靠肉眼扫太慢。
                        // 筛选只作用于展示，不改绑定本身（解绑/改键仍按 id 走）。
                        property string keyFilter: ""
                        // keyRows()/activeKeyPreset() 都是 C++ 的普通函数，绑定里调用读不到属性依赖，
                        // 改完键位表不会自己刷新。用一个自增 tick 当依赖，偏好一变就整体重算一次。
                        property int keyTick: 0
                        readonly property string activePreset: {
                            const tick = shortcutsPage.keyTick
                            return tick >= 0 ? prefs.activeKeyPreset() : "custom"
                        }
                        readonly property string activePresetNote: {
                            const tick = shortcutsPage.keyTick
                            const rows = tick >= 0 ? prefs.keyPresets() : []
                            for (let i = 0; i < rows.length; ++i) {
                                if (rows[i].id === shortcutsPage.activePreset)
                                    return rows[i].note
                            }
                            return qsTr("键位已被手工改动，不再等于任何一个预设")
                        }
                        // canUndoKeyPreset()/keyPresetUndoLabel() 同样是普通函数，靠 tick 建立依赖。
                        readonly property bool canUndoPreset: {
                            const tick = shortcutsPage.keyTick
                            return tick >= 0 && prefs.canUndoKeyPreset()
                        }
                        readonly property string undoPresetLabel: {
                            const tick = shortcutsPage.keyTick
                            return tick >= 0 ? prefs.keyPresetUndoLabel() : ""
                        }
                        // 上一次应用预设冲掉的手工键位；同样是普通函数，靠 tick 建依赖。
                        readonly property var overwrittenKeys: {
                            const tick = shortcutsPage.keyTick
                            return tick >= 0 ? prefs.keyPresetOverwritten() : []
                        }
                        // 「有没有自定义键位」也得走 tick：keyRows() 是普通函数，
                        // 在干净配置上点一次预设（列表因此冒出「默认」按钮）时，
                        // 直接调 prefs.keyRows() 的绑定不会重算，说明行会整行不出现。
                        readonly property bool hasCustomKeys: {
                            const tick = shortcutsPage.keyTick
                            return tick >= 0 && prefs.keyRows().some(function (row) { return row.custom })
                        }

                        Connections {
                            target: prefs
                            function onPreferencesChanged() { shortcutsPage.keyTick++ }
                        }

                        function filteredKeyRows() {
                            // 读一下 tick：让所有用到本函数的绑定跟着偏好变化重新求值。
                            const tick = shortcutsPage.keyTick
                            const rows = tick >= 0 ? prefs.keyRows() : []
                            const needle = shortcutsPage.keyFilter.trim().toLowerCase()
                            if (needle === "")
                                return rows
                            // 按词拆：分隔符（空格 / +）在搜索里一律忽略，敲「ctrl shift m」也要
                            // 命中 Ctrl+Shift+M；一个词都没剩（只敲了 +）就当没筛。
                            // 变量名不能叫 tokens：那是设计令牌对象的名字，门禁 D5 会判成「未声明的令牌」。
                            const words = needle.split(/[\s+]+/).filter(function (t) { return t !== "" })
                            if (words.length === 0)
                                return rows
                            return rows.filter(function (row) {
                                // 把动作名、键位、分组、动作 ID 拼成一条无分隔符的干草堆，
                                // 所有词都命中才算匹配（多词是「与」不是「或」）。
                                const hay = (String(row.label) + " " + String(row.key) + " "
                                             + String(row.group) + " " + String(row.id))
                                            .toLowerCase().replace(/[\s+、·]/g, "")
                                for (let i = 0; i < words.length; ++i) {
                                    if (hay.indexOf(words[i]) < 0)
                                        return false
                                }
                                return true
                            })
                        }

                        Text {
                            text: qsTr("快捷键（共 ") + shortcutsPage.filteredKeyRows().length
                                  + (shortcutsPage.keyFilter === "" ? "" : " / " + prefs.keyRows().length)
                                  + qsTr(" 项）")
                            color: panelRoot.textColor
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: qsTr("点击「改键」后直接按下新组合键；「解绑」置为空；「默认」删除自定义项。写入 [keys] <动作ID>，即时生效并重启保持。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }

                        // 换播放器过来的人第一件事就是找键位：预设点一下整套换好，不用逐条改。
                        // 预设只登记「该键位习惯不同」的动作，其余沿用 Palune 默认。
                        // 3.6 起六档：单行底槽塞不进六格（320/6 只有 53 宽，「方向键音量」这类
                        // 名字会压字），改用下拉——代价是多一次点击，换来档位再长也不换形态。
                        SettingRow {
                            label: qsTr("键位预设")
                            hint: qsTr("点开选一套即整套切换，不需要确认；选「Palune」等于清掉所有自定义。当前：") + shortcutsPage.activePresetNote
                            tech: "[keys] *"
                            SettingSelect {
                                slotWidth: tokens.settingControlW
                                current: shortcutsPage.activePreset
                                // 走查：PALUNE_SHOT_OPEN_SELECT=keyPreset 时自动展开，拍候选清单。
                                shotKey: "keyPreset"
                                options: {
                                    // 「手工键位」不是可选项，只是让下拉能把当前状态显示出来
                                    // （点它 applyKeyPreset 找不到这个 id，直接无害返回）。
                                    var rows = [
                                        { label: qsTr("Palune"), value: "palune" },
                                        { label: qsTr("mpv"), value: "mpv" },
                                        { label: qsTr("VLC"), value: "vlc" },
                                        { label: qsTr("经典"), value: "classic" },
                                        { label: qsTr("媒体键"), value: "media" },
                                        { label: qsTr("JKL 键"), value: "jkl" }
                                    ]
                                    if (shortcutsPage.activePreset === "custom")
                                        rows.push({ label: qsTr("手工键位"), value: "custom" })
                                    return rows
                                }
                                onPicked: function (v) { prefs.applyKeyPreset(v) }
                            }
                        }
                        // 差异摘要：以前只有一句自由文本，切完不知道动了哪些键。
                        // 第一行说这套习惯是什么，第二行给可核对的条数。
                        // 出厂态（palune、零改动）不显示：「共改 0 项 · 另外 71 项与出厂一致」
                        // 是纯噪音，机侧取证 S1 已确认这一行在默认页占位置却没信息。
                        Text {
                            visible: shortcutsPage.activePreset !== "custom"
                                     && shortcutsPage.activePreset !== "palune"
                            text: {
                                const tick = shortcutsPage.keyTick
                                if (tick < 0)
                                    return ""
                                const rows = prefs.keyPresets()
                                for (var i = 0; i < rows.length; ++i) {
                                    if (rows[i].id !== shortcutsPage.activePreset)
                                        continue
                                    const changed = rows[i].count
                                    const same = rows[i].total - changed
                                    return qsTr("共改 ") + changed + qsTr(" 项 · 另外 ")
                                           + same + qsTr(" 项与出厂一致")
                                }
                                return ""
                            }
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontCaption
                        }
                        Text {
                            visible: shortcutsPage.hasCustomKeys
                            text: shortcutsPage.activePresetNote
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        // 应用预设是整份重写：误点一次不该只能逐条改回来。
                        // 这一枚是「回到应用之前那一整套」的唯一出口，撤过一次就消失。
                        // 回执放在按钮前面：先告诉人被盖了哪几项，再给出口。
                        Text {
                            visible: shortcutsPage.overwrittenKeys.length > 0
                            text: {
                                const rows = shortcutsPage.overwrittenKeys
                                const names = []
                                for (var i = 0; i < rows.length; ++i)
                                    names.push(rows[i].label)
                                return qsTr("这次切换覆盖了你手工改过的 ") + rows.length
                                       + qsTr(" 项键位：") + names.join("、")
                            }
                            color: tokens.dangerStrong
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        // 两个「整份操作」按钮排同一行：撤销（回到上一套）与全部恢复默认（回到出厂）。
                        // 原先「全部恢复默认」落在筛选框下面，与撤销分居筛选框上下，
                        // 机侧 S2/S3 取证看起来像两颗散落的按钮；筛选框只负责筛选，不该夹在两个动作中间。
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceS
                            visible: shortcutsPage.canUndoPreset || shortcutsPage.hasCustomKeys
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                visible: shortcutsPage.canUndoPreset
                                label: shortcutsPage.undoPresetLabel === ""
                                       ? qsTr("撤销上次应用（回到手工键位）")
                                       : qsTr("撤销上次应用（回到「") + shortcutsPage.undoPresetLabel + qsTr("」）")
                                onClicked: prefs.undoKeyPreset()
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                visible: shortcutsPage.hasCustomKeys
                                label: qsTr("全部恢复默认")
                                onClicked: {
                                    var rows = prefs.keyRows()
                                    for (var i = 0; i < rows.length; ++i) {
                                        if (rows[i].custom)
                                            prefs.resetKeyBinding(rows[i].id)
                                    }
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceS
                            TextField {
                                id: keyFilterField
                                Layout.fillWidth: true
                                Layout.preferredHeight: tokens.ctrlH
                                placeholderText: qsTr("筛选动作名或键位，例如「字幕」「ctrl shift」（Ctrl+F 定位）")
                                placeholderTextColor: tokens.textFaint
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontBody
                                selectByMouse: true
                                leftPadding: tokens.spaceM
                                rightPadding: tokens.spaceM
                                background: Rectangle {
                                    radius: tokens.radiusS
                                    color: tokens.stateRest
                                    border.width: tokens.stroke
                                    border.color: keyFilterField.activeFocus ? panelRoot.accent : panelRoot.lineColor
                                }
                                onTextChanged: shortcutsPage.keyFilter = text
                            }
                        }

                        Text {
                            visible: shortcutsPage.filteredKeyRows().length === 0
                            Layout.fillWidth: true
                            text: qsTr("没有匹配的动作。清掉筛选框可以看全部。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                        }

                        Text {
                            visible: panelRoot.captureActionId !== ""
                            text: qsTr("正在等待新快捷键…按 Esc 取消")
                            color: panelRoot.accent
                            font.pixelSize: tokens.fontBody
                        }
                        PillButton {
                            height: tokens.ctrlH
                            Layout.preferredHeight: tokens.ctrlH
                            visible: panelRoot.captureActionId !== ""
                            label: qsTr("取消改键")
                            onClicked: panelRoot.captureActionId = ""
                        }
                        Text {
                            visible: prefs.keyConflicts().length > 0
                            text: qsTr("检测到 ") + prefs.keyConflicts().length + qsTr(" 处键位冲突（同作用域内相同组合键）")
                            color: tokens.dangerStrong
                            font.pixelSize: tokens.fontSmall
                        }
                        Repeater {
                            model: prefs.keyConflicts()
                            delegate: Text {
                                required property var modelData
                                text: "  · " + modelData.keys + qsTr("（") + modelData.scope + qsTr("）：")
                                      + modelData.first + qsTr(" / ") + modelData.second
                                color: tokens.dangerStrong
                                font.pixelSize: tokens.fontCaption
                            }
                        }
                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Repeater {
                            model: shortcutsPage.filteredKeyRows()
                            delegate: RowLayout {
                                required property var modelData
                                Layout.fillWidth: true
                                spacing: tokens.spaceS

                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.label
                                    color: panelRoot.textColor
                                    font.pixelSize: tokens.fontSmall
                                    elide: Text.ElideRight
                                }
                                // 124 而不是 92：媒体键的 token 本身就长
                                // （MediaTogglePlayPause 在 fontSmall 下要约 114），
                                // 92 宽会把键位截成「MediaTogglePI…」，看不清到底绑了什么。
                                Text {
                                    Layout.preferredWidth: 124
                                    horizontalAlignment: Text.AlignRight
                                    text: modelData.key === "" ? qsTr("（未绑定）") : modelData.key
                                    color: modelData.custom ? panelRoot.accent : panelRoot.mutedColor
                                    font.pixelSize: tokens.fontSmall
                                    elide: Text.ElideRight
                                }
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    label: panelRoot.captureActionId === modelData.id ? qsTr("按键中…") : qsTr("改键")
                                    onClicked: panelRoot.captureActionId = modelData.id
                                }
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    label: qsTr("解绑")
                                    onClicked: {
                                        panelRoot.captureActionId = ""
                                        prefs.clearKeyBinding(modelData.id)
                                    }
                                }
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    visible: modelData.custom
                                    label: qsTr("默认")
                                    onClicked: prefs.resetKeyBinding(modelData.id)
                                }
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }

                    // 7 媒体库（账户状态 + 根目录管理；P0 补齐设置页入口）
                    ColumnLayout {
                        id: serverForm
                        Layout.fillWidth: true
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        visible: panelRoot.page === panelRoot.pageIndex("library")
                        spacing: tokens.spaceL

                        // 表单状态挂在 serverForm 上，子项必须用 serverForm.xxx 访问：
                        // QML 的作用域只到「本对象 + 组件根对象 + id」，中间对象的属性对后代不可见。
                        property string serverKindValue: "jellyfin"
                        property string serverAuthValue: "password"
                        property string serverBusyText: ""
                        property bool confirmRemove: false
                        // 表单里装的是「已保存的服务器」还是「正在新建」。只有前者才需要「新建服务器」出口。
                        property bool editingExisting: false
                        // 只在明确是 API Key 模式时才切明文输入，其余一律按密码掩码。
                        readonly property bool apiKeyMode: serverAuthValue === "apikey"

                        function syncServerForm() {
                            confirmRemove = false
                            // 表单跟着当前选中的服务器走；没有选中任何一台就是新建态。
                            editingExisting = library.serverUrl !== ""
                            if (library.serverUrl !== "")
                                serverUrlField.text = library.serverUrl
                            if (library.serverAccount !== "")
                                serverUserField.text = library.serverAccount
                            // 切换服务器时不沿用上一台的密钥/密码。
                            serverSecretField.text = ""
                            var kind = library.serverKind
                            if (kind === "zhispace" || kind === "feiniu")
                                kind = "jellyfin-compat"
                            // 存储里可能是空串或缺省值：必须落回受支持的稳定 id，
                            // 否则会把 undefined 传给服务层，认证前就被判为「不支持的类型」。
                            serverKindValue = (kind === "jellyfin" || kind === "emby"
                                               || kind === "jellyfin-compat"
                                               || kind === "plex") ? kind : "jellyfin"
                            serverAuthValue = library.serverAuthMode === "apikey" ? "apikey" : "password"
                            // Plex 只支持 X-Plex-Token，没有用户名密码登录。
                            if (serverKindValue === "plex")
                                serverAuthValue = "apikey"
                        }
                        onVisibleChanged: if (visible) syncServerForm()
                        Component.onCompleted: if (visible) syncServerForm()

                        // 「添加服务器」：清空表单回到新建态；保存时按 kind|url|user 生成新配置。
                        function resetForNew() {
                            confirmRemove = false
                            editingExisting = false
                            serverUrlField.text = ""
                            serverUserField.text = ""
                            serverSecretField.text = ""
                            serverKindValue = "jellyfin"
                            serverAuthValue = "password"
                        }

                        Text { text: qsTr("账户"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        // 原实现这里直接把版本规划写进了界面（「1.1 之后显式延后，不计入 1.0.0 范围」），
                        // 用户看到的是内部计划而不是自己能做什么。界面只讲本机行为。
                        Text {
                            text: qsTr("不需要账户也能用：播放、媒体库与设置都在本机完成，不上传任何数据。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        // 媒体服务器连接表单：认证成功后立即拉库；token 只进系统凭据存储。
                        Text { text: qsTr("媒体服务器（Jellyfin / Emby / Plex）"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        Text {
                            // 默认面只留用户要做的判断；凭据存储实现与各品牌兼容清单收进类型选项与文档。
                            text: qsTr("已保存的服务器会同时连接，条目汇入同一个媒体库；密码只存在系统凭据存储，不写入配置文件。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }

                        // 已保存的服务器：全部同时连接并聚合展示；
                        // 每行可改名/编辑/两段确认删除，"当前"为主展示的那一台。
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: library.serverProfiles.length > 0
                            spacing: tokens.spaceS

                            Text {
                                text: qsTr("已保存的服务器")
                                color: panelRoot.mutedColor
                                font.pixelSize: tokens.fontBody
                            }

                            Repeater {
                                model: library.serverProfiles
                                delegate: Rectangle {
                                    id: profileCard
                                    required property var modelData
                                    Layout.fillWidth: true
                                    implicitHeight: profileColumn.implicitHeight + 2 * tokens.spaceM
                                    radius: tokens.radiusS
                                    color: modelData.active ? tokens.stateRow : tokens.stateRest
                                    border.width: tokens.stroke
                                    border.color: modelData.active ? tokens.accentBorder
                                                                   : panelRoot.lineColor
                                    property bool confirmDelete: false
                                    // 失败详情默认折叠：Plex/网络错误常常一次吐三四行，
                                    // 摊开会把「重试这台」挤到卡片外（体验走查 EX-08）。
                                    property bool failureOpen: false

                                    ColumnLayout {
                                        id: profileColumn
                                        anchors.fill: parent
                                        anchors.margins: tokens.spaceM
                                        spacing: tokens.spaceXS

                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: tokens.spaceS
                                            // 真实在线状态：有适配器且最近一次拉取未失败。
                                            Rectangle {
                                                width: 8
                                                height: 8
                                                radius: width / 2
                                                Layout.alignment: Qt.AlignVCenter
                                                color: profileCard.modelData.online ? tokens.accent
                                                       : (String(profileCard.modelData.failure || "") !== ""
                                                          ? tokens.danger : tokens.textFaint)
                                            }
                                            Text {
                                                Layout.fillWidth: true
                                                text: String(profileCard.modelData.name
                                                             || profileCard.modelData.id)
                                                color: panelRoot.textColor
                                                font.pixelSize: tokens.fontBody
                                                font.weight: profileCard.modelData.active
                                                             ? Font.DemiBold : Font.Normal
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                visible: profileCard.modelData.active
                                                text: qsTr("当前")
                                                color: tokens.accent
                                                font.pixelSize: tokens.fontCaption
                                            }
                                            // 圆点只有颜色，没说是"在线"还是"失败"，也不说是哪一台在查；补一句文字说明。
                                            // 「正在检查」这一态必须有：后台每 5 分钟安静体检一次，
                                            // 只说「在线」会让「刚才那次到底跑没跑」无从判断。
                                            Text {
                                                text: profileCard.modelData.busy === true
                                                      ? qsTr("正在检查…")
                                                      : (profileCard.modelData.online === true
                                                         ? qsTr("在线")
                                                         : (String(profileCard.modelData.failure || "") !== ""
                                                            ? qsTr("连接失败") : qsTr("未连接")))
                                                color: profileCard.modelData.online === true
                                                       ? tokens.accent
                                                       : (String(profileCard.modelData.failure || "") !== ""
                                                          ? tokens.dangerDim : tokens.textFaint)
                                                font.pixelSize: tokens.fontCaption
                                            }
                                            PillButton {
                                                height: tokens.ctrlH
                                                Layout.preferredHeight: tokens.ctrlH
                                                label: qsTr("编辑")
                                                onClicked: {
                                                    library.selectServerProfile(
                                                        String(profileCard.modelData.id))
                                                    serverForm.syncServerForm()
                                                }
                                            }
                                            PillButton {
                                                height: tokens.ctrlH
                                                Layout.preferredHeight: tokens.ctrlH
                                                visible: !profileCard.confirmDelete
                                                label: qsTr("删除")
                                                onClicked: profileCard.confirmDelete = true
                                            }
                                            PillButton {
                                                height: tokens.ctrlH
                                                Layout.preferredHeight: tokens.ctrlH
                                                visible: profileCard.confirmDelete
                                                label: qsTr("取消")
                                                onClicked: profileCard.confirmDelete = false
                                            }
                                            PillButton {
                                                height: tokens.ctrlH
                                                Layout.preferredHeight: tokens.ctrlH
                                                visible: profileCard.confirmDelete
                                                label: qsTr("确认删除")
                                                highlighted: true
                                                onClicked: {
                                                    profileCard.confirmDelete = false
                                                    library.removeServerProfile(
                                                        String(profileCard.modelData.id))
                                                }
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: panelRoot.serverKindLabel(
                                                      String(profileCard.modelData.kind || ""))
                                                  + " · " + String(profileCard.modelData.url || "")
                                                  + " · " + qsTr("%1 项")
                                                      .arg(Number(profileCard.modelData.itemCount || 0))
                                                  // UI-08：状态是什么时候确认的，写在同一行，
                                                  // 不让用户对着一个陈旧的「在线」猜。
                                                  + (Number(profileCard.modelData.lastCheckedMs || 0) > 0
                                                     ? " · " + qsTr("最后检查 %1").arg(
                                                           Qt.formatTime(new Date(Number(
                                                               profileCard.modelData.lastCheckedMs)), "HH:mm"))
                                                     : "")
                                            color: panelRoot.mutedColor
                                            font.pixelSize: tokens.fontSmall
                                            elide: Text.ElideRight
                                        }
                                        // 失败详情：默认只留一行摘要，需要时再展开整段报错。
                                        RowLayout {
                                            Layout.fillWidth: true
                                            visible: String(profileCard.modelData.failure || "") !== ""
                                            spacing: tokens.spaceS
                                            Text {
                                                Layout.fillWidth: true
                                                // 状态词由卡片角标承担（DPP §7.4 SP6：同一事实只留一个常驻表达位），
                                                // 这里只补原因，不再重复「连接失败」。
                                                text: {
                                                    var failure = String(profileCard.modelData.failure || "")
                                                    return profileCard.failureOpen
                                                        ? failure : failure.split("\n")[0]
                                                }
                                                color: tokens.dangerDim
                                                font.pixelSize: tokens.fontSmall
                                                wrapMode: profileCard.failureOpen ? Text.WordWrap : Text.NoWrap
                                                elide: profileCard.failureOpen ? Text.ElideNone : Text.ElideRight
                                            }
                                            PillButton {
                                                height: tokens.ctrlH
                                                Layout.preferredHeight: tokens.ctrlH
                                                label: profileCard.failureOpen ? qsTr("收起") : qsTr("详情")
                                                onClicked: profileCard.failureOpen = !profileCard.failureOpen
                                            }
                                        }

                                        // 连不上时给一个当场可用的出路：之前只有一行红字，没有任何重试入口（EX-08）。
                                        // 现在只重连这一台——原来点一下会把所有服务器一起重拉，
                                        // 已经连着的那几台跟着抖一次，用户看不出来是谁在查。
                                        PillButton {
                                            height: tokens.ctrlH
                                            Layout.preferredHeight: tokens.ctrlH
                                            visible: String(profileCard.modelData.failure || "") !== ""
                                                     && !profileCard.confirmDelete
                                            label: qsTr("重试这台")
                                            highlighted: true
                                            enabled: !library.serverBusy
                                            opacity: enabled ? 1 : 0.5
                                            onClicked: library.refreshServerProfile(
                                                           String(profileCard.modelData.id))
                                        }

                                        // 别名输入只在「当前」这张卡上常驻：每台都摆一个输入框会把列表撑成表单
                                        // （体验走查 EX-08）。
                                        RowLayout {
                                            Layout.fillWidth: true
                                            visible: profileCard.modelData.active === true
                                            spacing: tokens.spaceS
                                            Text {
                                                text: qsTr("别名")
                                                color: panelRoot.mutedColor
                                                font.pixelSize: tokens.fontSmall
                                                Layout.preferredWidth: 40
                                            }
                                            TextField {
                                                id: aliasField
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 26
                                                text: String(profileCard.modelData.alias || "")
                                                placeholderText: qsTr("留空则显示地址")
                                                placeholderTextColor: tokens.textFaint
                                                color: panelRoot.textColor
                                                font.pixelSize: tokens.fontSmall
                                                selectByMouse: true
                                                leftPadding: tokens.spaceS
                                                rightPadding: tokens.spaceS
                                                // 失焦/回车时落盘；空串恢复地址显示。
                                                onEditingFinished: library.setServerAlias(
                                                    String(profileCard.modelData.id), text)
                                                background: Rectangle {
                                                    radius: tokens.radiusS
                                                    color: tokens.stateRest
                                                    border.width: tokens.stroke
                                                    border.color: aliasField.activeFocus
                                                                  ? panelRoot.accent
                                                                  : panelRoot.lineColor
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            // 表单已经在新建态时这个按钮点了没有任何可见变化，只会清空用户刚输入的内容；
                            // 只有当前表单指向一台已保存的服务器时才需要「新建服务器」这个出口。
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                visible: serverForm.editingExisting
                                label: qsTr("新建服务器")
                                highlighted: true
                                onClicked: serverForm.resetForNew()
                            }
                            Item { Layout.fillWidth: true }
                        }

                        RowLayout {
                            spacing: tokens.spaceM
                            Text { text: qsTr("类型"); color: panelRoot.textColor; font.pixelSize: tokens.fontM; Layout.preferredWidth: 64 }
                            SettingSelect {
                                id: serverKindCycle
                                current: serverForm.serverKindValue
                                options: [
                                    { label: "Jellyfin", value: "jellyfin" },
                                    { label: "Emby", value: "emby" },
                                    { label: "Plex", value: "plex" },
                                    { label: qsTr("其他 Jellyfin（极空间 / 飞牛）"), value: "jellyfin-compat" }
                                ]
                                onPicked: function(value) {
                                    serverForm.serverKindValue = value
                                    // Plex 使用 X-Plex-Token，强制切到密钥输入。
                                    if (value === "plex")
                                        serverForm.serverAuthValue = "apikey"
                                }
                            }
                            Item { Layout.fillWidth: true }
                        }

                        // 登录方式单独一行：以前和「类型」挤在同一行，一行里出现两个标签、
                        // 两个下拉，读起来像两行被压扁了（2.2.4）。
                        RowLayout {
                            spacing: tokens.spaceM
                            visible: serverForm.serverKindValue !== "plex"
                            Text { text: qsTr("登录方式"); color: panelRoot.textColor; font.pixelSize: tokens.fontM; Layout.preferredWidth: 64 }
                            SettingSegments {
                                id: serverAuthCycle
                                visible: serverForm.serverKindValue !== "plex"
                                current: serverForm.serverAuthValue
                                options: [
                                    { label: qsTr("用户名 + 密码"), value: "password" },
                                    { label: qsTr("API Key"), value: "apikey" }
                                ]
                                onPicked: function(value) { serverForm.serverAuthValue = value }
                            }
                            Item { Layout.fillWidth: true }
                        }

                        RowLayout {
                            spacing: tokens.spaceM
                            Text { text: qsTr("服务器地址"); color: panelRoot.textColor; font.pixelSize: tokens.fontM; Layout.preferredWidth: 64 }
                            TextField {
                                id: serverUrlField
                                Layout.fillWidth: true
                                Layout.preferredHeight: tokens.ctrlH
                                placeholderText: "http://jellyfin.local:8096"
                                placeholderTextColor: tokens.textFaint
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontBody
                                selectByMouse: true
                                leftPadding: tokens.spaceM
                                rightPadding: tokens.spaceM
                                background: Rectangle {
                                    radius: tokens.radiusS
                                    color: tokens.stateRest
                                    border.width: tokens.stroke
                                    border.color: serverUrlField.activeFocus ? panelRoot.accent : panelRoot.lineColor
                                }
                            }
                        }

                        RowLayout {
                            spacing: tokens.spaceM
                            visible: serverForm.serverAuthValue !== "apikey"
                            Text { text: qsTr("用户名"); color: panelRoot.textColor; font.pixelSize: tokens.fontM; Layout.preferredWidth: 64 }
                            TextField {
                                id: serverUserField
                                Layout.fillWidth: true
                                Layout.preferredHeight: tokens.ctrlH
                                placeholderText: qsTr("Jellyfin 用户名")
                                placeholderTextColor: tokens.textFaint
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontBody
                                selectByMouse: true
                                leftPadding: tokens.spaceM
                                rightPadding: tokens.spaceM
                                background: Rectangle {
                                    radius: tokens.radiusS
                                    color: tokens.stateRest
                                    border.width: tokens.stroke
                                    border.color: serverUserField.activeFocus ? panelRoot.accent : panelRoot.lineColor
                                }
                            }
                        }

                        RowLayout {
                            spacing: tokens.spaceM
                            Text {
                                text: serverForm.serverKindValue === "plex"
                                      ? qsTr("令牌")
                                      : (serverForm.apiKeyMode ? qsTr("API Key") : qsTr("密码"))
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontM
                                Layout.preferredWidth: 64
                            }
                            TextField {
                                id: serverSecretField
                                Layout.fillWidth: true
                                Layout.preferredHeight: tokens.ctrlH
                                placeholderText: serverForm.serverKindValue === "plex"
                                                 ? qsTr("可留空，改用下方「Plex 登录」授权")
                                                 : (serverForm.apiKeyMode
                                                    ? qsTr("控制台 → 高级 → API 密钥")
                                                    : qsTr("密码"))
                                placeholderTextColor: tokens.textFaint
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontBody
                                echoMode: serverForm.apiKeyMode ? TextField.Normal : TextField.Password
                                selectByMouse: true
                                leftPadding: tokens.spaceM
                                rightPadding: tokens.spaceM
                                background: Rectangle {
                                    radius: tokens.radiusS
                                    color: tokens.stateRest
                                    border.width: tokens.stroke
                                    border.color: serverSecretField.activeFocus ? panelRoot.accent : panelRoot.lineColor
                                }
                            }
                        }

                        // Plex 登录：PIN 配对（创建 PIN → 浏览器授权 → 轮询 → 服务器列表），
                        // 省去让用户手工查找 X-Plex-Token；令牌由 C++ 直接进凭据存储。
                        ColumnLayout {
                            Layout.fillWidth: true
                            visible: serverForm.serverKindValue === "plex"
                            spacing: tokens.spaceS

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: tokens.spaceM
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    label: library.plexAuthBusy ? qsTr("等待授权…")
                                                                : qsTr("Plex 登录")
                                    highlighted: true
                                    enabled: !library.plexAuthBusy && !library.serverBusy
                                    opacity: enabled ? 1 : 0.5
                                    onClicked: library.startPlexPinLogin()
                                }
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    visible: library.plexAuthBusy
                                    label: qsTr("重新打开授权页")
                                    onClicked: library.reopenPlexAuthPage()
                                }
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    visible: library.plexAuthBusy
                                    label: qsTr("取消")
                                    onClicked: library.cancelPlexPinLogin()
                                }
                                Item { Layout.fillWidth: true }
                            }

                            Text {
                                Layout.fillWidth: true
                                visible: library.plexAuthStatus !== ""
                                text: library.plexAuthStatus
                                color: panelRoot.mutedColor
                                font.pixelSize: tokens.fontBody
                                wrapMode: Text.WordWrap
                                Layout.minimumWidth: 0
                            }

                            // 发现多台服务器时逐个列出：直连地址优先，只有远程地址的会标出 Plex Pass。
                            Repeater {
                                model: library.plexServers
                                delegate: RowLayout {
                                    required property var modelData
                                    required property int index
                                    Layout.fillWidth: true
                                    spacing: tokens.spaceM
                                    Text {
                                        Layout.fillWidth: true
                                        text: String(modelData.name)
                                              + (modelData.remoteOnly
                                                 ? qsTr("（仅远程，需 Plex Pass）") : "")
                                        color: panelRoot.textColor
                                        font.pixelSize: tokens.fontBody
                                        elide: Text.ElideRight
                                    }
                                    PillButton {
                                        height: tokens.ctrlH
                                        Layout.preferredHeight: tokens.ctrlH
                                        // 与表单底部的「保存并连接」区分：这颗只负责「用这一台发现的服务器」。
                                        label: qsTr("连接这台")
                                        highlighted: true
                                        enabled: !library.serverBusy
                                        opacity: enabled ? 1 : 0.5
                                        onClicked: library.savePlexServer(index)
                                    }
                                }
                            }

                            // 「仅远程 / 需 Plex Pass」原来只是一句括号话，没有原因也没有出路。
                            Text {
                                Layout.fillWidth: true
                                visible: {
                                    const list = library.plexServers
                                    for (let i = 0; i < list.length; ++i) {
                                        if (list[i] && list[i].remoteOnly)
                                            return true
                                    }
                                    return false
                                }
                                text: qsTr("「仅远程」表示这台服务器只能用 Plex 中继访问，需要 Plex Pass；在 Plex 服务端打开「远程访问」后可直接连接，不再需要中继。")
                                color: panelRoot.mutedColor
                                font.pixelSize: tokens.fontSmall
                                wrapMode: Text.WordWrap
                                Layout.minimumWidth: 0
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceM
                            Item { Layout.fillWidth: true }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("测试连接")
                                enabled: !library.serverBusy
                                opacity: enabled ? 1 : 0.5
                                onClicked: {
                                    serverForm.serverBusyText = qsTr("正在测试连接…")
                                    library.testServerConnectionAsync(serverForm.serverKindValue,
                                                                      serverUrlField.text,
                                                                      serverUserField.text,
                                                                      serverSecretField.text,
                                                                      serverForm.serverAuthValue)
                                }
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("保存并连接")
                                enabled: !library.serverBusy
                                opacity: enabled ? 1 : 0.5
                                onClicked: {
                                    serverForm.serverBusyText = qsTr("正在保存并拉取媒体库…")
                                    library.saveServerConnectionAsync(serverForm.serverKindValue,
                                                                      serverUrlField.text,
                                                                      serverUserField.text,
                                                                      serverSecretField.text,
                                                                      serverForm.serverAuthValue)
                                }
                            }
                            // 破坏性动作放最右并单独上色：三个同形按钮里点错一个就删了配置与凭据。
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("删除连接")
                                danger: true
                                enabled: !library.serverBusy
                                opacity: enabled ? 1 : 0.5
                                onClicked: serverForm.confirmRemove = true
                            }
                        }

                        // 删除会连同系统凭据一起清掉，必须二次确认。
                        RowLayout {
                            Layout.fillWidth: true
                            visible: serverForm.confirmRemove
                            spacing: tokens.spaceM
                            Text {
                                text: qsTr("将删除该服务器配置与已保存凭据，确认？")
                                color: tokens.dangerDim
                                font.pixelSize: tokens.fontBody
                                wrapMode: Text.WordWrap
                                Layout.minimumWidth: 0
                                Layout.fillWidth: true
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("取消")
                                onClicked: serverForm.confirmRemove = false
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("删除")
                                highlighted: true
                                onClicked: {
                                    serverForm.confirmRemove = false
                                    serverForm.serverBusyText = ""
                                    library.removeServerConnection()
                                    serverSecretField.text = ""
                                    serverUserField.text = ""
                                }
                            }
                        }

                        Connections {
                            target: library
                            function onServerBusyChanged() {
                                if (!library.serverBusy)
                                    serverForm.serverBusyText = ""
                            }
                            function onServerStatusChanged() {
                                if (library.serverConnected && !library.serverFailed
                                        && !library.serverBusy) {
                                    serverSecretField.text = ""
                                    serverUserField.text = library.serverAccount
                                }
                            }
                        }

                        // 服务器库选择：连接成功后由 /Views 返回；空值代表全部库。
                        RowLayout {
                            Layout.fillWidth: true
                            visible: library.serverLibraries.length > 0
                            spacing: tokens.spaceM
                            Text {
                                text: qsTr("媒体库")
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontM
                                Layout.preferredWidth: 64
                            }
                            SettingSelect {
                                current: library.serverLibraryId
                                options: {
                                    let out = [{ label: qsTr("全部库"), value: "" }]
                                    for (let i = 0; i < library.serverLibraries.length; ++i) {
                                        const lib = library.serverLibraries[i]
                                        out.push({ label: lib.name, value: lib.id })
                                    }
                                    return out
                                }
                                onPicked: function (value) { library.selectServerLibrary(value) }
                            }
                            Item { Layout.fillWidth: true }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceM
                            Text {
                                text: qsTr("播放方式")
                                color: panelRoot.plexPrimary ? tokens.textFaint : panelRoot.textColor
                                font.pixelSize: tokens.fontM
                                Layout.preferredWidth: 64
                            }
                            SettingSegments {
                                current: library.serverPlaybackMode
                                // Plex 只走直连 Play：置灰并禁用点击，避免用户以为能转码。
                                enabled: !panelRoot.plexPrimary
                                opacity: enabled ? 1 : 0.5
                                options: [
                                    { label: qsTr("自动（优先直连）"), value: "auto" },
                                    { label: qsTr("强制直连"), value: "direct" },
                                    { label: qsTr("强制转码（HLS）"), value: "transcode" }
                                ]
                                onPicked: function (value) { library.setServerPlaybackMode(value) }
                            }
                            Item { Layout.fillWidth: true }
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: panelRoot.plexPrimary
                            text: qsTr("Plex 仅支持直连播放（Direct Play），不会转码；播放方式对 Plex 无效。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                        }

                        // 状态单独占一行：与按钮同排时会被 RowLayout 压成 0 宽而不显示。
                        Text {
                            id: serverStatusText
                            Layout.fillWidth: true
                            text: qsTr("状态：") + (library.serverBusy
                                          ? (serverForm.serverBusyText !== "" ? serverForm.serverBusyText
                                                                              : qsTr("正在连接…"))
                                          : (library.serverStatus === "" ? qsTr("未连接") : library.serverStatus))
                            color: library.serverFailed && !library.serverBusy ? tokens.dangerDim : panelRoot.mutedColor
                            font.pixelSize: tokens.fontBody
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text { text: qsTr("媒体库"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        Text {
                            text: qsTr("条目 %1 · 根目录 %2 · 状态：%3")
                                  .arg(library.itemCount).arg(library.roots.length)
                                  .arg(library.scanStatus === "" ? qsTr("就绪") : library.scanStatus)
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontBody
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        // 扫描进度：遍历阶段总量未知（走不确定态），缩略图阶段总量已知（走百分比）。
                        // 两种态都可能要等上几十秒，所以必须给「取消」——否则用户只能等它跑完。
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceXS
                            visible: library.scanning

                            Rectangle {
                                id: scanTrack
                                Layout.fillWidth: true
                                Layout.preferredHeight: tokens.spaceHair * 2
                                radius: height / 2
                                color: tokens.stateRest
                                clip: true
                                readonly property bool determinate: library.scanTotal > 0

                                // 已知总量：按比例填充。
                                Rectangle {
                                    visible: scanTrack.determinate
                                    height: parent.height
                                    radius: height / 2
                                    color: tokens.accent
                                    width: scanTrack.determinate
                                           ? Math.max(scanTrack.radius * 2,
                                                      scanTrack.width * Math.min(1, library.scanDone
                                                                                  / Math.max(1, library.scanTotal)))
                                           : 0
                                    Behavior on width {
                                        NumberAnimation {
                                            duration: tokens.motionDur4
                                            easing.type: tokens.easingStandard
                                            easing.bezierCurve: tokens.easingStandardCurve
                                        }
                                    }
                                }

                                // 未知总量：一段来回走的光条，表明「在动，但说不准还剩多少」。
                                Rectangle {
                                    id: scanPulse
                                    visible: !scanTrack.determinate
                                    height: parent.height
                                    width: Math.max(48, scanTrack.width * 0.3)
                                    radius: height / 2
                                    color: tokens.accent
                                    SequentialAnimation on x {
                                        running: scanPulse.visible
                                        loops: Animation.Infinite
                                        NumberAnimation {
                                            from: 0
                                            to: Math.max(0, scanTrack.width - scanPulse.width)
                                            duration: tokens.durationPulse
                                            easing.type: tokens.easingPulse
                                        }
                                        NumberAnimation {
                                            from: Math.max(0, scanTrack.width - scanPulse.width)
                                            to: 0
                                            duration: tokens.durationPulse
                                            easing.type: tokens.easingPulse
                                        }
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: tokens.spaceM
                                Text {
                                    Layout.fillWidth: true
                                    text: library.scanTotal > 0
                                          ? qsTr("缩略图 %1 / %2").arg(library.scanDone).arg(library.scanTotal)
                                          : qsTr("已发现 %1 项，正在整理…").arg(library.scanFound)
                                    color: panelRoot.mutedColor
                                    font.pixelSize: tokens.fontSmall
                                    elide: Text.ElideRight
                                }
                                PillButton {
                                    height: tokens.ctrlH
                                    Layout.preferredHeight: tokens.ctrlH
                                    label: qsTr("取消扫描")
                                    onClicked: library.cancelScan()
                                }
                            }
                        }

                        Text {
                            // 索引文件是生成物：没生成就不占位，生成后才有「它在哪」这个信息。
                            visible: library.available
                            text: qsTr("索引文件：") + library.indexFile
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }
                        RowLayout {
                            // 本页其余动作组（存储 / 关于）都贴右缘：一组工具栏留在左边，
                            // 同一页就出现两条动作列，眼睛要来回找。
                            Layout.fillWidth: true
                            spacing: tokens.spaceM
                            Item { Layout.fillWidth: true }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("添加目录…")
                                onClicked: library.addRoot()
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("重新扫描")
                                onClicked: library.rescan()
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("打开媒体库")
                                onClicked: { if (panelRoot.hasWindow) win.action("openLibrary") }
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("打开索引目录")
                                onClicked: library.openLibraryDir()
                            }
                        }
                        SettingRow {
                            label: qsTr("默认视图")
                            hint: qsTr("可选 poster / list，即时生效，重启后保持")
                            tech: "[library] viewMode"
                            SettingSegments {
                                current: library.viewMode
                                options: [
                                    { label: qsTr("海报墙"), value: "poster" },
                                    { label: qsTr("列表"), value: "list" }
                                ]
                                onPicked: function (v) { library.setViewMode(v) }
                            }
                        }

                        SettingRow {
                            label: qsTr("播放队列形态")
                            hint: qsTr("只作用于播放队列，且两档都会给队列让出右侧列（顶栏与控制条收窄）。跟随皮肤＝经典用卡片、工作台与沉浸用通高列；卡片＝浮起带圆角与描边；通高列＝贴死窗口右缘。媒体库不受这一项影响——它是覆盖式大面板。")
                            tech: "[ui] panelDock"
                            SettingSegments {
                                current: prefs.panelDock
                                options: [
                                    { label: qsTr("跟随皮肤"), value: "auto" },
                                    { label: qsTr("卡片"), value: "float" },
                                    { label: qsTr("通高列"), value: "squeeze" }
                                ]
                                onPicked: function (v) { prefs.panelDock = v }
                            }
                        }

                        Text {
                            visible: library.roots.length === 0
                            text: qsTr("还没有添加视频目录。点击「添加目录…」后会扫描并生成缩略图。")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceS
                            Repeater {
                                model: library.roots
                                delegate: RowLayout {
                                    required property string modelData
                                    Layout.fillWidth: true
                                    spacing: tokens.spaceM
                                    Text {
                                        Layout.fillWidth: true
                                        text: modelData
                                        color: panelRoot.textColor
                                        font.pixelSize: tokens.fontSmall
                                        elide: Text.ElideMiddle
                                    }
                                    PillButton {
                                        height: tokens.ctrlH
                                        Layout.preferredHeight: tokens.ctrlH
                                        label: qsTr("移除")
                                        onClicked: library.removeRoot(modelData)
                                    }
                                }
                            }
                        }
                        Item { Layout.fillHeight: true }
                    }

                    // 8 存储（整组：占用展示、可重建缓存清理、索引重建、配置导出/迁移）
                    ColumnLayout {
                        id: storagePage
                        Layout.fillWidth: true
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        visible: panelRoot.page === panelRoot.pageIndex("storage")
                        spacing: tokens.spaceM

                        property var usage: ({})
                        property string historyNotice: ""
                        // 封面清理的回执贴在它自己那一行下面：写到 historyNotice 会显示在
                        // 「清除播放历史」下面，读起来像清了历史。
                        property string coverNotice: ""
                        // 3.10.0 堆叠条的三份派生数据，全部由 usage 算出来。
                        // 段色跟着「占用项」固定（缩略图永远是琥珀），不跟着大小走——
                        // 否则两次刷新之间同一项会换颜色，用户刚记住的对应关系就失效。
                        property var usageSegs: []
                        property var usageLegend: []
                        property real usageBudget: 0
                        property string budgetText: ""
                        function refreshUsage() {
                            const u = prefs.storageUsage()
                            storagePage.usage = u
                            storagePage.buildUsageGraph(u)
                        }
                        // 段序 = 图例序 = 「实占各项按大小降序，上限余量固定殿后」。
                        // 余量必须单独成段且排在最后：它通常比任何一项都大，混在中间会让
                        // 「谁在吃盘」这件事重新变模糊。
                        function buildUsageGraph(u) {
                            const items = [
                                { label: qsTr("缩略图"), bytes: Number(u.thumbsBytes) || 0,
                                  text: u.thumbsText || "-", color: tokens.storageSeg1 },
                                { label: qsTr("播放封面"), bytes: Number(u.coversBytes) || 0,
                                  text: u.coversText || "-", color: tokens.storageSeg2 },
                                { label: qsTr("索引"), bytes: Number(u.indexBytes) || 0,
                                  text: u.indexText || "-", color: tokens.storageSeg3 },
                                { label: qsTr("日志"), bytes: Number(u.logsBytes) || 0,
                                  text: u.logsText || "-", color: tokens.storageSeg4 },
                                { label: qsTr("配置"), bytes: Number(u.configBytes) || 0,
                                  text: u.configText || "-", color: tokens.storageSeg5 }
                            ]
                            items.sort(function (a, b) { return b.bytes - a.bytes })
                            const budget = Number(u.budgetBytes) || 0
                            const spare = Number(u.spareBytes) || 0
                            const segs = []
                            const legend = []
                            const pct = function (bytes) {
                                if (budget <= 0)
                                    return "-"
                                return (Math.round(bytes * 1000 / budget) / 10).toFixed(1) + "%"
                            }
                            for (var i = 0; i < items.length; ++i) {
                                // 条上只画「真的占了」的项：0 B 也画一个 2px 色块，等于在条上
                                // 宣称它占了位置。图例仍然六项全列，读数为 0 的照常显示 0 B。
                                if (items[i].bytes > 0)
                                    segs.push({ value: items[i].bytes, color: items[i].color })
                                legend.push({ label: items[i].label, color: items[i].color,
                                              text: items[i].text, pctText: pct(items[i].bytes) })
                            }
                            // 只有存在上限项时才有余量格：全部超限时不画 0 宽的空段。
                            // 余量只进图例、不进条：条上的「剩余空间」由底槽露出表达，
                            // 再叠一段灰条会把底槽整条盖住，等于又回到「永远满槽」。
                            // 色点画成空心圈：它对应的不是条上的某一段，而是整条底槽。
                            if (spare > 0) {
                                legend.push({ label: qsTr("上限余量"), color: tokens.segTrack,
                                              hollow: true,
                                              text: u.spareText || "-", pctText: pct(spare) })
                            }
                            storagePage.usageSegs = segs
                            storagePage.usageLegend = legend
                            storagePage.budgetText = u.budgetText || "-"
                            storagePage.usageBudget = budget
                        }
                        Component.onCompleted: refreshUsage()
                        onVisibleChanged: if (visible) refreshUsage()

                        Timer {
                            interval: 2500
                            repeat: true
                            running: storagePage.visible
                            onTriggered: storagePage.refreshUsage()
                        }

                        Text { text: qsTr("缓存与索引占用"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        // 3.10.0：一行「缩略图 X · 封面 Y · 索引 Z · 日志 W · 配置 V · 合计 U」换成
                        // 堆叠条 + 两列图例。原来六项里缩略图占 98.8%，却和 624 B 的配置占一样的篇幅，
                        // 用户扫完这一行得不到任何「谁在吃盘」的判断（2026-12-25 用户口径：
                        // 整个界面几乎全是文字，可视化内容太少）。
                        StackBar {
                            id: usageBar
                            Layout.fillWidth: true
                            Layout.topMargin: -tokens.spaceXS
                            segments: storagePage.usageSegs
                            budget: storagePage.usageBudget
                        }
                        Text {
                            text: qsTr("合计 %1 · 上限合计 %2")
                                  .arg(storagePage.usage.totalText || "-")
                                  .arg(storagePage.budgetText || "-")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            Layout.fillWidth: true
                        }
                        // 图例与条同序：条上从左到右 = 图例从上到下。色点＋名字＋数值＋占比，
                        // 四列都固定位置，六项扫下来右边缘是一条竖线。
                        GridLayout {
                            id: legendGrid
                            Layout.fillWidth: true
                            Layout.topMargin: -tokens.spaceXS
                            // 内容列窄到放不下「名字 + 数值 + 占比」两列时降单列：
                            // 两列在 560 内容宽下每列只剩 265，名字会被 elide 成三个字，
                            // 读数还都在，名字却认不出来（2026-12-25 设计稿约束）。
                            // 先竖着填满一列再填下一列：左列永远是最大的那几项，
                            // 「先读最大的」不用按 Z 字跳着读。
                            flow: GridLayout.TopToBottom
                            rows: twoCol
                                  ? Math.max(1, Math.ceil(storagePage.usageLegend.length / 2))
                                  : Math.max(1, storagePage.usageLegend.length)
                            columnSpacing: tokens.spaceXL
                            rowSpacing: tokens.spaceXS

                            // 格子宽度自己算：fillWidth 在 TopToBottom 下不会把两列等分，
                            // 右列会停在内容列一半偏左，图例右侧就成了一条参差的边。
                            readonly property bool twoCol: width >= tokens.bpLegendTwoCol
                            readonly property int cellW: twoCol
                                ? Math.max(0, (width - columnSpacing) / 2)
                                : width

                            Repeater {
                                model: storagePage.usageLegend
                                delegate: RowLayout {
                                    required property var modelData
                                    Layout.preferredWidth: legendGrid.cellW
                                    spacing: tokens.spaceS

                                    Rectangle {
                                        Layout.preferredWidth: 8
                                        Layout.preferredHeight: 8
                                        radius: width / 2
                                        // 空心圈＝「这条不是某个段，是整条底槽的余量」。
                                        color: modelData.hollow ? "transparent" : modelData.color
                                        border.width: modelData.hollow ? tokens.stroke : 0
                                        border.color: tokens.borderStrong
                                    }
                                    Text {
                                        text: modelData.label
                                        color: panelRoot.mutedColor
                                        font.pixelSize: tokens.fontSmall
                                    }
                                    Item { Layout.fillWidth: true }
                                    Text {
                                        text: modelData.text
                                        color: panelRoot.textColor
                                        font.pixelSize: tokens.fontSmall
                                    }
                                    Text {
                                        text: modelData.pctText
                                        color: tokens.textFaint
                                        font.pixelSize: tokens.fontSmall
                                        horizontalAlignment: Text.AlignRight
                                        Layout.preferredWidth: 44
                                    }
                                }
                            }
                        }
                        Text {
                            text: qsTr("配置目录：") + (storagePage.usage.configDir || "")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            elide: Text.ElideMiddle
                            Layout.fillWidth: true
                        }

                        SettingRow {
                            label: qsTr("缩略图缓存上限")
                            hint: qsTr("默认 2000 MB；下次扫描结束时按最旧优先淘汰")
                            tech: "[storage] thumbCacheLimitMb"
                            // 3.10.0：区间 100–20000、步长 100，光看数字判断不出「现在偏哪头」，
                            // 也看不出离默认 2000 多远。轨只读，操作仍只有 ±（防误拖改掉落盘参数）。
                            RangeRail {
                                value: prefs.thumbCacheLimitMb
                                minimum: 100
                                maximum: 20000
                                defaultValue: 2000
                            }
                            SettingStepper {
                                value: prefs.thumbCacheLimitMb
                                minimum: 100
                                maximum: 20000
                                step: 100
                                suffix: "MB"
                                onChanged: function (v) { prefs.thumbCacheLimitMb = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("播放封面缓存")
                            hint: qsTr("上限 200 MB；超出按最旧优先淘汰，清掉后条目回落类型图标")
                            tech: "thumbs/*.jpg"
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("清理")
                                danger: true
                                enabled: (storagePage.usage.coversBytes || 0) > 0
                                onClicked: {
                                    const removed = win.clearCoverCache()
                                    storagePage.refreshUsage()
                                    storagePage.coverNotice = removed > 0
                                            ? qsTr("已清理 %1 张封面").arg(removed)
                                            : qsTr("没有可清理的封面")
                                }
                            }
                        }
                        Text {
                            visible: storagePage.coverNotice !== ""
                            text: storagePage.coverNotice
                            color: panelRoot.accent
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        SettingRow {
                            label: qsTr("日志保留天数")
                            hint: qsTr("默认 14 天；修改后立即清理一次，启动时再清理")
                            tech: "[storage] logRetentionDays"
                            RangeRail {
                                value: prefs.logRetentionDays
                                minimum: 1
                                maximum: 365
                                defaultValue: 14
                            }
                            SettingStepper {
                                value: prefs.logRetentionDays
                                minimum: 1
                                maximum: 365
                                step: 1
                                suffix: qsTr("天")
                                onChanged: function (v) { prefs.logRetentionDays = v }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceM
                            Item { Layout.fillWidth: true }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("清理缩略图缓存")
                                onClicked: { library.clearThumbCache(); storagePage.refreshUsage() }
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("按上限立即清理")
                                onClicked: { library.trimThumbCache(); storagePage.refreshUsage() }
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                // 索引是媒体库的东西：库关着时这个按钮点了只会重建一份用不到的索引。
                                visible: panelRoot.libraryEnabled
                                label: qsTr("重建媒体库索引")
                                onClicked: { library.rebuildLibraryIndex(); storagePage.refreshUsage() }
                            }
                        }

                        // 3.7 播放历史：一个开关 + 一组排除目录 + 一个清除。
                        // 三样放在一起，因为它们回答同一个问题「哪些片子该被记住」。
                        // 以前这里只有「清除」，没有开关、也没有粒度——用户只能要么全记要么全清。
                        // 独立小标题：否则这三行会被读成上面「缓存与索引占用」的一部分。
                        Text { text: qsTr("播放历史"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold; Layout.topMargin: tokens.spaceL }
                        SettingRow {
                            label: qsTr("保存播放历史")
                            hint: qsTr("记下最近打开、看到哪儿、是否看完；关掉后不再新增记录，已有记录保留")
                            tech: "[history] enabled"
                            SettingSwitch {
                                checked: win.historySaving
                                onToggled: function (v) { win.historySaving = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("排除的文件夹")
                            hint: qsTr("这些文件夹（含子文件夹）里的文件即使开着保存也不记录，也不生成封面")
                            tech: "[history] excludes"
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("添加文件夹…")
                                enabled: win.historySaving
                                onClicked: win.addHistoryExclude()
                            }
                        }
                        // 排除项整行铺开：路径比标签长得多，挤在 320 的控件列里只能看到盘符。
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceXS
                            visible: win.historyExcludes.length > 0
                            Repeater {
                                model: win.historyExcludes
                                delegate: Rectangle {
                                    id: excludeRow
                                    required property string modelData
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: tokens.ctrlH
                                    radius: tokens.radiusS
                                    color: tokens.stateRest
                                    RowLayout {
                                        anchors.fill: parent
                                        anchors.leftMargin: tokens.spaceL
                                        anchors.rightMargin: tokens.spaceXS
                                        spacing: tokens.spaceS
                                        Text {
                                            Layout.fillWidth: true
                                            text: excludeRow.modelData
                                            color: tokens.textMuted
                                            font.pixelSize: tokens.fontSmall
                                            elide: Text.ElideMiddle
                                        }
                                        IconButton {
                                            label: qsTr("不再排除")
                                            icon: "qrc:/resources/icons/close.svg"
                                            buttonSize: 24
                                            iconSize: tokens.iconM
                                            onClicked: win.removeHistoryExclude(excludeRow.modelData)
                                        }
                                    }
                                }
                            }
                        }
                        // 清除是唯一跨两份数据的动作：最近文件 + 观看历史（+ 续播位置），
                        // 一次清干净。分成两个按钮就是「清了这边那边还在」的来源。
                        SettingRow {
                            label: qsTr("清除播放历史")
                            hint: qsTr("清空最近播放、观看记录与续播位置")
                            tech: "[files] recent / [history] resume"
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("清除")
                                danger: true
                                enabled: win.recentFiles.length > 0 || library.watchHistoryCount > 0
                                onClicked: {
                                    const removed = win.clearRecentFiles()
                                    storagePage.historyNotice = removed > 0
                                            ? qsTr("已清除 %1 条").arg(removed)
                                            : qsTr("没有可清除的记录")
                                }
                            }
                        }
                        Text {
                            visible: storagePage.historyNotice !== ""
                            text: storagePage.historyNotice
                            color: panelRoot.accent
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        // 独立小标题：导出/导入/打开目录是「整份配置」的动作，不该混在播放历史后面。
                        Text { text: qsTr("配置文件"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold; Layout.topMargin: tokens.spaceL }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceM
                            Item { Layout.fillWidth: true }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("导出配置…")
                                onClicked: { prefs.chooseExportConfig(); storagePage.refreshUsage() }
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("导入配置（重启生效）…")
                                onClicked: { prefs.chooseImportConfig(); storagePage.refreshUsage() }
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("打开配置目录")
                                onClicked: prefs.openStorageDir()
                            }
                        }
                        Text {
                            visible: prefs.storageNotice !== ""
                            text: prefs.storageNotice
                            color: panelRoot.accent
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        Text {
                            visible: library.scanStatus !== ""
                            text: qsTr("媒体库：") + library.scanStatus
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }
                        Item { Layout.fillHeight: true }
                    }

                    // 9 关于
                    ColumnLayout {
                        id: aboutPage
                        Layout.fillWidth: true
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        visible: panelRoot.page === panelRoot.pageIndex("about")
                        spacing: tokens.spaceL

                        // 代理表单：手动模式保存为 manual:host:port，随 preferences 立即应用。
                        property string proxyMode: "system"
                        property string proxyManual: ""
                        property bool proxyInvalid: false

                        function syncProxyForm() {
                            const value = prefs.updateProxy
                            proxyMode = value.indexOf("manual:") === 0 ? "manual"
                                      : (value === "none" ? "none" : "system")
                            if (value.indexOf("manual:") === 0)
                                proxyManual = value.substring(7)
                            proxyInvalid = false
                        }

                        function applyManualProxy() {
                            const endpoint = proxyManual.trim()
                            const parts = endpoint.split(":")
                            const port = parts.length === 2 ? Number(parts[1]) : 0
                            if (parts.length !== 2 || parts[0] === ""
                                    || !(port > 0 && port <= 65535)) {
                                proxyInvalid = true
                                return false
                            }
                            proxyInvalid = false
                            prefs.updateProxy = "manual:" + endpoint
                            return true
                        }

                        onVisibleChanged: if (visible) syncProxyForm()
                        Component.onCompleted: syncProxyForm()

                        // 品牌图标与窗口/任务栏/exe 共用同一份源（resources/brand）。
                        Image {
                            source: "qrc:/packaging/palune-256.png"
                            Layout.preferredWidth: 64
                            Layout.preferredHeight: 64
                            fillMode: Image.PreserveAspectFit
                            smooth: true
                        }
                        Text { text: "Palune " + panelRoot.appVersion; color: panelRoot.textColor; font.pixelSize: tokens.fontTitle; font.weight: Font.DemiBold }
                        Text { text: "Qt " + (typeof win !== "undefined" && win.qtVersion ? win.qtVersion : Qt.application.version)
                                     + (typeof player !== "undefined" ? " · " + player.backendVersion : "")
                                     + qsTr(" · 渲染路径：") + Qt.platform.os
                               color: panelRoot.mutedColor; font.pixelSize: tokens.fontBody
                               wrapMode: Text.WordWrap; Layout.fillWidth: true; Layout.minimumWidth: 0 }
                        Text {
                            visible: panelRoot.hasWindow
                            text: panelRoot.hasWindow
                                  ? qsTr("配置：") + win.configDir + qsTr("\n日志：") + win.logFile + qsTr("\n崩溃：") + win.crashDir
                                  : ""
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                            Layout.fillWidth: true
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text { text: qsTr("更新"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("更新通道")
                            hint: qsTr("可选 stable / beta；beta 通道需仓库先发布测试清单后才有内容")
                            tech: "[update] channel, latest-beta.json"
                            SettingSegments {
                                current: prefs.updateChannel
                                options: [
                                    { label: qsTr("正式版"), value: "stable" },
                                    { label: qsTr("测试版"), value: "beta" }
                                ]
                                onPicked: function (v) { prefs.updateChannel = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("启动时自动检查更新")
                            hint: qsTr("默认开；启动 3 秒后静默检查，只提示下载，不自动安装")
                            tech: "[update] autoCheck"
                            SettingSwitch {
                                checked: prefs.autoCheckUpdates
                                onToggled: function (v) { prefs.autoCheckUpdates = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("网络代理")
                            hint: qsTr("默认跟随系统；手动时填 host:port，仅作用于更新检查与下载")
                            tech: "[update] proxy, system / manual"
                            SettingSegments {
                                current: aboutPage.proxyMode
                                options: [
                                    { label: qsTr("跟随系统"), value: "system" },
                                    { label: qsTr("不使用代理"), value: "none" },
                                    { label: qsTr("手动"), value: "manual" }
                                ]
                                onPicked: function (v) {
                                    aboutPage.proxyMode = v
                                    if (v === "manual") {
                                        if (aboutPage.proxyManual !== "")
                                            aboutPage.applyManualProxy()
                                    } else {
                                        prefs.updateProxy = v
                                    }
                                }
                            }
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            visible: aboutPage.proxyMode === "manual"
                            spacing: tokens.spaceM
                            Text {
                                text: qsTr("代理地址")
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontM
                                Layout.preferredWidth: 64
                            }
                            TextField {
                                id: proxyManualField
                                Layout.fillWidth: true
                                Layout.preferredHeight: tokens.ctrlH
                                placeholderText: "127.0.0.1:7890"
                                placeholderTextColor: tokens.textFaint
                                color: panelRoot.textColor
                                font.pixelSize: tokens.fontBody
                                selectByMouse: true
                                leftPadding: tokens.spaceM
                                rightPadding: tokens.spaceM
                                text: aboutPage.proxyManual
                                onTextEdited: {
                                    aboutPage.proxyManual = text
                                    aboutPage.proxyInvalid = false
                                }
                                onEditingFinished: aboutPage.applyManualProxy()
                                background: Rectangle {
                                    radius: tokens.radiusS
                                    color: tokens.stateRest
                                    border.width: tokens.stroke
                                    border.color: proxyManualField.activeFocus ? panelRoot.accent
                                                                               : panelRoot.lineColor
                                }
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("应用")
                                onClicked: aboutPage.applyManualProxy()
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            visible: aboutPage.proxyMode === "manual" && aboutPage.proxyInvalid
                            text: qsTr("格式应为 host:port，端口范围 1–65535")
                            color: tokens.dangerDim
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                            Layout.minimumWidth: 0
                        }
                        SettingRow {
                            label: qsTr("下载目录")
                            hint: prefs.downloadDirEffective()
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("选择…")
                                onClicked: prefs.chooseDownloadDir()
                            }
                        }
                        SettingRow {
                            label: qsTr("截图目录")
                            hint: prefs.screenshotDirEffective()
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("选择…")
                                onClicked: prefs.chooseScreenshotDir()
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("打开")
                                actionId: "openScreenshotFolder"
                                onClicked: win.action("openScreenshotFolder")
                            }
                        }
                        UpdateSection {
                            id: updateSection
                            Layout.fillWidth: true
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: panelRoot.lineColor }

                        Text { text: qsTr("许可与诊断"); color: panelRoot.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: tokens.spaceM
                            Item { Layout.fillWidth: true }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("查看许可与开源声明")
                                onClicked: prefs.openLicense()
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("打开配置目录")
                                onClicked: prefs.openConfigDir()
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("打开崩溃目录")
                                onClicked: prefs.openCrashDir()
                            }
                        }
                        Item { Layout.fillHeight: true }
                    }
                    // 内容到底时给窗口下沿留出气口，最后一行操作不再贴着边框被裁（UI-13）。
                    Item { Layout.preferredHeight: tokens.spaceXL }
                    }   // contentColumn
                }       // contentFlick

                // B 的第三栏：字幕预览（绑定真实设置）+ BT.2390 预览降级说明
                Rectangle {
                    visible: panelRoot.previewColumn
                    Layout.preferredWidth: 1
                    Layout.fillHeight: true
                    color: panelRoot.lineColor
                }

                ColumnLayout {
                    visible: panelRoot.previewColumn
                    Layout.preferredWidth: 300
                    Layout.maximumWidth: 300
                    Layout.fillHeight: true
                    spacing: tokens.spaceM

                    Text {
                        text: qsTr("字幕预览")
                        color: panelRoot.textColor
                        font.pixelSize: tokens.fontSubtitle
                        font.weight: Font.DemiBold
                    }
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 150
                        radius: tokens.radiusM
                        // 预览必须像实机：字幕是压在画面上，不是压在设置页底色上。
                        // 跟随主题会在浅色下变成「白字压浅灰底」，既看不清也看不出描边效果。
                        color: tokens.stageVideo
                        border.width: tokens.stroke
                        border.color: panelRoot.lineColor
                        clip: true

                        OutlinedText {
                            width: parent.width - 32
                            anchors.horizontalCenter: parent.horizontalCenter
                            y: parent.height - height - Math.max(6, parent.height * (prefs.subtitlePosition / 100))
                            text: qsTr("这是一行用于校准字号与描边的字幕预览")
                            pixelSize: prefs.subtitleFontSize
                            textColor: prefs.subtitleColor
                            // 与播放器 sub-border-size 同口径（outline × 2），预览即实机。
                            outline: prefs.subtitleOutline * 2
                            horizontalAlignment: Text.AlignHCenter
                        }
                    }
                    Text {
                        text: qsTr("字号 %1 · 描边 %2px · 底部安全距 %3%")
                              .arg(prefs.subtitleFontSize)
                              // 与上面的「描边」行同数：同一页不能出现 1.0 和 2.0 两个描边值。
                              .arg(prefs.subtitleOutline.toFixed(1))
                              .arg(prefs.subtitlePosition)
                        color: panelRoot.mutedColor
                        font.pixelSize: tokens.fontSmall
                    }

                    Text {
                        text: qsTr("BT.2390 色调映射")
                        color: panelRoot.textColor
                        font.pixelSize: tokens.fontSubtitle
                        font.weight: Font.DemiBold
                        Layout.topMargin: tokens.spaceS
                    }
                    Text {
                        text: prefs.hdrPassthrough
                              ? qsTr("HDR 直通已开启：HDR 信号直出，不做映射，这条曲线不参与；显示器不支持 HDR 时仍按目标峰值 %1 nits 映射").arg(prefs.targetPeakNits)
                              : (prefs.hdrComputePeak
                                 ? qsTr("目标峰值按画面自动计算（当前 %1 nits）").arg(prefs.targetPeakNits)
                                 : qsTr("目标峰值 %1 nits，即时生效").arg(prefs.targetPeakNits))
                        color: panelRoot.textColor
                        font.pixelSize: tokens.fontBody
                        wrapMode: Text.WordWrap
                        Layout.minimumWidth: 0
                        Layout.fillWidth: true
                    }
                    // 直通开启时曲线不参与，压暗只是「本栏当前不生效」的可视提示，不额外加控件。
                    Rectangle {
                        Layout.fillWidth: true
                        Layout.preferredHeight: 96
                        opacity: prefs.hdrPassthrough ? 0.45 : 1.0
                        radius: tokens.radiusS
                        color: tokens.bg
                        border.width: tokens.stroke
                        border.color: panelRoot.lineColor
                        clip: true

                        readonly property int targetNits: prefs.targetPeakNits

                        Canvas {
                            id: curve
                            // 底部让出坐标说明行，否则曲线压到说明文字上。
                            anchors {
                                left: parent.left
                                right: parent.right
                                top: parent.top
                                bottom: curveCaption.top
                                margins: tokens.spaceM
                                bottomMargin: tokens.spaceXS
                            }
                            // 目标峰值变化即重绘。
                            property int targetNits: parent.targetNits
                            onTargetNitsChanged: requestPaint()

                            // PQ OETF：nits(0–10000) → 归一化码值 0–1
                            function pqOetf(nits) {
                                const m1 = 0.1593017578125, m2 = 78.84375
                                const c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875
                                const y = Math.max(0, Math.min(10000, nits)) / 10000
                                const p = Math.pow(y, m1)
                                return Math.pow((c1 + c2 * p) / (1 + c3 * p), m2)
                            }
                            // PQ EOTF：码值 0–1 → nits
                            function pqEotf(ep) {
                                const m1 = 0.1593017578125, m2 = 78.84375
                                const c1 = 0.8359375, c2 = 18.8515625, c3 = 18.6875
                                const p = Math.pow(Math.max(0, Math.min(1, ep)), 1 / m2)
                                const den = c2 - c3 * p
                                if (den <= 0)
                                    return 10000
                                return 10000 * Math.pow(Math.max(p - c1, 0) / den, 1 / m1)
                            }
                            // BT.2390 EETF：输入码值 E1、显示峰值码值 maxLum，返回映射后码值
                            function eetf(E1, maxLum) {
                                if (maxLum <= 1.0)
                                    return E1 * maxLum
                                const KS = 1.5 * maxLum - 0.5
                                if (E1 <= KS)
                                    return E1
                                const T = (E1 - KS) / (1 - KS)
                                const T2 = T * T, T3 = T2 * T
                                return (2 * T3 - 3 * T2 + 1) * KS
                                    + (T3 - 2 * T2 + T) * (1 - KS)
                                    + (-2 * T3 + 3 * T2) * maxLum
                            }
                            // 拐点（码值 KS 对应的输入 nits）
                            readonly property real kneeNits: {
                                const maxLum = pqOetf(targetNits)
                                return maxLum <= 1.0 ? targetNits : pqEotf(1.5 * maxLum - 0.5)
                            }

                            onPaint: {
                                const ctx = getContext("2d")
                                const w = width, h = height
                                ctx.clearRect(0, 0, w, h)
                                const target = Math.max(1, targetNits)
                                const maxLum = pqOetf(target)

                                // 参考线：不压缩时的 y=x（按目标峰值截断），虚线用手工短段绘制。
                                ctx.strokeStyle = tokens.gridLine
                                ctx.lineWidth = 1
                                for (let i = 0; i < w; i += 6) {
                                    const x0 = i / w * 10000
                                    const y0 = Math.min(x0, target) / target
                                    const x1 = Math.min(i + 3, w) / w * 10000
                                    const y1 = Math.min(x1, target) / target
                                    ctx.beginPath()
                                    ctx.moveTo(i, h - y0 * h)
                                    ctx.lineTo(Math.min(i + 3, w), h - y1 * h)
                                    ctx.stroke()
                                }

                                // 实际 EETF 曲线
                                ctx.strokeStyle = tokens.accent
                                ctx.lineWidth = 1.5
                                ctx.beginPath()
                                for (let i = 0; i <= w; i += 1) {
                                    const inn = i / w * 10000
                                    const outNits = Math.min(target, pqEotf(eetf(pqOetf(inn), maxLum)))
                                    const y = h - Math.min(1, outNits / target) * h
                                    if (i === 0)
                                        ctx.moveTo(i, y)
                                    else
                                        ctx.lineTo(i, y)
                                }
                                ctx.stroke()
                            }
                        }
                        Text {
                            id: curveCaption
                            anchors { left: parent.left; bottom: parent.bottom; margins: tokens.spaceS }
                            text: qsTr("输入 0–10000 nits（虚线=不压缩）")
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontCaption
                        }
                    }
                    Text {
                        text: qsTr("拐点 ≈ %1 nits · 10000 nits 输入映射到 %2 nits")
                              .arg(Math.round(curve.kneeNits))
                              .arg(Math.round(curve.pqEotf(
                                   curve.eetf(curve.pqOetf(10000),
                                              curve.pqOetf(prefs.targetPeakNits)))))
                        color: panelRoot.mutedColor
                        font.pixelSize: tokens.fontCaption
                        wrapMode: Text.WordWrap
                        Layout.minimumWidth: 0
                        Layout.fillWidth: true
                    }
                    Text {
                        text: qsTr("目标峰值在「播放」页修改，这里只预览曲线。")
                        color: panelRoot.mutedColor
                        font.pixelSize: tokens.fontCaption
                        wrapMode: Text.WordWrap
                        Layout.minimumWidth: 0
                        Layout.fillWidth: true
                    }
                    Item { Layout.fillHeight: true }
                }

                // ---------- 搜索结果（3.4） ----------
                // 与内容区占同一块位置：contentFlick 此时已隐藏，第三栏也随 previewColumn 收起。
                // 这里只做定位——点一行 = 切到那一页 + 滚到该行 + 标签变色，改值仍在你熟悉的那个控件上。
                Item {
                    id: searchPanel
                    visible: panelRoot.searchActive
                    Layout.fillWidth: true
                    Layout.preferredWidth: 420
                    Layout.fillHeight: true

                    readonly property var rows: panelRoot.searchMatches()

                    RowLayout {
                        id: searchHeader
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        height: 32

                        Text {
                            text: qsTr("「%1」· %2 项结果")
                                  .arg(panelRoot.searchText.trim())
                                  .arg(searchPanel.rows.length)
                            color: panelRoot.mutedColor
                            font.pixelSize: tokens.fontSmall
                        }
                        Item { Layout.fillWidth: true }
                        Rectangle {
                            // 「清除」做成小胶囊：它跟结果数在同一行、却横跨整幅宽，
                            // 裸文字飘在最右端像个游离的链接，落个底槽才归进这一行
                            // 的控件组（跟顶栏「关闭」同一套：底槽 + 圆角 + 悬停加深）。
                            implicitWidth: clearLabel.implicitWidth + tokens.spaceL * 2
                            implicitHeight: 26
                            radius: height / 2
                            color: clearHover.containsMouse ? tokens.stateHover : tokens.stateRest
                            Text {
                                id: clearLabel
                                anchors.centerIn: parent
                                text: qsTr("清除")
                                color: clearHover.containsMouse ? panelRoot.textColor : panelRoot.mutedColor
                                font.pixelSize: tokens.fontSmall
                            }
                            MouseArea {
                                id: clearHover
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: panelRoot.clearSearch()
                            }
                        }
                    }

                    Rectangle {
                        anchors.top: searchHeader.bottom
                        anchors.topMargin: tokens.spaceS
                        anchors.left: parent.left
                        anchors.right: parent.right
                        height: tokens.stroke
                        color: panelRoot.lineColor
                    }

                    Text {
                        anchors.top: searchHeader.bottom
                        anchors.topMargin: tokens.spaceXL + tokens.spaceS
                        anchors.left: parent.left
                        anchors.right: parent.right
                        visible: searchPanel.rows.length === 0
                        text: qsTr("没有匹配的设置项。清掉搜索可以看全部。")
                        color: panelRoot.mutedColor
                        font.pixelSize: tokens.fontSmall
                        wrapMode: Text.WordWrap
                    }

                    Flickable {
                        id: searchFlick
                        visible: searchPanel.rows.length > 0
                        anchors.top: searchHeader.bottom
                        anchors.topMargin: tokens.spaceS + tokens.stroke + tokens.spaceS
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        contentWidth: width
                        contentHeight: searchList.implicitHeight
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar {
                            width: 8
                            policy: searchFlick.contentHeight > searchFlick.height
                                    ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
                        }

                        Column {
                            id: searchList
                            // 右侧让出滚动条 8 + 间隙 8（同内容列口径）。
                            width: searchFlick.width - 16
                            spacing: 0

                            Repeater {
                                model: searchPanel.rows
                                delegate: Rectangle {
                                    id: resultRow
                                    required property var modelData
                                    required property int index
                                    width: searchList.width
                                    // 3.5：固定两行。行高恒定（有摘要 56、没摘要也 56），
                                    // 键盘跳行和 ensureSearchRowVisible 的定位都按这个值算。
                                    height: panelRoot.searchRowH
                                    radius: tokens.radiusXS
                                    color: panelRoot.searchSelected === index ? tokens.stateHover
                                           : (resultHover.containsMouse ? tokens.stateRow : "transparent")

                                    // 页名、标签、说明摘要收进一个垂直居中的列：
                                    // 页名与标签同一行（页名 48 宽的固定列，标签吃掉剩余），摘要缩进到标签下方。
                                    // 不用逐项写 topMargin 对齐——那样行长一变就得重算全部偏移。
                                    readonly property int pageColW: 48

                                    Column {
                                        id: resultTextBox
                                        anchors.left: parent.left
                                        anchors.leftMargin: tokens.spaceM
                                        anchors.right: resultArrow.left
                                        anchors.rightMargin: tokens.spaceM
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: tokens.spaceXS

                                        Row {
                                            id: resultLine
                                            width: parent.width
                                            spacing: tokens.spaceM

                                            Text {
                                                id: resultPage
                                                width: resultRow.pageColW
                                                text: panelRoot.pageTitleOf(modelData.pageKey)
                                                color: panelRoot.mutedColor
                                                font.pixelSize: tokens.fontCaption
                                                elide: Text.ElideRight
                                            }
                                            Text {
                                                id: resultLabel
                                                width: resultLine.width - resultPage.width - resultLine.spacing
                                                text: modelData.label
                                                color: panelRoot.textColor
                                                font.pixelSize: tokens.fontBody
                                                elide: Text.ElideRight
                                            }
                                        }

                                        // 说明摘要：同一页里「延迟 / 第二字幕延迟」这种近似标签，
                                        // 光看标签分不清差别；hint 本身已是译好的串，直接复用。
                                        Item {
                                            width: parent.width
                                            height: modelData.hint !== "" ? resultHint.implicitHeight : 0

                                            Text {
                                                id: resultHint
                                                x: resultPage.width + tokens.spaceM
                                                width: parent.width - x
                                                visible: modelData.hint !== ""
                                                text: String(modelData.hint)
                                                color: panelRoot.mutedColor
                                                font.pixelSize: tokens.fontCaption
                                                elide: Text.ElideRight
                                            }
                                        }
                                    }
                                    // 右向 chevron 自绘：两条 45° 细线，跟搜索框放大镜同一套画法，
                                    // 不走图标资源（chevron-down.svg 的描边是写死的浅色，浅色主题下看不见）。
                                    Item {
                                        id: resultArrow
                                        anchors.right: parent.right
                                        anchors.rightMargin: tokens.spaceM
                                        // 对齐标签那一行，不随第二行下沉
                                        anchors.verticalCenter: resultLabel.verticalCenter
                                        width: 6
                                        height: 10
                                        opacity: 0.55
                                        Rectangle {
                                            x: 1
                                            y: 0
                                            width: tokens.stroke
                                            height: 6
                                            color: panelRoot.mutedColor
                                            rotation: -45
                                            transformOrigin: Item.Bottom
                                        }
                                        Rectangle {
                                            x: 1
                                            y: 6
                                            width: tokens.stroke
                                            height: 6
                                            color: panelRoot.mutedColor
                                            rotation: 45
                                            transformOrigin: Item.Top
                                        }
                                    }
                                    MouseArea {
                                        id: resultHover
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: panelRoot.activateSearchResult(modelData)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
        // ---------- 滚动视口边界（4.6.1 / T-55） ----------
        // Flickable 的 clip 是一条硬边：内容滚到中间时，上一屏最后一张卡/一个标题
        // 会被沿视口上缘切成半截横条（4.5.0 取证 pal-set-7.png 里「缓存与索引占用」
        // 上方那条浅带）。收口不走描边、也不走常驻受光带——2026-12-23 那条顶部渐变
        // 在真机上被读成「窗口里脏了一块阴影」，已从设计里下线。这里让内容在视口两端
        // 各 12px 内淡进面板底色：看到的是"内容在这里结束"，不是"盖了一层东西"。
        // 两侧各自只在还有内容可滚时出现，滚到头就退场——静止的页上一条遮罩也没有。
        Item {
            id: contentEdgeMask
            // mapToItem 是函数调用，不会自己跟布局建立依赖：设置窗可以被拖大拖小，
            // 尺寸一变就得把 origin 重算一次，否则遮罩停在旧位置（比不画更难查）。
            property int viewportStamp: 0
            readonly property point viewportOrigin: {
                if (viewportStamp < 0)
                    return Qt.point(0, 0)
                return contentFlick.mapToItem(card, 0, 0)
            }
            readonly property bool scrollable: contentFlick.contentHeight > contentFlick.height + 0.5
            x: viewportOrigin.x
            y: viewportOrigin.y
            width: contentFlick.width
            height: contentFlick.height
            // 搜索态下这块位置整片让给结果列表，遮罩跟着内容区一起退场。
            // settings-nofade 只用于取证对照：同一滚动位置上关掉收边，拍出"修前"那张。
            visible: contentFlick.visible && scrollable && !panelRoot.shotFadeOff

            Connections {
                target: contentFlick
                function onWidthChanged() { contentEdgeMask.viewportStamp++ }
                function onHeightChanged() { contentEdgeMask.viewportStamp++ }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                // 让开浮在右缘的滚动条（spaceM = 8）：收边不该把滚动条的头削掉一截。
                anchors.rightMargin: tokens.spaceM
                anchors.top: parent.top
                // 16（spaceXL）而不是 12：设置行正文行高 ~16，12px 只能把半截字压到六成，
                // 仍读得出"这行还在"。取满一行行高，切到行中间时那一行已经淡到看不出来。
                height: tokens.spaceXL
                opacity: Math.min(1, Math.max(0, contentFlick.contentY) / tokens.spaceXL)
                visible: opacity > 0.01
                gradient: Gradient {
                    // 前 40% 全遮、后 60% 淡出：纯线性淡出时贴边那一行仍有约六成可见，
                    // 看着还是"半截卡"。先把贴边 6–7px 压到底色，再让它浮出来，
                    // 眼睛读到的是"内容从这里开始"，不是"这里有个切面"。
                    GradientStop { position: 0.0; color: panelRoot.viewportBase }
                    GradientStop { position: 0.4; color: panelRoot.viewportBase }
                    GradientStop {
                        position: 1.0
                        color: Qt.rgba(panelRoot.viewportBase.r, panelRoot.viewportBase.g,
                                       panelRoot.viewportBase.b, 0)
                    }
                }
            }

            Rectangle {
                anchors.left: parent.left
                anchors.right: parent.right
                // 与上缘收边同一口径：让开右缘滚动条（spaceM = 8）。
                anchors.rightMargin: tokens.spaceM
                anchors.bottom: parent.bottom
                height: tokens.spaceXL
                opacity: Math.min(1, Math.max(0, contentFlick.contentHeight
                                                 - contentFlick.height
                                                 - contentFlick.contentY) / tokens.spaceXL)
                visible: opacity > 0.01
                gradient: Gradient {
                    GradientStop {
                        position: 0.0
                        color: Qt.rgba(panelRoot.viewportBase.r, panelRoot.viewportBase.g,
                                       panelRoot.viewportBase.b, 0)
                    }
                    GradientStop { position: 0.6; color: panelRoot.viewportBase }
                    GradientStop { position: 1.0; color: panelRoot.viewportBase }
                }
            }
        }
    }
}


