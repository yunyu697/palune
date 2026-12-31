import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../tokens"

// 设置项行：左侧标签（+ 说明问号），右侧控件槽（默认属性）。
// 说明文字不再常驻：决策层（默认值、生效时机、后果）与配置键都挂在标签后的「?」上，悬停才出。
// 常驻一屏只有「标签 + 当前值」，一眼能扫完。
// 2.2.3：技术层入口从「另起一行靠右」收回标签行——原来那行 32 高的按钮把每行撑到 76，
// 一屏看不完六项，视觉上还像每项底下压了一条空白带。
// 3.1：标签行里那个「参数」字样也收进浮层了，一行只剩标签 + 问号 + 控件（2026-12-24 用户确认）。
ColumnLayout {
    id: row

    property string label: ""
    // 3.4：设置页全局搜索的索引标记。页容器递归收集行时靠这个布尔认对象——
    // 单看「有没有 label 属性」会把 PillButton（也有 label）一并收进来。
    readonly property bool isSettingRow: true
    // 搜索跳转后的短暂高亮：只换标签色，不画底、不改布局（画底要再包一层父项，
    // 会把 ColumnLayout 的 Layout 链改一遍，代价远大于收益）。
    property bool highlighted: false
    // 决策层：默认值、生效时机、后果。悬停「?」才显示，默认不占版面。
    property string hint: ""
    // 技术层：配置键与格式。跟说明同处「?」浮层，等宽字排在细线下。
    property string tech: ""
    // 标签列宽（3.3）：钉住之后「标签 / 问号 / 控件列」三者在同一页里都落在同一条竖线上。
    // 0 = 不钉（标签宽随文字走，3.2 及以前的行为），仅给需要横排的少数行留出口。
    property int labelWidth: tokens.settingLabelW
    // 实际是否钉列宽：放得下才钉。三栏布局下默认窗口的内容列只有 492，扣掉控件列 320
// 只剩 150 给标签，「HDR 色调映射」当场变「HDR 色调映…」——那是拿整齐换可读性，不划算。
// 所以只在「标签列 + 控件列 + 最小空隙」真放得下时才钉；窄窗保持 3.2.0 的自适应，
// 长标签照常完整显示（此时空隙本来就小，没有「横跳半屏」的问题）。
    readonly property bool pinned: labelWidth > 0 && width >= labelWidth + controlWidth + tokens.spaceM * 2
    readonly property int labelW: pinned ? Math.min(labelWidth, width - controlWidth - tokens.spaceM * 2) : 0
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

    readonly property QtObject tokens: Tokens

    RowLayout {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        // 行高钉在 ctrlH（32）：以前行高由右侧控件隐式高决定，开关（20）行比按钮行（40）
        // 矮 20，整页行距在 28/40/48 之间跳，扫一列标签时视线总要重新对焦（2.2.4）。
        Layout.preferredHeight: tokens.ctrlH
        spacing: tokens.spaceM

        // 标签 + 问号成组贴左。
        // 4.1.2：这里以前是「钉宽 260 的 RowLayout」，注释写的是「问号落在同一条竖线上」，
        // 但 QML 的 RowLayout 在没有 fillWidth 子项时会把余量摊给各格——容器 260、标签 26、
        // 问号 16 时问号实际落在 x=164 而不是 34。机侧实测：标签右缘到问号左缘 134px（音量）、
        // 150px（输出设备）、147px（下混归一化），既没贴住标签，也没排成一条线，
        // 一页二十几个空心圆散在空白里，就是这个页面显得乱的主因。
        // 现在换成 Item + 普通 Row 锚点贴左：问号与标签固定 spaceS（6px），
        // labelW 只作标签的 elide 上限，不再决定问号落点（布局引擎推不动它）。
        Item {
            id: labelGroup
            Layout.minimumWidth: 0
            Layout.preferredWidth: row.pinned ? row.labelW : labelInner.implicitWidth
            Layout.maximumWidth: row.pinned ? row.labelW : 100000
            Layout.alignment: Qt.AlignVCenter
            implicitWidth: labelInner.implicitWidth
            implicitHeight: labelInner.implicitHeight

            Row {
                id: labelInner
                anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter
                spacing: tokens.spaceS

                Text {
                    id: labelText
                    // 钉了列宽时，标签最多吃到「列宽 − 问号 − 间隙」，长标签 elide，
                    // 不挤问号也不压低控件；未钉（窄窗）时按自然宽，完整显示。
                    width: row.pinned
                           ? Math.min(implicitWidth, Math.max(0, row.labelW
                                         - (hintBadge.visible ? hintBadge.width + tokens.spaceS : 0)))
                           : implicitWidth
                    text: row.label
                    color: row.highlighted ? tokens.accent : tokens.text
                    font.pixelSize: tokens.fontM
                    elide: Text.ElideRight
                }

                // 说明问号：给了 hint 或 tech 就出现。悬停出整段说明，离开即收。
                // 3.1：技术层入口（原「参数」字样）并进这个浮层——十行里重复十个「参数」只是噪声，
                // 而配置键本来就是只读信息，跟说明放在一起才是一次悬停拿全（2026-12-24 用户确认）。
                Item {
                    id: hintBadge
                    visible: row.hint !== "" || row.tech !== ""
                    // 普通 Row 不认 Layout 附加属性：这里用锚点做垂直居中，
                    // 横向位置由 Row 排（紧贴标签 + spaceS）。
                    anchors.verticalCenter: parent.verticalCenter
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
                        contentItem: Column {
                            width: Math.max(220, Math.min(380, row.width - 2 * tokens.spaceXL))
                            spacing: tokens.spaceS

                            Text {
                                width: parent.width
                                visible: row.hint !== ""
                                text: row.hint
                                color: tokens.text
                                font.pixelSize: tokens.fontSmall
                                wrapMode: Text.WordWrap
                            }
                            // 技术层：配置键与格式。只读信息，跟说明同一个浮层，不再单占一行字。
                            Rectangle {
                                width: parent.width
                                height: tokens.stroke
                                visible: row.tech !== ""
                                color: tokens.border
                            }
                            Text {
                                width: parent.width
                                visible: row.tech !== ""
                                text: row.tech
                                color: tokens.textMuted
                                font.pixelSize: tokens.fontCaption
                                font.family: tokens.fontMono
                                wrapMode: Text.WordWrap
                            }
                        }
                    }
                }
            }
        }

        Item { Layout.fillWidth: true; Layout.minimumWidth: 0 }

        // 统一控件列（3.2）：同页所有行共用一条控件列，满列控件占满它、窄控件在列内右对齐。
        // 3.1 只把底槽总宽钉住了，行与行之间的左边界仍各走各的——字幕页同一列里控件左端能差
        // 260px（ASS 样式 630 / 字号 890 / 字重 930），扫一列时视线每行都要重新找起点。
        Item {
            id: contentSlot
            Layout.alignment: Qt.AlignVCenter
            Layout.preferredHeight: tokens.ctrlH
            // 兜底：行里塞了比控件列还宽的东西（预览图、路径框）时按内容撑开，不许压窄控件。
            Layout.preferredWidth: row.controlWidth > 0
                                   ? Math.max(row.controlWidth, contentRow.implicitWidth)
                                   : contentRow.implicitWidth

            Row {
                id: contentRow
                // 靠右：满列控件宽度正好等于控件列，等效左对齐；窄控件自然右对齐。
                anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter
                spacing: tokens.spaceS
            }
        }
    }

    // 统一控件列宽：0 = 不参与（控件各自贴右，3.1 及以前的行为）。
    property int controlWidth: tokens.settingControlW

    // 把控件列宽分给「吃列宽」的控件：声明了 slotWidth 的（底槽 / 下拉 / 滑杆）才有。
    // 步进器与开关不声明，于是保持自身宽度、在列内右对齐——它们是「数值微调 / 二元」控件，
    // 拉成 320 会让 − 与 + 相隔 250px，从读数移到按钮要走一趟，反而更费操作。
    function applyControlColumn() {
        if (contentRow === undefined)
            return
        var slots = []
        var fixedWidth = 0
        for (var i = 0; i < contentRow.children.length; ++i) {
            var child = contentRow.children[i]
            if (!child || !child.visible)
                continue
            if (child.slotWidth !== undefined) {
                slots.push(child)
            } else if (child.implicitWidth !== undefined) {
                // 与满列控件同排的定宽控件（步进器、开关、按钮）要先把宽度扣出来，
                // 否则满列控件仍按整列宽平分，一行总宽比列还宽，会向左压到标签区。
                // 3.10.0 读数轨 + 步进器就是这种组合（轨吃余量，步进器保持自身宽）。
                fixedWidth += child.implicitWidth
            }
        }
        if (slots.length === 0)
            return
        var spacing = contentRow.spacing * Math.max(0, contentRow.children.length - 1)
        // 一行里多个满列控件时平分列宽（减掉格间距与定宽控件），不然两个 320 会叠成 640 溢出到标签区。
        var width = row.controlWidth > 0
                    ? Math.max(0, (row.controlWidth - spacing - fixedWidth) / slots.length)
                    : 0
        for (var j = 0; j < slots.length; ++j)
            slots[j].slotWidth = width
    }

    onControlWidthChanged: applyControlColumn()
    Component.onCompleted: applyControlColumn()
}
