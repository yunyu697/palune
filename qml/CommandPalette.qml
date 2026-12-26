import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "tokens"

// 命令面板：Ctrl+K 唤出，输名字或键位找动作。
//
// 数据只有一处来源——C++ 的 ActionRegistry（context property `actions`）。
// 面板里**不写任何动作 id**：写一条就等于多出一份清单，改表不改面板（C10-5 会判红）。
// 空查询时列「高频」：哪些算高频由 specs/capabilities.tsv 的 rank 列决定，
// 面板只管按 rank 升序摆，不自带一套自己的排序偏好。
Popup {
    id: paletteRoot

    parent: Overlay.overlay
    width: parent ? parent.width : 0
    height: parent ? parent.height : 0
    padding: 0
    modal: true
    dim: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
    focus: true

    Tokens { id: tokens }

    // 打开时拉一次快照：面板是短命浮层，不需要跟着键位改动作实时重排；
    // 每次打开都重新取，改完键位再唤出看到的自然是新值。
    property var allActions: []
    property string query: ""
    property int current: 0
    // 空窗（没有片源）时窗口是自己透出去的：由 Main 绑定 hasFile 的反面，
    // 遮罩要先铺一块 stageIdle 不透明底，否则桌面会从面板背后透出来。
    property bool solidBackdrop: false

    readonly property var results: filterActions(query)

    // 行高与「一屏能露几整行」：列表只露整行，不做半行切边——
    // 半个字被切掉看起来像布局坏了，实际只是滚动区，观感与「列表在这继续」差很远。
    readonly property int rowH: 40
    // 卡片里除列表以外的高度：上下内边距 + 输入框 + 提示行 + 两处间距。
    readonly property int chromeH: tokens.spaceL * 2 + tokens.ctrlH + tokens.lineCaption
                                   + tokens.spaceS * 2
    // 结果少时卡片跟着矮，不撑一屏空白；多了到 8 行封顶，其余列表内滚动。
    readonly property int maxRows: 8
    readonly property int cardH: Math.min(chromeH + Math.min(results.length, maxRows) * rowH,
                                          (parent ? parent.height : 640) - tokens.space3XL * 4)
    readonly property int visibleRows: Math.max(1, Math.floor((cardH - chromeH) / rowH))

    function openWith(text) {
        allActions = (typeof actions !== "undefined" && actions) ? actions.actions() : []
        query = text === undefined || text === null ? "" : String(text)
        current = 0
        open()
    }

    function tokens_of(text) {
        return String(text).toLowerCase().split(/\s+/).filter(function (t) { return t.length > 0 })
    }

    function actionHaystack(a) {
        const keys = a.keys ? [a.keys.windows, a.keys.macos, a.keys.linux].join(" ") : ""
        return (a.id + " " + a.zh + " " + a.en + " " + a.group + " " + keys).toLowerCase()
    }

    // 匹配口径与设置页快捷键筛选一致：按词拆、「与」关系，空格与 + 都是分隔符。
    function filterActions(text) {
        const words = tokens_of(text)
        const hits = []
        for (let i = 0; i < allActions.length; ++i) {
            const a = allActions[i]
            const hay = actionHaystack(a)
            let ok = true
            for (let w = 0; w < words.length; ++w) {
                if (hay.indexOf(words[w]) < 0) {
                    ok = false
                    break
                }
            }
            if (ok)
                hits.push(a)
        }
        if (words.length > 0)
            return hits
        // 空查询：只留高频，按声明里的 rank 升序——排序位不在面板里另定一套。
        const hot = hits.filter(function (a) { return a.rank > 0 })
        hot.sort(function (x, y) { return x.rank - y.rank })
        return hot
    }

    function keyLabel(a) {
        if (!a.keys)
            return ""
        const p = Qt.platform.os === "osx" ? a.keys.macos
              : Qt.platform.os === "windows" ? a.keys.windows
              : a.keys.linux
        return String(p || "")
    }

    function run(index) {
        const a = paletteRoot.results[index]
        if (!a)
            return
        // 先收面板再派发：有的动作会开别的浮层（设置、媒体库、轨道菜单），
        // 面板后关会盖在它们上面。
        const id = String(a.id)
        close()
        win.action(id)
    }

    function move(delta) {
        const n = paletteRoot.results.length
        if (n === 0)
            return
        paletteRoot.current = (paletteRoot.current + delta + n) % n
        resultList.positionViewAtIndex(paletteRoot.current, ListView.Contain)
    }

    // 取证探针（声明表里 kind=internal 的 paletteProbe）：
    // 外部没法往这个进程里发按键时，用同一批函数走一遍选中移动与执行，
    // 证明 move()/run() 本身对；「按键到处理器」那一层仍需真机手测。
    // 用 + 分隔而不是逗号：--ui-actions 自己按逗号拆步骤。
    function probe(script) {
        const steps = String(script).split("+")
        for (let i = 0; i < steps.length; ++i) {
            const step = steps[i].trim()
            if (step === "down")
                move(1)
            else if (step === "up")
                move(-1)
            else if (step === "run")
                run(paletteRoot.current)
            else if (step === "close")
                close()
        }
    }

    onOpened: {
        queryField.text = paletteRoot.query
        queryField.forceActiveFocus()
    }
    onResultsChanged: current = 0

    contentItem: Item {
        // 遮罩分两层：有片源时只压 scrim（画面还看得见）；空窗时先铺一块 stageIdle 不透明底。
        // 空窗的窗口是自己透出去的，只压 scrim 会让桌面从面板背后透出来——
        // 「无画面时舞台是 stageIdle」这条口径在覆盖层上也得守，否则同一块遮罩随背后变脸。
        Rectangle {
            anchors.fill: parent
            visible: paletteRoot.solidBackdrop
            color: tokens.stageIdle

            MouseArea {
                anchors.fill: parent
                onClicked: paletteRoot.close()
            }
        }

        Rectangle {
            anchors.fill: parent
            color: tokens.scrim

            MouseArea {
                anchors.fill: parent
                onClicked: paletteRoot.close()
            }
        }

        Rectangle {
            id: card
            anchors.horizontalCenter: parent.horizontalCenter
            // 靠上而不居中：找动作时视线在屏幕上部，居中会让输入框离视线更远。
            y: Math.round(parent.height * 0.14)
            width: Math.min(560, parent.width - tokens.space3XL * 2)
            // 高度跟着结果条数走（上限 8 行），不做固定一屏：3 条结果时不该留一大片空白。
            height: paletteRoot.cardH
            radius: tokens.radiusL
            color: tokens.layerPopover
            border.width: tokens.stroke
            border.color: tokens.border

            // 吞掉卡片内的点击：否则点在卡片空白处会穿到遮罩、把面板关掉。
            MouseArea { anchors.fill: parent }

            ColumnLayout {
                anchors.fill: parent
                anchors.margins: tokens.spaceL
                spacing: tokens.spaceS

                TextField {
                    id: queryField
                    Layout.fillWidth: true
                    Layout.preferredHeight: tokens.ctrlH
                    font.pixelSize: tokens.fontS
                    color: tokens.text
                    placeholderText: qsTr("搜索动作，或输入键位…")
                    placeholderTextColor: tokens.textFaint
                    selectByMouse: true

                    background: Rectangle {
                        color: tokens.layerSunken
                        radius: tokens.radiusS
                        border.width: tokens.stroke
                        border.color: queryField.activeFocus ? tokens.accent : tokens.border
                    }

                    onTextChanged: paletteRoot.query = text

                    Keys.onDownPressed: function (event) {
                        paletteRoot.move(1)
                        event.accepted = true
                    }
                    Keys.onUpPressed: function (event) {
                        paletteRoot.move(-1)
                        event.accepted = true
                    }
                    Keys.onReturnPressed: function (event) {
                        paletteRoot.run(paletteRoot.current)
                        event.accepted = true
                    }
                    Keys.onEnterPressed: function (event) {
                        paletteRoot.run(paletteRoot.current)
                        event.accepted = true
                    }
                }

                Text {
                    Layout.fillWidth: true
                    visible: paletteRoot.results.length === 0
                    text: paletteRoot.query === "" ? qsTr("还没有可用的动作") : qsTr("没有匹配的动作")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontS
                }

                ListView {
                    id: resultList
                    Layout.fillWidth: true
                    // 高度只露整行；超过一屏的行在列表内部滚动。
                    Layout.preferredHeight: Math.min(paletteRoot.results.length,
                                                     paletteRoot.visibleRows) * paletteRoot.rowH
                    clip: true
                    model: paletteRoot.results
                    currentIndex: paletteRoot.current
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: Rectangle {
                        required property int index
                        required property var modelData

                        width: resultList.width
                        height: paletteRoot.rowH
                        radius: tokens.radiusS
                        // 选中态用 ListView.isCurrentItem：它由 ListView 在 currentIndex 变化时主动刷新，
                        // 手写 index === current 在 delegate 里读不到更新（跨 delegate context 的绑定不刷新）。
                        color: ListView.isCurrentItem
                               ? tokens.selFill
                               : (rowMouse.containsMouse ? tokens.stateHover : "transparent")

                        // 选中记号：2px 竖条贴左内缘（与章节列表、媒体库同一套面线分离口径）。
                        Rectangle {
                            visible: ListView.isCurrentItem
                            anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            width: tokens.selMarkerW
                            height: parent.height - tokens.selMarkerInset * 2
                            radius: tokens.selMarkerW / 2
                            color: tokens.accent
                        }

                        Text {
                            id: nameText
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, parent.width * 0.52)
                            text: modelData.zh
                            color: tokens.text
                            font.pixelSize: tokens.fontS
                            elide: Text.ElideRight
                        }

                        Text {
                            anchors.left: nameText.right
                            anchors.leftMargin: tokens.spaceM
                            anchors.right: keyText.left
                            anchors.rightMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.en
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                            elide: Text.ElideRight
                        }

                        Text {
                            id: keyText
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, parent.width * 0.26)
                            text: paletteRoot.keyLabel(modelData)
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontCaption
                            font.family: tokens.fontMono
                            horizontalAlignment: Text.AlignRight
                            elide: Text.ElideRight
                        }

                        MouseArea {
                            id: rowMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onEntered: paletteRoot.current = index
                            onClicked: paletteRoot.run(index)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: tokens.spaceS

                    Text {
                        Layout.fillWidth: true
                        text: qsTr("↑↓ 选择 · Enter 执行 · Esc 关闭")
                        color: tokens.textFaint
                        font.pixelSize: tokens.fontCaption
                        elide: Text.ElideRight
                    }

                    Text {
                        text: qsTr("%1 个动作").arg(paletteRoot.results.length)
                        color: tokens.textFaint
                        font.pixelSize: tokens.fontCaption
                    }
                }
            }
        }
    }
}