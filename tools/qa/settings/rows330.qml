import QtQuick
import QtQuick.Window
import "../../../qml/tokens"
import "../../../qml/components"

// 3.3.0 设置页「行内间距」比稿：同一组行，两种摆法。
//   1 现状（3.2.0）：控件列贴内容区右边界，标签与控件之间的空隙由窗口宽度决定——
//     窗口越宽，中间那截空白越大（字幕页实测 458px）。
//   2 钉列宽：内容列封顶 760，行内「标签列 340 + 24 间距 + 控件列 320」，行宽恒 684，
//     空隙恒定，宽出来的部分留在行尾（页边距），不再撑进行里。
// 只比形态与间距，不比文案；走真实 Tokens 与真实控件。
// 用法：qml.exe tools/qa/settings/rows330.qml
Window {
    id: win
    width: 1120
    height: 860
    visible: true
    color: tokens.layerSolid
    title: "Palune settings row gap 3.3.0"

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

    readonly property string outDir: "D:/palune-design330/"
    // 现状板按字幕页内容区实测宽（898）画；方案板内容列封顶 760。
    readonly property int nowW: 898
    readonly property int pinnedW: 660
    readonly property int labelW: 260
    readonly property int gapW: 24
    readonly property int colW: 320

    // 方案板的一行：标签列 340（文字 elide，问号贴文字后）+ 24 + 控件列 320。
    component PinnedRow: Item {
        id: prow
        property string label: ""
        width: win.pinnedW
        height: 44

        Item {
            id: labelCell
            anchors.left: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: win.labelW
            height: parent.height

            Text {
                id: labelText
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                text: prow.label
                color: tokens.text
                font.pixelSize: tokens.fontM
                elide: Text.ElideRight
                width: Math.min(implicitWidth, win.labelW - tokens.spaceS - 15)
            }
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: labelText.right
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
        }

        // 空隙标注：钉列宽之后这截是常数，不随窗口变
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            anchors.left: labelCell.right
            width: win.pinnedW - win.labelW - win.colW
            height: 1
            color: tokens.borderStrong
            Text {
                anchors.centerIn: parent
                text: "空隙 " + (win.pinnedW - win.labelW - win.colW) + "px 恒定"
                color: tokens.textFaint
                font.pixelSize: tokens.fontCaption
                font.family: tokens.fontMono
            }
        }
    }

    Column {
        anchors.fill: parent
        anchors.margins: tokens.spaceL
        spacing: tokens.spaceL

        // ---------- 1 现状 ----------
        Rectangle {
            id: board1
            width: win.nowW + tokens.spaceL * 2
            height: board1Col.implicitHeight + tokens.spaceL * 2
            radius: tokens.radiusL
            color: tokens.layerSolid
            border.width: tokens.stroke
            border.color: tokens.border

            Column {
                id: board1Col
                x: tokens.spaceL
                y: tokens.spaceL
                width: win.nowW
                spacing: tokens.spaceS
                Text {
                    text: "1 现状（3.2.0）：控件列贴右边界，标签与控件之间的空隙由窗口宽度决定"
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                }
                // 三行：量出真实空隙
                Repeater {
                    model: [
                        { label: "字号", kind: "stepper" },
                        { label: "颜色", kind: "segs4" },
                        { label: "ASS 颜色换算", kind: "segs4b" }
                    ]
                    delegate: Item {
                        required property var modelData
                        width: win.nowW
                        height: 44

                        Text {
                            id: t
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            text: modelData.label
                            color: tokens.text
                            font.pixelSize: tokens.fontM
                        }
                        Rectangle {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: t.right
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
                        // 空隙标注线
                        Rectangle {
                            id: gapLine
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: t.right
                            anchors.leftMargin: tokens.spaceS + 22
                            width: parent.width - win.colW - t.width - tokens.spaceS - 22
                            height: 1
                            color: tokens.borderStrong
                            Text {
                                anchors.centerIn: parent
                                text: "← 空隙 " + Math.round(parent.width) + "px →"
                                color: tokens.textFaint
                                font.pixelSize: tokens.fontCaption
                                font.family: tokens.fontMono
                            }
                        }
                        SettingSegments {
                            visible: modelData.kind !== "stepper"
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            slotWidth: win.colW
                            current: modelData.kind === "segs4" ? "white" : "1080"
                            options: modelData.kind === "segs4"
                                ? [{ label: "白色", value: "white" }, { label: "黄色", value: "yellow" },
                                   { label: "青色", value: "cyan" }, { label: "绿色", value: "green" }]
                                : [{ label: "不做换算", value: "off" }, { label: "1080p", value: "1080" },
                                   { label: "完整", value: "full" }, { label: "强制 601", value: "601" }]
                        }
                        SettingStepper {
                            visible: modelData.kind === "stepper"
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            value: 15
                            minimum: 8
                            maximum: 32
                        }
                    }
                }
            }
        }

        // ---------- 2 钉列宽 ----------
        Rectangle {
            id: board2
            width: win.pinnedW + tokens.spaceL * 2
            height: board2Col.implicitHeight + tokens.spaceL * 2
            radius: tokens.radiusL
            color: tokens.layerSolid
            border.width: tokens.stroke
            border.color: tokens.chipActiveBorder

            Column {
                id: board2Col
                x: tokens.spaceL
                y: tokens.spaceL
                width: win.pinnedW
                spacing: tokens.spaceS
                Text {
                    text: "2 钉列宽：内容列封顶 660，标签列 260 固定、控件列 320 贴右，空隙恒 80"
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                }
                PinnedRow {
                    label: "字号"
                    SettingStepper {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        value: 15
                        minimum: 8
                        maximum: 32
                    }
                }
                PinnedRow {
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
                PinnedRow {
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
            }
        }
    }

    Component.onCompleted: {
        shoot(board1, "330-gap-1-now.png")
        shoot(board2, "330-gap-2-pinned.png")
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