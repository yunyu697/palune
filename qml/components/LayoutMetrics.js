.pragma library

.import "Dock.js" as Dock

// 壳层几何的唯一算处（4.4.0 / T-38，判据见 `docs/STRUCTURE-CATALOG.md` §4）。
//
// 背景：条宽、让位、接缝这三件事此前在 `LayoutA/B/C` 与 `Main` 里各算一遍，
// 于是同一条缝有四个表述（`dockReserve` / `barRightReserve` / `barWidth` / `columnReserve`）。
// 4.3.4 在 A 上「把缝收成 0」，4.3.5 又得回来补「粘连 + 圆角缺口」——两批修的是同一个量，
// 因为没有任何一处是它的家。本文件就是那个家：布局与 Main 只读，不许就地重算。
//
// 口径（4.3.5 定稿，4.4.0 收进这里）：
//   1. 让位带宽 = 面板左缘到窗口右缘 = 画面右内缩，两处必须同值（否则接缝断成两段）。
//   2. chrome 右端与窗缘的缝：让位时 = 让位带宽 + spaceM（右缝 = 左缝 = 8）；不让位时 = spaceM。
//   3. 控制条可用宽度 = 窗口宽 − 左右各 spaceM − 让位带宽（让位时才扣）。
// 皮肤差异只允许在参数里（列宽上限、半径、描边、材质），不允许各写一套算式。

// 让位带宽：面板左缘到窗口右缘。卡片档含卡片自己的 spaceM 外边距，通高列没有。
function yieldWidth(tokens, winWidth, compact, overlayName, mode) {
    return Dock.chromeReserve(tokens, winWidth, compact, overlayName, mode)
}

// chrome（顶栏 / 控制条 / 窗控三键 / C 胶囊）右端与窗缘的缝。
function chromeRightGap(tokens, reserve, squeezing) {
    return squeezing ? reserve + tokens.spaceM : tokens.spaceM
}

// 贴窗通条的右端：**不留缝**（4.9.0-beta13 / T-99）。
//
// 贴窗通条（A 的控制条、B 的控制条）是「窗口的一条边」，不是浮在画面上的卡片：
// 给它留 spaceM 的缝，缝里露出来的就是窗口清屏色，深色档实测就是窗底一条黑线
// （1440×900 走查 18 设备像素）。让位时同理——让位只让列宽，不再加那道 spaceM。
// 顶栏仍走 chromeRightGap：A 的顶栏是透明层、B 的顶栏是通栏面，两者都贴窗顶，
// 右端的让位口径归 T-100 一并处理，这里先只动底边。
function chromeFlushRight(reserve, squeezing) {
    return squeezing ? reserve : 0
}

// 控制条可用宽度：左缝 + 右缝对称，让位带宽另行扣掉。
function barWidth(tokens, winWidth, reserve, squeezing) {
    return winWidth - tokens.spaceM * 2 - (squeezing ? reserve : 0)
}

// 视频窗右内缩：与让位带宽同值，接缝处画面与面板左缘严丝合缝。
function videoInsetRight(tokens, winWidth, compact, overlayName, mode) {
    return yieldWidth(tokens, winWidth, compact, overlayName, mode)
}