import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "tokens"

// 命令面板：Ctrl+K 唤出，一个框里同时找动作和设置项。
//
// 数据只有两处来源，都是运行期取、面板里不存清单：
//   · 动作 —— C++ 的 ActionRegistry（context property `actions`），唯一声明源是
//     specs/capabilities.tsv。面板里**不写任何动作 id**（C10-5 会判红）。
//   · 设置项 —— 设置页现算的索引（`win.settingEntries()`，来自各页 SettingRow）。
//     不把设置行抄进 TSV：那是第二份清单，改一处不改另一处，正是本批要消灭的东西。
// 空查询时列「高频」：哪些算高频由 rank 列决定，面板只管按 rank 升序摆。
// 有查询时动作在前、设置在后（设置项各占一行、最多 maxSettingHits 条，
// 否则一百多行设置会把几条动作挤出屏）。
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

    readonly property QtObject tokens: Tokens

    // 打开时拉一次快照：面板是短命浮层，不需要跟着键位改动作实时重排；
    // 每次打开都重新取，改完键位再唤出看到的自然是新值。
    property var allActions: []
    property var allSettings: []
    property string query: ""
    property int current: 0
    // 空窗（没有片源）时窗口是自己透出去的：由 Main 绑定 hasFile 的反面，
    // 遮罩要先铺一块 stageIdle 不透明底，否则桌面会从面板背后透出来。
    property bool solidBackdrop: false

    // 设置项命中上限：动作是几十条、设置是一百多行，不封顶时搜「字幕」
    // 会得到一百多条设置、把「字幕延迟 +0.5s」这类动作压到看不见。
    readonly property int maxSettingHits: 8

    readonly property var results: buildResults(query)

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
        // 设置索引由设置页现算：面板只消费。取不到就退化成「只有动作」，不报错、不空转。
        allSettings = (typeof win !== "undefined" && win && win.settingEntries)
                      ? win.settingEntries() : []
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

    // 设置项的搜索面：标签 + 配置键 + 所在页名。页名进 haystack 才搜得到
    // 「外观」「播放」这类按页记的位置（用户记住的常常是页，不是行）。
    function settingHaystack(s) {
        return (s.label + " " + (s.tech || "") + " " + (s.pageTitle || "")).toLowerCase()
    }

    function matches(hay, words) {
        for (let w = 0; w < words.length; ++w) {
            if (hay.indexOf(words[w]) < 0)
                return false
        }
        return true
    }

    // 动作行与设置行收成同一种形状，delegate 只认 kind，不各写一套分支：
    //   zh 主行 / sub 次行 / right 右列（动作是键位，设置是所在页）
    function asAction(a) {
        return { "kind": "action", "id": a.id, "zh": a.zh, "en": a.en,
                 "sub": a.en, "right": keyLabel(a), "rightMono": true, "rank": a.rank }
    }

    function asSetting(s) {
        // 次行留空：tech 是配置键（形如 "[history] excludes"），那是搜索用的材料、
        // 不是给人读的文案；设置行在面板里的身份由右列的页名承担。
        return { "kind": "setting", "key": s.key, "zh": s.label, "en": "",
                 "sub": "", "right": s.pageTitle || "", "rightMono": false, "rank": 0 }
    }

    // 匹配口径与设置页快捷键筛选一致：按词拆、「与」关系，空格与 + 都是分隔符。
    function buildResults(text) {
        const words = tokens_of(text)
        const hits = []
        for (let i = 0; i < allActions.length; ++i) {
            const a = allActions[i]
            if (matches(actionHaystack(a), words))
                hits.push(asAction(a))
        }
        if (words.length === 0) {
            // 空查询：只留高频，按声明里的 rank 升序——排序位不在面板里另定一套。
            // 设置项不进高频：一百多行没有「常用」可排，混进来只会把动作挤走。
            const hot = hits.filter(function (a) { return a.rank > 0 })
            hot.sort(function (x, y) { return x.rank - y.rank })
            return hot
        }
        // 有查询：动作按高频优先（rank>0 在前、rank 升序），再是设置项。
        hits.sort(function (x, y) {
            const rx = x.rank > 0 ? x.rank : 999
            const ry = y.rank > 0 ? y.rank : 999
            return rx - ry
        })
        let settingHits = 0
        for (let j = 0; j < allSettings.length && settingHits < maxSettingHits; ++j) {
            const s = allSettings[j]
            if (matches(settingHaystack(s), words)) {
                hits.push(asSetting(s))
                ++settingHits
            }
        }
        return hits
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
        // 先收面板再派发：设置与部分动作会开别的窗/浮层（设置页、媒体库、轨道菜单），
        // 面板后关会盖在它们上面。
        close()
        if (a.kind === "setting")
            win.openSettingAt(String(a.key))
        else
            win.action(String(a.id))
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
                    placeholderText: qsTr("搜索动作或设置，或输入键位…")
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
                    text: paletteRoot.query === "" ? qsTr("还没有可用的动作") : qsTr("没有匹配的动作或设置")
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
                            text: modelData.sub
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                            elide: Text.ElideRight
                        }

                        // Qt 6 没有 Qt.application.font，家族名从隐藏 Text 取（它继承父链字体，
                        // 也就是界面正文的家族）。见 tools/release/check_qml.ps1 第三条判据。
                        Text {
                            id: bodyFontProbe
                            visible: false
                            text: ""
                        }

                        Text {
                            id: keyText
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceM
                            anchors.verticalCenter: parent.verticalCenter
                            width: Math.min(implicitWidth, parent.width * 0.26)
                            // 右列：动作是键位（等宽），设置项是所在页名（界面正文字体——
                            // 令牌层没有「正文家族」这一档，正文就是系统默认家族，这里照它取）。
                            // 同一列表两种行靠这一列区分来源，行内不再单独加分组标签。
                            text: modelData.right
                            color: tokens.textMuted
                            font.pixelSize: tokens.fontCaption
                            font.family: modelData.rightMono ? tokens.fontMono
                                                             : bodyFontProbe.font.family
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
                        text: qsTr("%1 项").arg(paletteRoot.results.length)
                        color: tokens.textFaint
                        font.pixelSize: tokens.fontCaption
                    }
                }
            }
        }
    }
}
