import QtQuick
import QtQuick.Window
import "../../../qml/tokens"
import "../../../qml/components"

// 3.4.0 设置页「全局搜索」比稿：入口放哪儿，三版。
//   A 左栏顶部常驻——搜索与导航同列
//   B 顶栏右侧常驻——借顶栏空白，导航列不动
//   C 顶栏放大镜——点开才展开成输入框，常态零占用
// 三版内容区在搜索态下完全一样（同一份结果列表），只比入口位置；
// 走真实 Tokens，列宽口径与 SettingRow 一致（内容列封顶 660）。
// 用法：qml.exe tools/qa/settings/search340.qml
Window {
    id: win
    width: 1120
    height: 760
    visible: true
    color: tokens.layerSunken
    title: "Palune settings search 3.4.0"

    QtObject {
        id: localPrefs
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

    readonly property string outDir: "D:/palune-design340/"

    // 搜索态的四条结果：跨两页，正是「记不住在哪页」的那种。
    readonly property var results: [
        { page: "播放", label: "缓存时长" },
        { page: "存储", label: "缩略图缓存上限" },
        { page: "存储", label: "清理缩略图缓存" },
        { page: "存储", label: "按上限立即清理" }
    ]
    readonly property var navGroups: [
        { title: "常用", items: ["通用", "播放", "鼠标", "字幕", "音频"] },
        { title: "内容与文件", items: ["文件关联"] },
        { title: "系统", items: ["快捷键", "存储", "关于"] }
    ]

    component Glyph: Item {
        id: glyph
        property color ink: tokens.textMuted
        width: 14
        height: 14
        Rectangle {
            width: 9
            height: 9
            radius: width / 2
            color: "transparent"
            border.width: 1.3
            border.color: glyph.ink
        }
        Rectangle {
            x: 7.4
            y: 7.4
            width: 5
            height: 1.3
            color: glyph.ink
            rotation: 45
        }
    }

    component SearchField: Rectangle {
        id: field
        property bool withGlyph: true
        height: tokens.ctrlH
        radius: tokens.radiusS
        color: tokens.layerSunken
        border.width: tokens.stroke
        border.color: tokens.border

        Row {
            anchors.left: parent.left
            anchors.leftMargin: tokens.spaceM
            anchors.verticalCenter: parent.verticalCenter
            spacing: tokens.spaceS

            Glyph {
                visible: field.withGlyph
                anchors.verticalCenter: parent.verticalCenter
                ink: tokens.textFaint
            }

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: "缓存"
                color: tokens.text
                font.pixelSize: tokens.fontM
            }
        }

        Rectangle {
            anchors.right: parent.right
            anchors.rightMargin: tokens.spaceM
            anchors.verticalCenter: parent.verticalCenter
            width: 1
            height: tokens.fontM + 4
            color: tokens.accent
        }
    }

    component SearchButton: Rectangle {
        width: tokens.ctrlH
        height: tokens.ctrlH
        radius: tokens.radiusS
        color: "transparent"
        border.width: tokens.stroke
        border.color: tokens.border
        Glyph {
            anchors.centerIn: parent
            ink: tokens.textMuted
        }
    }

    component ResultRow: Item {
        id: rrow
        property string pageLabel: ""
        property string rowLabel: ""
        property bool hovered: false
        property int rowWidth: 660
        width: rrow.rowWidth
        height: 44

        Rectangle {
            anchors.fill: parent
            radius: tokens.radiusXS
            color: rrow.hovered ? tokens.layerFloating : "transparent"
        }

        Text {
            id: pageText
            anchors.left: parent.left
            anchors.leftMargin: tokens.spaceM
            anchors.verticalCenter: parent.verticalCenter
            width: 34
            text: rrow.pageLabel
            color: tokens.textFaint
            font.pixelSize: tokens.fontCaption
        }

        Text {
            anchors.left: pageText.right
            anchors.leftMargin: tokens.spaceM
            anchors.verticalCenter: parent.verticalCenter
            text: rrow.rowLabel
            color: tokens.text
            font.pixelSize: tokens.fontM
        }

        Text {
            anchors.right: parent.right
            anchors.rightMargin: tokens.spaceM
            anchors.verticalCenter: parent.verticalCenter
            text: "›"
            color: rrow.hovered ? tokens.accent : tokens.textFaint
            font.pixelSize: tokens.fontM
        }
    }

    Component {
        id: boardComponent

        Item {
            id: board
            property string mode: "A"
            width: 1020
            height: 600

            Rectangle {
                x: 0
                y: 0
                width: 1020
                height: 600
                radius: tokens.radiusL
                color: tokens.layerCard
                border.width: tokens.stroke
                border.color: tokens.border

                Item {
                    id: topBar
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 64

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: tokens.spaceXL
                        anchors.top: parent.top
                        anchors.topMargin: tokens.spaceL
                        text: "设置"
                        color: tokens.text
                        font.pixelSize: tokens.fontSubtitle
                        font.weight: Font.DemiBold
                    }
                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: tokens.spaceXL
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: tokens.spaceL
                        text: "Palune 3.4.0"
                        color: tokens.textFaint
                        font.pixelSize: tokens.fontCaption
                    }

                    Rectangle {
                        id: closeBtn
                        anchors.right: parent.right
                        anchors.rightMargin: tokens.spaceXL
                        anchors.verticalCenter: parent.verticalCenter
                        width: 56
                        height: tokens.ctrlH
                        radius: tokens.radiusS
                        color: "transparent"
                        border.width: tokens.stroke
                        border.color: tokens.border
                        Text {
                            anchors.centerIn: parent
                            text: "关闭"
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontM
                        }
                    }

                    SearchField {
                        visible: board.mode === "B"
                        anchors.right: closeBtn.left
                        anchors.rightMargin: tokens.spaceL
                        anchors.verticalCenter: parent.verticalCenter
                        width: 260
                    }

                    SearchButton {
                        visible: board.mode === "C"
                        anchors.right: closeBtn.left
                        anchors.rightMargin: tokens.spaceL
                        anchors.verticalCenter: parent.verticalCenter
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: topBar.bottom
                    height: tokens.stroke
                    color: tokens.border
                }

                Item {
                    id: navCol
                    anchors.left: parent.left
                    anchors.top: topBar.bottom
                    anchors.topMargin: tokens.stroke
                    anchors.bottom: parent.bottom
                    width: 176

                    SearchField {
                        visible: board.mode === "A"
                        anchors.left: parent.left
                        anchors.leftMargin: tokens.spaceM
                        anchors.right: parent.right
                        anchors.rightMargin: tokens.spaceM
                        anchors.top: parent.top
                        anchors.topMargin: tokens.spaceL
                        withGlyph: false
                    }

                    Column {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.topMargin: board.mode === "A"
                                          ? tokens.spaceL * 2 + tokens.ctrlH + tokens.spaceL
                                          : tokens.spaceL
                        spacing: tokens.spaceL

                        Repeater {
                            model: win.navGroups
                            Column {
                                required property var modelData
                                spacing: tokens.spaceXS
                                Text {
                                    x: tokens.spaceL
                                    text: modelData.title
                                    color: tokens.textFaint
                                    font.pixelSize: tokens.fontCaption
                                }
                                Repeater {
                                    model: modelData.items
                                    Rectangle {
                                        required property var modelData
                                        width: navCol.width - tokens.spaceM * 2
                                        height: 34
                                        x: tokens.spaceM
                                        radius: tokens.radiusS
                                        color: "transparent"
                                        Text {
                                            anchors.left: parent.left
                                            anchors.leftMargin: tokens.spaceL
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: modelData
                                            color: tokens.textMuted
                                            font.pixelSize: tokens.fontM
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Rectangle {
                    anchors.left: navCol.right
                    anchors.top: topBar.bottom
                    anchors.topMargin: tokens.stroke
                    anchors.bottom: parent.bottom
                    width: tokens.stroke
                    color: tokens.border
                }

                Item {
                    id: contentArea
                    anchors.left: navCol.right
                    anchors.leftMargin: tokens.stroke
                    anchors.top: topBar.bottom
                    anchors.topMargin: tokens.stroke
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom

                    Item {
                        id: contentCol
                        x: tokens.spaceXL
                        y: tokens.spaceL
                        width: Math.min(contentArea.width - tokens.spaceXL * 2, 660) // 4.3.4 起应用侧取消封顶，本板按当时的 660 定格
                        height: contentArea.height - tokens.spaceL * 2
                        visible: board.mode !== "C"

                        Item {
                            id: resultHead
                            width: parent.width
                            height: 32

                            Text {
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                text: "「缓存」 · 4 项结果"
                                color: tokens.textMuted
                                font.pixelSize: tokens.fontSmall
                            }
                            Text {
                                anchors.right: parent.right
                                anchors.verticalCenter: parent.verticalCenter
                                text: "清除"
                                color: tokens.accent
                                font.pixelSize: tokens.fontSmall
                            }
                        }

                        Rectangle {
                            anchors.top: resultHead.bottom
                            anchors.topMargin: tokens.spaceS
                            width: parent.width
                            height: tokens.stroke
                            color: tokens.border
                        }

                        Column {
                            anchors.top: resultHead.bottom
                            anchors.topMargin: tokens.spaceS + tokens.stroke + tokens.spaceS
                            width: parent.width
                            spacing: 0

                            Repeater {
                                model: win.results
                                ResultRow {
                                    required property var modelData
                                    required property int index
                                    rowWidth: contentCol.width
                                    pageLabel: modelData.page
                                    rowLabel: modelData.label
                                    hovered: index === 1
                                }
                            }
                        }

                        Text {
                            anchors.bottom: parent.bottom
                            text: "回车跳到第一条 · Esc 清空搜索 · 点任意结果跳到该项并高亮"
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                        }
                    }

                    // C 板的常态：正常页内容（鼠标页前三行），顶栏只有一个放大镜。
                    Item {
                        x: tokens.spaceXL
                        y: tokens.spaceL
                        width: Math.min(contentArea.width - tokens.spaceXL * 2, 660) // 4.3.4 起应用侧取消封顶，本板按当时的 660 定格
                        height: contentArea.height - tokens.spaceL * 2
                        visible: board.mode === "C"

                        Text {
                            text: "鼠标"
                            color: tokens.text
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }
                        Text {
                            y: 30
                            width: parent.width
                            text: "作用在画面上（控制条与面板上的点击不受影响）。每一项都是点一下即生效，不需要确认。"
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                        }

                        Column {
                            y: 76
                            width: parent.width
                            spacing: tokens.spaceS

                            SettingRow {
                                width: parent.width
                                label: "单击"
                                hint: "作用在画面上（控制条与面板上的点击不受影响）。"
                                SettingSegments {
                                    current: "playPause"
                                    options: [
                                        { label: "播放 / 暂停", value: "playPause" },
                                        { label: "全屏 / 还原", value: "fullscreen" },
                                        { label: "不响应", value: "none" }
                                    ]
                                }
                            }
                            SettingRow {
                                width: parent.width
                                label: "双击"
                                SettingSegments {
                                    current: "fullscreen"
                                    options: [
                                        { label: "全屏 / 还原", value: "fullscreen" },
                                        { label: "播放 / 暂停", value: "playPause" },
                                        { label: "不响应", value: "none" }
                                    ]
                                }
                            }
                            SettingRow {
                                width: parent.width
                                label: "滚轮"
                                SettingSegments {
                                    current: "volume"
                                    options: [
                                        { label: "音量", value: "volume" },
                                        { label: "进度", value: "seek" }
                                    ]
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    property int shotIndex: 0
    property Item currentBoard: null
    readonly property var boards: [
        { mode: "A", title: "方案 A · 搜索框常驻左栏顶部",
          note: "搜索与导航同列，输入后内容区整体换成结果列表。左栏只有 176 宽，框里大约只看得到 6 个字。",
          file: "search-A-left-nav.png" },
        { mode: "B", title: "方案 B · 搜索框常驻顶栏右侧",
          note: "借顶栏空白，导航列一点不动；输入框 260 宽够放查询词，与「关闭」同排。",
          file: "search-B-topbar.png" },
        { mode: "C", title: "方案 C · 顶栏只有放大镜",
          note: "常态零占用、最干净；点开才展开成输入框，代价是多一次点击。",
          file: "search-C-icon.png" }
    ]

    Component.onCompleted: nextShot()

    function nextShot() {
        if (shotIndex >= boards.length) {
            Qt.quit()
            return
        }
        var b = boards[shotIndex]
        currentBoard = boardComponent.createObject(win, { "mode": b.mode })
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