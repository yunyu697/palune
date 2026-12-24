import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import "../../../qml/components"
import "../../../qml/tokens"

// 3.1.0 设置页设计稿的稿侧渲染台：只搭「设置窗内容区」这一块，用真实 SettingRow / SettingSegments，
// 逐张 grabToImage 存 PNG。走 qml.exe 跑，不进正式构建（tools/ 不被门禁扫、也不进 qrc）。
// 用法：qml.exe tools/qa/settings/main.qml
Window {
    id: win
    width: 900
    height: 1100
    visible: true
    color: tokens.layerSolid
    title: "Palune settings preview 3.1.0"

    QtObject {
        id: prefs
        property bool darkAppearance: true
        property string fontTier: "standard"
        property string motionTier: "full"
        property string chromeAutoHide: "2.5s"
        property string chromeStyle: "tinted"
        property real chromeOpacity: 0.92
        property string accentSeed: ""
        property string queueDockWidthTier: "standard"
    }

    Tokens { id: tokens }

    readonly property string outDir: "D:/palune-design310/"

    function card(title, subtitle) {
        return cardComponent.createObject(win, { "titleText": title, "subtitleText": subtitle })
    }

    Component {
        id: cardComponent
        Rectangle {
            id: cardRoot
            property string titleText: ""
            property string subtitleText: ""
            width: 760
            height: content.implicitHeight + tokens.spaceXL * 2
            radius: tokens.radiusL
            color: tokens.layerCard
            border.width: tokens.stroke
            border.color: tokens.border

            ColumnLayout {
                id: content
                x: tokens.spaceXL
                y: tokens.spaceXL
                width: cardRoot.width - tokens.spaceXL * 2
                spacing: tokens.spaceM

                Text {
                    text: cardRoot.titleText
                    color: tokens.text
                    font.pixelSize: tokens.fontSubtitle
                    font.weight: Font.DemiBold
                }
                Text {
                    text: cardRoot.subtitleText
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                    wrapMode: Text.WordWrap
                    Layout.fillWidth: true
                }
                Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }

                // 占位：由调用方往里塞行
                ColumnLayout {
                    id: rows
                    Layout.fillWidth: true
                    spacing: tokens.spaceM
                }
            }
        }
    }

    // ---------- 稿 1：鼠标页（暗） ----------
    Rectangle {
        id: sheetMouseDark
        visible: false
        width: 800
        height: mouseDarkColumn.implicitHeight + tokens.spaceXL * 2
        color: tokens.layerSolid

        ColumnLayout {
            id: mouseDarkColumn
            x: tokens.spaceXL
            y: tokens.spaceXL
            width: 760
            spacing: tokens.spaceM

            Text { text: "鼠标"; color: tokens.text; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
            Text {
                text: "作用在画面上（控制条与面板上的点击不受影响）。每一项都是点一下即生效，不需要确认。"
                color: tokens.textMuted; font.pixelSize: tokens.fontSmall
                wrapMode: Text.WordWrap; Layout.fillWidth: true
            }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }

            SettingRow {
                label: "单击"
                hint: "会等满双击间隔再执行，这样双击不会被当成两次单击"
                tech: "[mouse] clickAction"
                SettingSegments {
                    current: "playPause"
                    options: [{ label: "播放 / 暂停", value: "playPause" }, { label: "不响应", value: "none" }]
                }
            }
            SettingRow {
                label: "双击"
                hint: "双击会撤销挂起的单击，只执行这里选的动作"
                tech: "[mouse] doubleClickAction"
                SettingSegments {
                    current: "fullscreen"
                    options: [{ label: "全屏 / 还原", value: "fullscreen" }, { label: "播放 / 暂停", value: "playPause" }, { label: "不响应", value: "none" }]
                }
            }
            SettingRow {
                label: "双击间隔"
                hint: "两次点击间隔小于这个值才算双击；调短更跟手，调长更宽容"
                tech: "[mouse] doubleClickIntervalMs"
                SettingSegments {
                    current: "system"
                    options: [{ label: "跟随系统", value: "system" }, { label: "250", value: 250 }, { label: "350", value: 350 }, { label: "500", value: 500 }]
                }
            }
            SettingRow {
                label: "滚轮"
                hint: "Ctrl + 滚轮始终是前后跳 10 秒，不受本行影响"
                tech: "[mouse] wheelAction"
                SettingSegments {
                    current: "volume"
                    options: [{ label: "音量", value: "volume" }, { label: "进度", value: "seek" }]
                }
            }
            SettingRow {
                label: "滚轮方向"
                hint: "反向只改画面上的滚轮，不改系统设置"
                tech: "[mouse] wheelInverted"
                SettingSegments {
                    current: "normal"
                    options: [{ label: "标准", value: "normal" }, { label: "反向", value: "inverted" }]
                }
            }
            SettingRow {
                label: "滚轮音量步长"
                hint: "每一格滚轮改变的音量百分比"
                tech: "[mouse] wheelVolumeStep"
                SettingSegments {
                    current: 5
                    options: [{ label: "1%", value: 1 }, { label: "2%", value: 2 }, { label: "5%", value: 5 }]
                }
            }
            SettingRow {
                label: "鼠标侧键"
                hint: "后退键执行所选动作，前进键执行相反的那个（上一集 / 下一集互换）"
                tech: "[mouse] sideButtonAction"
                SettingSegments {
                    current: "prevEpisode"
                    options: [{ label: "上一集 / 下一集", value: "prevEpisode" }, { label: "不响应", value: "none" }]
                }
            }
            SettingRow {
                label: "右键打开菜单"
                hint: "关闭后右键不弹菜单，适合把右键留给系统手势或录制工具"
                tech: "[mouse] contextMenuOnRightClick"
                SettingSegments {
                    current: "on"
                    options: [{ label: "开", value: "on" }, { label: "关", value: "off" }]
                }
            }
            SettingRow {
                label: "控制条唤出"
                hint: "鼠标移到画面下缘或右上角后的等待时间；调短更灵敏，调长不容易误触"
                tech: "[mouse] chromeRevealDelayMs"
                SettingSegments {
                    current: 0
                    options: [{ label: "立刻", value: 0 }, { label: "150 ms", value: 150 }, { label: "300 ms", value: 300 }]
                }
            }
            SettingRow {
                label: "控制条自动隐藏"
                hint: "鼠标离开后多久收起；读字幕、看细节时调长一点"
                tech: "[mouse] chromeHideDelayMs"
                SettingSegments {
                    current: 2500
                    options: [{ label: "1.5 s", value: 1500 }, { label: "2.5 s", value: 2500 }, { label: "4 s", value: 4000 }, { label: "不隐藏", value: -1 }]
                }
            }
        }
    }

    // ---------- 稿 2：鼠标页（浅） ----------
    Rectangle {
        id: sheetMouseLight
        visible: false
        width: 800
        height: mouseLightColumn.implicitHeight + tokens.spaceXL * 2
        color: tokens.layerSolid

        ColumnLayout {
            id: mouseLightColumn
            x: tokens.spaceXL
            y: tokens.spaceXL
            width: 760
            spacing: tokens.spaceM

            Text { text: "鼠标"; color: tokens.text; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
            Text {
                text: "作用在画面上（控制条与面板上的点击不受影响）。每一项都是点一下即生效，不需要确认。"
                color: tokens.textMuted; font.pixelSize: tokens.fontSmall
                wrapMode: Text.WordWrap; Layout.fillWidth: true
            }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }

            SettingRow {
                label: "单击"
                tech: "[mouse] clickAction"
                SettingSegments {
                    current: "playPause"
                    options: [{ label: "播放 / 暂停", value: "playPause" }, { label: "不响应", value: "none" }]
                }
            }
            SettingRow {
                label: "双击"
                tech: "[mouse] doubleClickAction"
                SettingSegments {
                    current: "fullscreen"
                    options: [{ label: "全屏 / 还原", value: "fullscreen" }, { label: "播放 / 暂停", value: "playPause" }, { label: "不响应", value: "none" }]
                }
            }
            SettingRow {
                label: "双击间隔"
                tech: "[mouse] doubleClickIntervalMs"
                SettingSegments {
                    current: "system"
                    options: [{ label: "跟随系统", value: "system" }, { label: "250", value: 250 }, { label: "350", value: 350 }, { label: "500", value: 500 }]
                }
            }
            SettingRow {
                label: "滚轮"
                tech: "[mouse] wheelAction"
                SettingSegments {
                    current: "seek"
                    options: [{ label: "音量", value: "volume" }, { label: "进度", value: "seek" }]
                }
            }
            SettingRow {
                label: "滚轮方向"
                tech: "[mouse] wheelInverted"
                SettingSegments {
                    current: "normal"
                    options: [{ label: "标准", value: "normal" }, { label: "反向", value: "inverted" }]
                }
            }
            SettingRow {
                label: "滚轮进度步长"
                tech: "[mouse] wheelSeekStepSec"
                SettingSegments {
                    current: 5
                    options: [{ label: "3 s", value: 3 }, { label: "5 s", value: 5 }, { label: "10 s", value: 10 }]
                }
            }
            SettingRow {
                label: "鼠标侧键"
                tech: "[mouse] sideButtonAction"
                SettingSegments {
                    current: "prevEpisode"
                    options: [{ label: "上一集 / 下一集", value: "prevEpisode" }, { label: "不响应", value: "none" }]
                }
            }
            SettingRow {
                label: "右键打开菜单"
                tech: "[mouse] contextMenuOnRightClick"
                SettingSegments {
                    current: "on"
                    options: [{ label: "开", value: "on" }, { label: "关", value: "off" }]
                }
            }
            SettingRow {
                label: "控制条唤出"
                tech: "[mouse] chromeRevealDelayMs"
                SettingSegments {
                    current: 0
                    options: [{ label: "立刻", value: 0 }, { label: "150 ms", value: 150 }, { label: "300 ms", value: 300 }]
                }
            }
            SettingRow {
                label: "控制条自动隐藏"
                tech: "[mouse] chromeHideDelayMs"
                SettingSegments {
                    current: 2500
                    options: [{ label: "1.5 s", value: 1500 }, { label: "2.5 s", value: 2500 }, { label: "4 s", value: 4000 }, { label: "不隐藏", value: -1 }]
                }
            }
        }
    }

    // ---------- 稿 3：播放页 OSD 区（暗） ----------
    Rectangle {
        id: sheetOsd
        visible: false
        width: 800
        height: osdColumn.implicitHeight + tokens.spaceXL * 2
        color: tokens.layerSolid

        ColumnLayout {
            id: osdColumn
            x: tokens.spaceXL
            y: tokens.spaceXL
            width: 760
            spacing: tokens.spaceM

            Text { text: "调整提示"; color: tokens.text; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
            Text {
                text: "音量和倍速变化时在画面上浮出一行读数（图标 + 轨道 + 数值）。"
                color: tokens.textMuted; font.pixelSize: tokens.fontSmall
                wrapMode: Text.WordWrap; Layout.fillWidth: true
            }
            Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: tokens.border }

            SettingRow {
                label: "显示调整提示"
                hint: "关闭后这些操作不再有任何浮层提示"
                tech: "[ui] osdEnabled"
                SettingSegments {
                    current: "on"
                    options: [{ label: "开", value: "on" }, { label: "关", value: "off" }]
                }
            }
            SettingRow {
                label: "出现位置"
                hint: "默认顶部居中——中心位置最容易压在画面主体上；底部档贴控制条上缘"
                tech: "[ui] osdPosition"
                SettingSegments {
                    current: "top"
                    options: [{ label: "顶部居中", value: "top" }, { label: "正中", value: "center" }, { label: "底部居中", value: "bottom" }]
                }
            }
            SettingRow {
                label: "宽度"
                hint: "小 / 标准 / 大；只影响读数型（带轨道的那种），动作型按文字自适应"
                tech: "[ui] osdSize"
                SettingSegments {
                    current: "standard"
                    options: [{ label: "小", value: "narrow" }, { label: "标准", value: "standard" }, { label: "大", value: "wide" }]
                }
            }
            SettingRow {
                label: "边距"
                hint: "顶部档离画面上缘、底部档离控制条的距离；贴边档最省画面，宽松档不压字幕"
                tech: "[ui] osdMargin"
                SettingSegments {
                    current: "standard"
                    options: [{ label: "贴边", value: "tight" }, { label: "标准", value: "standard" }, { label: "宽松", value: "loose" }]
                }
            }
        }
    }

    function shoot(item, name) {
        item.grabToImage(function (result) {
            result.saveToFile(win.outDir + name)
            console.log("saved " + name)
        }, Qt.size(item.width, item.height))
    }

    Timer {
        interval: 400
        running: true
        repeat: false
        onTriggered: {
            // 明暗由令牌层读 prefs.darkAppearance：逐张切换再 grab，否则两张稿都是深色。
            prefs.darkAppearance = false
            shoot(sheetMouseLight, "310-mouse-light.png")
            next.start()
        }
    }
    Timer {
        id: next
        interval: 700
        running: false
        onTriggered: {
            prefs.darkAppearance = true
            shoot(sheetMouseDark, "310-mouse-dark.png")
            shoot(sheetOsd, "310-osd-block.png")
            finish.start()
        }
    }
    Timer {
        id: finish
        interval: 1500
        running: false
        onTriggered: Qt.quit()
    }
}