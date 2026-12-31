import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"
import "../components/Dock.js" as Dock
import "../tokens"

ColumnLayout {
    id: shortcutsPage
    // T-122：本页独立成文件按页懒加载，root 由 SettingsPanel Loader 传入。
    property var hostPanel: null
    property real hostWidth: 0
    readonly property Tokens tokens: Tokens
    width: hostWidth
    // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
    // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
    spacing: tokens.spaceM

    // 动作表已经四十多条：一张平铺长表找人靠肉眼扫太慢。
    // 筛选只作用于展示，不改绑定本身（解绑/改键仍按 id 走）。
    // T-122：筛选词放面板根（hostPanel.shortcutFilter），本页懒加载后
    // 仍能在重新进页时还原，也供设置窗 Ctrl+F / Esc 入口统一读写。
    property bool focusKeyRequested: hostPanel.shortcutFocusPending
    property int filterClearTick: hostPanel.shortcutClearTick
    onFocusKeyRequestedChanged: if (focusKeyRequested) requestFilterFocus()
    onFilterClearTickChanged: {
        keyFilterField.text = ""
        hostPanel.shortcutFilter = ""
    }
    function requestFilterFocus() {
        if (!hostPanel.shortcutFocusPending)
            return
        hostPanel.shortcutFocusPending = false
        keyFilterField.forceActiveFocus()
        keyFilterField.selectAll()
    }
    // keyRows()/activeKeyPreset() 都是 C++ 的普通函数，绑定里调用读不到属性依赖，
    // 改完键位表不会自己刷新。用一个自增 tick 当依赖，偏好一变就整体重算一次。
    property int keyTick: 0
    readonly property string activePreset: {
        const tick = shortcutsPage.keyTick
        return tick >= 0 ? prefs.activeKeyPreset() : "custom"
    }
    readonly property string activePresetNote: {
        const tick = shortcutsPage.keyTick
        const rows = tick >= 0 ? prefs.keyPresets() : []
        for (let i = 0; i < rows.length; ++i) {
            if (rows[i].id === shortcutsPage.activePreset)
                return rows[i].note
        }
        return qsTr("键位已被手工改动，不再等于任何一个预设")
    }
    // canUndoKeyPreset()/keyPresetUndoLabel() 同样是普通函数，靠 tick 建立依赖。
    readonly property bool canUndoPreset: {
        const tick = shortcutsPage.keyTick
        return tick >= 0 && prefs.canUndoKeyPreset()
    }
    readonly property string undoPresetLabel: {
        const tick = shortcutsPage.keyTick
        return tick >= 0 ? prefs.keyPresetUndoLabel() : ""
    }
    // 上一次应用预设冲掉的手工键位；同样是普通函数，靠 tick 建依赖。
    readonly property var overwrittenKeys: {
        const tick = shortcutsPage.keyTick
        return tick >= 0 ? prefs.keyPresetOverwritten() : []
    }
    // 「有没有自定义键位」也得走 tick：keyRows() 是普通函数，
    // 在干净配置上点一次预设（列表因此冒出「默认」按钮）时，
    // 直接调 prefs.keyRows() 的绑定不会重算，说明行会整行不出现。
    readonly property bool hasCustomKeys: {
        const tick = shortcutsPage.keyTick
        return tick >= 0 && prefs.keyRows().some(function (row) { return row.custom })
    }

    Connections {
        target: prefs
        function onPreferencesChanged() { shortcutsPage.keyTick++ }
    }
    Component.onCompleted: if (hostPanel.shortcutFocusPending) requestFilterFocus()

    function filteredKeyRows() {
        // 读一下 tick：让所有用到本函数的绑定跟着偏好变化重新求值。
        const tick = shortcutsPage.keyTick
        const rows = tick >= 0 ? prefs.keyRows() : []
        const needle = hostPanel.shortcutFilter.trim().toLowerCase()
        if (needle === "")
            return rows
        // 按词拆：分隔符（空格 / +）在搜索里一律忽略，敲「ctrl shift m」也要
        // 命中 Ctrl+Shift+M；一个词都没剩（只敲了 +）就当没筛。
        // 变量名不能叫 tokens：那是设计令牌对象的名字，门禁 D5 会判成「未声明的令牌」。
        const words = needle.split(/[\s+]+/).filter(function (t) { return t !== "" })
        if (words.length === 0)
            return rows
        return rows.filter(function (row) {
            // 把动作名、键位、分组、动作 ID 拼成一条无分隔符的干草堆，
            // 所有词都命中才算匹配（多词是「与」不是「或」）。
            const hay = (String(row.label) + " " + String(row.key) + " "
                         + String(row.group) + " " + String(row.id))
                        .toLowerCase().replace(/[\s+、·]/g, "")
            for (let i = 0; i < words.length; ++i) {
                if (hay.indexOf(words[i]) < 0)
                    return false
            }
            return true
        })
    }

    Text {
        text: qsTr("快捷键（共 ") + shortcutsPage.filteredKeyRows().length
              + (hostPanel.shortcutFilter === "" ? "" : " / " + prefs.keyRows().length)
              + qsTr(" 项）")
        color: hostPanel.textColor
        font.pixelSize: tokens.fontSubtitle
        font.weight: Font.DemiBold
    }
    Text {
        text: qsTr("点击「改键」后直接按下新组合键；「解绑」置为空；「默认」删除自定义项。写入 [keys] <动作ID>，即时生效并重启保持。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }

    // 换播放器过来的人第一件事就是找键位：预设点一下整套换好，不用逐条改。
    // 预设只登记「该键位习惯不同」的动作，其余沿用 Palune 默认。
    // 3.6 起六档：单行底槽塞不进六格（320/6 只有 53 宽，「方向键音量」这类
    // 名字会压字），改用下拉——代价是多一次点击，换来档位再长也不换形态。
    SettingRow {
        label: qsTr("键位预设")
        hint: qsTr("点开选一套即整套切换，不需要确认；选「Palune」等于清掉所有自定义。当前：") + shortcutsPage.activePresetNote
        tech: "[keys] *"
        SettingSelect {
            slotWidth: tokens.settingControlW
            current: shortcutsPage.activePreset
            // 走查：PALUNE_SHOT_OPEN_SELECT=keyPreset 时自动展开，拍候选清单。
            shotKey: "keyPreset"
            options: {
                // 「手工键位」不是可选项，只是让下拉能把当前状态显示出来
                // （点它 applyKeyPreset 找不到这个 id，直接无害返回）。
                var rows = [
                    { label: qsTr("Palune"), value: "palune" },
                    { label: qsTr("mpv"), value: "mpv" },
                    { label: qsTr("VLC"), value: "vlc" },
                    { label: qsTr("经典"), value: "classic" },
                    { label: qsTr("媒体键"), value: "media" },
                    { label: qsTr("JKL 键"), value: "jkl" }
                ]
                if (shortcutsPage.activePreset === "custom")
                    rows.push({ label: qsTr("手工键位"), value: "custom" })
                return rows
            }
            onPicked: function (v) { prefs.applyKeyPreset(v) }
        }
    }
    // 差异摘要：以前只有一句自由文本，切完不知道动了哪些键。
    // 第一行说这套习惯是什么，第二行给可核对的条数。
    // 出厂态（palune、零改动）不显示：「共改 0 项 · 另外 71 项与出厂一致」
    // 是纯噪音，机侧取证 S1 已确认这一行在默认页占位置却没信息。
    Text {
        visible: shortcutsPage.activePreset !== "custom"
                 && shortcutsPage.activePreset !== "palune"
        text: {
            const tick = shortcutsPage.keyTick
            if (tick < 0)
                return ""
            const rows = prefs.keyPresets()
            for (var i = 0; i < rows.length; ++i) {
                if (rows[i].id !== shortcutsPage.activePreset)
                    continue
                const changed = rows[i].count
                const same = rows[i].total - changed
                return qsTr("共改 ") + changed + qsTr(" 项 · 另外 ")
                       + same + qsTr(" 项与出厂一致")
            }
            return ""
        }
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontCaption
    }
    Text {
        visible: shortcutsPage.hasCustomKeys
        text: shortcutsPage.activePresetNote
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    // 应用预设是整份重写：误点一次不该只能逐条改回来。
    // 这一枚是「回到应用之前那一整套」的唯一出口，撤过一次就消失。
    // 回执放在按钮前面：先告诉人被盖了哪几项，再给出口。
    Text {
        visible: shortcutsPage.overwrittenKeys.length > 0
        text: {
            const rows = shortcutsPage.overwrittenKeys
            const names = []
            for (var i = 0; i < rows.length; ++i)
                names.push(rows[i].label)
            return qsTr("这次切换覆盖了你手工改过的 ") + rows.length
                   + qsTr(" 项键位：") + names.join("、")
        }
        color: tokens.dangerStrong
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    // 两个「整份操作」按钮排同一行：撤销（回到上一套）与全部恢复默认（回到出厂）。
    // 原先「全部恢复默认」落在筛选框下面，与撤销分居筛选框上下，
    // 机侧 S2/S3 取证看起来像两颗散落的按钮；筛选框只负责筛选，不该夹在两个动作中间。
    RowLayout {
        spacing: tokens.spaceS
        visible: shortcutsPage.canUndoPreset || shortcutsPage.hasCustomKeys
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            visible: shortcutsPage.canUndoPreset
            label: shortcutsPage.undoPresetLabel === ""
                   ? qsTr("撤销上次应用（回到手工键位）")
                   : qsTr("撤销上次应用（回到「") + shortcutsPage.undoPresetLabel + qsTr("」）")
            onClicked: prefs.undoKeyPreset()
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            visible: shortcutsPage.hasCustomKeys
            label: qsTr("全部恢复默认")
            onClicked: {
                var rows = prefs.keyRows()
                for (var i = 0; i < rows.length; ++i) {
                    if (rows[i].custom)
                        prefs.resetKeyBinding(rows[i].id)
                }
            }
        }
        Item { Layout.fillWidth: true }
    }
    RowLayout {
        spacing: tokens.spaceS
        TextField {
            id: keyFilterField
            Layout.preferredHeight: tokens.ctrlH
            placeholderText: qsTr("筛选动作名或键位，例如「字幕」「ctrl shift」（Ctrl+F 定位）")
            placeholderTextColor: tokens.textFaint
            color: hostPanel.textColor
            text: hostPanel.shortcutFilter
            font.pixelSize: tokens.fontBody
            selectByMouse: true
            leftPadding: tokens.spaceM
            rightPadding: tokens.spaceM
            background: Rectangle {
                radius: tokens.radiusS
                color: tokens.stateRest
                border.width: tokens.stroke
                border.color: keyFilterField.activeFocus ? hostPanel.accent : hostPanel.lineColor
            }
            onTextChanged: hostPanel.shortcutFilter = text
        }
    }

    Text {
        visible: shortcutsPage.filteredKeyRows().length === 0
        text: qsTr("没有匹配的动作。清掉筛选框可以看全部。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
    }

    Text {
        visible: hostPanel.captureActionId !== ""
        text: qsTr("正在等待新快捷键…按 Esc 取消")
        color: hostPanel.accent
        font.pixelSize: tokens.fontBody
    }
    PillButton {
        height: tokens.ctrlH
        Layout.preferredHeight: tokens.ctrlH
        visible: hostPanel.captureActionId !== ""
        label: qsTr("取消改键")
        onClicked: hostPanel.captureActionId = ""
    }
    Text {
        visible: prefs.keyConflicts().length > 0
        text: qsTr("检测到 ") + prefs.keyConflicts().length + qsTr(" 处键位冲突（同作用域内相同组合键）")
        color: tokens.dangerStrong
        font.pixelSize: tokens.fontSmall
    }
    Repeater {
        model: prefs.keyConflicts()
        delegate: Text {
            required property var modelData
            text: "  · " + modelData.keys + qsTr("（") + modelData.scope + qsTr("）：")
                  + modelData.first + qsTr(" / ") + modelData.second
            color: tokens.dangerStrong
            font.pixelSize: tokens.fontCaption
        }
    }
    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Repeater {
        model: shortcutsPage.filteredKeyRows()
        delegate: RowLayout {
            required property var modelData
            spacing: tokens.spaceS

            Text {
                text: modelData.label
                color: hostPanel.textColor
                font.pixelSize: tokens.fontSmall
                elide: Text.ElideRight
            }
            // 124 而不是 92：媒体键的 token 本身就长
            // （MediaTogglePlayPause 在 fontSmall 下要约 114），
            // 92 宽会把键位截成「MediaTogglePI…」，看不清到底绑了什么。
            Text {
                Layout.preferredWidth: 124
                horizontalAlignment: Text.AlignRight
                text: modelData.key === "" ? qsTr("（未绑定）") : modelData.key
                color: modelData.custom ? hostPanel.accent : hostPanel.mutedColor
                font.pixelSize: tokens.fontSmall
                elide: Text.ElideRight
            }
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                label: hostPanel.captureActionId === modelData.id ? qsTr("按键中…") : qsTr("改键")
                onClicked: hostPanel.captureActionId = modelData.id
            }
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                label: qsTr("解绑")
                onClicked: {
                    hostPanel.captureActionId = ""
                    prefs.clearKeyBinding(modelData.id)
                }
            }
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                visible: modelData.custom
                label: qsTr("默认")
                onClicked: prefs.resetKeyBinding(modelData.id)
            }
        }
    }

    Item { Layout.fillHeight: true }
}
