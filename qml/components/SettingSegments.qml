import QtQuick
import QtQuick.Controls.Basic
import "../tokens"

// 一次点完的「多选一」：所有档位收进**一块底槽**，只有选中格填色。
// 2.9 的芯片平铺是「每个档位各做一个按钮」，十行扫下来是一排排长短不一的方块，右边缘看着乱；
// 3.1 改成槽内分格：整块是一个控件，格间无空隙，选中格才浮起来（2026-12-24 用户口径：
// 「与其每个值都做成一个按钮，做成一个容器多个标签会好很多」）。
// 接口不变（options / current / picked），所以四十处调用点都不用改。
// 档位多到槽里塞不下（字幕字体 6 档、声道 14 档、服务器库按后端返回）仍用 SettingSelect。
// token-exempt: 3.10.0 的 12px 色样块用 radiusXS（4），底槽与选中格仍是 radiusS（8）——
// 两档圆角分属「色样」与「槽/格」两个族，不是同一控件在不同状态间跳档。
Item {
    id: segments

    // [{ label: "...", value: ..., swatch: ["#..", "#.."] }]；current 保存当前 value。
    // swatch 可选：给了就在标签前画一块 12×12 色样，1 色=单块、2 色=左右分半、3 色=上中下三横带。
    // 3.10.0 明暗三档用它把「这套配色长什么样」直接画出来——三档原来只有「跟随系统/浅色/深色」
    // 六个字，用户必须先切一次才知道切过去是什么（2026-12-25 用户口径：可视化内容太少）。
    property var options: []
    property var current: undefined
    signal picked(var value)
    // 0 = 按档位里最长的文字定宽；>0 = 钉死总宽（同页多行要一条右边界时给同一个值）。
    property int slotWidth: 0
    // 槽内留边：选中格的药丸不能贴到槽壁上。
    readonly property int inset: 2

    // 只要有任意一档带色样，整槽统一加宽（格子等宽，单独给一档加宽会挤出锯齿）。
    readonly property bool anySwatch: {
        for (var i = 0; i < options.length; ++i) {
            if (options[i].swatch !== undefined && options[i].swatch !== null
                    && options[i].swatch.length > 0)
                return true
        }
        return false
    }
    // 色样 14×14：12 在 32 高的槽里读起来像个图标，和 12px 标签不成比例；
// 14 才让「这套配色长什么样」先被看见，而不是被当成装饰点。
    readonly property int swatchW: 14
    readonly property int swatchGap: tokens.spaceS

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
            const w = (optionWidths[i] || 0) + tokens.spaceM * 2
                + (anySwatch ? swatchW + swatchGap : 0)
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

    readonly property QtObject tokens: Tokens
    property var optionWidths: []
    readonly property real measuredFontM: tokens.fontM
    onMeasuredFontMChanged: remeasureOptions()
    onOptionsChanged: remeasureOptions()
    Component.onCompleted: remeasureOptions()
    TextMetrics { id: labelMetrics; font.pixelSize: tokens.fontM }

    // TextMetrics 只量当前 text，所以逐个赋值再读 advanceWidth。
    // 量宽不能放在 cellWidth 的响应式绑定里：写 labelMetrics.text 会重新触发
    // "cellWidth" 绑定环，设置页加载时同一条告警能刷上百次。改成 options/fontM
    // 变化时一次性量好写进 optionWidths，cellWidth 只读缓存。
    function remeasureOptions() {
        const widths = []
        for (var i = 0; i < options.length; ++i) {
            labelMetrics.text = String(options[i].label)
            widths.push(labelMetrics.advanceWidth)
        }
        optionWidths = widths
    }

    // 底槽：一块连续的面，不是一堆并排的小块。
    Rectangle {
        id: track
        anchors.fill: parent
        radius: tokens.radiusS
        color: tokens.segTrack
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

                Row {
                    anchors.centerIn: parent
                    spacing: segments.swatchGap

                    // 色样：1 色单块、2 色左右分半、3 色上中下三横带。
                    // 跟随系统那一档给的是 2 色（左浅右深）——它跟「深色」必须一眼能分开，
                    // 否则两块一样的色板就是在制造歧义（2026-12-25 稿面向修）。
                    Item {
                        visible: cell.modelData.swatch !== undefined
                                 && cell.modelData.swatch !== null
                                 && cell.modelData.swatch.length > 0
                        width: segments.swatchW
                        height: segments.swatchW
                        anchors.verticalCenter: parent.verticalCenter

                        Repeater {
                            model: (cell.modelData.swatch && cell.modelData.swatch.length) || 0
                            delegate: Rectangle {
                                required property int index
                                readonly property int count: cell.modelData.swatch.length
                                // 2 色：左右各半；3 色：上中下三等分。
                                width: count === 2 ? Math.round(segments.swatchW / 2) : segments.swatchW
                                height: count === 2 ? segments.swatchW
                                                    : Math.round(segments.swatchW / count)
                                x: count === 2 ? index * width : 0
                                y: count === 2 ? 0 : index * height
                                color: cell.modelData.swatch[index]
                                radius: count === 1 ? tokens.radiusXS : 0
                            }
                        }

                        // 外框：色样贴着底槽时，浅色那半会与槽壁糊在一起。
                        Rectangle {
                            anchors.fill: parent
                            radius: tokens.radiusXS
                            color: "transparent"
                            border.width: tokens.stroke
                            border.color: tokens.border
                        }
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: cell.modelData.label
                        color: cell.active ? tokens.chipActiveInk : tokens.text
                        font.pixelSize: tokens.fontM
                        font.weight: cell.active ? Font.DemiBold : Font.Normal
                    }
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
