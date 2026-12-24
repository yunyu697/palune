import QtQuick
import QtQuick.Window
import "../../../qml/tokens"
import "../../../qml/components"

// 3.5.0 比稿：设置搜索的两个未收口处。
//   一、窄窗（宽 < 720 或高 < 520）与 C 胶囊弹窗没有搜索入口——3.4 的明确边界。
//       480×270 下顶栏只剩「设置 / 关闭」，输入框挤不进去。
//       A 顶栏放大镜（点开顶栏整行换成输入条）/ B 顶栏常驻窄输入框 / C 内容区顶覆盖条
//   二、结果行只有「页名 + 标签」，同一页里两个近似标签（延迟 / 第二字幕延迟）分不清。
//       D1 单行（现状）/ D2 两行（标签 + 说明摘要）
// 走真实 Tokens，窄板 480×270、宽板 660 宽，跟 SettingsPanel 的窄窗口径一致。
// 用法：qml.exe tools/qa/settings/search350.qml
Window {
    id: win
    width: 1140
    height: 800
    visible: true
    color: tokens.layerSunken
    title: "Palune settings search 3.5.0"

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

    readonly property string outDir: "D:/palune-design350/"

    // 窄窗只有 157 高可用，按 44 一行正好三条；挑的三条都在窄窗里会真的搜到。
    readonly property var results: [
        { page: "字幕", label: "延迟", hint: "秒，正数延后，负数提前" },
        { page: "字幕", label: "第二字幕延迟", hint: "只作用于第二字幕轨" },
        { page: "播放", label: "缓存时长", hint: "向前缓冲多少秒" }
    ]
    readonly property var tabs: ["通用", "播放", "鼠标", "字幕", "音频", "文件关联", "快捷键", "存储", "关于"]

    component Glyph: Item {
        id: glyph
        property color ink: tokens.textMuted
        property real thick: 1.3
        width: 14
        height: 14
        Rectangle {
            width: 9
            height: 9
            radius: width / 2
            color: "transparent"
            border.width: glyph.thick
            border.color: glyph.ink
        }
        Rectangle {
            x: 7.4
            y: 7.4
            width: 5
            height: glyph.thick
            color: glyph.ink
            rotation: 45
        }
    }

    component CloseBtn: Rectangle {
        width: 56
        height: 28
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

    // 输入条：放大镜 + 查询词 + 光标。withGlyph 关掉时用于「常驻窄框」。
    component Field: Rectangle {
        id: field
        property string text: "缓存"
        property bool withGlyph: true
        height: 30
        radius: tokens.radiusS
        color: tokens.layerSunken
        border.width: tokens.stroke
        border.color: tokens.accent

        Row {
            anchors.left: parent.left
            anchors.leftMargin: tokens.spaceM
            anchors.verticalCenter: parent.verticalCenter
            spacing: tokens.spaceS
            Glyph {
                visible: field.withGlyph
                ink: tokens.textFaint
            }
            Text {
                text: field.text
                color: tokens.text
                font.pixelSize: tokens.fontM
            }
            Rectangle {
                width: 1
                height: tokens.fontM + 4
                color: tokens.accent
            }
        }
    }

    // ── 窄窗板：480×270 ────────────────────────────────────────────────
    Component {
        id: narrowBoard

        Item {
            id: nb
            property string mode: "A"
            property bool opened: false
            // A 板常态（放大镜在场、搜索未开）：内容区是正常的设置行，不是结果列表
            readonly property bool showPlain: mode === "A" && !opened
            width: 480
            height: 270

            Rectangle {
                anchors.fill: parent
                radius: tokens.radiusL
                color: tokens.layerCard
                border.width: tokens.stroke
                border.color: tokens.border

                Item {
                    id: nbTop
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    height: 54

                    // A 展开后：顶栏整行被输入条接管，标题让位（窄窗没有第三条路：
                    // 标题、输入框、关闭三者塞不进 480）。
                    Field {
                        id: openField
                        visible: nb.mode === "A" && nb.opened
                        anchors.left: parent.left
                        anchors.leftMargin: tokens.spaceL
                        anchors.right: cancelWord.left
                        anchors.rightMargin: tokens.spaceM
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    // 展开态的唯一出口：取消（收起输入条、清空搜索、回常态）
                    Text {
                        id: cancelWord
                        visible: nb.mode === "A" && nb.opened
                        anchors.right: parent.right
                        anchors.rightMargin: tokens.spaceL
                        anchors.verticalCenter: parent.verticalCenter
                        text: "取消"
                        color: tokens.textMuted
                        font.pixelSize: tokens.fontM
                    }

                    Column {
                        visible: !(nb.mode === "A" && nb.opened)
                        anchors.left: parent.left
                        anchors.leftMargin: tokens.spaceL
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 1
                        Text {
                            text: "设置"
                            color: tokens.text
                            font.pixelSize: tokens.fontTitle
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: "Palune 3.5.0"
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                        }
                    }

                    CloseBtn {
                        visible: !(nb.mode === "A" && nb.opened)
                        anchors.right: parent.right
                        anchors.rightMargin: tokens.spaceL
                        anchors.verticalCenter: parent.verticalCenter
                    }

                    // A：放大镜按钮，常态零占用，点开换上面那条输入条。
                    Rectangle {
                        visible: nb.mode === "A" && !nb.opened
                        anchors.right: parent.right
                        anchors.rightMargin: tokens.spaceL + 56 + tokens.spaceS
                        anchors.verticalCenter: parent.verticalCenter
                        width: 28
                        height: 28
                        radius: tokens.radiusS
                        color: "transparent"
                        border.width: tokens.stroke
                        border.color: tokens.border
                        Glyph {
                            anchors.centerIn: parent
                            ink: tokens.textMuted
                        }
                    }

                    // B：常驻窄输入框。480 宽里只放得下约 4 个字。
                    Rectangle {
                        visible: nb.mode === "B"
                        anchors.right: parent.right
                        anchors.rightMargin: tokens.spaceL + 56 + tokens.spaceS
                        anchors.verticalCenter: parent.verticalCenter
                        width: 118
                        height: 28
                        radius: tokens.radiusS
                        color: tokens.layerSunken
                        border.width: tokens.stroke
                        border.color: tokens.border
                        Row {
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: tokens.spaceS
                            Glyph { ink: tokens.textFaint }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: "缓存"
                                color: tokens.text
                                font.pixelSize: tokens.fontM
                            }
                        }
                    }
                }

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: nbTop.bottom
                    height: tokens.stroke
                    color: tokens.border
                }

                // 页签两行（480 宽十个页签放不下一行）
                Flow {
                    id: nbTabs
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: nbTop.bottom
                    anchors.topMargin: tokens.stroke + tokens.spaceS
                    anchors.leftMargin: tokens.spaceL
                    anchors.rightMargin: tokens.spaceL
                    spacing: tokens.spaceXS

                    Repeater {
                        model: win.tabs
                        Rectangle {
                            required property int index
                            required property string modelData
                            width: 88
                            height: 24
                            radius: tokens.radiusS
                            color: index === 3 ? tokens.chipActiveFill : "transparent"
                            border.width: tokens.stroke
                            border.color: index === 3 ? tokens.chipActiveBorder : "transparent"
                            Text {
                                anchors.centerIn: parent
                                text: modelData
                                color: index === 3 ? tokens.text : tokens.textMuted
                                font.pixelSize: tokens.fontCaption
                            }
                        }
                    }
                }

                // 结果列表：A/B 搜索态与 C 的覆盖条都落在同一块内容区。
                Item {
                    id: nbBody
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: nbTabs.bottom
                    anchors.topMargin: tokens.spaceS
                    anchors.bottom: parent.bottom
                    anchors.leftMargin: tokens.spaceL
                    anchors.rightMargin: tokens.spaceL

                    Row {
                        id: nbHead
                        width: parent.width
                        height: 26
                        // C 板的覆盖条自己承担输入与取消，计数行让位（窄窗只有 157 高）
                        visible: nb.mode !== "C" && !nb.showPlain
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: "「缓存」 · 3 项结果"
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontCaption
                        }
                        Item { width: parent.width - 160; height: 1 }
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            width: 44
                            height: 22
                            radius: height / 2
                            color: tokens.layerSunken
                            Text {
                                anchors.centerIn: parent
                                text: "清除"
                                color: tokens.textMuted
                                font.pixelSize: tokens.fontCaption
                            }
                        }
                    }

                    Column {
                        anchors.top: nbHead.bottom
                        width: parent.width
                        spacing: 0
                        visible: !nb.showPlain

                        Repeater {
                            model: win.results
                            Item {
                                required property var modelData
                                required property int index
                                width: nbBody.width
                                height: 40

                                Rectangle {
                                    anchors.fill: parent
                                    radius: tokens.radiusXS
                                    color: index === 1 ? tokens.layerFloating : "transparent"
                                }
                                Text {
                                    id: nbPage
                                    anchors.left: parent.left
                                    anchors.leftMargin: tokens.spaceM
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 30
                                    text: modelData.page
                                    color: tokens.textFaint
                                    font.pixelSize: tokens.fontCaption
                                }
                                Text {
                                    anchors.left: nbPage.right
                                    anchors.leftMargin: tokens.spaceM
                                    anchors.right: parent.right
                                    anchors.rightMargin: tokens.spaceL
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: modelData.label
                                    color: tokens.text
                                    font.pixelSize: tokens.fontM
                                    elide: Text.ElideRight
                                }
                                Glyph {
                                    anchors.right: parent.right
                                    anchors.rightMargin: tokens.spaceM
                                    anchors.verticalCenter: parent.verticalCenter
                                    ink: tokens.textFaint
                                    opacity: 0
                                }
                            }
                        }
                    }

                    // C：内容区顶部的覆盖条，压在内容之上（顶栏一点不动）。
                    Rectangle {
                        id: coverBar
                        visible: nb.mode === "C"
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.topMargin: -tokens.spaceS
                        height: 34
                        radius: tokens.radiusS
                        color: tokens.layerFloating
                        border.width: tokens.stroke
                        border.color: tokens.accent
                        Row {
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            spacing: tokens.spaceS
                            Glyph { ink: tokens.textFaint }
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: "缓存"
                                color: tokens.text
                                font.pixelSize: tokens.fontM
                            }
                            Rectangle {
                                anchors.verticalCenter: parent.verticalCenter
                                width: 1
                                height: tokens.fontM + 4
                                color: tokens.accent
                            }
                        }
                        Text {
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            text: "取消"
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontCaption
                        }
                    }

                    // A 板的常态：正常设置内容（窄窗里一屏只放得下两三行）
                    Column {
                        visible: nb.showPlain
                        width: parent.width
                        spacing: tokens.spaceL

                        Text {
                            text: "字幕"
                            color: tokens.text
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }

                        Repeater {
                            model: [
                                { label: "延迟", value: "0.00 s" },
                                { label: "字号", value: "46 px" }
                            ]
                            Column {
                                required property var modelData
                                width: nbBody.width
                                spacing: tokens.spaceS
                                Text {
                                    text: modelData.label
                                    color: tokens.textMuted
                                    font.pixelSize: tokens.fontSmall
                                }
                                Rectangle {
                                    width: 180
                                    height: 30
                                    radius: tokens.radiusS
                                    color: tokens.layerSunken
                                    border.width: tokens.stroke
                                    border.color: tokens.border
                                    Text {
                                        anchors.left: parent.left
                                        anchors.leftMargin: tokens.spaceM
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: modelData.value
                                        color: tokens.text
                                        font.pixelSize: tokens.fontM
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // ── 结果行板：660 宽，单行 / 双行 ──────────────────────────────────
    Component {
        id: rowBoard

        Item {
            id: rb
            property bool twoLine: false
            width: 660
            height: 236

            Rectangle {
                anchors.fill: parent
                radius: tokens.radiusL
                color: tokens.layerCard
                border.width: tokens.stroke
                border.color: tokens.border
            }

            Text {
                x: tokens.spaceXL
                y: tokens.spaceL
                text: "「字幕」 · 2 项结果"
                color: tokens.textMuted
                font.pixelSize: tokens.fontSmall
            }

            Rectangle {
                x: tokens.spaceXL
                y: 44
                width: parent.width - tokens.spaceXL * 2
                height: tokens.stroke
                color: tokens.border
            }

            Column {
                x: tokens.spaceXL
                y: 52
                width: parent.width - tokens.spaceXL * 2
                spacing: 0

                Repeater {
                    model: win.results.slice(0, 2)
                    Item {
                        required property var modelData
                        required property int index
                        width: parent.width
                        height: rb.twoLine ? 56 : 44

                        Rectangle {
                            anchors.fill: parent
                            radius: tokens.radiusXS
                            color: index === 0 ? tokens.layerFloating : "transparent"
                        }
                        Text {
                            id: rbPage
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceM
                            // 双行时页名与标签首行对齐
                            anchors.top: rb.twoLine ? parent.top : undefined
                            anchors.topMargin: rb.twoLine ? 12 : 0
                            anchors.verticalCenter: rb.twoLine ? undefined : parent.verticalCenter
                            width: 34
                            text: modelData.page
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                        }
                        Text {
                            id: rbLabel
                            anchors.left: rbPage.right
                            anchors.leftMargin: tokens.spaceM
                            anchors.top: rb.twoLine ? parent.top : undefined
                            anchors.topMargin: rb.twoLine ? 10 : 0
                            anchors.verticalCenter: rb.twoLine ? undefined : parent.verticalCenter
                            text: modelData.label
                            color: tokens.text
                            font.pixelSize: tokens.fontM
                        }
                        // 双行版副行：说明摘要。单行版没有这一行。
                        Text {
                            visible: rb.twoLine
                            anchors.left: rbPage.right
                            anchors.leftMargin: tokens.spaceM
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceL * 2
                            anchors.top: rbLabel.bottom
                            anchors.topMargin: 3
                            text: modelData.hint
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontCaption
                            elide: Text.ElideRight
                        }
                        Text {
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceM
                            anchors.top: rb.twoLine ? parent.top : undefined
                            anchors.topMargin: rb.twoLine ? 12 : 0
                            anchors.verticalCenter: rb.twoLine ? undefined : parent.verticalCenter
                            text: "›"
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontM
                        }
                    }
                }
            }
        }
    }

    property int shotIndex: 0
    property Item currentBoard: null
    readonly property var boards: [
        { kind: "narrow", mode: "A", opened: false, file: "narrow-A-icon.png",
          note: "A · 顶栏放大镜（常态）：搜索零占用，代价是一次点击" },
        { kind: "narrow", mode: "A", opened: true, file: "narrow-A-open.png",
          note: "A · 点开后：顶栏整行换成输入条，标题与关闭暂时让位" },
        { kind: "narrow", mode: "B", opened: false, file: "narrow-B-inline.png",
          note: "B · 顶栏常驻窄框 118 宽：465 宽窗口里只看得见 4 个字" },
        { kind: "narrow", mode: "C", opened: false, file: "narrow-C-coverbar.png",
          note: "C · 内容区顶覆盖条：顶栏不动，搜索条压在内容上" },
        { kind: "row", twoLine: false, file: "rows-single.png",
          note: "D1 · 单行（3.4 现状）：只有页名 + 标签" },
        { kind: "row", twoLine: true, file: "rows-double.png",
          note: "D2 · 两行：标签 + 说明摘要，行高 44 → 56" }
    ]

    Component.onCompleted: nextShot()

    function nextShot() {
        if (shotIndex >= boards.length) {
            Qt.quit()
            return
        }
        var b = boards[shotIndex]
        if (b.kind === "narrow")
            currentBoard = narrowBoard.createObject(win, { "mode": b.mode, "opened": b.opened })
        else
            currentBoard = rowBoard.createObject(win, { "twoLine": b.twoLine })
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