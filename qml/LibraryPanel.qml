import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "tokens"
import "components"
import "library"
import "components/Dock.js" as Dock
import "components/WheelAction.js" as WheelAction
import "components/ListColumns.js" as ListColumns
import "components/PosterGrid.js" as PosterGrid
import "components/TimeText.js" as TimeText

// 媒体库覆盖层（shell 层，不属于任何布局）。
// 形态跟随布局（设计稿 §1.3）：A = 右侧 352px 滑出侧栏；B = 居中宽面板；C = 右侧 76% 抽屉。
// 数据源：MediaLibraryService（本地目录扫描 + JSON 索引 + 缩略图）。
// 两种形态：海报墙（GridView）与列表/表格（ListView），由 library.viewMode 持久化。
Item {
    id: libraryPanel
    objectName: "libraryPanel"
    signal closeRequested()
    signal fileSelected(string path)
    signal settingsRequested()

    Tokens { id: tokens }

    // 扫描进行中且还没有任何结果时的轻量指示（不引入 Qt Quick Controls 依赖之外的模块）。
    component BusyLabel: Item {
        id: busyBase
        property int dots: 0
        implicitWidth: busyText.implicitWidth + 12
        implicitHeight: 32
        Text {
            id: busyText
            anchors.centerIn: parent
            text: qsTr("正在扫描") + ".".repeat(busyBase.dots)
            color: tokens.textMuted
            font.pixelSize: tokens.fontM
        }
        Timer {
            interval: 400
            repeat: true
            running: busyBase.visible
            onTriggered: busyBase.dots = (busyBase.dots + 1) % 4
        }
    }

    readonly property string mode: typeof themeRegistry !== "undefined"
                                   ? themeRegistry.currentTheme : "A"
    // 4.3.0：媒体库与播放列表分形态。媒体库要「从一大堆里找」，所以三皮肤统一成
    // **覆盖式大面板**（9/10 窗宽），不再是 352 的侧栏列——列里一屏只装得下 4 个。
    // 播放列表是「已确定的内容」，继续用窄列（QueuePanel），两者不共用一套列宽。
    //
    // 「覆盖式」是形态，皮肤身份只体现在材料与边缘上（4.3.0 口径：身份按材料与让位
    // 关系定，不按几何位置定——A 的身份是「浮」，但浮不等于必须居中卡片）：
    //   A（浮）  ：通高、上/右/下贴窗、左缘一条竖线，chrome 全隐，右侧滑出；
    //   B（分栏）：压暗层上铺 9/10，几何与 A 相同（浮起身份未实现，见 TODO T-96 挂账）；
    //   C（岛）  ：通高、上/右/下贴窗，浮岛常驻、内容按胶囊带收底。
    readonly property bool sheetMode: libraryPanel.mode === "A"
    readonly property bool drawerMode: libraryPanel.mode === "C"
    // 浮起式（B）：压暗层之上铺 9/10。几何与 A 同为贴窗（无窗缘缝、无描边），
    // 这里只决定压暗与竖线——「留一道窗缘 + 描边」的原设尚未落地，4.9.0-beta11 挂 T-96。
    readonly property bool bMode: libraryPanel.mode === "B"
    // railMode 只剩「挤压列」一种含义；媒体库不成列，恒为 false。
    readonly property bool railMode: false
    // 覆盖式面板宽度：9/10 窗宽（留 1/10 露主界面，点它就收起）。
    readonly property int coverWidth: Math.round(parent.width * 0.9)
        // 来源页签：全部 / 本地 / 服务器 / 最近。前三组由 C++ 分好，最近来自 win.recentFiles。
    property string sourceFilter: "all"
    readonly property bool hasServer: typeof library !== "undefined"
                                       && (library.serverConnected || library.serverUrl.length > 0)
    readonly property var recentItems: {
        let out = []
        if (typeof win === "undefined" || !win.recentFiles)
            return out
        for (let i = 0; i < win.recentFiles.length; ++i) {
            const entry = win.recentFiles[i]
            const path = String(entry.path || "")
            if (path === "")
                continue
            const remote = path.indexOf("://") >= 0
            out.push({
                key: "recent:" + path,
                path: path,
                title: String(entry.name || path),
                fileName: String(entry.name || path),
                folder: remote ? qsTr("服务器") : qsTr("最近打开"),
                formatText: "",
                sizeText: String(entry.sizeText || "—"),
                modifiedText: String(entry.modifiedText || "—"),
                resumeText: String(entry.resumeText || ""),
                poster: "",
                remote: remote,
                // 最近条目由 C++ 按后缀给出 audio/video；缺省按视频处理。
                type: String(entry.type || "video")
            })
        }
        return out
    }
    // 服务器页签先按剧集聚合；点进剧集后按季筛选。
    property string seriesFilter: ""
    // 剧集钻取标题与当前服务器筛选（空串 = 全部服务器）。
    property string seriesTitle: ""
    property string serverFilter: ""
    property int seasonFilter: -1
    // 剧集聚合键必须带服务器前缀：不同服务器的同名片/同 seriesId 不能合并。
    function seriesGroupKey(item) {
        const serverId = String(item.serverId || "")
        const seriesId = String(item.seriesId || "")
        const seriesKey = seriesId !== "" ? seriesId : String(item.seriesName || "")
        return serverId + "|" + seriesKey
    }
    // 单击条目与右键「播放」共用同一入口：普通条目直接起播，剧集组进入剧集列表。
    // 单双击语义不变：没有「先选中再双击」这一步。
    function activateItem(item) {
        if (!item)
            return
        if (item.isGroup === true) {
            seriesFilter = String(item.groupKey || "")
            seriesTitle = String(item.title || "")
            seasonFilter = -1
            return
        }
        if (String(item.path || "") !== "")
            libraryPanel.fileSelected(item.path)
    }
    // 一部剧当前可见的全部集，按季 + 集排序；加入队列与「从库移除」都按整组处理。
    function groupEpisodeItems(groupKey) {
        let eps = []
        if (typeof library === "undefined" || groupKey === "")
            return eps
        const items = library.serverItems
        for (let i = 0; i < items.length; ++i) {
            const item = items[i]
            if (String(item.contentType || "") !== "episode"
                    || String(item.seriesName || "") === ""
                    || seriesGroupKey(item) !== groupKey
                    || String(item.path || "") === "")
                continue
            eps.push(item)
        }
        eps.sort(function (a, b) {
            const sa = Number(a.season || 0)
            const sb = Number(b.season || 0)
            if (sa !== sb)
                return sa - sb
            const ea = Number(a.episode || 0)
            const eb = Number(b.episode || 0)
            if (ea !== eb)
                return ea - eb
            return String(a.path) < String(b.path) ? -1 : 1
        })
        return eps
    }
    function groupEpisodePaths(groupKey) {
        const eps = groupEpisodeItems(groupKey)
        const out = []
        for (let i = 0; i < eps.length; ++i)
            out.push(String(eps[i].path || ""))
        return out
    }
    function queueItem(item) {
        if (!item || typeof queue === "undefined")
            return
        if (item.isGroup === true) {
            const paths = groupEpisodePaths(String(item.groupKey || ""))
            if (paths.length > 0)
                queue.append(paths)
            return
        }
        const path = String(item.path || "")
        if (path !== "")
            queue.appendPath(path)
    }
    function removeLibraryItem(item) {
        if (!item)
            return
        const key = String(item.key || "")
        if (key.indexOf("recent:") === 0) {
            win.removeRecentFile(String(item.path || ""))
            return
        }
        if (typeof library === "undefined")
            return
        if (item.isGroup === true)
            library.hideItems(groupEpisodePaths(String(item.groupKey || "")))
        else
            library.hideItems([String(item.path || "")])
    }
    function openItemMenu(item, sceneX, sceneY) {
        if (!item)
            return
        const recent = String(item.key || "").indexOf("recent:") === 0
        const group = item.isGroup === true
        const path = String(item.path || "")
        const localPath = item.remote !== true && path !== ""
        const groupPaths = group ? groupEpisodePaths(String(item.groupKey || "")) : []
        const entries = [
            { label: group ? qsTr("打开剧集") : qsTr("播放"),
              run: function () { libraryPanel.activateItem(item) } },
            { label: qsTr("加入队列"),
              enabled: group ? groupPaths.length > 0 : path !== "",
              run: function () { libraryPanel.queueItem(item) } },
            { label: qsTr("打开所在文件夹"),
              visible: localPath,
              run: function () { if (typeof library !== "undefined") library.revealInExplorer(path) } },
            { kind: "sep" },
            { label: recent ? qsTr("从最近移除") : qsTr("从库移除"),
              danger: true,
              enabled: recent ? path !== "" : (group ? groupPaths.length > 0 : path !== ""),
              run: function () { libraryPanel.removeLibraryItem(item) } }
        ]
        itemMenu.entries = entries
        itemMenu.openAt(sceneX, sceneY)
    }
    function clockText(seconds) {
        // 换算规则收在 components/TimeText.js：队列时长列与播放内菜单用同一份。
        return TimeText.clock(seconds)
    }
    readonly property var serverGroups: {
        let out = []
        let byKey = ({})
        if (typeof library === "undefined")
            return out
        const items = library.serverItems
        for (let i = 0; i < items.length; ++i) {
            const item = items[i]
            if (serverFilter !== "" && String(item.serverId || "") !== serverFilter)
                continue
            const isEpisode = String(item.contentType || "") === "episode"
                && String(item.seriesName || "") !== ""
            const key = isEpisode ? "series:" + seriesGroupKey(item) : "item:" + String(item.id)
            if (!byKey[key]) {
                const group = {
                    key: key,
                    groupKey: isEpisode ? seriesGroupKey(item) : "",
                    isGroup: isEpisode,
                    title: isEpisode ? String(item.seriesName) : String(item.title || ""),
                    fileName: isEpisode ? "" : String(item.fileName || ""),
                    path: isEpisode ? "" : String(item.path || ""),
                    poster: String(item.poster || ""),
                    suffix: isEpisode ? qsTr("剧集") : String(item.suffix || ""),
                    folder: isEpisode ? String(item.serverName || "") : String(item.folder || ""),
                    serverId: String(item.serverId || ""),
                    serverName: String(item.serverName || ""),
                    remote: true,
                    type: "video",
                    contentType: isEpisode ? "series" : String(item.contentType || "movie"),
                    episodeCount: 0,
                    seasonCount: 0,
                    seasons: [],
                    playedCount: 0,
                    resumeSeconds: 0,
                    resumeSeason: 0,
                    resumeEpisode: 0,
                    progress: 0,
                    resumeText: "",
                    sizeText: "",
                    modifiedText: ""
                }
                byKey[key] = group
                out.push(group)
            }
            const group = byKey[key]
            if (isEpisode) {
                group.episodeCount += 1
                const season = Number(item.season || 0)
                if (group.seasons.indexOf(season) < 0)
                    group.seasons.push(season)
                if (item.played === true)
                    group.playedCount += 1
                // 取「未看完且进度最靠后」的一集作为续播入口。
                const resume = Number(item.resumeSeconds || 0)
                if (item.played !== true && resume > group.resumeSeconds) {
                    group.resumeSeconds = resume
                    group.resumeSeason = Number(item.season || 0)
                    group.resumeEpisode = Number(item.episode || 0)
                }
            }
        }
        for (let i = 0; i < out.length; ++i) {
            const group = out[i]
            if (group.isGroup) {
                group.seasons.sort(function (a, b) { return a - b })
                group.seasonCount = group.seasons.length
                group.sizeText = qsTr("%1 集").arg(group.episodeCount)
                group.modifiedText = qsTr("%1 季").arg(group.seasonCount)
                group.fileName = qsTr("%1 季 · %2 集").arg(group.seasonCount).arg(group.episodeCount)
                group.progress = group.episodeCount > 0
                                 ? group.playedCount / group.episodeCount : 0
                if (group.resumeSeconds > 0) {
                    group.resumeText = (group.resumeSeason > 0 || group.resumeEpisode > 0)
                        ? qsTr("看到 S%1E%2 · %3")
                            .arg(group.resumeSeason)
                            .arg(group.resumeEpisode)
                            .arg(clockText(group.resumeSeconds))
                        : qsTr("继续观看 · %1").arg(clockText(group.resumeSeconds))
                } else if (group.playedCount > 0) {
                    group.resumeText = qsTr("已看 %1/%2 集")
                        .arg(group.playedCount).arg(group.episodeCount)
                } else {
                    group.resumeText = qsTr("未开始")
                }
            }
        }
        return out
    }
    readonly property var seriesEpisodes: {
        let out = []
        if (seriesFilter === "" || typeof library === "undefined")
            return out
        for (let i = 0; i < library.serverItems.length; ++i) {
            const item = library.serverItems[i]
            if (serverFilter !== "" && String(item.serverId || "") !== serverFilter)
                continue
            if (String(item.contentType || "") === "episode"
                    && String(item.seriesName || "") !== ""
                    && seriesGroupKey(item) === seriesFilter)
                out.push(item)
        }
        return out
    }
    readonly property var seasonOptions: {
        let seasons = [-1]
        for (let i = 0; i < seriesEpisodes.length; ++i) {
            const season = Number(seriesEpisodes[i].season || 0)
            if (seasons.indexOf(season) < 0)
                seasons.push(season)
        }
        seasons.sort(function (a, b) { return a - b })
        return seasons
    }
    // 剧集续播入口（B3）：挑集逻辑在 C++，这里只负责文案与显隐。
    readonly property var seriesResume: {
        if (seriesFilter === "" || seriesEpisodes.length === 0 || typeof library === "undefined")
            return ({})
        return library.pickSeriesResume(seriesEpisodes)
    }
    readonly property string seriesResumeLabel: {
        const target = seriesResume
        if (!target || target.kind === undefined || target.kind === "none")
            return ""
        if (target.kind === "first")
            return qsTr("从第 1 集开始")
        const season = Number(target.season || 0)
        return season > 0 ? qsTr("继续 S%1E%2").arg(season).arg(Number(target.episode || 0))
                          : qsTr("继续第 %1 集").arg(Number(target.episode || 1))
    }
    // 按钮左边一句解释：为什么是这一集（看到哪儿 / 该看下一集 / 还没开始）。
    readonly property string seriesResumeHint: {
        const target = seriesResume
        if (!target || target.kind === undefined || target.kind === "none")
            return ""
        const seconds = Number(target.seconds || 0)
        if (target.kind === "resume" && seconds > 0)
            return qsTr("上次看到 %1").arg(clockText(seconds))
        if (target.kind === "next")
            return qsTr("上一集已看完")
        return qsTr("这部还没开始看")
    }    readonly property var serverEpisodes: {
        let out = []
        for (let i = 0; i < seriesEpisodes.length; ++i) {
            const item = seriesEpisodes[i]
            if (seasonFilter < 0 || Number(item.season || 0) === seasonFilter)
                out.push(item)
        }
        return out
    }
    readonly property var serverFilterOptions: {
        let out = [{ id: "", name: qsTr("全部服务器") }]
        if (typeof library === "undefined")
            return out
        for (let i = 0; i < library.serverProfiles.length; ++i) {
            const profile = library.serverProfiles[i]
            out.push({ id: String(profile.id), name: String(profile.name || profile.id) })
        }
        return out
    }
    readonly property var visibleItems: typeof library === "undefined" ? []
                                        : sourceFilter === "recent" ? recentItems
                                        : sourceFilter === "local" ? library.localItems
                                        : sourceFilter === "server"
                                          ? (seriesFilter === "" ? serverGroups : serverEpisodes)
                                        : library.items
    // 剧集连播顺序：当前剧的所有集按季 + 集排序，返回可播路径列表。
    // 点某一集时把整部剧交给播放器排队，演完一集自动接下一集；
    // 不在剧集里（或只有一集）时返回空，调用方退回单条打开。
    function episodeSequence(path) {
        if (seriesFilter === "" || seriesEpisodes.length < 2)
            return []
        const eps = seriesEpisodes.slice()
        eps.sort(function (a, b) {
            const sa = Number(a.season || 0)
            const sb = Number(b.season || 0)
            if (sa !== sb)
                return sa - sb
            const ea = Number(a.episode || 0)
            const eb = Number(b.episode || 0)
            if (ea !== eb)
                return ea - eb
            return String(a.path) < String(b.path) ? -1 : 1
        })
        const out = []
        for (let i = 0; i < eps.length; ++i) {
            const item = eps[i]
            if (String(item.path) !== "")
                out.push(String(item.path))
        }
        return out
    }    // 截图专用：把季菜单打开（--ui-actions openSeason 走这里）。
    function openShotSeasonMenu() {
        seasonMenu.openMenu()
    }

    // 截图专用：直接把某一档元数据筛选设成给定值（--ui-actions metaFilter:genre=动画 走这里）。
    // 真实路径是点下拉选一项；这里只为自动化能停在「筛选中」那一屏。
    function openShotMetaFilter(kind, value) {
        if (kind === "year")
            yearFilter = String(value)
        else if (kind === "actor")
            actorFilter = String(value)
        else
            genreFilter = String(value)
    }

    // 截图专用：展开某一档筛选的下拉（--ui-actions metaMenu:genre 走这里）。
    function openShotMetaMenu(kind) {
        if (kind === "year")
            yearMenu.openMenu()
        else if (kind === "actor")
            actorMenu.openMenu()
        else
            genreMenu.openMenu()
    }

    // 截图专用：直接进到第一部剧的钻取层（--ui-actions openSeries 走这里）。
    function openShotSeries() {
        sourceFilter = "server"
        const groups = serverGroups
        for (let i = 0; i < groups.length; ++i) {
            if (groups[i].isGroup) {
                seriesFilter = groups[i].groupKey
                seriesTitle = groups[i].title
                seasonFilter = -1
                return true
            }
        }
        return false
    }    onSourceFilterChanged: {
        seriesFilter = ""
        seriesTitle = ""
        seasonFilter = -1
        serverFilter = ""
        // 换页签等于换了一批条目：上一页签的筛选值在这里多半不存在，留着会让新页签空列表。
        clearMetaFilters()
    }
    // ── 检索与去重（B4 / T-37）───────────────────────────────────────────
    // 三个筛选维度只对「服务器给了元数据」的条目有效：本地目录扫描只认得文件本身，
    // 类型/年份/演员恒为空。所以选项集合直接从当前页签的条目里长出来——
    // 没有可筛的值时控件不出现（同 EX-04：空态里不摆无效操作）。
    property string genreFilter: ""
    property string yearFilter: ""
    property string actorFilter: ""

    // 归一化：去扩展名、去清晰度/编码/来源标记、去括号内容与分隔符。
    // 只用于「跨源同片」判重，不参与任何展示。
    function normName(text) {
        let s = String(text || "").toLowerCase()
        s = s.replace(/\.[a-z0-9]{2,5}$/, "")
        s = s.replace(/[\(\[【（][^\)\]】）]*[\)\]】）]/g, " ")
        s = s.replace(/\b(2160p|1080p|720p|480p|4k|uhd|hdr|sdr|10bit|8bit|x264|x265|h264|h265|hevc|avc|aac|ac3|dts|ddp|web-?dl|webrip|bluray|bdrip|remux|proper|repack)\b/g, " ")
        s = s.replace(/[\s\-_\.·:：,，、]+/g, "")
        return s
    }

    readonly property var metaOptions: {
        const genres = []
        const actors = []
        const years = []
        const seenGenre = ({})
        const seenActor = ({})
        const seenYear = ({})
        const list = libraryPanel.visibleItems
        for (let i = 0; i < list.length; ++i) {
            const item = list[i]
            const itemGenres = item.genres
            if (itemGenres && itemGenres.length) {
                for (let k = 0; k < itemGenres.length; ++k) {
                    const name = String(itemGenres[k] || "")
                    if (name !== "" && !seenGenre[name]) {
                        seenGenre[name] = true
                        genres.push(name)
                    }
                }
            }
            const year = Number(item.year || 0)
            if (year > 0 && !seenYear[year]) {
                seenYear[year] = true
                years.push(year)
            }
            const itemActors = item.actors
            if (itemActors && itemActors.length) {
                for (let k = 0; k < itemActors.length; ++k) {
                    const name = String(itemActors[k] || "")
                    if (name !== "" && !seenActor[name]) {
                        seenActor[name] = true
                        actors.push(name)
                    }
                }
            }
        }
        genres.sort()
        actors.sort()
        years.sort(function (a, b) { return b - a })
        const genreOut = []
        for (let i = 0; i < genres.length; ++i)
            genreOut.push({ value: genres[i], text: genres[i] })
        const yearOut = []
        for (let i = 0; i < years.length; ++i)
            yearOut.push({ value: String(years[i]), text: qsTr("%1 年").arg(years[i]) })
        const actorOut = []
        for (let i = 0; i < actors.length; ++i)
            actorOut.push({ value: actors[i], text: actors[i] })
        return { genres: genreOut, years: yearOut, actors: actorOut }
    }
    readonly property bool hasMetaFilters: metaOptions.genres.length > 0
                                            || metaOptions.years.length > 0
                                            || metaOptions.actors.length > 0
    readonly property bool metaFilterActive: genreFilter !== "" || yearFilter !== ""
                                             || actorFilter !== ""

    // 跨源同片只出一条（T-37 口径，写进 DESIGN-SYSTEM §17）：
    // 1) 只合并「电影」：远程剧集的标题是「剧名 S01E01 — 集名」，和本地文件名不是一套写法，
    //    硬合会把不同集并成一条；
    // 2) 键是归一化标题（本地取文件名 stem），不做模糊匹配——宁可两条，不可误并；
    // 3) 保留服务器那条（带海报、续播位置，进度也能写回服务器），本地那条不再重复出现，
    //    只在服务器条目上标 alsoLocal，界面显示「本机也有」。
    function dedupeCrossSource(list) {
        const localKeys = ({})
        for (let i = 0; i < list.length; ++i) {
            const item = list[i]
            if (item.remote === true)
                continue
            const key = normName(item.title || item.fileName)
            if (key !== "")
                localKeys[key] = true
        }
        const remoteKeys = ({})
        for (let i = 0; i < list.length; ++i) {
            const item = list[i]
            if (item.remote !== true || String(item.contentType || "") !== "movie")
                continue
            const key = normName(item.title)
            if (key !== "")
                remoteKeys[key] = true
        }
        const out = []
        for (let i = 0; i < list.length; ++i) {
            const item = list[i]
            if (item.remote === true) {
                if (String(item.contentType || "") === "movie")
                    item.alsoLocal = localKeys[normName(item.title)] === true
                out.push(item)
                continue
            }
            const key = normName(item.title || item.fileName)
            if (key !== "" && remoteKeys[key] === true)
                continue
            out.push(item)
        }
        return out
    }

    function matchesMeta(item) {
        if (genreFilter !== "") {
            const list = item.genres
            let hit = false
            if (list) {
                for (let i = 0; i < list.length; ++i) {
                    if (String(list[i]) === genreFilter) {
                        hit = true
                        break
                    }
                }
            }
            if (!hit)
                return false
        }
        if (yearFilter !== "" && String(Number(item.year || 0)) !== yearFilter)
            return false
        if (actorFilter !== "") {
            const list = item.actors
            let hit = false
            if (list) {
                for (let i = 0; i < list.length; ++i) {
                    if (String(list[i]) === actorFilter) {
                        hit = true
                        break
                    }
                }
            }
            if (!hit)
                return false
        }
        return true
    }

    function clearMetaFilters() {
        genreFilter = ""
        yearFilter = ""
        actorFilter = ""
    }
    // 演员不进副行（卡片一行只放得下两段），进悬停提示：位置不够但信息不能丢。
    function actorText(item) {
        const people = item.actors
        if (!people || people.length === 0)
            return ""
        const names = []
        for (let i = 0; i < people.length; ++i) {
            const name = String(people[i] || "")
            if (name !== "")
                names.push(name)
        }
        return names.length > 0 ? qsTr("主演：%1").arg(names.join(" / ")) : ""
    }

    property string searchText: ""
    property string sortMode: "name" // name | size | date
    property bool sortDescending: false
    property string typeFilter: "all" // all | video | audio
    function sortArrow(mode) {
        return sortMode === mode ? (sortDescending ? " ↓" : " ↑") : ""
    }
    function setSortMode(mode) {
        if (sortMode === mode) {
            sortDescending = !sortDescending
        } else {
            sortMode = mode
            sortDescending = mode !== "name"
        }
    }
    readonly property var displayItems: {
        // 先去重再筛：否则「本机也有」的那条会被当成两条分别参与筛选与计数。
        let list = dedupeCrossSource(visibleItems.slice(0))
        if (typeFilter !== "all") {
            list = list.filter(function (item) {
                return String(item.type || "video") === typeFilter
            })
        }
        if (metaFilterActive)
            list = list.filter(matchesMeta)
        const query = searchText.trim().toLowerCase()
        if (query !== "") {
            list = list.filter(function (item) {
                const title = String(item.title || "").toLowerCase()
                const file = String(item.fileName || "").toLowerCase()
                if (title.indexOf(query) >= 0 || file.indexOf(query) >= 0)
                    return true
                // 检索也要认演员/类型/年份：库里收了这几列却不给搜，等于白收。
                const people = item.actors
                if (people) {
                    for (let i = 0; i < people.length; ++i) {
                        if (String(people[i] || "").toLowerCase().indexOf(query) >= 0)
                            return true
                    }
                }
                const genres = item.genres
                if (genres) {
                    for (let i = 0; i < genres.length; ++i) {
                        if (String(genres[i] || "").toLowerCase().indexOf(query) >= 0)
                            return true
                    }
                }
                const year = Number(item.year || 0)
                return year > 0 && String(year) === query
            })
        }
        const direction = sortDescending ? -1 : 1
        if (sortMode === "size") {
            list.sort(function (a, b) {
                const av = Number(a.size) > 0 ? Number(a.size) : Number(a.durationSeconds) || 0
                const bv = Number(b.size) > 0 ? Number(b.size) : Number(b.durationSeconds) || 0
                return direction * (av - bv)
            })
        } else if (sortMode === "date") {
            list.sort(function (a, b) {
                return direction * String(a.modified || "").localeCompare(String(b.modified || ""))
            })
        } else if (sortMode === "recent") {
            // 最近观看（T-36）：服务器条目带 lastPlayedMs，本地条目没有这一列（恒 0），
            // 排在同值之后——不拿文件修改时间冒充「看过」。
            list.sort(function (a, b) {
                const av = Number(a.lastPlayedMs || 0)
                const bv = Number(b.lastPlayedMs || 0)
                return sortDescending ? (bv - av) : (av - bv)
            })
        } else {
            list.sort(function (a, b) {
                return direction * String(a.title || "").localeCompare(String(b.title || ""))
            })
        }
        return list
    }
    // 卡片/列表副标题：最近条目带续播位置，服务器剧集带已看进度。
    function metaText(item) {
        if (item.isGroup === true)
            return item.resumeText || ""
        const parts = []
        // 跨源同片只在服务器那条出现（T-37 去重口径），这里说明本机也存了一份。
        if (item.alsoLocal === true)
            parts.push(qsTr("本机也有"))
        if (item.resumeText)
            parts.push(item.resumeText)
        // 年份与类型必须写在条目上：筛完「动画 2024」如果列表里看不出每条为什么命中，
        // 筛选结果就没法核对，等于只给了一个会动的控件。服务器没给就留空，不猜。
        const year = Number(item.year || 0)
        if (year > 0)
            parts.push(String(year))
        const genres = item.genres
        if (genres && genres.length > 0) {
            const shown = []
            for (let i = 0; i < Math.min(2, genres.length); ++i) {
                const g = String(genres[i] || "")
                if (g !== "")
                    shown.push(g)
            }
            if (shown.length > 0)
                parts.push(shown.join(" / "))
        }
        const size = String(item.sizeText || "")
        const modified = String(item.modifiedText || "")
        if (size !== "" && size !== "—")
            parts.push(size)
        if (modified !== "" && modified !== "—")
            parts.push(modified)
        return parts.join(" · ")
    }
    readonly property bool hasItems: displayItems.length > 0
    // 矮窗里的列表：660×500 实测内容区只够一条表头，整块列表等于消失。列表要占
    // 「表头 28 + 三行 30」再留一点余量，按窗口高度判（`bpShort` 520），而不是按内容区
    // 实测高度判——提示行本身会占高度，用实测值会触发「出现提示 → 高度变小 → 提示消失」的循环。
    readonly property bool listFits: libraryPanel.height >= tokens.bpShort
    // 存的是「列表」但窗口放不下：渲染回海报，工具行给一行原因。
    readonly property bool listTooShort: typeof library !== "undefined"
                                        && library.viewMode === "list" && !libraryPanel.listFits
    // 两种「不是你选的那个形态」合成一行说明，不各占一行：矮窗里每行 chrome 都从内容区扣。
    // 1) 选了列表但窗口太矮 → 本次按海报显示。媒体库 4.3.0 起是覆盖式大面板，不再有挤压形态，
    //    所以「选了挤压但装不下」这条说明随挤压分支一起退休。
    readonly property string fallbackNote: libraryPanel.listTooShort
                                          ? qsTr("已按海报显示（窗口过矮）") : ""
    readonly property bool posterMode: typeof library === "undefined"
                                       || library.viewMode !== "list" || !libraryPanel.listFits
    // 有没有可筛的东西：一个目录都没有、也一条素材都没有时，先别把 8 个筛选控件摆出来
    // （体验走查 EX-04：空态下两排筛选 + 搜索 + 排序全是无效操作）。
    readonly property bool hasRoots: typeof library !== "undefined" && library.roots.length > 0
    readonly property bool filterRelevant: libraryPanel.hasItems || libraryPanel.hasRoots
                                          || libraryPanel.sourceFilter === "server"
                                          || libraryPanel.sourceFilter === "recent"
    // 拖入目录后的即时反馈（本地面板内提示，不打断操作）。
    property string dropNote: ""
    // 「粘贴路径」入口：面板里也有一个，空态卡里另有一个（两处共用同一套返回码语义）。
    property bool pasteOpen: false

    // 返回码同 MediaLibraryService::addRootPath：0 已添加 / 1 重复 / 2 路径无效。
    function submitPastedPath(path) {
        if (typeof library === "undefined")
            return 2
        const result = library.addRootPath(path)
        if (result === 0)
            libraryPanel.dropNote = qsTr("已添加，正在扫描")
        else if (result === 1)
            libraryPanel.dropNote = qsTr("这个目录已经在媒体库里了")
        else
            libraryPanel.dropNote = qsTr("这个路径不是一个存在的文件夹")
        dropNoteTimer.restart()
        if (result === 0)
            libraryPanel.pasteOpen = false
        return result
    }

    function addDroppedFolders(urls) {
        if (typeof library === "undefined")
            return 0
        let added = 0
        let skipped = 0
        for (let i = 0; i < urls.length; ++i) {
            const text = String(urls[i] ? urls[i].toString() : "")
            const path = text.indexOf("file:///") === 0 ? decodeURIComponent(text.substring(8))
                                                        : text
            const result = library.addRootPath(path)
            if (result === 0)
                ++added
            else if (result === 1)
                ++skipped
        }
        if (added > 0)
            libraryPanel.dropNote = qsTr("已添加 %1 个目录，正在扫描").arg(added)
        else if (skipped > 0)
            libraryPanel.dropNote = qsTr("这些目录已经在媒体库里了")
        dropNoteTimer.restart()
        return added + skipped
    }

    Timer {
        id: dropNoteTimer
        interval: 2600
        onTriggered: libraryPanel.dropNote = ""
    }

    // 目录拖进面板即加入媒体库：与「添加目录」对话框等价，省掉一层系统对话框。
    DropArea {
        anchors.fill: parent
        onEntered: function (drag) {
            drag.accepted = true
        }
        onDropped: function (drop) {
            if (!drop.hasUrls)
                return
            // 全是文件（不是目录）时交回主窗口按播放处理，不在这里吞掉。
            if (libraryPanel.addDroppedFolders(drop.urls) === 0)
                win.handleDrop(drop.urls)
        }
    }

    // 点击关闭层：A 的滑出面板不压暗（左侧 1/10 要露出画面，点它就收起）；
    // C 是覆盖式抽屉，压暗背景。
    Rectangle {
        anchors.fill: parent
        color: libraryPanel.bMode || libraryPanel.drawerMode ? tokens.scrim : "transparent"
        MouseArea {
            anchors.fill: parent
            onClicked: libraryPanel.closeRequested()
            // 露出的 1/10 是唯一还能碰到画面的地方：点它收起面板，滚轮仍然操作播放
            // （音量/进度，语义与画面上滚轮同一份，见 WheelAction.js）。OSD 由 C++ 出。
            onWheel: function (wheel) {
                wheel.accepted = true
                WheelAction.apply(wheel, win, typeof prefs !== "undefined" ? prefs : null)
            }

            // 露出区（1/10）既是关闭出口也是唯一还看得见画面的地方：全屏时给一句话。
            Rectangle {
                objectName: "libraryBackHint"
                visible: libraryPanel.fullscreenNow && libraryPanel.backHintShown
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                width: Math.max(0, parent.width - libraryPanel.coverWidth)
                height: hintText.implicitHeight + tokens.spaceM * 2
                radius: tokens.radiusM
                color: tokens.layerPopover
                border.width: tokens.stroke
                border.color: tokens.border

                Text {
                    id: hintText
                    anchors.centerIn: parent
                    width: parent.width - tokens.spaceM * 2
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap
                    text: qsTr("点击此处返回播放")
                    color: tokens.text
                    font.pixelSize: tokens.fontSmall
                }
            }
        }
    }

    // 形态口径（4.3.0）：媒体库是覆盖式大面板，不进右侧列、不挤压画面。
    // 设置项 ui.panelDock（挤压/悬浮）从此只管播放队列，媒体库在任何主题下都不看它。
    readonly property string themeId: typeof themeRegistry !== "undefined" ? themeRegistry.currentTheme : "A"
    readonly property bool compactUi: typeof compactMode !== "undefined" && compactMode.compact
    // 矮窗（1.8.0）：面板铺满窗口，所以「窗口矮」就是面板矮。控制条带与上下边界
    // 都要按紧凑档算，否则矮窗里抽屉底部会多留 8～18px。
    readonly property bool shortUi: libraryPanel.height < tokens.bpShort
    // 滑出进度：由 Main.qml 的 libraryLoader.reveal 绑定进来（0 = 在右缘外，1 = 到位）。
    property real sheetProgress: 1
    // 全屏下露出区的出口提示（4.3.0）：全屏里单击本来是「播放/暂停」，面板打开时这一下
    // 被面板接管成「收起」，不写一句话没人猜得到。每次打开只浮 1.2s，之后让画面干净。
    property bool backHintShown: false
    readonly property bool fullscreenNow: typeof win !== "undefined" && win.fullscreen
    onVisibleChanged: {
        if (visible && libraryPanel.fullscreenNow) {
            libraryPanel.backHintShown = true
            backHintTimer.restart()
        } else {
            libraryPanel.backHintShown = false
        }
    }
    Timer {
        id: backHintTimer
        interval: 1200
        onTriggered: libraryPanel.backHintShown = false
    }
    // 4.3.0：媒体库打开时 C 的胶囊一起隐藏（LayoutC 的 capsule 绑 drawerCovering），
    // 所以这里不再为胶囊收底——收底就等于在面板底部留一条没有东西的空带。

    Rectangle {
        id: card
        // 三皮肤同一宽度口径：9/10 窗宽。差的只有边缘——贴死窗缘（A/C）还是浮起一道窗缘（B）。
        width: libraryPanel.coverWidth
        // 高度吃满窗高（浮起式再扣掉上下两道窗缘）：面板显示时 chrome 已让位，
        // 没有「让开顶栏与控制条」这回事，所以不再按 dockTopAt/dockBottomAt 算。
        height: parent.height
        // 滑出：x 由 loader 的 reveal 驱动 0→1，面板从右缘外滑到位（关的时候原路滑回去）。
        x: libraryPanel.sheetMode ? parent.width - width * Math.max(0, Math.min(1, libraryPanel.sheetProgress))
                                  : parent.width - width
        y: 0
        // 贴窗缘的两个角（右上、右下）取窗口圆角本身，与顶栏/控制条/队列面板同一口径
        // （4.9.0-beta11，T-96）：面板上/右/下三边贴死窗缘，这两个角就是窗口的那两个角；
        // 半径等于窗口圆角时内层弧与窗口弧重合，不会鼓出窗角，也不再依赖 DWM 裁角
        // （最大化或清掉 Region 时不裁）。左缘是压在画面上的直缝，两个左角必须是直角。
        radius: 0
        topRightRadius: win.windowRadius
        bottomRightRadius: win.windowRadius
        // 与队列浮窗同一口径：面板底必须不透明。layerCard 带 95% 透明度，
        // 亮画面（以及启动遮罩的「正在打开视频…」）会从面板下面透上来，字叠字。
        color: tokens.layerSolid
        border.width: 0
        border.color: tokens.border

        // 滑出面板与画面之间只留一条竖线（4.2.0 起 B 的整窗唯一竖线口径）。
        Rectangle {
            visible: libraryPanel.sheetMode || libraryPanel.bMode
            anchors.left: parent.left
            width: tokens.stroke
            height: parent.height
            color: tokens.border
        }

        // 卡片自身吞掉全部鼠标操作（左/右/中/侧键、双击、滚轮）：空白边距、非控件文字、
        // 面板内滚轮都不能穿透到下层视频层；子控件都在本层之后声明，仍优先收到事件。
        PanelInputShield { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            // 滑出面板与抽屉同一套内距（space3XL）。
            anchors.leftMargin: tokens.space3XL
            anchors.rightMargin: anchors.leftMargin
            // 三形态同一套收底：胶囊在媒体库打开时不显示，底部不再有需要让位的带。
            anchors.bottomMargin: anchors.leftMargin
            anchors.topMargin: anchors.leftMargin
            spacing: tokens.spaceM

            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceS
                Text {
                    text: qsTr("媒体库")
                    color: tokens.text
                    font.pixelSize: libraryPanel.railMode ? tokens.fontTitle : tokens.fontL
                    font.weight: Font.DemiBold
                }
                Text {
                    visible: libraryPanel.hasItems
                    text: libraryPanel.displayItems.length
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontM
                }
                Item { Layout.fillWidth: true }
                PillButton {
                    label: qsTr("关闭")
                    // 4.8.0（T-13）：C 抽屉打开时右上三键已随面板一起收起，这里不再为它让位——
                    // 留着 windowButtonsReserve 会在右缘空出一段无主的空白，关闭键整体偏左。
                    onClicked: libraryPanel.closeRequested()
                }
            }

            // 来源页签：服务器条目不再混在本地列表里，用户可直接切到「服务器」查看。
            RowLayout {
                Layout.fillWidth: true
                spacing: tokens.spaceS
                PillButton {
                    label: qsTr("全部")
                    highlighted: libraryPanel.sourceFilter === "all"
                    onClicked: libraryPanel.sourceFilter = "all"
                }
                PillButton {
                    label: qsTr("本地")
                    highlighted: libraryPanel.sourceFilter === "local"
                    onClicked: libraryPanel.sourceFilter = "local"
                }
                PillButton {
                    label: qsTr("服务器")
                    highlighted: libraryPanel.sourceFilter === "server"
                    onClicked: libraryPanel.sourceFilter = "server"
                }
                PillButton {
                    label: qsTr("最近")
                    highlighted: libraryPanel.sourceFilter === "recent"
                    onClicked: libraryPanel.sourceFilter = "recent"
                }
                Item { Layout.fillWidth: true }
            }

            // 多服务器筛选：只在服务器页签且保存了多台时出现。
            RowLayout {
                Layout.fillWidth: true
                visible: libraryPanel.sourceFilter === "server"
                         && libraryPanel.serverFilterOptions.length > 2
                spacing: tokens.spaceS
                Repeater {
                    model: libraryPanel.serverFilterOptions
                    delegate: PillButton {
                        required property var modelData
                        label: String(modelData.name)
                        highlighted: libraryPanel.serverFilter === String(modelData.id)
                        onClicked: {
                            libraryPanel.serverFilter = String(modelData.id)
                            libraryPanel.seriesFilter = ""
                            libraryPanel.seriesTitle = ""
                            libraryPanel.seasonFilter = -1
                        }
                    }
                }
                Item { Layout.fillWidth: true }
            }

            // 类型筛选：本地按后缀、服务器统一按视频归类。
            // 钻取层里全是剧集（只可能是视频），这行纯占位，隐藏掉换集列表的空间。
            // 矮窗里也收起：660×500 实测这几排工具把内容区压到只剩一行，海报墙等于没内容。
            RowLayout {
                Layout.fillWidth: true
                visible: libraryPanel.filterRelevant && libraryPanel.seriesFilter === ""
                         && libraryPanel.listFits
                spacing: tokens.spaceS
                PillButton {
                    label: qsTr("全部")
                    highlighted: libraryPanel.typeFilter === "all"
                    onClicked: libraryPanel.typeFilter = "all"
                }
                PillButton {
                    label: qsTr("视频")
                    highlighted: libraryPanel.typeFilter === "video"
                    onClicked: libraryPanel.typeFilter = "video"
                }
                PillButton {
                    label: qsTr("音频")
                    highlighted: libraryPanel.typeFilter === "audio"
                    onClicked: libraryPanel.typeFilter = "audio"
                }
                Item { Layout.fillWidth: true }
            }

            // 元数据筛选（B4 / T-37）：类型 / 年份 / 演员。
            // 只在「当前页签真有这几列的值」时出现——本地目录没有元数据，
            // 纯本地库不摆三个永远空着的下拉（EX-04：空态里不给无效操作）。
            RowLayout {
                Layout.fillWidth: true
                visible: libraryPanel.filterRelevant && libraryPanel.seriesFilter === ""
                         && libraryPanel.listFits && libraryPanel.hasMetaFilters
                spacing: tokens.spaceS
                MetaFilterMenu {
                    id: genreMenu
                    objectName: "genreFilterMenu"
                    visible: libraryPanel.metaOptions.genres.length > 0
                    allLabel: qsTr("全部类型")
                    options: libraryPanel.metaOptions.genres
                    current: libraryPanel.genreFilter
                    onPicked: function (value) {
                        libraryPanel.genreFilter = value
                    }
                }
                MetaFilterMenu {
                    id: yearMenu
                    objectName: "yearFilterMenu"
                    visible: libraryPanel.metaOptions.years.length > 0
                    allLabel: qsTr("全部年份")
                    options: libraryPanel.metaOptions.years
                    current: libraryPanel.yearFilter
                    onPicked: function (value) {
                        libraryPanel.yearFilter = value
                    }
                }
                MetaFilterMenu {
                    id: actorMenu
                    objectName: "actorFilterMenu"
                    visible: libraryPanel.metaOptions.actors.length > 0
                    allLabel: qsTr("全部演员")
                    options: libraryPanel.metaOptions.actors
                    current: libraryPanel.actorFilter
                    onPicked: function (value) {
                        libraryPanel.actorFilter = value
                    }
                }
                // 筛过就留一个显式出口：否则用户得挨个下拉点回「全部」。
                PillButton {
                    objectName: "clearMetaFilters"
                    visible: libraryPanel.metaFilterActive
                    label: qsTr("清除筛选")
                    onClicked: libraryPanel.clearMetaFilters()
                }
                Item { Layout.fillWidth: true }
            }

            // 剧集钻取：返回剧集 → 季筛选 → 集列表。
            RowLayout {
                Layout.fillWidth: true
                visible: libraryPanel.sourceFilter === "server"
                         && libraryPanel.seriesFilter !== ""
                spacing: tokens.spaceS
                PillButton {
                    label: qsTr("← 剧集")
                    onClicked: {
                        libraryPanel.seriesFilter = ""
                        libraryPanel.seriesTitle = ""
                        libraryPanel.seasonFilter = -1
                    }
                }
                Text {
                    text: libraryPanel.seriesTitle
                    color: tokens.text
                    font.pixelSize: tokens.fontBody
                    elide: Text.ElideRight
                    Layout.maximumWidth: libraryPanel.railMode ? 120 : 260
                }
                // 季不再摊成一排标签：A 布局 352px 侧栏里那排会折成两三行（见 SeasonMenu 注释）。
                SeasonMenu {
                    id: seasonMenu
                    panel: libraryPanel
                }
                Item { Layout.fillWidth: true }
                // 工具行在钻取层让位了，视图切换跟上：集列表更适合列表模式，入口不能丢。
                ViewModeToggle {
                    panel: libraryPanel
                }
            }

// 剧集续播（B3）：进到剧集钻取这一层，右上给一个唯一的「下一步」入口。
            // 挑集规则在 C++（MediaLibraryService::pickSeriesResume）：看了一半的接着看，
            // 看完了给顺序上的下一集，全没看从第一集；全看完返回 none，按钮不出现。
            RowLayout {
                Layout.fillWidth: true
                visible: libraryPanel.sourceFilter === "server"
                         && libraryPanel.seriesFilter !== ""
                         && libraryPanel.seriesResume.kind !== ""
                         && libraryPanel.seriesResume.kind !== "none"
                spacing: tokens.spaceS

                Text {
                    Layout.fillWidth: true
                    text: libraryPanel.seriesResumeHint
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                    elide: Text.ElideRight
                }
                PillButton {
                    objectName: "seriesResume"
                    label: libraryPanel.seriesResumeLabel
                    highlighted: true
                    onClicked: libraryPanel.fileSelected(libraryPanel.seriesResume.path)
                }
            }

            // 搜索 + 排序：按标题/文件名过滤，排序只影响当前页签。
            RowLayout {
                Layout.fillWidth: true
                visible: libraryPanel.filterRelevant
                spacing: tokens.spaceS
                Rectangle {
                    Layout.fillWidth: true
                    height: 28
                    radius: tokens.radiusS
                    color: tokens.stateRest
                    border.width: tokens.stroke
                    border.color: searchInput.activeFocus ? tokens.accent : tokens.border
                    TextInput {
                        id: searchInput
                        anchors.fill: parent
                        anchors.leftMargin: tokens.spaceM
                        anchors.rightMargin: tokens.spaceM
                        verticalAlignment: TextInput.AlignVCenter
                        color: tokens.text
                        selectionColor: tokens.accent
                        selectedTextColor: tokens.layerCard
                        font.pixelSize: tokens.fontS
                        clip: true
                        onTextChanged: libraryPanel.searchText = text
                    }
                    Text {
                        anchors.fill: parent
                        anchors.leftMargin: tokens.spaceM
                        anchors.rightMargin: tokens.spaceM
                        verticalAlignment: Text.AlignVCenter
                        visible: searchInput.text.length === 0
                        text: qsTr("搜索标题或文件名")
                        color: tokens.textFaint
                        font.pixelSize: tokens.fontS
                    }
                }
                PillButton {
                    // 矮窗压缩：排序让位给内容（搜索保留，它是找片的主入口）。
                    visible: libraryPanel.listFits
                    label: (libraryPanel.sortMode === "name" ? qsTr("名称")
                           : libraryPanel.sortMode === "size" ? qsTr("大小")
                           : libraryPanel.sortMode === "date" ? qsTr("日期")
                           : qsTr("最近观看"))
                           + (libraryPanel.sortDescending ? " ↓" : " ↑")
                    onClicked: {
                        // 四档循环：名称 → 大小 → 日期 → 最近观看。最近观看是 T-36 的排序口径，
                        // 数据来自服务器条目的 lastPlayedMs，本地条目没有这一列。
                        const order = ["name", "size", "date", "recent"]
                        const next = order[(order.indexOf(libraryPanel.sortMode) + 1)
                                           % order.length]
                        libraryPanel.setSortMode(next)
                    }
                }
            }

            // 服务器状态只在「服务器」页签显示：在线/离线、条目数、刷新入口。
            RowLayout {
                Layout.fillWidth: true
                // 钻取层不显示连接状态与刷新：那两件事属于「服务器列表」这一层。
                visible: libraryPanel.sourceFilter === "server" && libraryPanel.seriesFilter === ""
                spacing: tokens.spaceS
                Text {
                    Layout.fillWidth: true
                    text: {
                        if (!libraryPanel.hasServer)
                            return qsTr("尚未连接媒体服务器")
                        return library.serverStatus !== "" ? library.serverStatus : qsTr("已连接服务器")
                    }
                    color: typeof library !== "undefined" && library.serverFailed
                           ? tokens.danger : tokens.textMuted
                    font.pixelSize: tokens.fontS
                    elide: Text.ElideRight
                }
                PillButton {
                    visible: libraryPanel.hasServer
                    label: qsTr("刷新")
                    onClicked: library.refreshServerLibrary()
                }
                PillButton {
                    visible: !libraryPanel.hasServer
                    label: qsTr("去设置")
                    highlighted: true
                    onClicked: libraryPanel.settingsRequested()
                }
            }

            // 目录 + 操作条：空态时由空态卡里的「添加目录」承担，这里不再重复出现
            // （体验走查 EX-03：同一个空态里出现两组「添加目录 / 重新扫描」）。
            // 钻取层整行让位：添加目录 / 粘贴路径 / 重新扫描 都是本地目录的动作，
            // 剧集里用不上；视图切换已挪进钻取行，不丢入口。
            RowLayout {
                Layout.fillWidth: true
                visible: libraryPanel.filterRelevant && libraryPanel.seriesFilter === ""
                spacing: tokens.spaceS
                PillButton {
                    visible: libraryPanel.sourceFilter !== "recent"
                    label: qsTr("添加目录")
                    highlighted: true
                    onClicked: library.addRoot()
                }
                PillButton {
                    visible: libraryPanel.sourceFilter !== "recent"
                    label: qsTr("粘贴路径")
                    highlighted: libraryPanel.pasteOpen
                    onClicked: {
                        libraryPanel.pasteOpen = !libraryPanel.pasteOpen
                        if (libraryPanel.pasteOpen)
                            panelPasteField.forceActiveFocus()
                    }
                }
                PillButton {
                    visible: libraryPanel.sourceFilter !== "recent"
                    label: typeof library !== "undefined" && library.scanning ? qsTr("扫描中…") : qsTr("重新扫描")
                    enabled: typeof library !== "undefined" && !library.scanning
                    onClicked: library.rescan()
                }
                PillButton {
                    visible: libraryPanel.sourceFilter === "recent"
                    label: qsTr("清空最近")
                    onClicked: win.clearRecentFiles()
                }
                Item { Layout.fillWidth: true }
                // 视图切换：海报墙 / 列表（组件化，钻取行也用同一个）
                ViewModeToggle {
                    panel: libraryPanel
                }
            }

            // 两种「不是你选的那个形态」都要说明出处，不能悄悄换掉（合成一行见 fallbackNote）。
            Text {
                Layout.fillWidth: true
                objectName: "dockFallbackNote"
                visible: libraryPanel.fallbackNote !== ""
                text: libraryPanel.fallbackNote
                color: tokens.textMuted
                font.pixelSize: tokens.fontCaption
                elide: Text.ElideRight
            }

            // 粘路径行：回车即加入；失败就地说明，不弹对话框。
            RowLayout {
                Layout.fillWidth: true
                visible: libraryPanel.pasteOpen
                spacing: tokens.spaceS
                TextField {
                    id: panelPasteField
                    Layout.fillWidth: true
                    Layout.preferredHeight: tokens.ctrlH
                    placeholderText: qsTr("把文件夹路径粘贴到这里，例如 D:\\Movies 或 \\\\NAS\\Media")
                    placeholderTextColor: tokens.textFaint
                    color: tokens.text
                    font.pixelSize: tokens.fontS
                    selectByMouse: true
                    leftPadding: tokens.spaceS
                    rightPadding: tokens.spaceS
                    onAccepted: libraryPanel.submitPastedPath(text)
                    background: Rectangle {
                        radius: tokens.radiusS
                        color: tokens.stateRest
                        border.width: tokens.stroke
                        border.color: panelPasteField.activeFocus ? tokens.accent : tokens.border
                    }
                }
                PillButton {
                    label: qsTr("加入")
                    highlighted: true
                    onClicked: libraryPanel.submitPastedPath(panelPasteField.text)
                }
            }

            // 根目录 chips（可逐个移除）
            Flow {
                Layout.fillWidth: true
                visible: libraryPanel.sourceFilter !== "server"
                         && libraryPanel.sourceFilter !== "recent"
                         && typeof library !== "undefined" && library.roots.length > 0
                spacing: tokens.spaceS
                Repeater {
                    model: typeof library !== "undefined" ? library.roots : []
                    delegate: Rectangle {
                        height: 22
                        width: rootText.implicitWidth + 30
                        radius: height / 2
                        color: tokens.stateRest
                        border.width: tokens.stroke
                        border.color: tokens.border
                        Text {
                            id: rootText
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            text: {
                                const value = String(modelData)
                                const normalized = value.replace(/\\/g, "/")
                                const parts = normalized.split("/").filter(p => p.length > 0)
                                return parts.length > 0 ? parts[parts.length - 1] : value
                            }
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontS
                            elide: Text.ElideMiddle
                            width: Math.min(implicitWidth, libraryPanel.railMode ? 200 : 300)
                        }
                        Text {
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            text: "×"
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontBody
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -tokens.spaceS
                                cursorShape: Qt.PointingHandCursor
                                onClicked: library.removeRoot(String(modelData))
                            }
                        }
                    }
                }
            }

            Rectangle {
                Layout.fillWidth: true
                height: 1
                color: tokens.border
            }

            // 扫描状态放在工具栏下方，不覆盖内容区（alpha10 之后发现底部叠加会压住最后一排条目）。
            Text {
                Layout.fillWidth: true
                // 扫描计数在矮窗里也收起：它是「有变化」的提示，不该占掉最后一行内容的高度。
                visible: typeof library !== "undefined" && library.scanStatus !== ""
                         && libraryPanel.listFits
                text: typeof library !== "undefined" ? library.scanStatus : ""
                color: tokens.textFaint
                font.pixelSize: tokens.fontS
                elide: Text.ElideRight
            }

            // 拖入目录后的即时反馈：紧贴工具栏，2.6s 后自清。
            Text {
                Layout.fillWidth: true
                visible: libraryPanel.dropNote !== ""
                text: libraryPanel.dropNote
                color: tokens.accent
                font.pixelSize: tokens.fontS
                elide: Text.ElideRight
            }

            // 内容区
            Item {
                Layout.fillWidth: true
                Layout.fillHeight: true

                MediaLibraryEmpty {
                    anchors.fill: parent
                    visible: libraryPanel.sourceFilter !== "server"
                             && libraryPanel.sourceFilter !== "recent"
                             && !libraryPanel.hasItems
                             && libraryPanel.searchText === ""
                             && !(typeof library !== "undefined" && library.scanning)
                }

                BusyLabel {
                    anchors.centerIn: parent
                    visible: libraryPanel.sourceFilter !== "server"
                             && libraryPanel.sourceFilter !== "recent"
                             && !libraryPanel.hasItems
                             && libraryPanel.searchText === ""
                             && typeof library !== "undefined" && library.scanning
                }

                Text {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - tokens.space3XL * 2, 420)
                    visible: libraryPanel.sourceFilter === "recent"
                             && !libraryPanel.hasItems && libraryPanel.searchText === ""
                    text: qsTr("还没有最近记录。打开一个文件后会出现在这里。")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontM
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }

                Text {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - tokens.space3XL * 2, 420)
                    visible: libraryPanel.sourceFilter !== "server"
                             && !libraryPanel.hasItems && libraryPanel.searchText !== ""
                    text: qsTr("没有匹配「%1」的条目。").arg(libraryPanel.searchText)
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontM
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }

                Text {
                    anchors.centerIn: parent
                    width: Math.min(parent.width - tokens.space3XL * 2, 420)
                    visible: libraryPanel.sourceFilter === "server" && !libraryPanel.hasItems
                    text: libraryPanel.hasServer
                          ? (libraryPanel.searchText !== ""
                             ? qsTr("没有匹配「%1」的条目。").arg(libraryPanel.searchText)
                             : qsTr("服务器还没有返回影片或剧集。可以点上方「刷新」重试。"))
                          : qsTr("在设置 → 媒体库中连接 Jellyfin / Emby 后，影片和剧集会出现在这里。")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontM
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                }

                // 海报墙
                GridView {
                    id: posterGrid
                    anchors.fill: parent
                    visible: libraryPanel.hasItems && libraryPanel.posterMode
                    clip: true
                    // 卡片宽度随列数走，但**封面高度由宽度算死**（海报 2:3），
                    // 标题一行 + 副标题一行的高度也是常量，所以 cellHeight 不随内容变——
                    // 渐进加载、缺图、长标题都不会让格子跳动。
                    readonly property int tileMargin: tokens.spaceXS
                    readonly property int tileTextBand: tokens.spaceM + tokens.lineBody
                                                      + tokens.spaceXS + tokens.lineCaption
                                                      + tokens.spaceXS
                    readonly property real tileWidth: cellWidth - tileMargin * 2
                    // 封面比例跟「这批数据的形状」走（4.3.0）：服务器/剧集给的是竖版海报（2:3），
                    // 本地影片的缩略图是抓帧出来的 16:9。以前一律 2:3 + Fit，每格上下各留一条灰底。
                    readonly property bool posterTiles: libraryPanel.sourceFilter === "server"
                                                       || libraryPanel.seriesTitle !== ""
                    readonly property real tileAspect: posterTiles ? 1.5 : 9 / 16
                    readonly property real tileHeight: Math.round(tileWidth * tileAspect)
                    cellWidth: {
                        // 列预算走 PosterGrid.columns：窄抽屉补列，宽窗读数不变。
                        // 见 components/PosterGrid.js 的注释与 tst_docklayout 的钉子。
                        const columns = PosterGrid.columns(width, libraryPanel.railMode)
                        return width / columns
                    }
                    cellHeight: tileHeight + tileMargin * 2 + tileTextBand
                    model: libraryPanel.displayItems
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: Item {
                        width: posterGrid.cellWidth
                        height: posterGrid.cellHeight

                        Rectangle {
                            id: tile
                            // 三种封面态：真图 / 正在解码（骨架）/ 根本没有图（类型首字占位）。
                            readonly property bool hasPoster: modelData.poster !== undefined
                                                              && String(modelData.poster) !== ""
                            x: posterGrid.tileMargin
                            y: posterGrid.tileMargin
                            width: posterGrid.tileWidth
                            height: posterGrid.tileHeight
                            radius: tokens.radiusM
                            color: hoverArea.containsMouse ? tokens.stateHover : tokens.stateRest
                            border.width: tokens.stroke
                            border.color: hoverArea.containsMouse ? tokens.accent : tokens.border
                            clip: true

                            Image {
                                id: posterImage
                                anchors.fill: parent
                                source: tile.hasPoster ? modelData.poster : ""
                                opacity: status === Image.Ready ? 1 : 0
                                visible: opacity > 0
                                // 格子比例已经和缩略图一致，一律 Crop 铺满（Fit 会留边）。
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                cache: false
                                // 图出来的时候淡入，避免「空块 → 硬切一张图」。
                                Behavior on opacity {
                                    NumberAnimation {
                                        duration: tokens.motionDur2
                                        easing.type: tokens.easingStandard
                                        easing.bezierCurve: tokens.easingStandardCurve
                                    }
                                }
                            }

                            // 骨架：有海报但还没解码完。形状与真图一致，只是中性色，
                            // 所以加载过程中版面不动，用户看到的是「这里将有一张图」而不是空白。
                            Rectangle {
                                anchors.fill: parent
                                visible: tile.hasPoster && posterImage.status !== Image.Ready
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: tokens.posterGradTop }
                                    GradientStop { position: 1.0; color: tokens.posterBg }
                                }
                                Rectangle {
                                    id: skeletonPulse
                                    anchors.centerIn: parent
                                    width: parent.width * 0.42
                                    height: tokens.spaceHair * 2
                                    radius: height / 2
                                    color: tokens.stateHover
                                    SequentialAnimation on opacity {
                                        running: parent.visible
                                        loops: Animation.Infinite
                                        NumberAnimation {
                                            from: 0.45; to: 1.0
                                            duration: tokens.durationPulse
                                            easing.type: tokens.easingPulse
                                        }
                                        NumberAnimation {
                                            from: 1.0; to: 0.45
                                            duration: tokens.durationPulse
                                            easing.type: tokens.easingPulse
                                        }
                                    }
                                }
                            }

                            // 无缩略图处理器时的占位：类型 + 首字。
                            Rectangle {
                                anchors.fill: parent
                                visible: !tile.hasPoster
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: tokens.posterGradTop }
                                    GradientStop { position: 1.0; color: tokens.posterBg }
                                }
                                Text {
                                    anchors.centerIn: parent
                                    text: (modelData.suffix || "?").toUpperCase()
                                    color: tokens.textFaint
                                    font.pixelSize: tokens.fontBodyL
                                    font.weight: Font.DemiBold
                                }
                            }

                            // 服务器来源徽标：A 侧栏没有「目录」列，靠它区分本地/远端。
                            Rectangle {
                                visible: modelData.remote === true
                                anchors.top: parent.top
                                anchors.right: parent.right
                                anchors.margins: tokens.spaceS
                                height: 18
                                width: Math.min(serverLabel.implicitWidth + 12, 120)
                                radius: tokens.radiusXS
                                color: tokens.badgeBg
                                Text {
                                    id: serverLabel
                                    anchors.centerIn: parent
                                    width: parent.width - 12
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                    text: String(modelData.serverName || "") !== ""
                                          ? String(modelData.serverName) : qsTr("服务器")
                                    color: tokens.floatAccent
                                    font.pixelSize: tokens.fontCaption
                                }
                            }

                            // 剧集进度：已看集数占比，贴在封面底部。
                            Rectangle {
                                visible: modelData.isGroup === true && Number(modelData.progress || 0) > 0
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.bottom: parent.bottom
                                height: 3
                                color: tokens.badgeBg
                                Rectangle {
                                    height: parent.height
                                    width: parent.width * Math.max(0, Math.min(1, Number(modelData.progress || 0)))
                                    color: tokens.floatAccent
                                }
                            }

                            Rectangle {
                                anchors.left: parent.left
                                anchors.bottom: parent.bottom
                                anchors.margins: tokens.spaceS
                                height: 18
                                width: suffixLabel.implicitWidth + 12
                                radius: tokens.radiusXS
                                color: tokens.badgeBg
                                Text {
                                    id: suffixLabel
                                    anchors.centerIn: parent
                                    text: (modelData.suffix || "").toUpperCase()
                                    color: tokens.floatOnMuted
                                    font.pixelSize: tokens.fontCaption
                                }
                            }

                        }

                        Text {
                            anchors.top: tile.bottom
                            anchors.topMargin: tokens.spaceM
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceS
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceS
                            height: tokens.lineBody
                            verticalAlignment: Text.AlignVCenter
                            text: modelData.title !== undefined ? modelData.title : ""
                            color: hoverArea.containsMouse ? tokens.accent : tokens.text
                            font.pixelSize: tokens.fontS
                            elide: Text.ElideRight
                            maximumLineCount: 1
                        }
                        Text {
                            anchors.top: tile.bottom
                            anchors.topMargin: tokens.spaceM + tokens.lineBody + tokens.spaceXS
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceS
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceS
                            height: tokens.lineCaption
                            verticalAlignment: Text.AlignVCenter
                            text: libraryPanel.metaText(modelData)
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                            elide: Text.ElideRight
                            ToolTip.visible: hoverArea.containsMouse
                                             && libraryPanel.actorText(modelData) !== ""
                            ToolTip.text: libraryPanel.actorText(modelData)
                            ToolTip.delay: 500
                        }

                        // 整张卡片热区：封面、标题、副行都在同一块里，悬停/左键/右键不再只认封面。
                        MouseArea {
                            id: hoverArea
                            anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            cursorShape: Qt.PointingHandCursor
                            onClicked: function (mouse) {
                                if (mouse.button === Qt.RightButton) {
                                    const at = hoverArea.mapToItem(null, mouse.x, mouse.y)
                                    libraryPanel.openItemMenu(modelData, at.x, at.y)
                                    return
                                }
                                libraryPanel.activateItem(modelData)
                            }

                            // 最近条目：悬停整张卡片才显示 ×；点在按钮上只移除最近记录，不触发播放。
                            // 作为热区子项声明：父层 containsMouse 在指针移到 × 上时仍为真，不会闪没。
                            Rectangle {
                                readonly property bool isRecent: String(modelData.key || "").indexOf("recent:") === 0
                                visible: isRecent && hoverArea.containsMouse
                                x: posterGrid.tileMargin + tokens.spaceS
                                y: posterGrid.tileMargin + tokens.spaceS
                                width: 20
                                height: 20
                                radius: width / 2
                                color: tokens.badgeBg
                                z: 5
                                Text {
                                    anchors.centerIn: parent
                                    text: "×"
                                    color: tokens.floatOn
                                    font.pixelSize: tokens.fontS
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: function (mouse) {
                                        mouse.accepted = true
                                        win.removeRecentFile(modelData.path)
                                    }
                                }
                            }
                        }
                    }
                }

                // 列表/表格
                Column {
                    anchors.fill: parent
                    visible: libraryPanel.hasItems && !libraryPanel.posterMode
                    spacing: 0

                    // 表头
                    Rectangle {
                        width: parent.width
                        height: 28
                        color: tokens.stateHeader
                        Row {
                            id: headerRow
                            anchors.fill: parent
                            anchors.leftMargin: tokens.spaceM
                            anchors.rightMargin: tokens.spaceM
                            spacing: tokens.spaceM
                            // 列集合由 components/ListColumns.js 按可用宽度算（表头与行同源）。
                            readonly property var cols: ListColumns.plan(width, libraryPanel.railMode)
                            Text {
                                width: headerRow.cols.preview
                                text: qsTr("预览")
                                color: tokens.textFaint
                                font.pixelSize: tokens.fontS
                            }
                            Text {
                                width: headerRow.cols.name
                                text: qsTr("名称") + libraryPanel.sortArrow("name")
                                color: libraryPanel.sortMode === "name" ? tokens.text : tokens.textFaint
                                font.pixelSize: tokens.fontS
                                elide: Text.ElideRight
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: libraryPanel.setSortMode("name")
                                }
                            }
                            Text {
                                visible: headerRow.cols.format > 0
                                width: headerRow.cols.format
                                text: qsTr("格式")
                                color: tokens.textFaint
                                font.pixelSize: tokens.fontS
                            }
                            Text {
                                visible: headerRow.cols.size > 0
                                width: headerRow.cols.size
                                text: qsTr("大小/时长") + libraryPanel.sortArrow("size")
                                color: libraryPanel.sortMode === "size" ? tokens.text : tokens.textFaint
                                font.pixelSize: tokens.fontS
                                elide: Text.ElideRight
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: libraryPanel.setSortMode("size")
                                }
                            }
                            Text {
                                visible: headerRow.cols.date > 0
                                width: headerRow.cols.date
                                text: qsTr("修改日期") + libraryPanel.sortArrow("date")
                                color: libraryPanel.sortMode === "date" ? tokens.text : tokens.textFaint
                                font.pixelSize: tokens.fontS
                                elide: Text.ElideRight
                                MouseArea {
                                    anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: libraryPanel.setSortMode("date")
                                }
                            }
                            Text {
                                visible: headerRow.cols.dir > 0
                                width: headerRow.cols.dir
                                text: qsTr("目录")
                                color: tokens.textFaint
                                font.pixelSize: tokens.fontS
                                elide: Text.ElideRight
                            }
                        }
                    }

                    ListView {
                        width: parent.width
                        height: parent.height - 28
                        clip: true
                        model: libraryPanel.displayItems
                        boundsBehavior: Flickable.StopAtBounds
                        delegate: Rectangle {
                            width: ListView.view.width
                            height: 56
                            color: rowHover.containsMouse ? tokens.stateHover : (index % 2 === 0 ? "transparent" : tokens.stateZebra)
                            radius: tokens.radiusXS

                            Row {
                                id: delegateRow
                                anchors.fill: parent
                                anchors.leftMargin: tokens.spaceM
                                anchors.rightMargin: tokens.spaceM
                                spacing: tokens.spaceM
                                readonly property var cols: ListColumns.plan(width, libraryPanel.railMode)

                                Rectangle {
                                    width: delegateRow.cols.preview
                                    height: 54
                                    anchors.verticalCenter: parent.verticalCenter
                                    radius: tokens.radiusXS
                                    color: tokens.posterBg
                                    clip: true
                                    Image {
                                        anchors.fill: parent
                                        source: modelData.poster !== undefined ? modelData.poster : ""
                                        visible: source.toString() !== ""
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        cache: false
                                    }
                                    Text {
                                        anchors.centerIn: parent
                                        visible: modelData.poster === undefined || modelData.poster === ""
                                        text: (modelData.suffix || "?").toUpperCase()
                                        color: tokens.textFaint
                                        font.pixelSize: tokens.fontSmall
                                    }
                                }

                                Column {
                                    width: delegateRow.cols.name
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: tokens.spaceHair
                                    Text {
                                        width: parent.width
                                        text: modelData.title !== undefined ? modelData.title : ""
                                        color: rowHover.containsMouse ? tokens.accent : tokens.text
                                        font.pixelSize: tokens.fontM
                                        elide: Text.ElideRight
                                    }
                                    Text {
                                        width: parent.width
                                        text: (modelData.isGroup !== true && modelData.resumeText
                                               ? modelData.resumeText + " · " : "")
                                              + (modelData.remote === true ? qsTr("服务器") + " · " : "")
                                              + (modelData.fileName !== undefined ? modelData.fileName : "")
                                              + (modelData.isGroup === true && modelData.resumeText
                                                 ? " · " + modelData.resumeText : "")
                                        color: tokens.textFaint
                                        font.pixelSize: tokens.fontCaption
                                        elide: Text.ElideRight
                                    }
                                }
                                Text {
                                    visible: delegateRow.cols.format > 0
                                    width: delegateRow.cols.format
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: (modelData.suffix || "").toUpperCase()
                                    color: tokens.textMuted
                                    font.pixelSize: tokens.fontS
                                }
                                Text {
                                    visible: delegateRow.cols.size > 0
                                    width: delegateRow.cols.size
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.sizeText || ""
                                    color: tokens.textMuted
                                    font.pixelSize: tokens.fontS
                                    elide: Text.ElideRight
                                }
                                Text {
                                    visible: delegateRow.cols.date > 0
                                    width: delegateRow.cols.date
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.modifiedText || ""
                                    color: tokens.textMuted
                                    font.pixelSize: tokens.fontS
                                    elide: Text.ElideRight
                                }
                                Text {
                                    visible: delegateRow.cols.dir > 0
                                    width: delegateRow.cols.dir
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: {
                                        const folder = String(modelData.folder || "").replace(/\\/g, "/")
                                        const parts = folder.split("/").filter(p => p.length > 0)
                                        return parts.length > 0 ? parts[parts.length - 1] : ""
                                    }
                                    color: tokens.textFaint
                                    font.pixelSize: tokens.fontS
                                    elide: Text.ElideRight
                                }
                            }

                            MouseArea {
                                id: rowHover
                                anchors.fill: parent
                                hoverEnabled: true
                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                cursorShape: Qt.PointingHandCursor
                                onClicked: function (mouse) {
                                    if (mouse.button === Qt.RightButton) {
                                        const at = rowHover.mapToItem(null, mouse.x, mouse.y)
                                        libraryPanel.openItemMenu(modelData, at.x, at.y)
                                        return
                                    }
                                    libraryPanel.activateItem(modelData)
                                }

                                // 最近条目：悬停整行才显示 ×；点 × 只移除最近记录，不触发播放。
                                Rectangle {
                                    readonly property bool isRecent: String(modelData.key || "").indexOf("recent:") === 0
                                    visible: isRecent && rowHover.containsMouse
                                    anchors.right: parent.right
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.rightMargin: tokens.spaceS
                                    width: 20
                                    height: 20
                                    radius: width / 2
                                    color: tokens.badgeBg
                                    z: 5
                                    Text {
                                        anchors.centerIn: parent
                                        text: "×"
                                        color: tokens.floatOn
                                        font.pixelSize: tokens.fontS
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: function (mouse) {
                                            mouse.accepted = true
                                            win.removeRecentFile(modelData.path)
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // 行级右键菜单：条目本身不保存状态，所有动作都从当前点击的 modelData 现场构造。
    ContextMenu {
        id: itemMenu
        tokens: tokens
        iconBase: "qrc:/resources/icons/"
        onActivated: function (entry) {
            if (entry && entry.run)
                entry.run()
        }
    }
}
