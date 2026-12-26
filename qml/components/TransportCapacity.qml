import QtQuick
import "../tokens"

// 控制条容量账本：A / B / C 三布局共用一套「谁先收」的规则。
//
// 为什么单独一个组件：以前三份布局各写各的阈值，同一个「音轨」按钮在 A 里 620px 就出现、
// 在 C 里要 900px；判断基数还各不相同（A 用控制条自身宽度，B/C 用整窗宽度，C 的胶囊还
// 封顶 980）。结果是同一个窗口大小切主题，按钮凭空多出来或消失，用户得重新找。
//
// 现在只有一套规则，按「账本」算而不是按窗口宽度猜：
//   常驻（永远不收）：播放 / 后退 / 前进 / 静音 / 设置 / 全屏
//   依次收（后进先出）：倍速 → 画面比例 → 音量条 → 轨道三枚 → 媒体库/队列
//
// freeWidth 由各布局自己量：行宽 - 两侧内边距 - 常驻动作宽度 - 同行进度条的最小宽度。
// 不复用窗口宽度，因为 A 是双行（进度条独占一行的剩余宽度）、B 要给右侧检查器让位、
// C 的胶囊有封顶宽度，三者能用到的像素根本不是一回事。
QtObject {
    id: capacity

    // 行内已经被「常驻动作 + 进度条 + 边距」吃掉之后，还能花掉多少像素。
    property real freeWidth: 0
    property bool compact: false
    // 这皮肤的控制条要不要摆状态提示带。B 是「工作台」，右侧检查器本来就把
    // 音轨/字幕/解码三行常显在画面边上，控制条再摆一遍就是同一事实说两遍，
    // 还白占一个画幅按钮的钱。A/C 没有信息列，才需要这枚读数。
    property bool chips: true

    readonly property int iconCost: tokens.ctrlH + tokens.spaceM
    readonly property int volumeCost: tokens.transportVolumeW + tokens.spaceM
    readonly property int trackCost: tokens.ctrlH * 3 + tokens.spaceM * 3
    readonly property int panelCost: tokens.ctrlH * 2 + tokens.spaceM * 2
    // 状态提示带（T-30）：按「一枚」和「第二枚」分开点票。
    // 一枚的上限宽 ≈ "音轨 2/12"（78）+ 左右内边距（26）；第二枚只用再加
    // 一枚"软解"（62）+ 缝（4）= 66。按两张一次性付 176 的话，中等宽度窗口会
    // 为一枚付掉两枚的钱，状态带整条被收掉——信息就白做了。
    // 它在账本里排在倍速之后、画幅/音量之前：状态是「读数」，比再点开一个菜单更值钱；
    // 画幅还有右键菜单、音量还有静音键与滚轮可以退。
    // 注意这里只扣一次——各布局的 freeWidth 是「余额」，状态带从余额里花，
    // 不许再往 permanentWidth 里预扣一遍（那会双重收费，B 皮肤直接把状态带挤没）。
    readonly property int statusCost: 104
    readonly property int statusMoreCost: 66

    // 依次点票：每一档都只在「付得起」时才出现，且下一档只看剩下的钱。
    readonly property bool showSpeed: !compact && freeWidth >= iconCost
    readonly property real afterSpeed: freeWidth - (showSpeed ? iconCost : 0)
    readonly property bool showStatus: !compact && chips && afterSpeed >= statusCost
    readonly property real afterStatus: afterSpeed - (showStatus ? statusCost : 0)
    // 第二枚状态胶囊：付得起就多显示一枚，付不起就只留最要紧的那一枚。
    readonly property bool showStatusTwo: showStatus && afterStatus >= statusMoreCost
    readonly property real afterStatusTwo: afterStatus - (showStatusTwo ? statusMoreCost : 0)
    readonly property bool showAspect: !compact && afterStatusTwo >= iconCost
    readonly property real afterAspect: afterStatusTwo - (showAspect ? iconCost : 0)
    readonly property bool showVolume: !compact && afterAspect >= volumeCost
    readonly property real afterVolume: afterAspect - (showVolume ? volumeCost : 0)
    readonly property bool showTracks: !compact && afterVolume >= trackCost
    readonly property real afterTracks: afterVolume - (showTracks ? trackCost : 0)
    readonly property bool showPanels: !compact && afterTracks >= panelCost

    // Tokens 是 QtObject（没有默认属性），只能作为属性值实例化，不能当子项挂。
    readonly property Tokens tokens: Tokens {}
}