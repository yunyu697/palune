import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import "../tokens"
import "../components"

// 媒体库空状态（M4：本地目录扫描）。
Item {
    id: emptyLibrary

    readonly property QtObject tokens: Tokens

    // 「粘贴路径」是给已经知道目录在哪的用户准备的第三条路：
    // 系统对话框要一层层点进去，拖拽又得先找到窗口，复制一条路径最快。
    property bool pasteOpen: false
    property string pasteNote: ""
    property bool pasteFailed: false

    function submitPath() {
        if (typeof library === "undefined")
            return
        const result = library.addRootPath(pasteField.text)
        if (result === 0) {
            emptyLibrary.pasteNote = qsTr("已添加，正在扫描")
            emptyLibrary.pasteFailed = false
            emptyLibrary.pasteOpen = false
            pasteField.text = ""
        } else if (result === 1) {
            emptyLibrary.pasteNote = qsTr("这个目录已经在媒体库里了")
            emptyLibrary.pasteFailed = true
        } else {
            emptyLibrary.pasteNote = qsTr("这个路径不是一个存在的文件夹")
            emptyLibrary.pasteFailed = true
        }
        pasteNoteTimer.restart()
    }

    Timer {
        id: pasteNoteTimer
        interval: 3200
        onTriggered: emptyLibrary.pasteNote = ""
    }

    ColumnLayout {
        anchors.centerIn: parent
        width: Math.min(520, parent.width - 40)
        spacing: tokens.spaceM

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: typeof library !== "undefined" ? library.emptyTitle : qsTr("媒体库还是空的")
            color: tokens.text
            font.pixelSize: tokens.fontDisplay
            font.weight: Font.DemiBold
        }
        Text {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignHCenter
            text: typeof library !== "undefined" ? library.emptyHint : ""
            color: tokens.textMuted
            font.pixelSize: tokens.fontM
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        RowLayout {
            Layout.alignment: Qt.AlignHCenter
            spacing: tokens.spaceS
            PillButton {
                label: qsTr("添加目录")
                highlighted: true
                onClicked: library.addRoot()
            }
            PillButton {
                label: qsTr("粘贴路径")
                highlighted: emptyLibrary.pasteOpen
                onClicked: {
                    emptyLibrary.pasteOpen = !emptyLibrary.pasteOpen
                    if (emptyLibrary.pasteOpen)
                        pasteField.forceActiveFocus()
                }
            }
        }
        // 没有目录时「重新扫描」没有可扫的东西，改成告诉用户还能拖（体验走查 EX-02/EX-03）。
        // 1.6.x 打磨：这句原本挂在按钮行里，读起来像「粘贴路径」的尾巴；
        // 拖拽是第三种打开方式，不是某个按钮的注解，所以单独占一行。
        Text {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignHCenter
            text: qsTr("或把文件夹拖到这里")
            color: tokens.textFaint
            font.pixelSize: tokens.fontSmall
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }

        // 粘路径行：回车即提交，错误就地说明，不弹对话框。
        RowLayout {
            Layout.fillWidth: true
            visible: emptyLibrary.pasteOpen
            spacing: tokens.spaceS
            TextField {
                id: pasteField
                Layout.fillWidth: true
                Layout.preferredHeight: tokens.ctrlH
                placeholderText: qsTr("把文件夹路径粘贴到这里，例如 D:\\Movies 或 \\\\NAS\\Media")
                placeholderTextColor: tokens.textFaint
                color: tokens.text
                font.pixelSize: tokens.fontS
                selectByMouse: true
                leftPadding: tokens.spaceS
                rightPadding: tokens.spaceS
                onAccepted: emptyLibrary.submitPath()
                background: Rectangle {
                    radius: tokens.radiusS
                    color: tokens.stateRest
                    border.width: tokens.stroke
                    border.color: pasteField.activeFocus ? tokens.accent : tokens.border
                }
            }
            PillButton {
                label: qsTr("加入")
                highlighted: true
                onClicked: emptyLibrary.submitPath()
            }
        }
        Text {
            Layout.fillWidth: true
            Layout.alignment: Qt.AlignHCenter
            visible: emptyLibrary.pasteNote !== ""
            text: emptyLibrary.pasteNote
            color: emptyLibrary.pasteFailed ? tokens.dangerDim : tokens.textMuted
            font.pixelSize: tokens.fontS
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            visible: typeof library !== "undefined" && library.scanStatus !== ""
            text: typeof library !== "undefined" ? library.scanStatus : ""
            color: tokens.textFaint
            font.pixelSize: tokens.fontS
        }
    }
}
