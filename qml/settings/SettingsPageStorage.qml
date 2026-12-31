import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"
import "../components/Dock.js" as Dock
import "../tokens"

ColumnLayout {
    id: storagePage
    // T-122：本页独立成文件按页懒加载，root 由 SettingsPanel Loader 传入。
    property var hostPanel: null
    property real hostWidth: 0
    readonly property Tokens tokens: Tokens
    width: hostWidth
    // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
    // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
    spacing: tokens.spaceM

    property var usage: ({})
    property string historyNotice: ""
    // 封面清理的回执贴在它自己那一行下面：写到 historyNotice 会显示在
    // 「清除播放历史」下面，读起来像清了历史。
    property string coverNotice: ""
    // 3.10.0 堆叠条的三份派生数据，全部由 usage 算出来。
    // 段色跟着「占用项」固定（缩略图永远是琥珀），不跟着大小走——
    // 否则两次刷新之间同一项会换颜色，用户刚记住的对应关系就失效。
    property var usageSegs: []
    property var usageLegend: []
    property real usageBudget: 0
    property string budgetText: ""
    function refreshUsage() {
        const u = prefs.storageUsage()
        storagePage.usage = u
        storagePage.buildUsageGraph(u)
    }
    // 段序 = 图例序 = 「实占各项按大小降序，上限余量固定殿后」。
    // 余量必须单独成段且排在最后：它通常比任何一项都大，混在中间会让
    // 「谁在吃盘」这件事重新变模糊。
    function buildUsageGraph(u) {
        const items = [
            { label: qsTr("缩略图"), bytes: Number(u.thumbsBytes) || 0,
              text: u.thumbsText || "-", color: tokens.storageSeg1 },
            { label: qsTr("播放封面"), bytes: Number(u.coversBytes) || 0,
              text: u.coversText || "-", color: tokens.storageSeg2 },
            { label: qsTr("索引"), bytes: Number(u.indexBytes) || 0,
              text: u.indexText || "-", color: tokens.storageSeg3 },
            { label: qsTr("日志"), bytes: Number(u.logsBytes) || 0,
              text: u.logsText || "-", color: tokens.storageSeg4 },
            { label: qsTr("配置"), bytes: Number(u.configBytes) || 0,
              text: u.configText || "-", color: tokens.storageSeg5 }
        ]
        items.sort(function (a, b) { return b.bytes - a.bytes })
        const budget = Number(u.budgetBytes) || 0
        const spare = Number(u.spareBytes) || 0
        const segs = []
        const legend = []
        const pct = function (bytes) {
            if (budget <= 0)
                return "-"
            return (Math.round(bytes * 1000 / budget) / 10).toFixed(1) + "%"
        }
        for (var i = 0; i < items.length; ++i) {
            // 条上只画「真的占了」的项：0 B 也画一个 2px 色块，等于在条上
            // 宣称它占了位置。图例仍然六项全列，读数为 0 的照常显示 0 B。
            if (items[i].bytes > 0)
                segs.push({ value: items[i].bytes, color: items[i].color })
            legend.push({ label: items[i].label, color: items[i].color,
                          text: items[i].text, pctText: pct(items[i].bytes) })
        }
        // 只有存在上限项时才有余量格：全部超限时不画 0 宽的空段。
        // 余量只进图例、不进条：条上的「剩余空间」由底槽露出表达，
        // 再叠一段灰条会把底槽整条盖住，等于又回到「永远满槽」。
        // 色点画成空心圈：它对应的不是条上的某一段，而是整条底槽。
        if (spare > 0) {
            legend.push({ label: qsTr("上限余量"), color: tokens.segTrack,
                          hollow: true,
                          text: u.spareText || "-", pctText: pct(spare) })
        }
        storagePage.usageSegs = segs
        storagePage.usageLegend = legend
        storagePage.budgetText = u.budgetText || "-"
        storagePage.usageBudget = budget
    }
    Component.onCompleted: refreshUsage()
    onVisibleChanged: if (visible) refreshUsage()

    Timer {
        interval: 2500
        repeat: true
        running: storagePage.visible
        onTriggered: storagePage.refreshUsage()
    }

    Text { text: qsTr("缓存与索引占用"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    // 3.10.0：一行「缩略图 X · 封面 Y · 索引 Z · 日志 W · 配置 V · 合计 U」换成
    // 堆叠条 + 两列图例。原来六项里缩略图占 98.8%，却和 624 B 的配置占一样的篇幅，
    // 用户扫完这一行得不到任何「谁在吃盘」的判断（2026-12-25 用户口径：
    // 整个界面几乎全是文字，可视化内容太少）。
    StackBar {
        id: usageBar
        Layout.topMargin: -tokens.spaceXS
        segments: storagePage.usageSegs
        budget: storagePage.usageBudget
    }
    Text {
        text: qsTr("合计 %1 · 上限合计 %2")
              .arg(storagePage.usage.totalText || "-")
              .arg(storagePage.budgetText || "-")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
    }
    // 图例与条同序：条上从左到右 = 图例从上到下。色点＋名字＋数值＋占比，
    // 四列都固定位置，六项扫下来右边缘是一条竖线。
    GridLayout {
        id: legendGrid
        Layout.topMargin: -tokens.spaceXS
        // 内容列窄到放不下「名字 + 数值 + 占比」两列时降单列：
        // 两列在 560 内容宽下每列只剩 265，名字会被 elide 成三个字，
        // 读数还都在，名字却认不出来（2026-12-25 设计稿约束）。
        // 先竖着填满一列再填下一列：左列永远是最大的那几项，
        // 「先读最大的」不用按 Z 字跳着读。
        flow: GridLayout.TopToBottom
        rows: twoCol
              ? Math.max(1, Math.ceil(storagePage.usageLegend.length / 2))
              : Math.max(1, storagePage.usageLegend.length)
        columnSpacing: tokens.spaceXL
        rowSpacing: tokens.spaceXS

        // 格子宽度自己算：fillWidth 在 TopToBottom 下不会把两列等分，
        // 右列会停在内容列一半偏左，图例右侧就成了一条参差的边。
        readonly property bool twoCol: width >= tokens.bpLegendTwoCol
        readonly property int cellW: twoCol
            ? Math.max(0, (width - columnSpacing) / 2)
            : width

        Repeater {
            model: storagePage.usageLegend
            delegate: RowLayout {
                required property var modelData
                Layout.preferredWidth: legendGrid.cellW
                spacing: tokens.spaceS

                Rectangle {
                    Layout.preferredWidth: 8
                    Layout.preferredHeight: 8
                    radius: width / 2
                    // 空心圈＝「这条不是某个段，是整条底槽的余量」。
                    color: modelData.hollow ? "transparent" : modelData.color
                    border.width: modelData.hollow ? tokens.stroke : 0
                    border.color: tokens.borderStrong
                }
                Text {
                    text: modelData.label
                    color: hostPanel.mutedColor
                    font.pixelSize: tokens.fontSmall
                }
                Item { Layout.fillWidth: true }
                Text {
                    text: modelData.text
                    color: hostPanel.textColor
                    font.pixelSize: tokens.fontSmall
                }
                Text {
                    text: modelData.pctText
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontSmall
                    horizontalAlignment: Text.AlignRight
                    Layout.preferredWidth: 44
                }
            }
        }
    }
    Text {
        text: qsTr("配置目录：") + (storagePage.usage.configDir || "")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        elide: Text.ElideMiddle
    }

    SettingRow {
        label: qsTr("缩略图缓存上限")
        hint: qsTr("默认 2000 MB；下次扫描结束时按最旧优先淘汰")
        tech: "[storage] thumbCacheLimitMb"
        // 3.10.0：区间 100–20000、步长 100，光看数字判断不出「现在偏哪头」，
        // 也看不出离默认 2000 多远。轨只读，操作仍只有 ±（防误拖改掉落盘参数）。
        RangeRail {
            value: prefs.thumbCacheLimitMb
            minimum: 100
            maximum: 20000
            defaultValue: 2000
        }
        SettingStepper {
            value: prefs.thumbCacheLimitMb
            minimum: 100
            maximum: 20000
            step: 100
            suffix: "MB"
            onChanged: function (v) { prefs.thumbCacheLimitMb = v }
        }
    }
    SettingRow {
        label: qsTr("播放封面缓存")
        hint: qsTr("上限 200 MB；超出按最旧优先淘汰，清掉后条目回落类型图标")
        tech: "thumbs/*.jpg"
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("清理")
            danger: true
            enabled: (storagePage.usage.coversBytes || 0) > 0
            onClicked: {
                const removed = win.clearCoverCache()
                storagePage.refreshUsage()
                storagePage.coverNotice = removed > 0
                        ? qsTr("已清理 %1 张封面").arg(removed)
                        : qsTr("没有可清理的封面")
            }
        }
    }
    Text {
        visible: storagePage.coverNotice !== ""
        text: storagePage.coverNotice
        color: hostPanel.accent
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    SettingRow {
        label: qsTr("日志保留天数")
        hint: qsTr("默认 14 天；修改后立即清理一次，启动时再清理")
        tech: "[storage] logRetentionDays"
        RangeRail {
            value: prefs.logRetentionDays
            minimum: 1
            maximum: 365
            defaultValue: 14
        }
        SettingStepper {
            value: prefs.logRetentionDays
            minimum: 1
            maximum: 365
            step: 1
            suffix: qsTr("天")
            onChanged: function (v) { prefs.logRetentionDays = v }
        }
    }

    RowLayout {
        spacing: tokens.spaceM
        Item { Layout.fillWidth: true }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("清理缩略图缓存")
            onClicked: { library.clearThumbCache(); storagePage.refreshUsage() }
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("按上限立即清理")
            onClicked: { library.trimThumbCache(); storagePage.refreshUsage() }
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            // 索引是媒体库的东西：库关着时这个按钮点了只会重建一份用不到的索引。
            visible: hostPanel.libraryEnabled
            label: qsTr("重建媒体库索引")
            onClicked: { library.rebuildLibraryIndex(); storagePage.refreshUsage() }
        }
    }

    // 3.7 播放历史：一个开关 + 一组排除目录 + 一个清除。
    // 三样放在一起，因为它们回答同一个问题「哪些片子该被记住」。
    // 以前这里只有「清除」，没有开关、也没有粒度——用户只能要么全记要么全清。
    // 独立小标题：否则这三行会被读成上面「缓存与索引占用」的一部分。
    Text { text: qsTr("播放历史"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold; Layout.topMargin: tokens.spaceL }
    SettingRow {
        label: qsTr("保存播放历史")
        hint: qsTr("记下最近打开、看到哪儿、是否看完；关掉后不再新增记录，已有记录保留")
        tech: "[history] enabled"
        SettingSwitch {
            checked: win.historySaving
            onToggled: function (v) { win.historySaving = v }
        }
    }
    SettingRow {
        label: qsTr("排除的文件夹")
        hint: qsTr("这些文件夹（含子文件夹）里的文件即使开着保存也不记录，也不生成封面")
        tech: "[history] excludes"
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("添加文件夹…")
            enabled: win.historySaving
            onClicked: win.addHistoryExclude()
        }
    }
    // 排除项整行铺开：路径比标签长得多，挤在 320 的控件列里只能看到盘符。
    ColumnLayout {
        spacing: tokens.spaceXS
        visible: win.historyExcludes.length > 0
        Repeater {
            model: win.historyExcludes
            delegate: Rectangle {
                id: excludeRow
                required property string modelData
                Layout.preferredHeight: tokens.ctrlH
                radius: tokens.radiusS
                color: tokens.stateRest
                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: tokens.spaceL
                    anchors.rightMargin: tokens.spaceXS
                    spacing: tokens.spaceS
                    Text {
                        text: excludeRow.modelData
                        color: tokens.textMuted
                        font.pixelSize: tokens.fontSmall
                        elide: Text.ElideMiddle
                    }
                    IconButton {
                        label: qsTr("不再排除")
                        icon: "qrc:/resources/icons/close.svg"
                        buttonSize: 24
                        iconSize: tokens.iconM
                        onClicked: win.removeHistoryExclude(excludeRow.modelData)
                    }
                }
            }
        }
    }
    // 清除是唯一跨两份数据的动作：最近文件 + 观看历史（+ 续播位置），
    // 一次清干净。分成两个按钮就是「清了这边那边还在」的来源。
    SettingRow {
        label: qsTr("清除播放历史")
        hint: qsTr("清空最近播放、观看记录与续播位置")
        tech: "[files] recent / [history] resume"
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("清除")
            danger: true
            enabled: win.recentFiles.length > 0 || library.watchHistoryCount > 0
            onClicked: {
                const removed = win.clearRecentFiles()
                storagePage.historyNotice = removed > 0
                        ? qsTr("已清除 %1 条").arg(removed)
                        : qsTr("没有可清除的记录")
            }
        }
    }
    Text {
        visible: storagePage.historyNotice !== ""
        text: storagePage.historyNotice
        color: hostPanel.accent
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    // 独立小标题：导出/导入/打开目录是「整份配置」的动作，不该混在播放历史后面。
    Text { text: qsTr("配置文件"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold; Layout.topMargin: tokens.spaceL }
    RowLayout {
        spacing: tokens.spaceM
        Item { Layout.fillWidth: true }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("导出配置…")
            onClicked: { prefs.chooseExportConfig(); storagePage.refreshUsage() }
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("导入配置（重启生效）…")
            onClicked: { prefs.chooseImportConfig(); storagePage.refreshUsage() }
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("打开配置目录")
            onClicked: prefs.openStorageDir()
        }
    }
    Text {
        visible: prefs.storageNotice !== ""
        text: prefs.storageNotice
        color: hostPanel.accent
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    Text {
        visible: library.scanStatus !== ""
        text: qsTr("媒体库：") + library.scanStatus
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    Item { Layout.fillHeight: true }
}
