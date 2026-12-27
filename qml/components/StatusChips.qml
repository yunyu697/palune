import QtQuick
import QtQuick.Controls.Basic
import "../tokens"

// 状态提示带（4.5.0 / T-30）。
//
// 解决的问题：控制条上的音轨/字幕/解码此前只有 hover 提示和点开菜单两条路，用户
// 得先「点开看看」才知道现在是什么状态——本产品「比 mpv 好用」的一部分就在这里：
// 该说的状态直接摆在条上，不用说。
//
// 两条设计约束（判据写在实现里，而不是靠自觉）：
//   1. 只显示「非默认」。倍速 1x、字幕开着、硬解正常这些默认态一个字都不显示，
//      否则常驻四五枚胶囊，等于把控制条变成仪表盘，比不说更吵。
//   2. 数据只从 playerState 取，不读 player.xxx。哪个状态算「非默认」由 C++
//      的 PlayerState::chipKeys() 一处定义，这个组件只翻文案、只派发动作。
//
// 显示不下就不出现：容量由 TransportCapacity 的 showStatus 一票决定，宽度不够时
// 这些信息退回图标 hover 提示，不挤掉任何按钮。
Row {
    id: root

    // 最多两枚：三枚就开始跟「播放/后退/前进」抢眼睛。上限由容量账本给（付得起第二枚
    // 才给 2），组件自己只负责"不超过它、也不超过 2"。
    property int maxChips: 2
    readonly property int chipLimit: Math.min(2, Math.max(1, maxChips))
    // slice() 而不是让 model 直接等于 QStringList：QML 里 QStringList 是只读序列，
    // 只有转成 JS 数组才能截断。
    readonly property var keys: (typeof playerState !== "undefined" && playerState.hasFile)
                               ? playerState.chipKeys.slice(0, chipLimit) : []
    visible: keys.length > 0
    spacing: tokens.spaceS

    function textOf(key) {
        if (key === "abLoop")
            return qsTr("A-B 循环")
        if (key === "subtitleOff")
            return qsTr("字幕关")
        if (key === "audioAlt")
            return qsTr("音轨 %1/%2").arg(playerState.audioTrackIndex).arg(playerState.audioTrackCount)
        if (key === "softDecode")
            return qsTr("软解")
        return ""
    }

    // 提示语：胶囊本身很短，说清「点它会发生什么」。
    function hintOf(key) {
        if (key === "abLoop")
            return qsTr("正在 A-B 区间内循环，点击取消")
        if (key === "subtitleOff")
            return qsTr("有 %1 条字幕但没显示，点击打开").arg(playerState.subtitleTrackCount)
        if (key === "audioAlt")
            return qsTr("当前是第 %1 条音轨（共 %2 条），点击切换")
                   .arg(playerState.audioTrackIndex).arg(playerState.audioTrackCount)
        if (key === "softDecode")
            return qsTr("这条片源未启用硬解，点击打开设置")
        return ""
    }

    // 点哪儿去哪：字幕就地开关（最快），音轨进菜单选，解码进设置查。
    function run(key) {
        if (key === "abLoop")
            win.action("abLoopClear")
        else if (key === "subtitleOff")
            win.action("toggleSubtitle")
        else if (key === "audioAlt")
            win.action("showAudioMenu")
        else if (key === "softDecode")
            win.action("openSettings")
    }

    Repeater {
        model: root.keys

        delegate: PillButton {
            required property string modelData
            label: root.textOf(modelData)
            onClicked: root.run(modelData)

            ToolTip.visible: hovered
            ToolTip.delay: 500
            ToolTip.text: root.hintOf(modelData)
        }
    }
}