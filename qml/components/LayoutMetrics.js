.pragma library

.import "Dock.js" as Dock

// 壳层几何的唯一算处（4.4.0 / T-38，判据见 `docs/STRUCTURE-CATALOG.md` §4）。
//
// 背景：条宽、让位、接缝这三件事此前在 `LayoutA/B/C` 与 `Main` 里各算一遍，
// 于是同一条缝有四个表述（`dockReserve` / `barRightReserve` / `barWidth` / `columnReserve`）。
// 4.3.4 在 A 上「把缝收成 0」，4.3.5 又得回来补「粘连 + 圆角缺口」——两批修的是同一个量，
// 因为没有任何一处是它的家。本文件就是那个家：布局与 Main 只读，不许就地重算。
//
// 口径（4.3.5 定稿，4.4.0 收进这里；4.9.0-beta20 / T-109 复核）：
//   1. 让位带宽 = 面板左缘到窗口右缘 = 画面右内缩，两处必须同值（否则接缝断成两段）。
//   2. chrome 右端与窗缘的缝：让位时 = 让位带宽 + spaceM（右缝 = 左缝 = 8）；不让位时 = spaceM。
//      控制条也走这一条——它是一张浮在画面上的卡，四周缝同值（T-109）。
//   3. 控制条可用宽度 = 窗口宽 − 左右各 spaceM − 让位带宽（让位时才扣）。
// 皮肤差异只允许在参数里（列宽上限、半径、描边、材质），不允许各写一套算式。

// 让位带宽：面板左缘到窗口右缘。卡片档含卡片自己的 spaceM 外边距，通高列没有。
// reveal 是队列开合进度（0..1，缺省 1 兼容静态几何）；动画期间只缩放这一条带宽。
function yieldWidth(tokens, winWidth, compact, overlayName, mode, reveal) {
    return Dock.chromeReserve(tokens, winWidth, compact, overlayName, mode, reveal)
}

// chrome（顶栏 / 控制条 / 窗控三键 / C 胶囊）右端与窗缘的缝。
function chromeRightGap(tokens, reserve, squeezing) {
    return squeezing ? reserve + tokens.spaceM : tokens.spaceM
}

// 4.9.0-beta20（T-109）：`chromeFlushRight` 已退役，不要再加回来。
//
// beta13（T-99）它把贴窗通条的右端缝归零，理由是「窗底一条黑线」。那条线真正的成因是
// **只有底边一条缝、左右贴死**——缝在窗底横贯整窗，就成了给窗口描的一条边。
// 四周一致留缝时它是「卡片的一圈底」，读法完全不同；而 T-74 单窗管线之后，缝里露出的是
// 画面本身（VideoHost 铺满整窗），不是窗口清屏色。所以控制条右端重新走 chromeRightGap：
// 让位时 = 让位带 + spaceM（右缝 = 左缝），不让位时 = spaceM。

// 控制条可用宽度：左缝 + 右缝对称，让位带宽另行扣掉。
function barWidth(tokens, winWidth, reserve, squeezing) {
    return winWidth - tokens.spaceM * 2 - (squeezing ? reserve : 0)
}

// 视频右内缩：与让位带宽同值，接缝处画面与面板左缘严丝合缝；同样跟随开合进度。
function videoInsetRight(tokens, winWidth, compact, overlayName, mode, reveal) {
    return yieldWidth(tokens, winWidth, compact, overlayName, mode, reveal)
}