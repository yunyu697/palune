import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../tokens"

// 应用内右键菜单（4.9.0 / T-82）。
//
// 为什么不用 Controls 的 Menu/MenuItem：Basic 样式只让底板跟着 palette 走，行本身
// 仍是系统默认——没有勾选位、没有内距控制、悬停色与文字色不听主题、分隔线是一条
// 灰杠、子菜单靠系统箭头。三皮肤下唯一变化的是那一圈底色，所以用户看到的是
// 「右键菜单完全没做」。这里把整张表自绘：行高、内距、悬停、勾选位、分隔线、
// 子菜单箭头各只有一个来源，三皮肤同一份口径。
//
// 调用约定（菜单只负责画与派发，不认业务）：
//   entries = [{ label, run, checkable, checked, enabled, visible, danger }     // 普通行
//              { kind: "sep" }                                                  // 分隔线
//              { kind: "sub", label, entries: [...] }]                          // 二级
//   run 是一个闭包：点中后菜单自己关闭，再调它。菜单不认识 win.action，
//   也就不会出现「组件里硬编码一份动作名、调用方心里另有一份」的分叉。
//   二级菜单由调用方再开一个实例（组件不实例化自己），保证只有一层嵌套。
Popup {
    id: root

    property var entries: []
    // 图标目录由调用方给（三皮肤/面板各自持有自己的 iconBase）。
    property string iconBase: ""
    // 令牌必须由调用方传同一份实例：组件自己 new 一个 Tokens，会在弹层上下文里
    // 读到另一套明暗（实测整张表变白底黑字），主体与菜单各说一套话。
    required property QtObject tokens

    // 点中普通行（菜单已关闭）
    signal activated(var entry)
    // 点中带二级的行：回调方把 entry.entries 交给另一个实例，在 point 处打开
    signal subRequested(var entry, point at)

    parent: Overlay.overlay
    width: tokens.menuW
    padding: tokens.spaceXS
    modal: false
    dim: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    // 打开位置钳制在窗口内：右键点在右下角时，菜单不能有一半落在窗口外。
    // 只钳制不做翻转——翻转会让「点在哪里」与「菜单从哪里长出来」脱钩。
    //
    // 高度必须由 entries 自己算（wantedContentH），不能读 column.implicitHeight：
    // 调用方是「先设 entries、紧接着调 openAt」，此刻 Repeater 的 delegate 还没建出来，
    // 读到的 implicitHeight 是 0 —— 实测因此 y 完全没被夹，菜单从窗口底边溢出。
    function openAt(px, py) {
        const boundsW = root.parent ? root.parent.width : 0
        const boundsH = root.parent ? root.parent.height : 0
        const gap = tokens.spaceXS
        const chrome = root.topPadding + root.bottomPadding
        // 两个上限一起夹：窗口剩余高度（不溢出底边）与 16 行的菜单上限（不顶满整窗）。
        // 只夹窗口高度时，35 项主菜单会把菜单拉到 y=spaceXS、高度等于整窗，
        // 光标在哪里完全看不出关系——那就不是菜单而是一块板。
        const room = Math.max(tokens.rowH * 4,
                              Math.min(boundsH - gap * 2 - chrome,
                                       tokens.rowH * tokens.menuMaxRows))
        root.listMaxH = root.snapToRows(Math.min(root.wantedContentH, room))
        const h = root.listMaxH + chrome
        root.x = Math.max(gap, Math.min(px, boundsW - root.width - gap))
        root.y = Math.max(gap, Math.min(py, boundsH - h - gap))
        root.open()
    }

    // 这张表展开后应该多高：只按行本身的行高与分隔线累加，与布局、时机无关。
    readonly property int wantedContentH: {
        const list = root.entries || []
        let total = 0
        for (let i = 0; i < list.length; ++i) {
            const entry = list[i]
            if (entry === null || entry === undefined || entry.visible === false)
                continue
            total += entry.kind === "sep" ? tokens.spaceM : tokens.rowH
        }
        return total
    }

    // 把预算裁成「整行」的边界：预算 480 遇上 30 行 + 8 分隔线时，最后一行会被
    // 切一半（截图取证里「书签…」只剩上半截），看着像裁切 bug 而不是「还有更多」。
    // 这里只保留放得下的整行，剩下的一律靠滚动。
    function snapToRows(budget) {
        const list = root.entries || []
        let total = 0
        for (let i = 0; i < list.length; ++i) {
            const entry = list[i]
            if (entry === null || entry === undefined || entry.visible === false)
                continue
            const rowH = entry.kind === "sep" ? tokens.spaceM : tokens.rowH
            if (total + rowH > budget)
                break
            total += rowH
        }
        return total > 0 ? total : Math.min(budget, tokens.rowH)
    }

    // 有勾选项才留勾选位：全体无勾选（如「打开最近」）时不留一条空沟，
    // 但同一张表里必须一致——否则「窗口置顶」与「退出」的标签会差一格。
    readonly property bool hasChecks: {
        const list = root.entries || []
        for (let i = 0; i < list.length; ++i) {
            if (list[i] && list[i].checkable === true)
                return true
        }
        return false
    }

    // 菜单最高不超过窗口：35 项中文全展开约 1100px，900 高的窗口里必须能滚，
    // 否则下半截（截图/设置/退出）永远在窗外——菜单"没做"的一部分就是这个。
    // listMaxH 由 openAt 每次按「点击位置到窗口底边」算好；没开过时按整窗预算兜底。
    property int listMaxH: 0
    readonly property int listBudget: root.listMaxH > 0 ? root.listMaxH : root.wantedContentH

    // 底板必须自己画：Popup 的 Basic 样式只给一块 palette 底（浅色近白），
    // 压在视频上的深色界面里会变成一张白纸。
    background: Rectangle {
        // token-exempt: 底板 radiusM 与行高亮 radiusS 是同心圆角（外大内小，间距 spaceXS），
        // 与「同一控件族只允许一档」不冲突——这是两层同心的面板/行，不是一族控件。
        radius: tokens.radiusM
        color: tokens.layerPopover
        border.width: tokens.stroke
        border.color: tokens.border
    }

    contentItem: Flickable {
        id: flick
        implicitWidth: tokens.menuW - root.leftPadding - root.rightPadding
        implicitHeight: Math.min(column.implicitHeight, root.listBudget)
        contentWidth: width
        contentHeight: column.implicitHeight
        boundsBehavior: Flickable.StopAtBounds
        clip: true

        ScrollBar.vertical: ScrollBar {
            id: bar
            width: tokens.spaceM
            policy: flick.contentHeight > flick.height ? ScrollBar.AsNeeded : ScrollBar.AlwaysOff
            contentItem: Rectangle {
                implicitWidth: tokens.spaceXS
                radius: tokens.spaceXS / 2
                color: bar.pressed ? tokens.textMuted : tokens.borderStrong
            }
        }

        Column {
            id: column
            width: flick.width
            spacing: 0

            Repeater {
                model: root.entries

                delegate: Item {
                    id: entryRow
                    required property var modelData
                    required property int index

                    readonly property bool isSep: entryRow.modelData !== null
                                                  && entryRow.modelData !== undefined
                                                  && entryRow.modelData.kind === "sep"
                    readonly property bool isSub: entryRow.modelData !== null
                                                  && entryRow.modelData !== undefined
                                                  && entryRow.modelData.kind === "sub"
                    readonly property bool isChecked: entryRow.modelData !== null
                                                      && entryRow.modelData !== undefined
                                                      && entryRow.modelData.checked === true
                    readonly property bool isDanger: entryRow.modelData !== null
                                                     && entryRow.modelData !== undefined
                                                     && entryRow.modelData.danger === true
                    readonly property bool rowEnabled: entryRow.modelData === null
                                                       || entryRow.modelData === undefined
                                                       || entryRow.modelData.enabled !== false

                    width: column.width
                    height: entryRow.isSep ? tokens.spaceM : tokens.rowH
                    visible: entryRow.modelData === null
                             || entryRow.modelData === undefined
                             || entryRow.modelData.visible !== false

                    // 分隔线：一条 1px 中性线，左右各退一格内距，不与行底板抢注意力。
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        x: tokens.spaceM
                        width: entryRow.width - tokens.spaceM * 2
                        height: tokens.stroke
                        color: tokens.border
                        visible: entryRow.isSep
                    }

                    Rectangle {
                        id: face
                        anchors.fill: parent
                        anchors.topMargin: tokens.spaceHair
                        anchors.bottomMargin: tokens.spaceHair
                        radius: tokens.radiusS
                        // 危险项（移除 / 退出）悬停走 dangerHover：红底只在指到时出现，
                        // 平时只是红字——常驻红底会让人以为那一项已经是错误状态。
                        color: !entryRow.rowEnabled || entryRow.isSep
                               ? "transparent"
                               : (entryRow.isDanger
                                  ? (hover.containsMouse ? tokens.dangerHover : "transparent")
                                  : (hover.containsMouse ? tokens.stateHover : "transparent"))

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: tokens.spaceM
                            anchors.rightMargin: tokens.spaceM
                            spacing: tokens.spaceS

                            // 勾选位：常驻占位（有勾选项时），勾号只在 checked 时画。
                            Item {
                                Layout.preferredWidth: root.hasChecks ? tokens.iconM : 0
                                Layout.preferredHeight: tokens.iconM
                                Layout.alignment: Qt.AlignVCenter

                                Item {
                                    anchors.fill: parent
                                    visible: entryRow.isChecked

                                    // 勾号两条斜杠自绘：图标集里没有 check，字体里的 ✓ 在不同
                                    // 机器上可能是缺字方块，画两条 2px 圆头短杠最稳。
                                    Rectangle {
                                        width: tokens.iconM * 0.3
                                        height: tokens.spaceHair
                                        radius: tokens.spaceHair / 2
                                        color: tokens.accent
                                        x: tokens.iconM * 0.17
                                        y: tokens.iconM * 0.61
                                        rotation: 45
                                        antialiasing: true
                                    }
                                    Rectangle {
                                        width: tokens.iconM * 0.58
                                        height: tokens.spaceHair
                                        radius: tokens.spaceHair / 2
                                        color: tokens.accent
                                        x: tokens.iconM * 0.335
                                        y: tokens.iconM * 0.446
                                        rotation: -45
                                        antialiasing: true
                                    }
                                }
                            }

                            Text {
                                Layout.fillWidth: true
                                text: entryRow.modelData === null
                                      || entryRow.modelData === undefined
                                      || entryRow.modelData.label === undefined
                                      ? "" : entryRow.modelData.label
                                color: !entryRow.rowEnabled ? tokens.textFaint
                                       : (entryRow.isDanger
                                          ? (hover.containsMouse ? tokens.dangerHoverText
                                                                 : tokens.danger)
                                          : tokens.text)
                                font.pixelSize: tokens.fontBody
                                elide: Text.ElideRight
                            }

                            // 二级标记：chevron-down 转 -90° 得到右向箭头，不新造图标。
                            TintedIcon {
                                visible: entryRow.isSub
                                Layout.preferredWidth: tokens.iconS
                                Layout.preferredHeight: tokens.iconS
                                Layout.alignment: Qt.AlignVCenter
                                size: tokens.iconS
                                source: root.iconBase + "chevron-down.svg"
                                color: entryRow.rowEnabled ? tokens.textMuted : tokens.textFaint
                                rotation: -90
                            }
                        }

                        MouseArea {
                            id: hover
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: entryRow.rowEnabled && !entryRow.isSep
                            cursorShape: entryRow.rowEnabled && !entryRow.isSep
                                         ? Qt.PointingHandCursor : Qt.ArrowCursor

                            onClicked: {
                                const entry = entryRow.modelData
                                if (entryRow.isSub) {
                                    // 父层先关再开子层：两层同时在场时，
                                    // 点完子项父菜单还挂着，等于要关两次。
                                    const at = hover.mapToItem(null, hover.width, hover.height / 2)
                                    root.close()
                                    root.subRequested(entry, at)
                                    return
                                }
                                root.close()
                                root.activated(entry)
                            }
                        }
                    }
                }
            }
        }
    }
}