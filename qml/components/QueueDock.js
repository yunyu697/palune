.pragma library

// 播放列表（队列）的「开关 + 抽屉」判据（4.9.0 T-105）。
//
// 为什么单独一个文件：这套逻辑有三个输入（开关位、面板悬停、右缘热区悬停）加一个时间窗，
// 状态组合是 2×2×2×2 = 16 面。写在 Main.qml 的 binding 里就只能靠开窗口手动试，
// 而它的故障形态恰好都是「某一种组合下不出现」——试不出来。放这里之后单测能穷举，
// 机侧探针也读同一份函数，不存在「测试台一套、真机另一套」。
//
// 术语（与界面文案对齐）：
//   pinned = 控制栏「播放队列」按钮的开关位。开着 = 「显示」，关着 = 「隐藏」。
//   open   = 面板此刻在不在屏幕上。开关开着时它仍会随指针进出而收放，所以两者不是一回事。

// 右缘热区的可用段最小高度：低于这个值就当这条热区不存在。
// 矮窗里标题栏与控制条两条带已经吃掉大半个右缘，剩下一小条热区会变成「鼠标路过就弹面板」的陷阱。
var EDGE_MIN_HEIGHT = 120

// 刚被唤出后的保护窗。指针从热区往里走、或者面板出场动画还在跑的时候，
// 面板自己还没接到悬停事件；没有这个窗，700ms 计时器会在指针到达之前就把面板收掉，
// 用户看到的是「碰一下右缘，面板闪了一下」。
var EDGE_GRACE_MS = 400

// 右缘热区几何：上端让开标题栏带（topInset），下端让开控制条带（bottomInset）。
// 「让开」而不是「盖在上面」是 T-106 的优先级要求在这一处的落地：顶/底两条带已经被
// chrome 的热区占着，右侧热区伸进去就会一次唤出两样东西。
// 返回 {top, height}；窗口太矮（height < minHeight）时返回 null，热区不生效。
function edgeBand(winHeight, topInset, bottomInset, minHeight) {
    const min = (minHeight === undefined) ? EDGE_MIN_HEIGHT : minHeight
    const height = winHeight - topInset - bottomInset
    if (!(height >= min))
        return null
    return { top: topInset, height: height }
}

// 「面板此刻该不该在」。
//   pinned = false（开关在「隐藏」）：不自动显示。自动显示的唯一出口被关掉，
//     面板只能由按钮/菜单显式打开，而且打开后也不会因为指针靠近右缘再自己出来。
//   pinned = true（开关在「显示」）：指针在面板上、在右缘热区里、键盘焦点在面板内、
//     刚唤出未满保护窗、或者仍在「显式打开后的停留窗」里——任一成立就显示；
//     全都不成立时由调用方按延迟收起。
//
// stickyUntil 是给「显式打开」用的：点按钮那一刻指针必然在底部的按钮上，不在面板也不在右缘，
// 没有这个窗的话面板会在 700ms 后被自己的规则收掉——用户看到的是「点了按钮，面板闪一下就没了」。
// 它不是「永远钉住」：指针进过面板就清零，或到点自动失效，之后照常跟指针走。
function shouldShow(scene) {
    if (!scene.pinned)
        return false
    if (scene.stickyUntil > 0 && scene.nowMs < scene.stickyUntil)
        return true
    if (scene.panelHovered || scene.edgeHovered || scene.focusInPanel)
        return true
    if (scene.revealedAt > 0 && (scene.nowMs - scene.revealedAt) < EDGE_GRACE_MS)
        return true
    return false
}

// 按钮语义：只翻开关位。以前同一个按钮既当「打开」又当「关闭」（openPanel 的 toggle 分支），
// 面板被自动收起之后按钮却还亮着，点一下变成「再开一次」而不是「关掉」——开关位和显示态
// 搅在一起，用户读不出它在表达什么。
function toggled(pinned) {
    return !pinned
}
