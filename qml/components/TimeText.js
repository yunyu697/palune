.pragma library

// 秒 → 时长文本（m:ss / h:mm:ss）。
//
// 为什么单独一份：这段换算原来在 LibraryPanel.clockText 与 TrackMenu.timeText 里各写一遍，
// 队列要加时长列就是第三遍。三处一歪，同一个 1:02:03 会在三块界面里显示成三种样子
// （尤其「1 小时整」——是 60:00 还是 1:00:00）。规则只留这里。
function clock(seconds) {
    const total = Math.max(0, Math.round(Number(seconds) || 0))
    const h = Math.floor(total / 3600)
    const m = Math.floor((total % 3600) / 60)
    const s = total % 60
    return h > 0 ? h + ":" + String(m).padStart(2, "0") + ":" + String(s).padStart(2, "0")
                 : m + ":" + String(s).padStart(2, "0")
}

// 未知时长返回空串：队列里没播过的条目不该显示 0:00。
function clockOrEmpty(seconds) {
    const value = Number(seconds)
    return value > 0 ? clock(value) : ""
}