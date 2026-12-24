import QtQuick
import QtQuick.Window
import "../../../qml/tokens"
import "../../../qml/components"

// 3.2.0 设置页「控件列」比稿：同一批行（字幕页风格：步进器 / 底槽 / 下拉 / 开关混排）三种摆法。
//   1 现状——控件各自宽、一律贴右：右端齐，左端每行都跳；
//   2 统一列 · 窄控件右对齐——底槽/下拉/滑块满列，步进器与开关保持自身宽、在列内右对齐；
//   3 统一列 · 全部满列——步进器也拉成列宽，整列左右各一条线。
// 列宽 tokens.settingControlW（320）；竖线是列的左边界，用来直接看齐不齐。
// 只比形态与对齐，不比文案；走真实 Tokens 与真实控件。
// 用法：qml.exe tools/qa/settings/rows320.qml
Window {
    id: win
    width: 660
    height: 1240
    visible: true
    color: tokens.layerSolid
    title: "Palune settings control column 3.2.0"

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

    readonly property string outDir: "D:/palune-design320/"
    readonly property int colW: 320
    readonly property int boardW: 600

    // 行壳：与 SettingRow 同构（标签 + 问号 + 弹簧 + 控件区），列宽由 columnMode 决定。
    component RowShell: Item {
        id: shell
        // 0 = 现状（控件各自贴右）／1 = 窄控件右对齐／2 = 全部满列
        property int columnMode: 0
        property string label: ""
        width: shell.parent ? shell.parent.width : 520
        height: 36

        Text {
            id: shellLabel
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: parent.left
            text: shell.label
            color: tokens.text
            font.pixelSize: tokens.fontM
        }
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: shellLabel.right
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
        // 列的左边界竖线：只在统一列的两块板上出现。
        Rectangle {
            visible: shell.columnMode > 0
            anchors.right: parent.right
            anchors.rightMargin: win.colW
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: tokens.stroke
            color: tokens.chipActiveBorder
        }
    }

    Column {
        anchors.fill: parent
        anchors.margins: tokens.spaceL
        spacing: tokens.spaceL

        // ---------- 1 现状 ----------
        Rectangle {
            id: board1
            width: win.boardW
            height: board1Col.implicitHeight + tokens.spaceL * 2
            radius: tokens.radiusL
            color: tokens.layerSolid

            Column {
                id: board1Col
                x: tokens.spaceL
                y: tokens.spaceL
                width: parent.width - tokens.spaceL * 2
                spacing: tokens.spaceS
                Text {
                    text: "1 现状：控件各自宽，右端齐、左端每行都跳"
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                }
                RowShell {
                    label: "字号"
                    SettingStepper {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        value: 15
                        minimum: 8
                        maximum: 32
                    }
                }
                RowShell {
                    label: "颜色"
                    SettingSegments {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        current: "white"
                        options: [
                            { label: "白色", value: "white" },
                            { label: "黄色", value: "yellow" },
                            { label: "青色", value: "cyan" },
                            { label: "绿色", value: "green" }
                        ]
                    }
                }
                RowShell {
                    label: "字体"
                    SettingSelect {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        current: "default"
                        options: [{ label: "默认", value: "default" }]
                    }
                }
                RowShell {
                    label: "ASS 颜色换算"
                    SettingSegments {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        current: "1080"
                        options: [
                            { label: "不做换算", value: "off" },
                            { label: "1080p", value: "1080" },
                            { label: "完整", value: "full" },
                            { label: "强制 601", value: "601" }
                        ]
                    }
                }
                RowShell {
                    label: "描边跟随主题"
                    SettingSwitch {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        checked: true
                    }
                }
            }
        }

        // ---------- 2 统一列 · 窄控件右对齐 ----------
        Rectangle {
            id: board2
            width: win.boardW
            height: board2Col.implicitHeight + tokens.spaceL * 2
            radius: tokens.radiusL
            color: tokens.layerSolid

            Column {
                id: board2Col
                x: tokens.spaceL
                y: tokens.spaceL
                width: parent.width - tokens.spaceL * 2
                spacing: tokens.spaceS
                Text {
                    text: "2 统一列：列宽 320，底槽/下拉满列，步进器与开关在列内右对齐"
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                }
                RowShell {
                    columnMode: 1
                    label: "字号"
                    SettingStepper {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        value: 15
                        minimum: 8
                        maximum: 32
                    }
                }
                RowShell {
                    columnMode: 1
                    label: "颜色"
                    SettingSegments {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        slotWidth: win.colW
                        current: "white"
                        options: [
                            { label: "白色", value: "white" },
                            { label: "黄色", value: "yellow" },
                            { label: "青色", value: "cyan" },
                            { label: "绿色", value: "green" }
                        ]
                    }
                }
                RowShell {
                    columnMode: 1
                    label: "字体"
                    SettingSelect {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: win.colW
                        current: "default"
                        options: [{ label: "默认", value: "default" }]
                    }
                }
                RowShell {
                    columnMode: 1
                    label: "ASS 颜色换算"
                    SettingSegments {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        slotWidth: win.colW
                        current: "1080"
                        options: [
                            { label: "不做换算", value: "off" },
                            { label: "1080p", value: "1080" },
                            { label: "完整", value: "full" },
                            { label: "强制 601", value: "601" }
                        ]
                    }
                }
                RowShell {
                    columnMode: 1
                    label: "描边跟随主题"
                    SettingSwitch {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        checked: true
                    }
                }
            }
        }

        // ---------- 3 统一列 · 全部满列 ----------
        Rectangle {
            id: board3
            width: win.boardW
            height: board3Col.implicitHeight + tokens.spaceL * 2
            radius: tokens.radiusL
            color: tokens.layerSolid

            Column {
                id: board3Col
                x: tokens.spaceL
                y: tokens.spaceL
                width: parent.width - tokens.spaceL * 2
                spacing: tokens.spaceS
                Text {
                    text: "3 统一列满宽：步进器也拉成 320，左右各一条线，代价是数字控件显得空"
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                }
                RowShell {
                    columnMode: 2
                    label: "字号"
                    SettingStepper {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: win.colW
                        value: 15
                        minimum: 8
                        maximum: 32
                    }
                }
                RowShell {
                    columnMode: 2
                    label: "颜色"
                    SettingSegments {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        slotWidth: win.colW
                        current: "white"
                        options: [
                            { label: "白色", value: "white" },
                            { label: "黄色", value: "yellow" },
                            { label: "青色", value: "cyan" },
                            { label: "绿色", value: "green" }
                        ]
                    }
                }
                RowShell {
                    columnMode: 2
                    label: "字体"
                    SettingSelect {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        width: win.colW
                        current: "default"
                        options: [{ label: "默认", value: "default" }]
                    }
                }
                RowShell {
                    columnMode: 2
                    label: "ASS 颜色换算"
                    SettingSegments {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        slotWidth: win.colW
                        current: "1080"
                        options: [
                            { label: "不做换算", value: "off" },
                            { label: "1080p", value: "1080" },
                            { label: "完整", value: "full" },
                            { label: "强制 601", value: "601" }
                        ]
                    }
                }
                RowShell {
                    columnMode: 2
                    label: "描边跟随主题"
                    SettingSwitch {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        checked: true
                    }
                }
            }
        }
    }

    Component.onCompleted: {
        shoot(board1, "320-col-1-before.png")
        shoot(board2, "320-col-2-narrow-right.png")
        shoot(board3, "320-col-3-all-fill.png")
    }

    function shoot(item, name) {
        item.grabToImage(function (result) {
            if (result.saveToFile(win.outDir + name))
                console.log("saved " + name)
            else
                console.log("FAILED " + name)
        }, Qt.size(item.width, item.height))
    }
}