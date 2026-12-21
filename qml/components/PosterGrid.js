.pragma library

// 海报墙的列预算。三种容器（B 的居中模态 / C 的抽屉 / A 的挤压列）宽度差得很远：
// 1440 窗下抽屉内容宽 1000+，660 窄窗只剩 453。
//
// 背景：列数原来只有一条 `Math.max(2, Math.floor(width / 168))`，宽窗没问题，
// 窄窗就露馅——453 除出来是 2 列、每格 226×339，40 条要滚十几屏，
// 看着是「一堆灰块」而不是海报墙。同一个公式在宽窗给 200 宽，在窄窗给 226 宽，
// 说明它不是「卡片宽稳定」，只是「列数取整」。
//
// 现在保留 168（挤压列 156）作为目标宽，再给卡片宽加一条上限：
// 超过目标宽的 4/3 就补一列。于是任何宽度下卡片都落在 156–208 / 168–224 之间，
// 窄窗自然变成 3 列。宽窗读数一个都没变（1000 仍是 5 列、200 宽）。
var targetW = 168       // 常规容器（模态 / 抽屉）的目标卡片宽
var targetRailW = 156   // 挤压列比抽屉窄，目标宽跟着收
var maxColumns = 16     // 兜底：不让 while 在极端宽度下空转

function columns(width, railMode) {
    if (!(width > 0))
        return 2
    var target = railMode ? targetRailW : targetW
    var maxW = Math.round(target * 4 / 3)
    var cols = Math.max(2, Math.floor(width / target))
    while (cols < maxColumns && width / cols > maxW)
        ++cols
    return cols
}