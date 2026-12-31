import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "components"
import "components/Dock.js" as Dock
import "tokens"
import "settings"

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

    readonly property Tokens tokens: Tokens

    readonly property color accent: tokens.accent
    readonly property color textColor: tokens.text
    readonly property color mutedColor: tokens.textMuted
    readonly property color lineColor: tokens.border
    // 内容视口背后那一层（滚动收边用的就是它）：独立窗口是 panelElevated，
    // 浮层态是卡片的 layerCard。渐变两端必须是「视口真正压住的那个底色」，
    // 换成别的色阶会在上下缘留下一条比卡片更亮/更暗的带。
    readonly property color viewportBase: panelRoot.windowMode ? tokens.panelElevated : tokens.layerCard

    // 换页即回顶：各页共用同一个 Flickable，contentY 不复位就会把新页首标题裁在视口外。
    // 换页也会卸载上一页（T-122 懒加载），旧页的行对象随即销毁，高亮引用必须先撤掉。
    onPageChanged: {
        contentScrollY = 0
        if (highlightedRow !== null) {
            highlightedRow = null
            highlightTimer.stop()
        }
    }

    // 快捷键页筛选框的键盘入口（设置窗 Keys.onPressed 调这两个）：
    // Ctrl+F 落到筛选框并全选，Esc 先清筛选、再按一次才关窗——长表里翻的时候不该把窗关掉。
    // T-122：快捷键页按页懒加载，筛选词与焦点请求改由面板根转发，不直接摸页内 id。
    property string shortcutFilter: ""
    property int shortcutClearTick: 0
    property bool shortcutFocusPending: false
    // 关于页懒加载：请求打开下载通道下拉时先记一票，页加载完成后消费。
    property bool updateChannelsPending: false
    readonly property bool keyFilterHasText: panelRoot.shortcutFilter !== ""
    function focusKeyFilter() {
        if (page !== pageIndex("shortcuts") || captureActionId !== "")
            return false
        panelRoot.shortcutFocusPending = true
        return true
    }
    function clearKeyFilter() {
        if (!keyFilterHasText)
            return false
        panelRoot.shortcutClearTick++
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
    property string pendingScrollKey: ""
    property int scrollLocateRetries: 0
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
    // T-122：设置页按页懒加载，行对象不再全部常驻，搜索索引改由构建期从
    // SettingsPanel.qml 的 SettingRow 生成（settingsWindow.settingsSearchIndex()），
    // 这里只做本地化与页面映射。索引行不带 obj；定位时再落到目标页找当前行对象。
    function buildSearchIndex() {
        const raw = (typeof settingsWindow !== "undefined" && settingsWindow !== null)
                    ? settingsWindow.settingsSearchIndex() : []
        const out = []
        for (let i = 0; i < raw.length; ++i) {
            const r = raw[i]
            out.push({
                "pageKey": String(r.pageKey),
                "label": qsTr(String(r.label)),
                "tech": String(r.tech),
                "hint": String(r.hint) === "" ? "" : qsTr(String(r.hint))
            })
        }
        panelRoot.searchIndex = out
    }
    function loaderForPage(pageKey) {
        switch (pageKey) {
        case "general": return generalLoader
        case "associations": return associationsLoader
        case "playback": return playbackLoader
        case "mouse": return mouseLoader
        case "subtitle": return subtitleLoader
        case "audio": return audioLoader
        case "shortcuts": return shortcutsLoader
        case "library": return libraryLoader
        case "storage": return storageLoader
        case "about": return aboutLoader
        }
        return null
    }
    function locateSettingRow(key) {
        const cut = key.indexOf("|")
        if (cut <= 0)
            return null
        const pageKey = key.substring(0, cut)
        const label = key.substring(cut + 1)
        const loader = panelRoot.loaderForPage(pageKey)
        if (loader === null || loader.item === null)
            return null
        const rows = []
        panelRoot.collectSettingRows(loader.item, pageKey, rows)
        for (let i = 0; i < rows.length; ++i) {
            if (rows[i].label === label)
                return rows[i].obj
        }
        return null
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
        highlightTimer.stop()
        panelRoot.highlightedRow = null
        panelRoot.pendingScrollRow = null
        panelRoot.pendingScrollKey = item.pageKey + "|" + item.label
        panelRoot.scrollLocateRetries = 0
        panelRoot.page = panelRoot.pageIndex(item.pageKey)
        // 页切换会把 contentY 复位到 0；新页由 Loader 建立、布局算完后再找行并滚动，
        // 走一次短延时；若该页尚未就绪则有限重试。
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
            let row = panelRoot.pendingScrollRow
            if (row === null && panelRoot.pendingScrollKey !== "")
                row = panelRoot.locateSettingRow(panelRoot.pendingScrollKey)
            if (row === null && panelRoot.pendingScrollKey !== ""
                    && panelRoot.scrollLocateRetries < 8) {
                panelRoot.scrollLocateRetries++
                scrollToRowTimer.restart()
                return
            }
            if (row !== null) {
                panelRoot.scrollToRow(row)
                panelRoot.highlightRow(row)
            }
            panelRoot.pendingScrollRow = null
            panelRoot.pendingScrollKey = ""
            panelRoot.scrollLocateRetries = 0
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
    // 设置形态跟随布局（设计稿 §1.3）：A 居中 1020×660 三栏、
    // C 右下 560×452 弹出卡（两栏：导航 + 表单）。
    // 4.9.0-beta21（T-110）：B 主题移除，原先的「B 居中 1080×660」分支一并删掉。
    readonly property string layoutMode: typeof themeRegistry !== "undefined"
                                         ? themeRegistry.currentTheme : "A"
    // 设置形态按尺寸判定，不按皮肤名（T-120）：三皮肤共用同一个 1020×660 独立设置窗，
    // C 不再固定走右下角 560×452 弹出卡（会缩成半张窗、右侧控件被裁）。
    // 只有「在主窗内弹层且窗体本身很小」时才用小卡片形态；独立窗口一律大窗形态，
    // 小窗口由 narrow 维度接管。
    readonly property bool capsulePopup: !panelRoot.windowMode
                                         && panelRoot.width <= tokens.settingsCardCW
                                         && panelRoot.height <= tokens.settingsCardCH
    // 设计稿 a-settings 为「导航 + 表单 + 字幕预览」三栏；宽窗三栏，窄窗收成两栏。
    readonly property bool threeColumn: panelRoot.width >= tokens.settingsCardW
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
                                        : Math.min(tokens.settingsCardW,
                                                   parent.width - (panelRoot.narrow ? tokens.spaceXL
                                                                                    : tokens.settingsGutter)))
    // 浮层形态下，标题栏是压在面板上面的一层（它不是面板的一部分）。
    // 窗口一矮，卡片几乎填满高度、y 就被居中到很小，面板自己的「设置 / 关闭」整行钻到
    // 标题栏底下（660×500 实测：标题被 PALU 标题条裁掉一半，「关闭」和窗口按钮叠在一起）。
    // 所以浮层要先让出标题栏高度，再在剩下的区域里居中。
    readonly property int overlayTop: panelRoot.windowMode || panelRoot.capsulePopup
                                      ? 0
                                      : tokens.topBarHeight
    // 底部同理：控制条也是压在浮层上面的常驻 chrome，卡片伸进去就会被它盖掉最后一屏内容
    // （660×500 实测：新加的「观看历史」说明与「导出配置…」整行都落在控制条底下）。
    readonly property int overlayBottom: panelRoot.windowMode || panelRoot.capsulePopup
                                         ? 0
                                         : tokens.transportHeight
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
    readonly property bool narrow: panelRoot.width < tokens.bpCompact
                                   || panelRoot.height < tokens.bpShort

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
    // T-122：关于页按页懒加载，交给页内消费 pending，避免页还没建就摸 updateSection。
    function openUpdateChannels() {
        panelRoot.page = panelRoot.pageIndex("about")
        panelRoot.updateChannelsPending = true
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
                    Loader {
                        id: generalLoader
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        Layout.preferredHeight: item ? (item as Item).implicitHeight : 0
                        active: panelRoot.page === panelRoot.pageIndex("general")
                        visible: active
                        sourceComponent: generalComponent
                    }
                    Component {
                        id: generalComponent
                        SettingsPageGeneral {
                            hostPanel: panelRoot
                            hostWidth: generalLoader.width
                        }
                    }

                    // 1 文件关联（从「通用 → 系统集成」拆出：格式清单是一次性设定，
                    // 不该和每次启动都要看的开关挤在同一页）
                    Loader {
                        id: associationsLoader
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        Layout.preferredHeight: item ? (item as Item).implicitHeight : 0
                        active: panelRoot.page === panelRoot.pageIndex("associations")
                        visible: active
                        sourceComponent: associationsComponent
                    }
                    Component {
                        id: associationsComponent
                        SettingsPageAssociations {
                            hostPanel: panelRoot
                            hostWidth: associationsLoader.width
                        }
                    }

                    // 2 播放
                    Loader {
                        id: playbackLoader
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        Layout.preferredHeight: item ? (item as Item).implicitHeight : 0
                        active: panelRoot.page === panelRoot.pageIndex("playback")
                        visible: active
                        sourceComponent: playbackComponent
                    }
                    Component {
                        id: playbackComponent
                        SettingsPagePlayback {
                            hostPanel: panelRoot
                            hostWidth: playbackLoader.width
                        }
                    }

                    // 3 鼠标
                    Loader {
                        id: mouseLoader
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        Layout.preferredHeight: item ? (item as Item).implicitHeight : 0
                        active: panelRoot.page === panelRoot.pageIndex("mouse")
                        visible: active
                        sourceComponent: mouseComponent
                    }
                    Component {
                        id: mouseComponent
                        SettingsPageMouse {
                            hostPanel: panelRoot
                            hostWidth: mouseLoader.width
                        }
                    }

                    // 4 字幕
                    Loader {
                        id: subtitleLoader
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        Layout.preferredHeight: item ? (item as Item).implicitHeight : 0
                        active: panelRoot.page === panelRoot.pageIndex("subtitle")
                        visible: active
                        sourceComponent: subtitleComponent
                    }
                    Component {
                        id: subtitleComponent
                        SettingsPageSubtitle {
                            hostPanel: panelRoot
                            hostWidth: subtitleLoader.width
                        }
                    }

                    // 5 音频
                    Loader {
                        id: audioLoader
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        Layout.preferredHeight: item ? (item as Item).implicitHeight : 0
                        active: panelRoot.page === panelRoot.pageIndex("audio")
                        visible: active
                        sourceComponent: audioComponent
                    }
                    Component {
                        id: audioComponent
                        SettingsPageAudio {
                            hostPanel: panelRoot
                            hostWidth: audioLoader.width
                        }
                    }

                    // 6 快捷键
                    Loader {
                        id: shortcutsLoader
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        Layout.preferredHeight: item ? (item as Item).implicitHeight : 0
                        active: panelRoot.page === panelRoot.pageIndex("shortcuts")
                        visible: active
                        sourceComponent: shortcutsComponent
                    }
                    Component {
                        id: shortcutsComponent
                        SettingsPageShortcuts {
                            hostPanel: panelRoot
                            hostWidth: shortcutsLoader.width
                        }
                    }

                    // 7 媒体库（账户状态 + 根目录管理；P0 补齐设置页入口）
                    Loader {
                        id: libraryLoader
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        Layout.preferredHeight: item ? (item as Item).implicitHeight : 0
                        active: panelRoot.page === panelRoot.pageIndex("library")
                        visible: active
                        sourceComponent: libraryComponent
                    }
                    Component {
                        id: libraryComponent
                        SettingsPageLibrary {
                            hostPanel: panelRoot
                            hostWidth: libraryLoader.width
                        }
                    }

                    // 8 存储（整组：占用展示、可重建缓存清理、索引重建、配置导出/迁移）
                    Loader {
                        id: storageLoader
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        Layout.preferredHeight: item ? (item as Item).implicitHeight : 0
                        active: panelRoot.page === panelRoot.pageIndex("storage")
                        visible: active
                        sourceComponent: storageComponent
                    }
                    Component {
                        id: storageComponent
                        SettingsPageStorage {
                            hostPanel: panelRoot
                            hostWidth: storageLoader.width
                        }
                    }

                    // 9 关于
                    Loader {
                        id: aboutLoader
                        Layout.fillWidth: true
                        Layout.minimumWidth: 0
                        Layout.maximumWidth: contentColumn.width
                        Layout.preferredHeight: item ? (item as Item).implicitHeight : 0
                        active: panelRoot.page === panelRoot.pageIndex("about")
                        visible: active
                        sourceComponent: aboutComponent
                    }
                    Component {
                        id: aboutComponent
                        SettingsPageAbout {
                            hostPanel: panelRoot
                            hostWidth: aboutLoader.width
                        }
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


