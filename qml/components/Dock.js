.pragma library

// 队列面板形态的唯一判定源（设置项 `[ui] panelDock`）＋ chrome 让位宽度。
//
// 背景：1.6.x 打磨期这段判定被抄过三份——`Main.dockSqueezing`（画面内缩）、
// `QueuePanel.squeeze`（面板形态）、`LayoutA.squeezeReserve`（控制条宽度）。
// 三份只要漏一份，用户看到的就是「画面让开了、面板还浮着，右缘空出一条带」，
// 而这在 B/C 主题上真的发生过：Main 按队列让了画面，QueuePanel 却把挤压限死在 A。
// 所以「面板怎么摆、谁给它让位」只在这里判一次，谁要用谁来问。
//
// 4.3.0 口径：
//   - **两档都让位**。以前「悬浮」= 面板压在控制条上，结果同一块画面上并排两块
//     不透明底（控制条底 + 面板底），接缝处看着是两种底色。现在队列打开时，
//     顶栏与控制条一律向右收窄，面板永远落在自己的列里。
//   - 档位只决定材料：float = 浮起卡片（四周 spaceM、圆角、描边）；
//     squeeze = 贴窗通高列（直角、无描边、左缘一条分隔线）。
//   - `auto`（出厂值）按皮肤身份取：A（浮）→ 卡片；B（分栏）、C（覆盖）→ 通高列。
//   - 媒体库不成列（它是 9/10 的覆盖式面板），`panelColumn` 对它恒返回 0。

function queueMode(pref, themeId) {
    const value = String(pref === undefined || pref === null ? "auto" : pref)
    if (value === "float" || value === "squeeze")
        return value
    return String(themeId === undefined || themeId === null ? "A" : themeId) === "A"
        ? "float" : "squeeze"
}

// 列宽（= 面板自身宽度，也是它让位时要让出的宽度；窄窗由令牌夹取）。
function columnWidth(tokens, winWidth, compact) {
    return tokens.queueDockWidthAt(winWidth, compact)
}

function panelColumn(tokens, overlayName, winWidth, compact) {
    if (overlayName === "library")
        return 0
    return columnWidth(tokens, winWidth, compact)
}

// chrome 让位宽度：列宽 + 缝。缝留在 chrome 那一侧，面板与画面之间严丝合缝，
// 否则列边上会多出一条比画面亮的细线。卡片还要另加自己右侧的 spaceM 外边距。
function chromeReserve(tokens, winWidth, compact, overlayName, mode) {
    var col = panelColumn(tokens, overlayName, winWidth, compact)
    if (col <= 0)
        return 0
    return col + (String(mode) === "float" ? tokens.spaceM * 2 : tokens.spaceM)
}

// 队列打开即成一列（两档都让位）。保留这个函数名：三个布局与 Main 都在问它。
function squeezePanel(themeId, mode, overlayName, queueDockOpen) {
    return queueDockOpen ? "queue" : ""
}
