import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"
import "../components/Dock.js" as Dock
import "../tokens"

ColumnLayout {
    id: mousePage
    // T-122：本页独立成文件按页懒加载，root 由 SettingsPanel Loader 传入。
    property var hostPanel: null
    property real hostWidth: 0
    readonly property Tokens tokens: Tokens
    width: hostWidth
    // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
    // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
    spacing: tokens.spaceM

    Text { text: qsTr("鼠标"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    Text {
        text: qsTr("作用在画面上（控制条与面板上的点击不受影响）。每一项都是点一下即生效，不需要确认。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    // 3.1：十行平铺改成四段（点击 / 滚轮 / 侧键与菜单 / 控制条）。
    // 页级标题之下再分一层小组标题，找「滚轮方向」不用从头数。
    SettingGroupHead { title: qsTr("点击") }
    SettingRow {
        label: qsTr("单击")
        hint: qsTr("会等满系统的双击间隔（本机约 %1 ms）再执行，这样双击不会被当成两次单击")
              .arg(prefs.doubleClickIntervalMs)
        tech: "[mouse] clickAction"
        SettingSegments {
            slotWidth: 280
            current: prefs.clickAction
            options: [
                { label: qsTr("播放 / 暂停"), value: "playPause" },
                { label: qsTr("不响应"), value: "none" }
            ]
            onPicked: function (v) { prefs.clickAction = v }
        }
    }
    SettingRow {
        label: qsTr("双击")
        hint: qsTr("双击会撤销挂起的单击，只执行这里选的动作")
        tech: "[mouse] doubleClickAction"
        SettingSegments {
            slotWidth: 280
            current: prefs.doubleClickAction
            options: [
                { label: qsTr("全屏 / 还原"), value: "fullscreen" },
                { label: qsTr("播放 / 暂停"), value: "playPause" },
                { label: qsTr("不响应"), value: "none" }
            ]
            onPicked: function (v) { prefs.doubleClickAction = v }
        }
    }

    SettingGroupHead { title: qsTr("滚轮") }
    SettingRow {
        label: qsTr("滚轮")
        hint: qsTr("Ctrl + 滚轮始终是前后跳 10 秒，方向与步长都不受本页影响")
        tech: "[mouse] wheelAction"
        SettingSegments {
            slotWidth: 280
            current: prefs.wheelAction
            options: [
                { label: qsTr("音量"), value: "volume" },
                { label: qsTr("进度"), value: "seek" }
            ]
            onPicked: function (v) { prefs.wheelAction = v }
        }
    }
    SettingRow {
        label: qsTr("滚轮方向")
        hint: qsTr("反向＝上滚减小、下滚增大。只改画面上的滚轮，不碰系统设置")
        tech: "[mouse] wheelInverted"
        SettingSegments {
            slotWidth: 280
            current: prefs.wheelInverted
            options: [
                { label: qsTr("标准"), value: false },
                { label: qsTr("反向"), value: true }
            ]
            onPicked: function (v) { prefs.wheelInverted = v }
        }
    }
    SettingRow {
        label: qsTr("滚轮音量步长")
        visible: prefs.wheelAction === "volume"
        hint: qsTr("每一格滚轮改变的音量百分比")
        tech: "[mouse] wheelVolumeStep"
        SettingSegments {
            slotWidth: 280
            current: prefs.wheelVolumeStep
            options: [
                { label: "1%", value: 1 },
                { label: "2%", value: 2 },
                { label: "5%", value: 5 }
            ]
            onPicked: function (v) { prefs.wheelVolumeStep = v }
        }
    }
    SettingRow {
        label: qsTr("滚轮进度步长")
        visible: prefs.wheelAction === "seek"
        hint: qsTr("每一格滚轮跳多少秒；Ctrl + 滚轮不受这一项影响，固定 10 秒")
        tech: "[mouse] wheelSeekStepSec"
        SettingSegments {
            slotWidth: 280
            current: prefs.wheelSeekStepSec
            options: [
                { label: qsTr("3 秒"), value: 3 },
                { label: qsTr("5 秒"), value: 5 },
                { label: qsTr("10 秒"), value: 10 }
            ]
            onPicked: function (v) { prefs.wheelSeekStepSec = v }
        }
    }

    SettingGroupHead { title: qsTr("侧键与菜单") }
    SettingRow {
        label: qsTr("鼠标侧键")
        hint: qsTr("后退键执行所选动作，前进键执行相反的那个（上一集 / 下一集互换）")
        tech: "[mouse] sideButtonAction"
        SettingSegments {
            slotWidth: 280
            current: prefs.sideButtonAction
            options: [
                { label: qsTr("上一集 / 下一集"), value: "prevEpisode" },
                { label: qsTr("不响应"), value: "none" }
            ]
            onPicked: function (v) { prefs.sideButtonAction = v }
        }
    }
    SettingRow {
        label: qsTr("右键打开菜单")
        hint: qsTr("关闭后右键不弹菜单，适合把右键留给系统手势或录制工具")
        tech: "[mouse] contextMenuOnRightClick"
        SettingSwitch {
            checked: prefs.contextMenuOnRightClick
            onToggled: function (v) { prefs.contextMenuOnRightClick = v }
        }
    }

    // 控制条两项跟「鼠标划到哪、停多久」直接相关，从通用页搬到这里：
    // 原来按外观归类，结果「鼠标划上去控制条不出现」要去外观页找答案。
    SettingGroupHead { title: qsTr("控制条") }
    SettingRow {
        label: qsTr("唤出")
        hint: qsTr("鼠标进底部热区或顶部那一条后，等这么久再点亮控制条与右上三键。调长可以避免路过时闪一下；0＝立刻")
        tech: "[ui] chromeRevealDelayMs = 0 / 150 / 300"
        SettingSegments {
            slotWidth: 280
            current: prefs.chromeRevealDelayMs
            options: [
                { label: qsTr("立刻"), value: 0 },
                { label: qsTr("150 ms"), value: 150 },
                { label: qsTr("300 ms"), value: 300 }
            ]
            onPicked: function (v) { prefs.chromeRevealDelayMs = v }
        }
    }
    SettingRow {
        label: qsTr("自动隐藏")
        hint: qsTr("播放中鼠标离开热区后多久收起控制条；常显＝一直留着（暂停时本来就常显）")
        tech: "[ui] chromeAutoHide = 2.5s / 5s / 10s / never"
        SettingSegments {
            slotWidth: 280
            current: prefs.chromeAutoHide
            options: [
                { label: qsTr("2.5 秒"), value: "2.5s" },
                { label: qsTr("5 秒"), value: "5s" },
                { label: qsTr("10 秒"), value: "10s" },
                { label: qsTr("常显"), value: "never" }
            ]
            onPicked: function (v) { prefs.chromeAutoHide = v }
        }
    }

    Item { Layout.fillHeight: true }
}
