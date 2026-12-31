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
//   - `auto`（出厂值）按皮肤身份取：A（浮）→ 卡片；C（覆盖）→ 通高列。
//   - 媒体库不成列（它是 9/10 的覆盖式面板），`panelColumn` 对它恒返回 0。
// 4.9.0-beta21（T-110）：B 主题移除，`auto` 的判据从「A 对 B/C」变成「A 对 C」，
// 函数形状不变——这里只需要知道「是不是 A」，不需要枚举每个主题。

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

// chrome 让位宽度：**面板左缘到窗口右缘的距离**，一直算到面板真正开始的位置。
//
// 4.3.4：取消「chrome 比画面再多让一道 spaceM」这个额外项。旧口径按下档位写死
// `col + spaceM * 2`（卡片档）/`col + spaceM`（挤压档），于是 chrome 右缘永远比
// 面板左缘少 8px，中间那条 8px 竖缝从顶栏一直开到控制条：
//   - 卡片档（A）缝落在画面里，深色下读成「窗口右缘被切掉一角」（用户批注：凹口）；
//   - 挤压档缝落在列左边，浅色顶栏贴着一列黑。
// 两档的正确值本来就不同，因为面板落点不同：
//   - float 卡片：卡片距窗缘 spaceXS → 面板左缘 = width − col − spaceXS；
//   - squeeze 通高列：列贴窗缘 → 面板左缘 = width − col。
// T-79：卡片档的缝从 spaceM 收到 spaceXS，与 QueuePanel 的卡片圆角同源
// （圆角 = 窗口圆角 − 缝；缝 8 时 A 只剩 4px 弧，屏上是直角）。这里必须同步，
// 否则画面右缘与面板左缘又错开 4px，接缝上会重新出现一条竖槽。
// T-108：缝回到 spaceM。T-95 之后弧只取窗口圆角、不再与缝配对，T-79 收窄缝的
// 理由（保住可见的弧）已经不成立；而缝 4 让卡片贴死窗缘，用户读作「间距被去掉了」。
// 注意这条缝在**面板右缘与窗缘之间**，画面接缝仍是「画面右缘 = 面板左缘」，不会开凹口。
// 空态（没有画面）时 QueuePanel 把缝收 0，chromeReserve 仍按本函数算——空态舞台与
// 那条让位带同色，多出的 8px 落在同色底上看不见。
// 所以这里按档位算，算出来的数就等于 `Main.dockInsetRight`（画面右内缩）：
// 画面右缘 = 面板左缘，两者无缝相接，接缝才是一条连续表面。
// 4.3.5：**画面/卡片之间无缝**这条不变，但 chrome 自己要再退一道 spaceM
// （`LayoutA.barRightReserve`）——顶栏与控制条右端贴死列会读成粘在一起，
// 用户要的是右缝等于左缝 8。所以本函数只管「让位带宽」，不含 chrome 的呼吸位。
// 队列满开时让位带的总宽度（不受进度影响）。画面右缘、让位带右缘与面板左缘
// 都用它算，开合过程中只乘同一个 0..1 进度，避免三处各算一份再漂移。
function queueFullReserve(tokens, winWidth, compact, mode) {
    const col = columnWidth(tokens, winWidth, compact)
    if (col <= 0)
        return 0
    // 三个布局传进来的 mode 都已经是解析过的 float/squeeze；没解析过的按卡片档算
    // （auto 的出厂解析在 A 皮肤上就是卡片）。
    return col + (String(mode) === "squeeze" ? 0 : tokens.spaceM)
}

function clampUnit(value) {
    const n = Number(value)
    if (isNaN(n))
        return 0
    return Math.max(0, Math.min(1, n))
}

// T-123：让位进度是队列面板开合的唯一时基。旧写法只在 overlayName === "queue" 时
// 给满额让位，收起那一刻 overlayName 先变空、位置立刻弹回 0，面板还在出场动画里，
// 控制条已经伸到面板下面——过渡帧就叠在一起。现在进度由面板自己的 reveal 写进
// uiState.dockReveal，收起期间即使 overlayName 已清空也继续按队列列宽 × 进度收回。
function chromeReserve(tokens, winWidth, compact, overlayName, mode, reveal) {
    const hasProgress = reveal !== undefined && reveal !== null
    const progress = hasProgress ? clampUnit(reveal) : 1
    const queueYielding = String(overlayName) === "queue" || (hasProgress && progress > 0.0001)
    if (!queueYielding)
        return 0
    return queueFullReserve(tokens, winWidth, compact, mode) * progress
}

// 面板出场/入场的平移距离：与 chromeReserve 共用 queueFullReserve。
// 进度 p 时面板左缘 = 终态左缘 + (1-p)×满开让位带 = 窗口右缘 − p×满开让位带，
// 恰好贴着让位带边界一起走，因此不会跨进控制条的呼吸位。
function queueSlideOffset(tokens, winWidth, compact, mode, reveal) {
    const progress = clampUnit(reveal)
    return (1 - progress) * queueFullReserve(tokens, winWidth, compact, mode)
}

// 队列打开即成一列（两档都让位）。保留这个函数名：三个布局与 Main 都在问它。
function squeezePanel(themeId, mode, overlayName, queueDockOpen) {
    return queueDockOpen ? "queue" : ""
}
