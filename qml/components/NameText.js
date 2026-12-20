.pragma library

// 文件名显示口径：列表类界面（播放队列、最近打开、空态「继续上次」）只显示主名，
// 不显示视频扩展名——同一屏里有的带 .mp4 有的不带，看起来像两份数据。
//
// 只剥「确实是视频扩展名」的后缀：`S01E01.1080p` 这种名字里的点必须留着，
// 所以按白名单判断，而不是 `lastIndexOf(".")` 一刀切。
var videoSuffixes = ["mp4", "mkv", "avi", "mov", "webm", "ts", "m2ts",
                     "flv", "wmv", "mpg", "mpeg", "m4v", "3gp", "ogv",
                     "rmvb", "m3u8", "iso"]

// name 可能是纯文件名，也可能是完整路径：两种都按「末段 + 白名单后缀」处理。
function displayName(value) {
    var raw = String(value || "")
    var cut = Math.max(raw.lastIndexOf("/"), raw.lastIndexOf("\\"))
    var base = cut >= 0 ? raw.slice(cut + 1) : raw
    var dot = base.lastIndexOf(".")
    if (dot <= 0)
        return base
    var suffix = base.slice(dot + 1).toLowerCase()
    return videoSuffixes.indexOf(suffix) >= 0 ? base.slice(0, dot) : base
}