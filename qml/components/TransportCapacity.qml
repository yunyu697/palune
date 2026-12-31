import QtQuick
import "../tokens"

// 控制条容量账本：A / B / C 三布局共用一套「谁先收」的规则。
//
// 为什么单独一个组件：以前三份布局各写各的阈值，同一个「音轨」按钮在 A 里 620px 就出现、
// 在 C 里要 900px；判断基数还各不相同（A 用控制条自身宽度，B/C 用整窗宽度，C 的胶囊还
// 封顶 980）。结果是同一个窗口大小切主题，按钮凭空多出来或消失，用户得重新找。
//
// 现在只有一套规则，按「账本」算而不是按窗口宽度猜：
//   常驻（永远不收）：播放 / 后退 / 前进 / 上一集 / 下一集 / 跳片头 / 静音 / 溢出菜单 / 设置 / 全屏
//   依次收（后进先出）：倍速 → 状态带 → 面板入口（媒体库/队列）→ 音轨/字幕 → 音量条
//
// 4.6.0（T-53）改了收票顺序，理由：
//   1. 追剧三枚（上一集/下一集/跳片头）与溢出菜单占了 160px 常驻成本，同宽度下
//      4.5.0 能显示的按钮装不下了。1600×900 实测 A/C 的「媒体库」入口整枚消失——
//      那是产品的主入口，比音轨/字幕更不该先收（后者右键菜单与快捷键都到得了）。
//   2. 因此把面板入口提到音轨/字幕之前，音量条放到最后（静音键常驻、滚轮可调音量，
//      音量条是这条链上最可退的一档）。
//   3. 状态带只在真的有事可说时才计票（chipsActive）：4.5.0 对「没有任何非默认状态」
//      的普通片源也白扣 104px，等于凭空少一枚按钮。
// 4.6.0（T-53）：画面比例、章节、A-B 循环、书签搬进溢出菜单后，账本里不再有「画面比例」
// 这一档——留着它会让每个皮肤白扣一枚图标的预算。
//
// freeWidth 由各布局自己量：行宽 - 两侧内边距 - 常驻动作宽度 - 同行进度条的最小宽度。
// 不复用窗口宽度，因为 A 是双行（进度条独占一行的剩余宽度）、B 要给右侧检查器让位、
// C 的胶囊有封顶宽度，三者能用到的像素根本不是一回事。
QtObject {
    id: capacity

    // 行内已经被「常驻动作 + 进度条 + 边距」吃掉之后，还能花掉多少像素。
    property real freeWidth: 0
    property bool compact: false
    // 控制条要不要摆状态提示带。A/C 都是浮条，没有右侧常驻信息列，
    // 音轨/字幕/解码只在控制条上露一次，这枚读数才留得下。
    property bool chips: true
    // 状态带这一刻有没有内容（playerState.chipKeys 非空）。
    // 没有内容就不该计票：4.5.0 对普通片源也白扣 104px，等于凭空少一枚按钮。
    property bool chipsActive: true
    // 媒体库入口是否真的存在（T-120 账本按实际按钮计费）：关掉媒体库能力时不该再扣这一枚。
    property bool libraryAvailable: true

    readonly property int iconCost: tokens.ctrlH + tokens.spaceM

    // 常驻动作的成本——永远不收的那几枚。4.6.0（T-53）起收拢到这里一处：
    // 此前 A/B/C 三份布局各写一遍同一个公式，加一枚常驻键要改三处、漏一处就是
    // 「某个皮肤多出一枚看不见的按钮、进度条被压窄」。
    // 常驻 10 枚 = 播放（大一号）+ 后退 / 前进 / 上一集 / 下一集 / 跳片头 / 静音 /
    // 溢出菜单 / 设置 / 全屏，间距比枚数多一个。
    readonly property int permanentSmallCount: 9
    readonly property int permanentCost: (tokens.ctrlH + 8) + tokens.ctrlH * permanentSmallCount
                                          + tokens.spaceM * (permanentSmallCount + 1)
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
    readonly property bool showStatus: !compact && chips && chipsActive && afterSpeed >= statusCost
    readonly property real afterStatus: afterSpeed - (showStatus ? statusCost : 0)
    // 第二枚状态胶囊：付得起就多显示一枚，付不起就只留最要紧的那一枚。
    readonly property bool showStatusTwo: showStatus && afterStatus >= statusMoreCost
    readonly property real afterStatusTwo: afterStatus - (showStatusTwo ? statusMoreCost : 0)
    // 面板入口（媒体库/队列）逐枚计费（T-120）：媒体库关闭时把这一枚的钱还给后面的轨道/音量；
    // 队列无权关闭，始终计费。showPanels 保留为「至少一枚在」的聚合名。
    readonly property bool showLibrary: !compact && libraryAvailable && afterStatusTwo >= iconCost
    readonly property real afterLibrary: afterStatusTwo - (showLibrary ? iconCost : 0)
    readonly property bool showQueue: !compact && afterLibrary >= iconCost
    readonly property bool showPanels: showLibrary || showQueue
    readonly property real afterPanels: afterLibrary - (showQueue ? iconCost : 0)
    readonly property bool showTracks: !compact && afterPanels >= trackCost
    readonly property real afterTracks: afterPanels - (showTracks ? trackCost : 0)
    readonly property bool showVolume: !compact && afterTracks >= volumeCost

    // Tokens 是 QtObject（没有默认属性），只能作为属性值实例化，不能当子项挂。
    readonly property QtObject tokens: Tokens
}
