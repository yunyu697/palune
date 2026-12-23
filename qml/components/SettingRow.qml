import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../tokens"

// 设置项行：左侧标签（+ 说明问号 + 参数入口），右侧控件槽（默认属性），下方技术层。
// 说明文字不再常驻：决策层（默认值、生效时机、后果）挂在标签后的「?」上，鼠标悬停才出。
// 常驻一屏只有「标签 + 当前值」，一眼能扫完；长解释、配置键各自有出口（? / 参数）。
// 2.2.3：技术层入口从「另起一行靠右」收回标签行——原来那行 32 高的按钮把每行撑到 76，
// 一屏看不完六项，视觉上还像每项底下压了一条空白带。
ColumnLayout {
    id: row

    property string label: ""
    // 决策层：默认值、生效时机、后果。悬停「?」才显示，默认不占版面。
    property string hint: ""
    // 技术层：配置键与格式。默认收起，显式触发、显式退出（DPP §7.5 CL2）。
    property string tech: ""
    property bool techOpen: false
    default property alias content: contentRow.data

    Layout.fillWidth: true
    // 最小宽必须写 0：布局项的 Layout.minimumWidth 未显式给值时按内容隐式宽兜底，
    // 一行「标签 + 控件槽」的隐式宽能到 600+，窄窗（560）下整页会被撑到 642，
    // 结果右侧「参数」被推出窗口（2026-12-22 实测）。
    // 允许压窄之后，长文本靠 elide / WordWrap 收尾，与其余设置行表现一致。
    Layout.minimumWidth: 0
    // 上限钉在父容器宽上：只写 minimumWidth: 0 时测量仍是「隐式宽优先」，
    // 窄窗会把整行按 642 摆开（超出父级 520），于是「参数」被顶出屏幕。
    Layout.maximumWidth: row.parent && row.parent.width !== undefined ? row.parent.width : 100000
    spacing: tokens.spaceXS

    Tokens { id: tokens }

    RowLayout {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        // 行高钉在 ctrlH（32）：以前行高由右侧控件隐式高决定，开关（20）行比按钮行（40）
        // 矮 20，整页行距在 28/40/48 之间跳，扫一列标签时视线总要重新对焦（2.2.4）。
        Layout.preferredHeight: tokens.ctrlH
        spacing: tokens.spaceM

        // 标签 + 问号 + 参数成组贴左：标签不 fillWidth，否则长标签会把问号顶到控件旁边，
        // 「深色 ?」被拆成两截。夹在中间的空 Item 吃掉余量，控件仍然靠右。
        RowLayout {
            id: labelGroup
            Layout.minimumWidth: 0
            Layout.alignment: Qt.AlignVCenter
            spacing: tokens.spaceS

            Text {
                Layout.minimumWidth: 0
                text: row.label
                color: tokens.text
                font.pixelSize: tokens.fontM
                elide: Text.ElideRight
            }

            // 说明问号：只有给了 hint 才出现。悬停出整段说明，离开即收。
            Item {
                id: hintBadge
                visible: row.hint !== ""
                Layout.alignment: Qt.AlignVCenter
                implicitWidth: tokens.fontCaption + tokens.spaceS
                implicitHeight: implicitWidth
                width: implicitWidth
                height: implicitHeight

                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: "transparent"
                    border.width: tokens.stroke
                    border.color: badgeHover.containsMouse ? tokens.accent : tokens.border
                }

                Text {
                    anchors.centerIn: parent
                    text: "?"
                    color: badgeHover.containsMouse ? tokens.accent : tokens.textFaint
                    font.pixelSize: tokens.fontCaption
                }

                MouseArea {
                    id: badgeHover
                    anchors.fill: parent
                    // 视觉是 16px 小圆，热区外扩到 32（DPP §7.4 SP5）：不然要拿鼠标去戳一个小点。
                    anchors.margins: -Math.max(0, (tokens.minHit - hintBadge.width) / 2)
                    hoverEnabled: true
                    cursorShape: Qt.ArrowCursor
                }

                // 自定义 contentItem 才控得住换行宽度：默认 ToolTip 的 Text 不换行，
                // 一段两行的说明会横着铺满整屏。
                ToolTip {
                    id: hintTip
                    visible: badgeHover.containsMouse
                    delay: 250
                    padding: tokens.spaceL
                    contentItem: Text {
                        width: Math.max(220, Math.min(380, row.width - 2 * tokens.spaceXL))
                        text: row.hint
                        color: tokens.text
                        font.pixelSize: tokens.fontSmall
                        wrapMode: Text.WordWrap
                    }
                }
            }

            // 技术层入口：10px 的小字链接，和标签同一条基线，不再单占一行。
            Text {
                id: techToggle
                visible: row.tech !== ""
                Layout.alignment: Qt.AlignVCenter
                text: row.techOpen ? qsTr("收起") : qsTr("参数")
                color: row.techOpen ? tokens.accent : tokens.textFaint
                font.pixelSize: tokens.fontCaption

                MouseArea {
                    anchors.fill: parent
                    // 视觉是 10px 的字，热区补到 32 高 / 左右各 8（够按，不动版面）。
                    anchors.margins: -Math.max(0, (tokens.minHit - techToggle.implicitHeight) / 2)
                    anchors.leftMargin: -tokens.spaceS
                    anchors.rightMargin: -tokens.spaceS
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: row.techOpen = !row.techOpen
                }
            }
        }

        Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

        Row {
            id: contentRow
            // 控件槽垂直居中：行高已固定 32，开关（20 高）不走顶端对齐。
            Layout.alignment: Qt.AlignVCenter
            spacing: tokens.spaceS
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