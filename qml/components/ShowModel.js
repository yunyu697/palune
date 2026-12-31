.pragma library

// 界面「表面该不该在」的统一判据（4.9.0 T-120）。
//
// 为什么单独一个文件：显示条件此前散在 Main.qml 的计时器、LayoutA/LayoutC 的 visible
// 绑定、空态卡和两条集合状态位里。同一条规则抄三份，漏一份的表现就是「某个主题里
// 空态卡被队列顶掉」「面板开着时控制条还亮着」这类彼此矛盾的现象。这里把「输入 → 表面」
// 写成纯函数，布局与壳层只消费结果；单测（tst_showmodel）穷举输入组合。
//
// 输入只有三类：
//   panel    当前面板："" / "library" / "settings" / "queue"
//   hasFile  是否有片（player.filePath 非空）
//   paused   是否暂停（只影响自动隐藏计时器）
//
// 优先级（方案表，见 docs/decisions/ADR-0005-display-model.md）：
//   覆盖面板（媒体库 / 设置）> 队列侧栏 > 迷你模式 > 普通播放
//   覆盖面板打开时 chrome 整套退出、空态卡隐藏；队列打开只让位，不隐藏 chrome 与空态卡。

var PANEL_NONE = ""
var PANEL_LIBRARY = "library"
var PANEL_SETTINGS = "settings"
var PANEL_QUEUE = "queue"

function normalizePanel(name) {
    var value = String(name === undefined || name === null ? "" : name)
    if (value === PANEL_LIBRARY || value === PANEL_SETTINGS || value === PANEL_QUEUE)
        return value
    return PANEL_NONE
}

// 覆盖式面板：会遮住主界面、需要整套退出 chrome 的那一类（不含队列侧栏）。
function isOverlayPanel(panel) {
    var p = normalizePanel(panel)
    return p === PANEL_LIBRARY || p === PANEL_SETTINGS
}

// chrome 是否因面板而退出（两条带与淡入进度都看这一位）。
function chromeSuppressed(panel) {
    return isOverlayPanel(panel)
}

// 空态卡：只在无片、且没有被覆盖式面板挡住时显示。队列是侧栏，不遮空态卡——
// 没开文件时用快捷键/菜单打开队列，空态卡不应该凭空消失。
function emptyCardPresent(hasFile, panel) {
    return !hasFile && !isOverlayPanel(panel)
}

function chromeTopPresent(hasFile, panel) {
    return !!hasFile && !chromeSuppressed(panel)
}

function chromeBottomPresent(hasFile, panel) {
    return !!hasFile && !chromeSuppressed(panel)
}

// 窗口三键：有片时属顶带，无片时单独浮在右上；两种情况都只在覆盖面板打开时退出。
function windowButtonsPresent(hasFile, panel) {
    // 有无片都成立：有片时属于顶带，无片时是空态单独浮出的三键；唯一会退出的是覆盖面板。
    return !chromeSuppressed(panel)
}

// 自动隐藏计时器的公共前提：用户选了常显（delay <= 0）、无片、暂停、覆盖面板打开时都不收。
// 队列打开不算阻断（侧栏只让位）。各带自己的悬停条件由调用方另加。
function chromeAutoHide(hasFile, paused, panel, delayMs) {
    return delayMs > 0 && !!hasFile && !paused && !chromeSuppressed(panel)
}

// 控制条队列按钮的「点亮」位：面板此刻在屏幕上，或自动显示开关开着。
function queueButtonActive(panel, pinned) {
    return normalizePanel(panel) === PANEL_QUEUE || pinned === true
}

// 控制条队列按钮的点击意图（T-120 修「开关开着、面板已自动收起时点一下只是把开关关掉」）：
//   面板在屏幕上 → 收起，并把自动显示开关关掉；
//   面板不在屏幕上（无论开关开没开）→ 显示面板并打开自动显示开关。
// 返回 {pinned: 开关位目标值, open: 是否让面板出现在屏幕上}。
function queueButtonIntent(panel, pinned) {
    if (normalizePanel(panel) === PANEL_QUEUE)
        return { pinned: false, open: false }
    return { pinned: true, open: true }
}
