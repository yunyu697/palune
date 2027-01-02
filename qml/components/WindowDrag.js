.pragma library

// 非控件区拖窗的纯逻辑（T-102），QML 与单测共用这一份，不各写一套阈值。
//
// 为什么不在 onPressed 直接 startSystemMove：
// 视频区左键单击还要负责播放/暂停、双击全屏、右键菜单、滚轮调音量。
// 按下就进系统移动循环会把单击/双击吞掉。这里按下只记基线，
// 移动超过系统拖动阈值（WindowController.startDragDistance → QStyleHints）
// 才真正进入系统移动；未过阈值的轻点仍走原来的点击语义。
function shouldBegin(armed, pressed, started, fullscreen, x, y, pressX, pressY, threshold) {
    if (!armed || !pressed || started || fullscreen)
        return false
    const limit = threshold > 0 ? threshold : 6
    return Math.abs(x - pressX) >= limit || Math.abs(y - pressY) >= limit
}
