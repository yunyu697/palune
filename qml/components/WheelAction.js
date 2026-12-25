.pragma library

// 滚轮语义只有一份（4.3.0）。
// 4.3.0 之前这份逻辑只写在 Main.qml 的画面 MouseArea 里；媒体库覆盖面板打开时
// 左缘露出的 1/10 也要能滚轮调音量/进度，抄一份就是第二个写者，
// 所以抽成这个库，画面与媒体库露出区都调它。
// 返回 "" 表示这一个滚轮事件不需要动作（没有文件在播）。
function apply(wheel, win, prefs) {
    if (!win)
        return
    // Ctrl+滚轮固定 +10/-10 秒：有意不跟 wheelInverted，也不跟 wheelSeekStepSec 走。
    if (wheel.modifiers & Qt.ControlModifier) {
        win.action("seekBy", wheel.angleDelta.y > 0 ? 10 : -10)
        return
    }
    const p = prefs || null
    const inverted = p ? p.wheelInverted : false
    const delta = inverted ? -wheel.angleDelta.y : wheel.angleDelta.y
    const wheelAction = p ? p.wheelAction : "volume"
    if (wheelAction === "seek") {
        const seekStep = p ? p.wheelSeekStepSec : 10
        win.action("seekBy", (delta / 120) * seekStep)
    } else {
        const step = p ? p.wheelVolumeStep : 5
        win.action("volumeBy", (delta / 120) * step)
    }
}