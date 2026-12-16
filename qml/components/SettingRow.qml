import QtQuick
import QtQuick.Layouts
import "../tokens"

// 设置项行：左侧标签，右侧控件槽（默认属性），下方决策层说明。
// 技术层（配置键、格式、内部换算）收在「参数」后，默认不展开（DPP §7.5 CL2）。
ColumnLayout {
    id: row

    property string label: ""
    // 决策层：默认值、生效时机、后果。默认面常驻。
    property string hint: ""
    // 技术层：配置键与格式。默认收起，显式触发、显式退出。
    property string tech: ""
    property bool techOpen: false
    default property alias content: contentRow.data

    Layout.fillWidth: true
    spacing: tokens.spaceXS

    Tokens { id: tokens }

    RowLayout {
        Layout.fillWidth: true
        spacing: tokens.spaceM

        Text {
            Layout.fillWidth: true
            text: row.label
            color: tokens.text
            font.pixelSize: tokens.fontM
            elide: Text.ElideRight
        }

        Row {
            id: contentRow
            spacing: tokens.spaceS
        }
    }

    RowLayout {
        Layout.fillWidth: true
        visible: row.hint !== "" || row.tech !== ""
        spacing: tokens.spaceS

        Text {
            Layout.fillWidth: true
            visible: row.hint !== ""
            text: row.hint
            color: tokens.textMuted
            font.pixelSize: tokens.fontCaption
            wrapMode: Text.WordWrap
        }

        Text {
            id: techToggle
            visible: row.tech !== ""
            Layout.preferredWidth: Math.max(implicitWidth, tokens.minHit)
            Layout.preferredHeight: tokens.minHit
            Layout.alignment: Qt.AlignTop | Qt.AlignRight
            horizontalAlignment: Text.AlignHCenter
            verticalAlignment: Text.AlignVCenter
            text: row.techOpen ? qsTr("收起") : qsTr("参数")
            color: row.techOpen ? tokens.accent : tokens.textMuted
            font.pixelSize: tokens.fontCaption

            MouseArea {
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: row.techOpen = !row.techOpen
            }
        }
    }

    Text {
        visible: row.tech !== "" && row.techOpen
        Layout.fillWidth: true
        text: row.tech
        color: tokens.textMuted
        font.pixelSize: tokens.fontCaption
        font.family: tokens.fontMono
        wrapMode: Text.WordWrap
    }
}