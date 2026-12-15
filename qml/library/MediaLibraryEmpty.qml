import QtQuick
import QtQuick.Layouts
import "../tokens"
import "../components"

// 媒体库空状态（M4：本地目录扫描）。
Item {
    id: emptyLibrary

    Tokens { id: tokens }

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
            // 没有目录时「重新扫描」没有可扫的东西，改成告诉用户还能拖（体验走查 EX-02/EX-03）。
            Text {
                text: qsTr("或把文件夹拖到这里")
                color: tokens.textFaint
                font.pixelSize: tokens.fontSmall
                Layout.alignment: Qt.AlignVCenter
            }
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
