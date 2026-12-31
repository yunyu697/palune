import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../tokens"

// 低频动作的溢出菜单（4.6.0 / T-53）。
//
// 为什么要有它：控制条是「看着片子随手点」的地方，只能留给每集都会用几次的动作
// （播放 / 前后 10 秒 / 上一集下一集 / 跳片头 / 音量 / 音轨 / 字幕）。章节、画面比例、
// A-B 循环、书签属于「换一种看法」而不是「继续看下去」，各占一枚图标就把追剧动线挤没了。
// 三套皮肤共用这一个组件：同一菜单项在三皮肤里必须同序、同名、同来源。
//
// 与 T-58 的关系：A-B 循环搬进菜单后，「正在循环」不能只在菜单里说——按钮本身在循环
// 激活时点亮（active），状态带还会多一枚「A-B 循环」胶囊（点它即取消）；菜单项在激活态
// 改文案为「取消 A-B 循环」。三处出口，同一份真值（playerState.abLoopActive / player.abLoopA|B）。
Item {
    id: root

    // A / B / C 三布局各自传自己的图标目录，组件不猜皮肤。
    property string iconBase: ""
    // 容量账本给的显示许可（宽度不够时整枚收起，各项仍可从右键菜单进入）。
    property bool visibleWhen: true
    // 章节项：B 皮肤右侧检查器已常显章节读数时不重复，由布局传 false。
    property bool showChapters: true
    // 书签项。
    property bool showBookmarks: true
    // 菜单要再抬高多少：B 皮肤的控制条是两行（技术条 + 走带），按钮挂在下面那行，
    // 只抬 -height-spaceS 会把菜单压到技术条上，把刚读到的码率/帧率盖掉。
    // 由布局传自己「按钮顶到条顶」的高度，组件不猜皮肤行数。
    property int riseExtra: 0

    implicitWidth: button.implicitWidth
    implicitHeight: button.implicitHeight
    visible: visibleWhen

    readonly property QtObject tokens: Tokens

    readonly property bool abActive: typeof playerState !== "undefined" && playerState.abLoopActive
    readonly property string aspectText: {
        const v = String(player.aspectRatio || "")
        return (v === "" || v === "auto") ? qsTr("自动") : v
    }

    // 时间码短格式（mm:ss）：菜单行只有一行宽，不摆毫秒也不摆小时。
    function timeShort(seconds) {
        const v = Number(seconds)
        if (!isFinite(v) || v < 0)
            return "--:--"
        const total = Math.floor(v)
        const m = Math.floor(total / 60)
        const s = total % 60
        return (m < 10 ? "0" : "") + m + ":" + (s < 10 ? "0" : "") + s
    }

    IconButton {
        id: button
        anchors.fill: parent
        label: qsTr("更多：章节 / 画面比例 / A-B 循环")
        icon: root.iconBase + "more.svg"
        // 循环进行中点亮：这是控制条上「现在处于 A-B 循环」的第一眼信号。
        active: root.abActive
        // 故意不写 actionId：它只展开本地菜单，不派发任何命令，登记成 actionId 就得
        // 先往 capabilities.tsv 造一条不存在的命令（命令面板会多出一个假动作）。
        onClicked: overflow.open()
    }

    Popup {
        id: overflow
        parent: root
        width: tokens.aspectMenuW
        // 与画面比例菜单同宽：两个菜单都挂在控制条同一处，宽度不同会显得像两套控件。
        // 160（倍速菜单宽）实测把「设置 A-B 循环」与右侧值挤成一行糊字，见 4.6.0 取证。
        // 控制条贴在窗口底部，一律向上弹：向下弹会被窗口下缘裁掉。
        x: root.width - width
        y: -height - tokens.spaceS - root.riseExtra
        padding: tokens.spaceS
        modal: true
        dim: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: tokens.layerPopover
            radius: tokens.radiusM
            border.width: tokens.stroke
            border.color: tokens.border
        }

        contentItem: ColumnLayout {
            width: overflow.availableWidth
            spacing: tokens.spaceHair

            TransportOverflowRow {
                visible: root.showChapters
                name: qsTr("章节")
                value: player.chapters.length > 0 ? qsTr("%1 个").arg(player.chapters.length) : qsTr("无")
                highlighted: player.chapters.length > 0
                onActivated: {
                    overflow.close()
                    win.action("showChapterMenu")
                }
            }
            TransportOverflowRow {
                name: qsTr("画面比例")
                value: root.aspectText
                highlighted: root.aspectText !== qsTr("自动")
                onActivated: {
                    overflow.close()
                    win.action("showAspectMenu")
                }
            }
            TransportOverflowRow {
                name: root.abActive ? qsTr("取消 A-B 循环") : qsTr("设置 A-B 循环")
                value: root.abActive
                       ? root.timeShort(player.abLoopA) + " → " + root.timeShort(player.abLoopB)
                       : qsTr("未设置")
                highlighted: root.abActive
                onActivated: {
                    overflow.close()
                    win.action(root.abActive ? "abLoopClear" : "abLoopCycle")
                }
            }
            TransportOverflowRow {
                // 只在 A-B 已设好时出现：没设两点时这一行点了只会弹「先设 A、B」，
                // 与其放一条按下去就报错的入口，不如让菜单跟着状态长出来。
                visible: root.abActive
                name: qsTr("导出 A-B 片段")
                // 时长与上一行端点取同一口径：先把两个端点各自 floor 成显示值再相减。
                // 直接对差值 floor 会出现「00:04 → 00:06」却「00:01」的自相矛盾（4.6.1 取证）。
                // 不足 1 秒按 1 秒显示：下限 0.5 秒即可导出，写 00:00 等于说这段不存在。
                value: root.abActive
                       ? root.timeShort(Math.max(1, Math.floor(player.abLoopB) - Math.floor(player.abLoopA)))
                       : qsTr("未设置")
                onActivated: {
                    overflow.close()
                    win.action("exportAbSegment")
                }
            }
            TransportOverflowRow {
                visible: root.showBookmarks
                name: qsTr("书签")
                // 只写键位：这一行的右值放不下「B 记 / Ctrl+B 看」，实测会挤到一起。
                // 记/看的分工由右键菜单与 OSD 说明，菜单里只给「怎么调出来」。
                value: qsTr("Ctrl+B")
                onActivated: {
                    overflow.close()
                    win.action("showBookmarks")
                }
            }
        }
    }

    // 走查钩子（PALUNE_SHOT_PIN=overflow）：弹出层不点开就拍不到，鼠标不进的时候
    // 由这个钩子替用户点一下，取证脚本才能截到菜单本体（而不是只截到那枚按钮）。
    Timer {
        interval: 1500
        running: typeof win !== "undefined" && win.shotPin("overflow")
        onTriggered: overflow.open()
    }
}
