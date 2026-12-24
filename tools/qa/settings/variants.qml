import QtQuick
import QtQuick.Window
import "../../../qml/tokens"

// 3.1.0 设置页控件形态比稿：同一页（鼠标，10 行）分别用
//   A 底槽分格（track，320 宽） / B 下拉（select，200 宽） / C 底槽分格 240 + 分组小标题
// 渲染，全部走真实 Tokens，逐张 grabToImage。只比形态，不比文案。
// 用法：qml.exe tools/qa/settings/variants.qml
Window {
    id: win
    width: 900
    height: 1200
    visible: true
    color: tokens.layerSolid
    title: "Palune settings variants 3.1.0"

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

    // 标签 + 说明问号 + 参数链接，右侧留给控件（真实 SettingRow 的同构稿）。
    component RowBase: Item {
        id: base
        property string label: ""
        property bool withTech: true
        width: 760
        height: 34

        Text {
            id: baseLabel
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            text: base.label
            color: tokens.text
            font.pixelSize: tokens.fontM
            elide: Text.ElideRight
            width: Math.min(implicitWidth, 240)
        }
        Rectangle {
            id: qBadge
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: baseLabel.right
            anchors.leftMargin: tokens.spaceS
            width: 15
            height: 15
            radius: width / 2
            color: "transparent"
            border.width: tokens.stroke
            border.color: tokens.border
            Text {
                anchors.centerIn: parent
                text: "?"
                color: tokens.textFaint
                font.pixelSize: tokens.fontCaption
            }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: qBadge.right
            anchors.leftMargin: tokens.spaceS
            visible: base.withTech
            text: "参数"
            color: tokens.textFaint
            font.pixelSize: tokens.fontCaption
        }
    }

    // 方案 A / C：一块底槽，格间无空隙；只有选中格填色。
    component TrackRow: RowBase {
        id: trow
        property var options: []
        property int current: 0
        property int trackW: 320

        Rectangle {
            id: track
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: trow.trackW
            height: 26
            radius: tokens.radiusS
            color: tokens.layerSunken
            border.width: tokens.stroke
            border.color: tokens.border

            Row {
                anchors.fill: parent
                anchors.margins: 2
                spacing: 0
                Repeater {
                    model: trow.options
                    delegate: Item {
                        required property int index
                        required property var modelData
                        readonly property bool active: index === trow.current
                        width: (trow.trackW - 4) / trow.options.length
                        height: parent.height
                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: 1
                            radius: tokens.radiusS - 1
                            color: active ? tokens.chipActiveFill : "transparent"
                            border.width: active ? tokens.stroke : 0
                            border.color: tokens.chipActiveBorder
                        }
                        Text {
                            anchors.centerIn: parent
                            text: modelData
                            color: active ? tokens.chipActiveInk : tokens.textMuted
                            font.pixelSize: tokens.fontM
                            font.weight: active ? Font.DemiBold : Font.Normal
                        }
                    }
                }
            }
        }
    }

    // 方案 B：下拉，一次点击展开、一次点击选中。
    component SelectRow: RowBase {
        id: srow
        property string value: ""

        Rectangle {
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: 200
            height: 26
            radius: tokens.radiusS
            color: tokens.layerSunken
            border.width: tokens.stroke
            border.color: tokens.border
            Text {
                anchors.left: parent.left
                anchors.leftMargin: tokens.spaceS
                anchors.verticalCenter: parent.verticalCenter
                text: srow.value
                color: tokens.text
                font.pixelSize: tokens.fontM
            }
            Text {
                anchors.right: parent.right
                anchors.rightMargin: tokens.spaceS
                anchors.verticalCenter: parent.verticalCenter
                text: "▾"
                color: tokens.textMuted
                font.pixelSize: tokens.fontSmall
            }
        }
    }

    component GroupHead: Item {
        property string title: ""
        width: 760
        height: 26
        Text {
            anchors.left: parent.left
            anchors.bottom: parent.verticalCenter
            text: parent.title
            color: tokens.textMuted
            font.pixelSize: tokens.fontSmall
            font.weight: Font.DemiBold
            font.letterSpacing: 0.6
        }
        Rectangle {
            width: parent.width
            height: 1
            anchors.bottom: parent.bottom
            color: tokens.border
        }
    }

    component PageHead: Item {
        width: 760
        height: 62
        Text {
            text: "鼠标"
            color: tokens.text
            font.pixelSize: tokens.fontSubtitle
            font.weight: Font.DemiBold
        }
        Text {
            anchors.top: parent.top
            anchors.topMargin: 26
            text: "作用在画面上（控制条与面板上的点击不受影响）。每一项都是点一下即生效，不需要确认。"
            color: tokens.textMuted
            font.pixelSize: tokens.fontSmall
        }
    }

    readonly property var rows: [
        { label: "单击", options: ["播放 / 暂停", "不响应"], current: 0, value: "播放 / 暂停" },
        { label: "双击", options: ["全屏 / 还原", "播放 / 暂停", "不响应"], current: 0, value: "全屏 / 还原" },
        { label: "双击间隔", options: ["跟随系统", "250", "350", "500"], current: 0, value: "跟随系统" },
        { label: "滚轮", options: ["音量", "进度"], current: 0, value: "音量" },
        { label: "滚轮方向", options: ["标准", "反向"], current: 0, value: "标准" },
        { label: "滚轮音量步长", options: ["1%", "2%", "5%"], current: 2, value: "5%" },
        { label: "鼠标侧键", options: ["上一集 / 下一集", "不响应"], current: 0, value: "上一集 / 下一集" },
        { label: "右键打开菜单", options: ["开", "关"], current: 0, value: "开" },
        { label: "控制条唤出", options: ["立刻", "150 ms", "300 ms"], current: 0, value: "立刻" },
        { label: "控制条自动隐藏", options: ["1.5 s", "2.5 s", "4 s", "不隐藏"], current: 1, value: "2.5 s" }
    ]

    // C 的分组：行按下标落组。
    readonly property var groups: [
        { title: "点击", from: 0, to: 2 },
        { title: "滚轮", from: 3, to: 5 },
        { title: "侧键与菜单", from: 6, to: 7 },
        { title: "控制条", from: 8, to: 9 }
    ]

    function shoot(item, name) {
        item.grabToImage(function (result) {
            result.saveToFile(win.outDir + name)
            console.log("saved " + name)
        }, Qt.size(item.width, item.height))
    }

    // ---------- 方案 A ----------
    Rectangle {
        id: sheetA
        visible: false
        width: 800
        height: colA.implicitHeight + tokens.spaceXL * 2
        color: tokens.layerSolid
        Column {
            id: colA
            x: tokens.spaceXL
            y: tokens.spaceXL
            width: 760
            spacing: tokens.spaceS
            PageHead { }
            Item { width: 1; height: tokens.spaceS }
            Repeater {
                model: win.rows
                delegate: TrackRow {
                    required property var modelData
                    label: modelData.label
                    options: modelData.options
                    current: modelData.current
                    trackW: 320
                }
            }
        }
    }

    // ---------- 方案 B ----------
    Rectangle {
        id: sheetB
        visible: false
        width: 800
        height: colB.implicitHeight + tokens.spaceXL * 2
        color: tokens.layerSolid
        Column {
            id: colB
            x: tokens.spaceXL
            y: tokens.spaceXL
            width: 760
            spacing: tokens.spaceS
            PageHead { }
            Item { width: 1; height: tokens.spaceS }
            Repeater {
                model: win.rows
                delegate: SelectRow {
                    required property var modelData
                    label: modelData.label
                    value: modelData.value
                }
            }
        }
    }

    // ---------- 方案 C ----------
    Rectangle {
        id: sheetC
        visible: false
        width: 800
        height: colC.implicitHeight + tokens.spaceXL * 2
        color: tokens.layerSolid
        Column {
            id: colC
            x: tokens.spaceXL
            y: tokens.spaceXL
            width: 760
            spacing: tokens.spaceS
            PageHead { }
            Item { width: 1; height: tokens.spaceS }
            Repeater {
                model: win.groups
                delegate: Column {
                    required property var modelData
                    width: 760
                    spacing: tokens.spaceS
                    GroupHead { title: modelData.title }
                    Repeater {
                        model: win.rows.slice(modelData.from, modelData.to + 1)
                        delegate: TrackRow {
                            required property var modelData
                            label: modelData.label
                            options: modelData.options
                            current: modelData.current
                            trackW: 280
                            withTech: false
                        }
                    }
                }
            }
        }
    }

    // ---------- 方案 C 细节：说明浮层（悬停「?」） ----------
    Rectangle {
        id: sheetD
        visible: false
        width: 800
        height: 300
        color: tokens.layerSolid

        Column {
            x: tokens.spaceXL
            y: tokens.spaceXL
            width: 760
            spacing: tokens.spaceS
            GroupHead { title: "点击" }
            TrackRow {
                label: "双击间隔"
                options: ["跟随系统", "250", "350", "500"]
                current: 0
                trackW: 280
                withTech: false
            }
            Item { width: 1; height: 6 }
            // 悬停「?」的说明浮层：正文说明 + 底部技术键，两个出口合成一个。
            Rectangle {
                x: 0
                width: 340
                height: tipColumn.implicitHeight + tokens.spaceL * 2
                radius: tokens.radiusS
                color: tokens.layerPopover
                border.width: tokens.stroke
                border.color: tokens.borderStrong
                Column {
                    id: tipColumn
                    x: tokens.spaceL
                    y: tokens.spaceL
                    width: parent.width - tokens.spaceL * 2
                    spacing: tokens.spaceS
                    Text {
                        width: parent.width
                        text: "两次点击间隔小于这个值才算双击；调短更跟手，调长更宽容。"
                        color: tokens.text
                        font.pixelSize: tokens.fontSmall
                        wrapMode: Text.WordWrap
                    }
                    Rectangle { width: parent.width; height: 1; color: tokens.border }
                    Text {
                        text: "[mouse] doubleClickIntervalMs"
                        color: tokens.textMuted
                        font.pixelSize: tokens.fontCaption
                        font.family: tokens.fontMono
                    }
                }
            }
        }
    }

    Timer {
        interval: 400
        running: true
        onTriggered: {
            prefs.darkAppearance = true
            shoot(sheetA, "310-variant-a-track.png")
            shoot(sheetB, "310-variant-b-select.png")
            shoot(sheetC, "310-variant-c-grouped.png")
            shoot(sheetD, "310-variant-c-detail.png")
            next.start()
        }
    }
    Timer {
        id: next
        interval: 700
        running: false
        onTriggered: {
            prefs.darkAppearance = false
            shoot(sheetC, "310-variant-c-light.png")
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