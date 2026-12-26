import QtQuick
import QtQuick.Window
import "../../../qml/tokens"
import "../../../qml/components"

// 3.6.0 比稿：快捷键页「键位预设」从 4 档平铺扩到 6 档之后怎么摆，以及切换前能不能看清代价。
//   B1 现状：4 档单行分格 + 一行自由文本说明（档位再+2 就挤到 53 宽/格）
//   B2 一个底槽两行三列（6 档，106 宽/格）+ 结构化差异摘要
//   B3 下拉（320 宽）+ 差异摘要，档位再多也不涨高度
//   B4 B2 的代价态：这个预设会覆盖你手工改过的 N 项 + 撤销入口
//   B5 B2 浅色
// 走真实 Tokens；板宽 660 = 当时的设置页内容列宽上限（该令牌已于 4.3.4 取消，本板保留 660 定格）。
// 用法：qml.exe tools/qa/settings/keypresets360.qml
Window {
    id: win
    width: 720
    height: 620
    visible: true
    color: tokens.layerSunken
    title: "Palune key presets 3.6.0"

    // Tokens 读的是上下文里的 prefs；渲染台把 id 直接叫 prefs，
    // 切 darkAppearance 就能整体换一套色（写死 hex 的浅色板会跟着深色令牌一起露底）。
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

    readonly property string outDir: "D:/palune-design360/"

    // 内容列口径照 SettingsPanel：标签 260 + 间距 8 + 控件 320 = 588，板 660 居中。
    readonly property int contentW: tokens.settingLabelW + tokens.spaceM + tokens.settingControlW
    readonly property int contentX: Math.round((660 - contentW) / 2)

    // 六档：两档新增的都按「键位习惯」命名，不带外部播放器产品名（品牌卫生门禁）。
    readonly property var presetOptions: [
        { label: "Palune", value: "palune" },
        { label: "mpv", value: "mpv" },
        { label: "VLC", value: "vlc" },
        { label: "经典", value: "classic" },
        { label: "媒体键", value: "media" },
        { label: "方向键音量", value: "arrows" }
    ]

    // 差异摘要：预设相对出厂键位改了什么。给 6 条，多的折成「还有 N 项」。
    readonly property var diffRows: [
        "↑ 跳 60 秒", "↓ 退 60 秒", "0 音量 +", "9 音量 −",
        "f 全屏", "s 截图", "q 退出", "停止 无键"
    ]

    component Board: Rectangle {
        id: board
        width: 660
        color: tokens.panelElevated
        radius: tokens.radiusM
        border.width: tokens.stroke
        border.color: tokens.border

        Column {
            x: tokens.settingsGutter
            y: tokens.spaceXL
            width: board.width - tokens.settingsGutter * 2
            spacing: tokens.spaceS
        }
    }

    component Label: Text {
        text: "键位预设"
        color: tokens.text
        font.pixelSize: tokens.fontBody
        font.weight: Font.Medium
        verticalAlignment: Text.AlignVCenter
    }

    // 一块底槽、格间无空隙、只有选中格填色——与 SettingSegments 同一形态，
    // 区别只在能排两行。
    component Grid6: Rectangle {
        id: grid
        property int cols: 3
        property int cellCount: 6
        property int currentIndex: 1
        width: tokens.settingControlW
        height: tokens.ctrlH * 2 + 2
        radius: tokens.radiusS
        color: tokens.stateRest
        border.width: tokens.stroke
        border.color: tokens.border

        Grid {
            anchors.fill: parent
            anchors.margins: 2
            columns: grid.cols
            columnSpacing: 0
            rowSpacing: 0

            Repeater {
                model: grid.cellCount
                delegate: Rectangle {
                    required property int index
                    width: (grid.width - 4) / grid.cols
                    height: (grid.height - 4) / 2
                    radius: tokens.radiusXS
                    color: index === grid.currentIndex ? tokens.accentFaint : "transparent"
                    Text {
                        anchors.centerIn: parent
                        text: win.presetOptions[index].label
                        color: index === grid.currentIndex ? tokens.accent : tokens.textMuted
                        font.pixelSize: tokens.fontBody
                        font.weight: index === grid.currentIndex ? Font.DemiBold : Font.Normal
                    }
                }
            }
        }
    }

    component DiffLine: Item {
        id: diff
        width: parent ? parent.width : 400
        height: tokens.fontSmall + 8
        property string summary: ""
        Text {
            text: diff.summary
            color: tokens.textMuted
            font.pixelSize: tokens.fontSmall
            elide: Text.ElideRight
            width: diff.width
        }
    }

    readonly property var boards: [
        { file: "K1-now.png", kind: "now" },
        { file: "K2-grid.png", kind: "grid" },
        { file: "K3-select.png", kind: "select" },
        { file: "K3b-expand.png", kind: "expand" },
        { file: "K4-cost.png", kind: "cost" },
        { file: "K5-grid-light.png", kind: "gridlight" }
    ]

    property int shotIndex: 0
    property var currentBoard: null

    Component {
        id: boardComponent
        Board {}
    }

    // B1 现状：4 档单行（每格 79 宽），档位名短所以还撑得住；加第 5 档就只能靠压字。
    Component {
        id: nowBoard
        Rectangle {
            width: 660
            height: 132
            color: tokens.panelElevated
            radius: tokens.radiusM
            border.width: tokens.stroke
            border.color: tokens.border
            Column {
                x: win.contentX
                y: tokens.spaceXL
                width: win.contentW
                spacing: tokens.spaceS
                Row {
                    width: parent.width
                    spacing: tokens.spaceM
                    Label { width: tokens.settingLabelW; height: tokens.ctrlH }
                    Rectangle {
                        width: tokens.settingControlW
                        height: tokens.ctrlH
                        radius: tokens.radiusS
                        color: tokens.stateRest
                        border.width: tokens.stroke
                        border.color: tokens.border
                        Row {
                            anchors.fill: parent
                            anchors.margins: 2
                            Repeater {
                                model: 4
                                delegate: Rectangle {
                                    required property int index
                                    width: (tokens.settingControlW - 4) / 4
                                    height: parent.height
                                    radius: tokens.radiusXS
                                    color: index === 1 ? tokens.accentFaint : "transparent"
                                    Text {
                                        anchors.centerIn: parent
                                        text: win.presetOptions[index].label
                                        color: index === 1 ? tokens.accent : tokens.textMuted
                                        font.pixelSize: tokens.fontBody
                                    }
                                }
                            }
                        }
                    }
                }
                Text {
                    width: parent.width
                    text: "点一下即整套切换，不需要确认；选「Palune」等于清掉所有自定义。当前：方向键跳转、0/9 调音量、f 全屏、s 截图；停止键不设（与 s 同键）"
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                    wrapMode: Text.WordWrap
                }
            }
        }
    }

    // B2 推荐：一个底槽两行三列，档位名有个固定格子；下面把「改了什么」变成可扫的短句。
    Component {
        id: gridBoard
        Rectangle {
            id: gb
            property bool light: false
            width: 660
            height: 176
            color: tokens.panelElevated
            radius: tokens.radiusM
            border.width: tokens.stroke
            border.color: tokens.border
            Column {
                x: win.contentX
                y: tokens.spaceXL
                width: win.contentW
                spacing: tokens.spaceS
                Row {
                    width: parent.width
                    spacing: tokens.spaceM
                    Text {
                        width: tokens.settingLabelW
                        height: tokens.ctrlH * 2
                        text: "键位预设"
                        color: tokens.text
                        font.pixelSize: tokens.fontBody
                        font.weight: Font.Medium
                        verticalAlignment: Text.AlignVCenter
                    }
                    Grid6 { currentIndex: 1 }
                }
                Item { width: 1; height: tokens.spaceS }
                Text {
                    width: parent.width
                    text: "mpv 习惯：方向键跳转、0/9 调音量、f 全屏、s 截图"
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                }
                DiffLine { summary: "↑ ↓ 跳 60 秒 · ← → 跳 10 秒 · Shift + ← → 跳 1 秒 · 0 / 9 音量 · [ ] 倍速 · f 全屏 · s 截图 · q 退出" }
                Text {
                    width: parent.width
                    text: "共改 15 项 · 另外 7 项与出厂一致"
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontCaption
                }
            }
        }
    }

    // B3 下拉（闭合 + 摘要）：档位继续长也不涨高度，代价是多一次点击。
    Component {
        id: selectBoard
        Rectangle {
            width: 660
            height: 152
            color: tokens.panelElevated
            radius: tokens.radiusM
            border.width: tokens.stroke
            border.color: tokens.border
            Column {
                x: win.contentX
                y: tokens.spaceXL
                width: win.contentW
                spacing: tokens.spaceS
                Row {
                    width: parent.width
                    spacing: tokens.spaceM
                    Label { width: tokens.settingLabelW; height: tokens.ctrlH }
                    Rectangle {
                        width: tokens.settingControlW
                        height: tokens.ctrlH
                        radius: tokens.radiusS
                        color: tokens.stateRest
                        border.width: tokens.stroke
                        border.color: tokens.border
                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            text: "mpv"
                            color: tokens.text
                            font.pixelSize: tokens.fontBody
                        }
                        // 自绘 chevron（描边跟主题走，不用会写死浅色的 svg）
                        Item {
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            width: 10
                            height: 6
                            Rectangle {
                                width: 7; height: 1.4; radius: 0.7
                                color: tokens.textMuted
                                rotation: 45
                                x: 0; y: 3
                            }
                            Rectangle {
                                width: 7; height: 1.4; radius: 0.7
                                color: tokens.textMuted
                                rotation: -45
                                x: 3; y: 3
                            }
                        }
                    }
                }
                Item { width: 1; height: 2 }
                Text {
                    width: parent.width
                    text: "mpv 习惯：方向键跳转、0/9 调音量、f 全屏、s 截图"
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                }
                DiffLine { summary: "共改 15 项 · 另外 7 项与出厂一致" }
            }
        }
    }

    // B3b 下拉展开：六档一列，选中打勾；开合不挤压下面的行。
    Component {
        id: expandBoard
        Rectangle {
            width: 660
            height: 268
            color: tokens.panelElevated
            radius: tokens.radiusM
            border.width: tokens.stroke
            border.color: tokens.border
            Column {
                x: win.contentX
                y: tokens.spaceXL
                width: win.contentW
                spacing: tokens.spaceS
                Row {
                    width: parent.width
                    spacing: tokens.spaceM
                    Label { width: tokens.settingLabelW; height: tokens.ctrlH }
                    Rectangle {
                        width: tokens.settingControlW
                        height: tokens.ctrlH
                        radius: tokens.radiusS
                        color: tokens.stateRest
                        border.width: tokens.stroke
                        border.color: tokens.border
                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            text: "mpv"
                            color: tokens.text
                            font.pixelSize: tokens.fontBody
                        }
                    }
                }
                // 展开的候选列（浮层，压在下一行上面；绝对定位在控件列下方，不能被 Column 拉回左列）
                Rectangle {
                    x: win.contentX + tokens.settingLabelW + tokens.spaceM
                    y: tokens.spaceXL + tokens.ctrlH + tokens.spaceS
                    width: tokens.settingControlW
                    height: 6 * 30 + 8
                    radius: tokens.radiusS
                    color: tokens.layerPopover
                    border.width: tokens.stroke
                    border.color: tokens.borderStrong
                    Column {
                        anchors.fill: parent
                        anchors.margins: 4
                        Repeater {
                            model: win.presetOptions
                            delegate: Rectangle {
                                required property int index
                                required property var modelData
                                width: parent.width
                                height: 30
                                radius: tokens.radiusXS
                                color: index === 1 ? tokens.stateHover : "transparent"
                                Text {
                                    anchors.left: parent.left
                                    anchors.leftMargin: tokens.spaceM
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.label
                                    color: index === 1 ? tokens.accent : tokens.textMuted
                                    font.pixelSize: tokens.fontBody
                                }
                                // 选中打勾（自绘两笔，不用图标文件）
                                Item {
                                    visible: index === 1
                                    anchors.right: parent.right
                                    anchors.rightMargin: tokens.spaceM
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 10
                                    height: 10
                                    Rectangle { width: 6; height: 1.6; radius: 0.8; color: tokens.accent; rotation: 45; x: 0; y: 5 }
                                    Rectangle { width: 10; height: 1.6; radius: 0.8; color: tokens.accent; rotation: -45; x: 3; y: 4 }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // B4 代价态：点了会覆盖手工改过的项，先让人看见再让他点。
    Component {
        id: costBoard
        Rectangle {
            width: 660
            height: 226
            color: tokens.panelElevated
            radius: tokens.radiusM
            border.width: tokens.stroke
            border.color: tokens.border
            Column {
                x: win.contentX
                y: tokens.spaceXL
                width: win.contentW
                spacing: tokens.spaceS
                Row {
                    width: parent.width
                    spacing: tokens.spaceM
                    Label { width: tokens.settingLabelW; height: tokens.ctrlH * 2 }
                    Grid6 { currentIndex: 4 }
                }
                Item { width: 1; height: tokens.spaceS }
                Text {
                    width: parent.width
                    text: "媒体键习惯：键盘上的播放 / 暂停、上一集、下一集、停止直接接管"
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                }
                DiffLine { summary: "MediaPlayPause 播放 / 暂停 · MediaNext 下一集 · MediaPrevious 上一集 · MediaStop 停止" }
                Text {
                    width: parent.width
                    text: "已切到「媒体键」，其中 3 项覆盖了你手工改过的键位：字幕延迟、循环、静音"
                    color: tokens.dangerStrong
                    font.pixelSize: tokens.fontSmall
                    wrapMode: Text.WordWrap
                }
                Rectangle {
                    width: undoLabel.width + tokens.spaceL * 2
                    height: tokens.ctrlH
                    radius: tokens.radiusS
                    color: tokens.stateRest
                    border.width: tokens.stroke
                    border.color: tokens.border
                    Text {
                        id: undoLabel
                        anchors.centerIn: parent
                        text: "撤销上次应用（回到「mpv」）"
                        color: tokens.text
                        font.pixelSize: tokens.fontBody
                    }
                }
            }
        }
    }

    Component.onCompleted: nextShot()

    function nextShot() {
        if (shotIndex >= boards.length) {
            Qt.quit()
            return
        }
        var b = boards[shotIndex]
        // 明暗走令牌：切 prefs.darkAppearance 让 Tokens 整体换一套色，
        // 板内底色/边框/文字全部跟着走，不写死 hex。
        prefs.darkAppearance = (b.kind !== "gridlight")
        if (b.kind === "now")
            currentBoard = nowBoard.createObject(win)
        else if (b.kind === "grid")
            currentBoard = gridBoard.createObject(win, { "light": false })
        else if (b.kind === "gridlight")
            currentBoard = gridBoard.createObject(win, { "light": true })
        else if (b.kind === "select")
            currentBoard = selectBoard.createObject(win)
        else if (b.kind === "expand")
            currentBoard = expandBoard.createObject(win)
        else
            currentBoard = costBoard.createObject(win)
        if (currentBoard === null) {
            console.log("create failed")
            Qt.quit()
            return
        }
        currentBoard.x = 0
        currentBoard.y = 0
        shootTimer.name = b.file
        shootTimer.restart()
    }

    Timer {
        id: shootTimer
        interval: 900
        property string name: ""
        onTriggered: {
            if (win.currentBoard === null)
                return
            win.currentBoard.grabToImage(function (result) {
                if (result.saveToFile(win.outDir + name))
                    console.log("saved " + name)
                else
                    console.log("FAILED " + name)
                win.currentBoard.destroy()
                win.currentBoard = null
                win.shotIndex += 1
                win.nextShot()
            }, Qt.size(win.currentBoard.width, win.currentBoard.height))
        }
    }
}