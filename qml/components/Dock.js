.pragma library

// 侧栏让位方式（设置项 `[ui] panelDock`）的唯一判定源。
//
// 背景：1.6.x 打磨期里这段判定被抄过三份——`Main.dockSqueezing`（画面内缩）、
// `QueuePanel.squeeze`（面板形态）、`LayoutA.squeezeReserve`（控制条宽度）。
// 三份只要漏一份，用户看到的就是「画面让开了、面板还浮着，右缘空出一条带」，
// 而这在 B/C 主题上真的发生过：Main 按队列让了画面，QueuePanel 却把挤压限死在 A。
// 所以「面板能不能成列」只在这里判一次，谁要用谁来问。
//
// 规则：挤压档要求面板**本身是右侧通高列**。
//   - 队列：三个主题是同一份浮窗（`QueuePanel.qml`），都能成列 → 三主题都挤压。
//   - 媒体库：只有 A 是右侧整列；B 是居中模态面板、C 是抽屉，压成列会推翻各自骨架，
//     所以这两个主题下「挤压」对媒体库不成立（设置页文案已写明）。
//   - 媒体库还多两道门槛：列宽要 ≥ 352（列表里「预览 96 + 名称 140 + 格式 52」加两
//     道间距与内距），且让出列之后画面还得剩下 420（`queueDockMinVideo`）。
//     窗口窄到 660 时 352 的列只给画面剩 300，媒体库的工具行（两排筛选胶囊 + 三个
//     按钮）本身也挤不下——实测直接溢出到窗口右缘外，「最近」「重新扫描」「格式」
//     全被切断。宁可退回滑出栏，也不给一条装不下的列。
var libraryMinColumn = 352
var libraryMinVideo = 420
var libraryGap = 8

function squeezePanel(themeId, mode, overlayName, queueDockOpen, columnW, winWidth) {
    if (mode !== "squeeze")
        return ""
    if (queueDockOpen)
        return "queue"
    if (overlayName === "library" && themeId === "A") {
        // columnW 缺省时按「够用」处理：调用方还没算出列宽的老代码不至于静默退化成悬浮。
        var col = (typeof columnW === "undefined") ? libraryMinColumn : columnW
        if (col < libraryMinColumn)
            return ""
        // winWidth 缺省时不判画面下限（老调用方），给了就按真实窗口判。
        if (typeof winWidth === "number"
                && winWidth - col - libraryGap < libraryMinVideo)
            return ""
        return "library"
    }
    return ""
}

// 挤压列宽：画面与控制条按这个值收。列宽本身是令牌算出来的（窄窗夹取），
// 这里只做一次包装，避免各处再按窗口宽度各算一遍。
function columnWidth(tokens, winWidth, compact) {
    return tokens.queueDockWidthAt(winWidth, compact)
}

// 某一侧栏的列宽 = 面板自身宽度，也是它让位时画面与控制条要让出的宽度。
// 媒体库跟队列不是同一把尺子：队列是浮窗（360/300/240 随窗口夹取），媒体库是列表，
// 列宽只有「装得下」一个口径（352，窗口更窄才按窗口收）。两者混用会让媒体库在
// 660 窄窗里被压成 240 的列——工具行超出面板右缘，行内「大小时长」列也被切掉。
function panelColumn(tokens, overlayName, winWidth, compact) {
    if (overlayName === "library")
        return Math.max(0, Math.min(tokens.libraryRailW, winWidth - tokens.spaceL * 2))
    return columnWidth(tokens, winWidth, compact)
}

// 控制条 / 顶栏要让出的宽度：列宽 + 一道缝（缝留在 chrome 那一侧，
// 面板与画面之间严丝合缝，否则列边上会多出一条比画面亮的细线）。
function chromeReserve(tokens, winWidth, compact, overlayName) {
    return panelColumn(tokens, overlayName, winWidth, compact) + tokens.spaceM
}