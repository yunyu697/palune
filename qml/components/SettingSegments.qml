import QtQuick
import QtQuick.Controls.Basic
import "../tokens"

// 一次点完的「多选一」：所有档位收进**一块底槽**，只有选中格填色。
// 2.9 的芯片平铺是「每个档位各做一个按钮」，十行扫下来是一排排长短不一的方块，右边缘看着乱；
// 3.1 改成槽内分格：整块是一个控件，格间无空隙，选中格才浮起来（2026-12-24 用户口径：
// 「与其每个值都做成一个按钮，做成一个容器多个标签会好很多」）。
// 接口不变（options / current / picked），所以四十处调用点都不用改。
// 档位多到槽里塞不下（字幕字体 6 档、声道 14 档、服务器库按后端返回）仍用 SettingSelect。
Item {
    id: segments

    // [{ label: "...", value: ... }]；current 保存当前 value。
    property var options: []
    property var current: undefined
    signal picked(var value)
    // 0 = 按档位里最长的文字定宽；>0 = 钉死总宽（同页多行要一条右边界时给同一个值）。
    property int slotWidth: 0
    // 槽内留边：选中格的药丸不能贴到槽壁上。
    readonly property int inset: 2

    // Row 时代高度就是 ctrlH；槽体沿用同一高度，设置行的行距与控件对齐不用重排。
    height: tokens.ctrlH
    activeFocusOnTab: true

    readonly property int currentIndex: {
        for (var i = 0; i < options.length; ++i) {
            if (options[i].value === current)
                return i
        }
        return -1
    }

    // 等宽格：档位宽度按「最长的那个标签」定，同一槽里的格子一样宽，
    // 文字长短不一时格线才不会挤成锯齿。
    // 量宽用 TextMetrics 的 advanceWidth **属性**（赋 text 后读值），不是方法——
    // 写成 advanceWidth(label) 会在运行时报「不是函数」，绑定静默失败、cellWidth 变 0，
    // 整块槽塌成一条 4px 竖线（2026-12-24 机侧抓图发现，静态门禁与 --qml-check 都查不到）。
    readonly property real cellWidth: {
        if (options.length === 0)
            return tokens.ctrlH
        if (slotWidth > 0)
            return Math.max(tokens.ctrlH, (slotWidth - inset * 2) / options.length)
        var widest = 0
        for (var i = 0; i < options.length; ++i) {
            const w = measureWidth(String(options[i].label)) + tokens.spaceM * 2
            if (w > widest)
                widest = w
        }
        return Math.max(tokens.ctrlH, widest)
    }

    width: options.length === 0 ? 0 : cellWidth * options.length + inset * 2
    // 隐式尺寸必须跟着算出来：控件挂在 SettingRow 的 Row 里，再由 RowLayout 量宽。
    // 只写 width 时隐式宽仍是 0，布局会按 0 摆（播放页四行整块塌成一条 4px 竖线，
    // 2026-12-24 机侧抓图发现）；鼠标页那几行给了 slotWidth，宽度偶然没塌，把问题盖住了。
    implicitWidth: width
    implicitHeight: height

    Tokens { id: tokens }
    TextMetrics { id: labelMetrics; font.pixelSize: tokens.fontM }

    // TextMetrics 只量当前 text，所以逐个赋值再读 advanceWidth。
    function measureWidth(labelText) {
        labelMetrics.text = labelText
        return labelMetrics.advanceWidth
    }

    // 底槽：一块连续的面，不是一堆并排的小块。
    Rectangle {
        id: track
        anchors.fill: parent
        radius: tokens.radiusS
        color: tokens.layerSunken
        border.width: tokens.stroke
        border.color: segments.activeFocus ? tokens.borderStrong : tokens.border
        opacity: segments.enabled ? 1 : 0.45
    }

    Row {
        anchors.fill: parent
        anchors.margins: segments.inset
        spacing: 0

        Repeater {
            model: segments.options
            delegate: Item {
                id: cell
                required property int index
                required property var modelData

                readonly property bool active: segments.currentIndex === index

                width: segments.cellWidth
                height: parent.height

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: tokens.stroke
                    radius: tokens.radiusS - 1
                    color: cell.active ? tokens.chipActiveFill
                                       : (cellHover.containsMouse && segments.enabled
                                          ? tokens.stateHover : "transparent")
                    border.width: cell.active ? tokens.stroke : 0
                    border.color: tokens.chipActiveBorder
                }

                Text {
                    anchors.centerIn: parent
                    width: parent.width - tokens.spaceS * 2
                    text: cell.modelData.label
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideRight
                    color: cell.active ? tokens.chipActiveInk : tokens.text
                    font.pixelSize: tokens.fontM
                    font.weight: cell.active ? Font.DemiBold : Font.Normal
                }

                MouseArea {
                    id: cellHover
                    anchors.fill: parent
                    hoverEnabled: true
                    enabled: segments.enabled
                    cursorShape: segments.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: {
                        segments.forceActiveFocus()
                        segments.picked(cell.modelData.value)
                    }
                }
            }
        }
    }

    // 键盘：左右键换档（与格序一致），空格/回车不做事——档位已经全在屏幕上，
    // 「再点一下」没有可表达的语义。
    Keys.onPressed: function (event) {
        if (options.length === 0)
            return
        var step = 0
        if (event.key === Qt.Key_Left)
            step = -1
        else if (event.key === Qt.Key_Right)
            step = 1
        if (step === 0)
            return
        var index = currentIndex
        if (index < 0)
            index = step > 0 ? -1 : 0
        var next = (index + step + options.length) % options.length
        segments.picked(options[next].value)
        event.accepted = true
    }
}