.pragma library

// 侧栏让位方式（设置项 `[ui] panelDock`）的唯一判定源。
//
// 背景：1.6.x 打磨期里这段判定被抄过三份——`Main.dockSqueezing`（画面内缩）、
// `QueuePanel.squeeze`（面板形态）、`LayoutA.squeezeReserve`（控制条宽度）。
// 三份只要漏一份，用户看到的就是「画面让开了、面板还浮着，右缘空出一条带」，
// 而这在 B/C 主题上真的发生过：Main 按队列让了画面，QueuePanel 却把挤压限死在 A。
// 所以「面板能不能成列」只在这里判一次，谁要用谁来问。
//
// 规则（4.3.0 起）：**只有播放队列能成列**。
//   - 队列：三主题同一份浮窗（`QueuePanel.qml`），都能成列 → 三主题都能挤压。
//   - 媒体库：4.3.0 起三主题都是覆盖式面板（A 右侧滑出 9/10、B 居中、C 抽屉 0.76），
//     它要的是「从一大堆里找」的大面积，压成 352 的列一屏只剩 4 个海报格。
//     所以「媒体库不成列」不再是按主题的特例，而是这条判定的全部含义：
//     设置项 `[ui] panelDock` 从此只作用于播放队列。

function squeezePanel(themeId, mode, overlayName, queueDockOpen) {
    if (mode !== "squeeze")
        return ""
    if (queueDockOpen)
        return "queue"
    return ""
}

// 挤压列宽：画面与控制条按这个值收。列宽本身是令牌算出来的（窄窗夹取），
// 这里只做一次包装，避免各处再按窗口宽度各算一遍。
function columnWidth(tokens, winWidth, compact) {
    return tokens.queueDockWidthAt(winWidth, compact)
}

// 面板列宽 = 面板自身宽度，也是它让位时画面与控制条要让出的宽度。
// 4.3.0 起只有队列会成列，媒体库不再参与（它覆盖在画面上，画面一点不让）。
function panelColumn(tokens, overlayName, winWidth, compact) {
    if (overlayName === "library")
        return 0
    return columnWidth(tokens, winWidth, compact)
}

// 控制条 / 顶栏要让出的宽度：列宽 + 一道缝（缝留在 chrome 那一侧，
// 面板与画面之间严丝合缝，否则列边上会多出一条比画面亮的细线）。
function chromeReserve(tokens, winWidth, compact, overlayName) {
    var col = panelColumn(tokens, overlayName, winWidth, compact)
    if (col <= 0)
        return 0
    return col + tokens.spaceM
}