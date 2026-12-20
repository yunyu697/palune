.pragma library

// 媒体库列表（表格视图）的列预算。表头与行必须共用这一份，否则「列头写着、格子对不上」。
//
// 背景：这段预算原来在表头和行里各写一次，且是「名称吃剩下的」两串魔法数——
//   railMode ? 118 : 324
// 118 是给 格式 52 + 大小 76 留的，可两列之间还有两道 8 的间距，实际要 144；
// 于是 A 的挤压列（360）与滑出栏（352）里「大小时长」这列被面板右缘切掉一截，
// 而 324 在 C 的窄窗抽屉（501）里把名称列压到 33px，整列只剩一个省略号。
//
// 现在改成按可用宽度取舍：名称先保底，再把 格式 / 大小 / 修改日期 / 目录 依次放，
// 放不下的整列不显示（表头与行同时消失，不留空槽）。宽度仍是令牌级的常量，
// 但不再是「猜一个够用的差」。
//
// 顺序为什么是 格式 → 大小 → 日期 → 目录：媒体库里选片看的是类型与体积，
// 日期与目录是回查用的次要信息（A 的滑出栏历来就只留前两列）。

var previewW = 96   // 预览缩略块
var gapW = 8        // 列间距，与 Row.spacing 同源
var minNameW = 140  // 宽形态下名称列的下限：再窄就读不出片名
var minNameRailW = 120 // 窄列（挤压列 / 滑出栏）里的下限
var formatW = 52
var sizeW = 76
var dateW = 92
var dirW = 100

// rowWidth：Row 自身宽度（已扣掉行左右内距）
// railMode：媒体库是否处于「贴右缘的窄列」（A 的挤压列 / 滑出栏）
function plan(rowWidth, railMode) {
    var cols = { preview: previewW, name: 0, format: 0, size: 0, date: 0, dir: 0 }
    var minName = railMode ? minNameRailW : minNameW
    var budget = rowWidth - cols.preview - gapW - minName
    var order = [["format", formatW], ["size", sizeW], ["date", dateW], ["dir", dirW]]
    var spent = 0
    for (var i = 0; i < order.length; ++i) {
        var w = order[i][1]
        if (spent + w + gapW <= budget) {
            cols[order[i][0]] = w
            spent += w + gapW
        }
    }
    cols.name = Math.max(0, rowWidth - cols.preview - gapW - spent)
    return cols
}