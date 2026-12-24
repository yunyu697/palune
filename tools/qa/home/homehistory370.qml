import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import "../../../qml/tokens"
import "../../../qml/components"

// 3.7.0 比稿：主界面「最近播放」从「一行继续上次」升级成可管理的小列表，顺带解决三件事：
//   ① 长文件名 + 进度挤在一起会顶出卡片（现状把文件名宽写成 parent.width - 96，而 parent 是 Row，
//      宽度本身由子项决定，等于拿一个循环依赖当上限）；
//   ②「媒体库 / 设置」两个无底文字链和卡片里的胶囊不是一族；
//   ③ 主界面没有删除入口、条数也没有上限，而设置里清的是另一套数据（watchHistory），
//      清完主界面的「继续上次」照样在。
//   H0 现状复刻（长文件名 + 长进度，文字真的越过卡片右缘）
//   H1 方案 A：紧凑文本行 ×3（34 高）+ 行内「续播」「×」+ 底部工具条
//   H2 方案 B：封面行 ×3（56 高）+ 同样两个动作 + 工具条
//   H3 方案 C：首条横条（封面 + 细进度 + 主胶囊）+ 两条次行 + 右上角图标入口
//   S1 设置页「播放历史」区块：保存开关 / 排除文件夹 / 清除（与主界面同一份数据）
//   H1L 方案 A 浅色
// 走真实 Tokens / PillButton / SettingRow / SettingSwitch；板宽 460 = tokens.emptyCardW。
// 用法：qml.exe tools/qa/home/homehistory370.qml
Window {
    id: win
    width: 700
    height: 900
    visible: true
    color: tokens.layerSunken
    title: "Palune home recent 3.7.0"

    // Tokens 读的是上下文里的 prefs：id 直接叫 prefs，切 darkAppearance 就整体换色。
    QtObject {
        id: prefs
        property bool darkAppearance: true
        property string fontTier: "standard"
        property string motionTier: "full"
        property string chromeAutoHide: "2.5s"
        property string chromeStyle: "tinted"
        property real chromeOpacity: 0.92
        property string accentSeed: ""
        property string queueDockWidthTier: "standard"
    }

    Tokens { id: tokens }

    readonly property string outDir: "D:/palune-design370/"

    // 主界面最多显示 3 条；这条口径要和设置里的「保存播放历史」共用一份数据。
    readonly property var rows: [
        { n: "The.Bear.S03E05.2160p.WEB-DL.DDP5.1.Atmos.HDR.x265-NTb.mkv", p: "1:02:18 / 2:14:07" },
        { n: "漫长的季节 第04集.mp4", p: "11:07 / 46:20" },
        { n: "demo-reel-2026.mov", p: "已看完" }
    ]

    // ---- 图标：稿子里用手绘几何，避免依赖系统符号字体（渲染机缺字形会出豆腐块）----
    component LibIcon: Item {
        width: 14; height: 14
        Rectangle { x: 0; y: 0; width: 6; height: 6; radius: 1.5; color: tokens.textMuted }
        Rectangle { x: 8; y: 0; width: 6; height: 6; radius: 1.5; color: tokens.textMuted }
        Rectangle { x: 0; y: 8; width: 6; height: 6; radius: 1.5; color: tokens.textMuted }
        Rectangle { x: 8; y: 8; width: 6; height: 6; radius: 1.5; color: tokens.textMuted }
    }
    // 设置图标：三条滑轨 + 两个旋钮（tune 形），比齿轮好画且不会缺字形
    component TuneIcon: Item {
        width: 14; height: 14
        Repeater {
            model: 3
            Rectangle {
                x: 0; y: 2 + index * 4
                width: 14; height: 1
                color: tokens.textMuted
            }
        }
        Rectangle { x: 3; y: 0.5; width: 3; height: 3; radius: 1.5; color: tokens.textMuted }
        Rectangle { x: 8; y: 8.5; width: 3; height: 3; radius: 1.5; color: tokens.textMuted }
    }

    // ---- 行内动作：ghost 文字按钮（22 高）+ 删除图标位（22×22）----
    component RowGhost: Rectangle {
        property string label: ""
        property bool danger: false
        width: labelText.implicitWidth + 14
        height: 22
        radius: 11
        color: "transparent"
        Text {
            id: labelText
            anchors.centerIn: parent
            text: parent.label
            color: parent.danger ? tokens.danger : tokens.accent
            font.pixelSize: tokens.fontSmall
        }
    }
    component RowDelete: Rectangle {
        width: 22; height: 22; radius: 11
        color: "transparent"
        Text {
            anchors.centerIn: parent
            text: "×"
            color: tokens.textFaint
            font.pixelSize: 14
        }
    }

    // ---- 工具条入口（替代现状的两个无底文字链）----
    component ToolItem: Rectangle {
        property string label: ""
        property bool tune: false
        width: inner.implicitWidth + tokens.spaceL * 2
        height: 28
        radius: tokens.radiusS
        color: "transparent"
        Row {
            id: inner
            anchors.centerIn: parent
            spacing: tokens.spaceS
            LibIcon { visible: !parent.parent.tune; anchors.verticalCenter: parent.verticalCenter }
            TuneIcon { visible: parent.parent.tune; anchors.verticalCenter: parent.verticalCenter }
            Text {
                text: parent.parent.label
                color: tokens.textMuted
                font.pixelSize: tokens.fontSmall
                anchors.verticalCenter: parent.verticalCenter
            }
        }
    }

    // =====================================================================
    // H0 现状复刻
    // =====================================================================
    Component {
        id: compNow
        Rectangle {
            width: tokens.emptyCardW
            height: nowCol.implicitHeight + tokens.space3XL * 2
            radius: tokens.radiusL
            color: tokens.glass
            border.width: tokens.stroke
            border.color: tokens.border

            Column {
                id: nowCol
                anchors.centerIn: parent
                width: parent.width - tokens.space3XL * 2
                spacing: tokens.spaceL

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "PALUNE"; color: tokens.accent
                    font.pixelSize: tokens.fontL; font.letterSpacing: tokens.trackingL
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("将视频拖到这里，或选择一种打开方式")
                    color: tokens.textMuted; font.pixelSize: tokens.fontM
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: tokens.spaceM
                    PillButton { label: qsTr("打开文件"); highlighted: true }
                    PillButton { label: qsTr("打开文件夹") }
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: tokens.spaceL
                    LinkButton { label: qsTr("媒体库") }
                    LinkButton { label: qsTr("设置") }
                }
                // 现状那一行：文件名上限写成 parent.width - 96，右侧还有进度文字，
                // 两者一撞就顶出卡片右缘——这就是用户说的「内容溢出容器」。
                Rectangle {
                    width: parent.width
                    height: tokens.rowHL
                    radius: tokens.radiusS
                    color: tokens.stateRest

                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: tokens.spaceL
                        width: parent.width - tokens.spaceL * 2
                        spacing: tokens.spaceS
                        Text {
                            text: qsTr("继续上次"); color: tokens.accent
                            font.pixelSize: tokens.fontSmall
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: win.rows[0].n; color: tokens.text
                            font.pixelSize: tokens.fontSmall
                            elide: Text.ElideMiddle
                            width: Math.min(implicitWidth, parent.width - 96)
                            anchors.verticalCenter: parent.verticalCenter
                        }
                        Text {
                            text: win.rows[0].p; color: tokens.textFaint
                            font.pixelSize: tokens.fontSmall
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }
            }
        }
    }

    // =====================================================================
    // H1 方案 A：紧凑文本行 ×3 + 底部工具条
    // =====================================================================
    Component {
        id: compA
        Rectangle {
            width: tokens.emptyCardW
            height: aCol.implicitHeight + tokens.space3XL * 2
            radius: tokens.radiusL
            color: tokens.glass
            border.width: tokens.stroke
            border.color: tokens.border

            Column {
                id: aCol
                anchors.centerIn: parent
                width: parent.width - tokens.space3XL * 2
                spacing: tokens.spaceL

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "PALUNE"; color: tokens.accent
                    font.pixelSize: tokens.fontL; font.letterSpacing: tokens.trackingL
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("将视频拖到这里，或选择一种打开方式")
                    color: tokens.textMuted; font.pixelSize: tokens.fontM
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: tokens.spaceM
                    PillButton { label: qsTr("打开文件"); highlighted: true }
                    PillButton { label: qsTr("打开文件夹") }
                }

                // 最近播放：分区标题 + 3 行 + 每行「续播 / ×」
                RowLayout {
                    width: parent.width
                    spacing: tokens.spaceS
                    Text {
                        text: qsTr("最近播放")
                        color: tokens.textFaint
                        font.pixelSize: tokens.fontSmall
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: qsTr("全部 ›")
                        color: tokens.accent
                        font.pixelSize: tokens.fontSmall
                    }
                }
                Column {
                    width: parent.width
                    spacing: tokens.spaceHair
                    Repeater {
                        model: win.rows
                        Rectangle {
                            width: aCol.width
                            height: tokens.rowHL
                            radius: tokens.radiusS
                            // 只有最近一条常驻底色，其余悬停才出底：三条实心色块太重
                            color: index === 0 ? tokens.stateRow : "transparent"
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: tokens.spaceL
                                anchors.rightMargin: tokens.spaceS
                                spacing: tokens.spaceS
                                Text {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: modelData.n
                                    color: tokens.text
                                    font.pixelSize: tokens.fontSmall
                                    elide: Text.ElideMiddle
                                }
                                Text {
                                    text: modelData.p
                                    color: tokens.textFaint
                                    font.pixelSize: tokens.fontSmall
                                }
                                RowGhost { label: qsTr("续播") }
                                RowDelete { }
                            }
                        }
                    }
                }

                Rectangle { width: parent.width; height: tokens.stroke; color: tokens.border }
                RowLayout {
                    width: parent.width
                    spacing: tokens.spaceL
                    ToolItem { label: qsTr("媒体库") }
                    ToolItem { label: qsTr("设置"); tune: true }
                    Item { Layout.fillWidth: true }
                }
            }
        }
    }

    // =====================================================================
    // H2 方案 B：封面行 ×3（56 高）
    // =====================================================================
    Component {
        id: compB
        Rectangle {
            width: tokens.emptyCardW
            height: bCol.implicitHeight + tokens.space3XL * 2
            radius: tokens.radiusL
            color: tokens.glass
            border.width: tokens.stroke
            border.color: tokens.border

            Column {
                id: bCol
                anchors.centerIn: parent
                width: parent.width - tokens.space3XL * 2
                spacing: tokens.spaceL

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "PALUNE"; color: tokens.accent
                    font.pixelSize: tokens.fontL; font.letterSpacing: tokens.trackingL
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("将视频拖到这里，或选择一种打开方式")
                    color: tokens.textMuted; font.pixelSize: tokens.fontM
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: tokens.spaceM
                    PillButton { label: qsTr("打开文件"); highlighted: true }
                    PillButton { label: qsTr("打开文件夹") }
                }

                RowLayout {
                    width: parent.width
                    spacing: tokens.spaceS
                    Text {
                        text: qsTr("最近播放")
                        color: tokens.textFaint
                        font.pixelSize: tokens.fontSmall
                    }
                    Item { Layout.fillWidth: true }
                    Text {
                        text: qsTr("全部 ›")
                        color: tokens.accent
                        font.pixelSize: tokens.fontSmall
                    }
                }
                Column {
                    width: parent.width
                    spacing: tokens.spaceHair
                    Repeater {
                        model: win.rows
                        Rectangle {
                            width: bCol.width
                            height: tokens.rowHXL
                            radius: tokens.radiusS
                            color: index === 0 ? tokens.stateRow : "transparent"
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: tokens.spaceS
                                anchors.rightMargin: tokens.spaceS
                                spacing: tokens.spaceM
                                // 封面位：真实实现取缩略图，取不到退成一块底 + 播放三角
                                Item {
                                    Layout.preferredWidth: 64
                                    Layout.preferredHeight: 36
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: tokens.radiusXS
                                        color: tokens.layerSunken
                                    }
                                    Text {
                                        anchors.centerIn: parent
                                        text: "▶"
                                        color: tokens.textFaint
                                        font.pixelSize: 12
                                    }
                                }
                                // 文本块用 Item + 绝对锚点：两行文字在 56 高行里各自挂上下半格，
                                // 不依赖 Column 的隐式高（RowLayout 里 Column 没有隐式高，行高会被压到 0）。
                                Item {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    Text {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.verticalCenterOffset: -7
                                        text: modelData.n
                                        color: tokens.text
                                        font.pixelSize: tokens.fontSmall
                                        elide: Text.ElideMiddle
                                    }
                                    Text {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        anchors.verticalCenterOffset: 7
                                        text: modelData.p
                                        color: tokens.textFaint
                                        font.pixelSize: tokens.fontCaption
                                        elide: Text.ElideRight
                                    }
                                }
                                RowGhost { label: qsTr("续播") }
                                RowDelete { }
                            }
                        }
                    }
                }

                Rectangle { width: parent.width; height: tokens.stroke; color: tokens.border }
                RowLayout {
                    width: parent.width
                    spacing: tokens.spaceL
                    ToolItem { label: qsTr("媒体库") }
                    ToolItem { label: qsTr("设置"); tune: true }
                    Item { Layout.fillWidth: true }
                }
            }
        }
    }

    // =====================================================================
    // H3 方案 C：首条横条（封面 + 细进度 + 主胶囊）+ 右上角图标入口
    // =====================================================================
    Component {
        id: compC
        Rectangle {
            width: tokens.emptyCardW
            height: cCol.implicitHeight + tokens.space3XL * 2
            radius: tokens.radiusL
            color: tokens.glass
            border.width: tokens.stroke
            border.color: tokens.border

            // 右上角两个图标位（媒体库 / 设置），28×28
            Row {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.rightMargin: tokens.spaceL
                anchors.topMargin: tokens.spaceL
                spacing: tokens.spaceXS
                Repeater {
                    model: 2
                    Rectangle {
                        width: 28; height: 28
                        radius: tokens.radiusS
                        color: "transparent"
                        LibIcon { visible: index === 0; anchors.centerIn: parent }
                        TuneIcon { visible: index === 1; anchors.centerIn: parent }
                    }
                }
            }

            Column {
                id: cCol
                anchors.centerIn: parent
                width: parent.width - tokens.space3XL * 2
                spacing: tokens.spaceL

                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: "PALUNE"; color: tokens.accent
                    font.pixelSize: tokens.fontL; font.letterSpacing: tokens.trackingL
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width; horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.WordWrap
                    text: qsTr("将视频拖到这里，或选择一种打开方式")
                    color: tokens.textMuted; font.pixelSize: tokens.fontM
                }
                Row {
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: tokens.spaceM
                    PillButton { label: qsTr("打开文件"); highlighted: true }
                    PillButton { label: qsTr("打开文件夹") }
                }

                // 首条：一条横条，封面 + 两行文字 + 细进度 + 主胶囊，高度对齐 72
                Rectangle {
                    width: parent.width
                    height: 72
                    radius: tokens.radiusM
                    color: tokens.stateRow
                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: tokens.spaceL
                        anchors.rightMargin: tokens.spaceL
                        spacing: tokens.spaceL
                        Item {
                            Layout.preferredWidth: 80
                            Layout.preferredHeight: 45
                            Rectangle {
                                anchors.fill: parent
                                radius: tokens.radiusS
                                color: tokens.layerSunken
                            }
                            Text {
                                anchors.centerIn: parent
                                text: "▶"
                                color: tokens.textFaint
                                font.pixelSize: 14
                            }
                        }
                        Column {
                            Layout.fillWidth: true
                            spacing: tokens.spaceXS
                            Text {
                                width: parent.width
                                text: win.rows[0].n
                                color: tokens.text
                                font.pixelSize: tokens.fontM
                                elide: Text.ElideMiddle
                            }
                            Text {
                                text: win.rows[0].p
                                color: tokens.textFaint
                                font.pixelSize: tokens.fontCaption
                            }
                            Rectangle {
                                width: parent.width
                                height: tokens.spaceHair
                                radius: 1
                                color: tokens.border
                                Rectangle {
                                    width: parent.width * 0.82
                                    height: parent.height
                                    radius: 1
                                    color: tokens.accent
                                }
                            }
                        }
                        PillButton {
                            label: qsTr("续播")
                            highlighted: true
                            height: 24
                        }
                        RowDelete { }
                    }
                }

                // 次条：34 高两行
                Column {
                    width: parent.width
                    spacing: tokens.spaceHair
                    Repeater {
                        model: [win.rows[1], win.rows[2]]
                        Rectangle {
                            width: cCol.width
                            height: tokens.rowHL
                            radius: tokens.radiusS
                            color: "transparent"
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: tokens.spaceL
                                anchors.rightMargin: tokens.spaceS
                                spacing: tokens.spaceS
                                Text {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: modelData.n
                                    color: tokens.text
                                    font.pixelSize: tokens.fontSmall
                                    elide: Text.ElideMiddle
                                }
                                Text {
                                    text: modelData.p
                                    color: tokens.textFaint
                                    font.pixelSize: tokens.fontSmall
                                }
                                RowGhost { label: qsTr("续播") }
                                RowDelete { }
                            }
                        }
                    }
                }
            }
        }
    }

    // =====================================================================
    // S1 设置页「播放历史」区块（内容列 588 = 标签 260 + 8 + 控件 320）
    // =====================================================================
    Component {
        id: compSet
        Rectangle {
            width: 660
            height: setCol.implicitHeight + tokens.spaceXL * 2
            radius: tokens.radiusM
            color: tokens.layerCard
            border.width: tokens.stroke
            border.color: tokens.border

            ColumnLayout {
                id: setCol
                x: tokens.spaceXL
                y: tokens.spaceXL
                width: parent.width - tokens.spaceXL * 2
                spacing: tokens.spaceM

                Text {
                    text: qsTr("播放历史")
                    color: tokens.text
                    font.pixelSize: tokens.fontBodyL
                    font.weight: Font.DemiBold
                }

                SettingRow {
                    label: qsTr("保存播放历史")
                    hint: qsTr("关掉后不再记录进度，主界面也不显示最近播放；已记的不会自动删")
                    tech: "[playback] saveHistory"
                    SettingSwitch { checked: true }
                }

                SettingRow {
                    label: qsTr("排除的文件夹")
                    hint: qsTr("这里的视频即使开着「保存播放历史」也不进历史，主界面也不会出现")
                    tech: "[playback] historyExcludes"
                    PillButton {
                        label: qsTr("添加文件夹…")
                        height: tokens.ctrlH
                    }
                }

                // 排除项列表：一行一个文件夹，路径 ellipsis，右侧移除
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: tokens.settingLabelW + tokens.spaceM
                    spacing: tokens.spaceHair
                    Repeater {
                        model: [
                            { n: "样片", p: "D:\\临时素材\\样片" },
                            { n: "movies", p: "\\\\NAS\\share\\movies\\private" }
                        ]
                        Rectangle {
                            Layout.fillWidth: true
                            height: 32
                            radius: tokens.radiusS
                            color: tokens.stateRest
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: tokens.spaceL
                                anchors.rightMargin: tokens.spaceS
                                spacing: tokens.spaceS
                                Text {
                                    text: modelData.n
                                    color: tokens.text
                                    font.pixelSize: tokens.fontSmall
                                }
                                Text {
                                    Layout.fillWidth: true
                                    Layout.minimumWidth: 0
                                    text: modelData.p
                                    color: tokens.textFaint
                                    font.pixelSize: tokens.fontCaption
                                    elide: Text.ElideMiddle
                                }
                                RowDelete { }
                            }
                        }
                    }
                }

                SettingRow {
                    label: qsTr("清除播放历史")
                    hint: qsTr("同时清空主界面的最近播放与续播位置，不可撤销")
                    tech: "[playback] watchHistory"
                    PillButton {
                        label: qsTr("清除")
                        danger: true
                        height: tokens.ctrlH
                    }
                }
                // 回执用小条整行铺开：锚在行内左缘最稳，Text 直接吃 Layout 宽度时
                                // 位置会跟标签列的 pinned 判定走，稿子里量出来会跳。
                                Rectangle {
                                    id: noticeBar
                                    Layout.fillWidth: true
                                    height: 32
                                    radius: tokens.radiusS
                                    color: tokens.accentFaint
                                    Text {
                                        anchors.left: parent.left
                                        anchors.leftMargin: tokens.spaceL
                                        anchors.right: parent.right
                                        anchors.rightMargin: tokens.spaceL
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: qsTr("已清除 6 条，主界面的最近播放已同步清空")
                                        color: tokens.accent
                                        font.pixelSize: tokens.fontSmall
                                        elide: Text.ElideRight
                                    }
                                }
            }
        }
    }

    // =====================================================================
    // 抓图序列
    // =====================================================================
    Loader {
        id: stage
        anchors.centerIn: parent
    }

    property int step: 0
    property var steps: [
        { c: compNow, name: "H0-now.png", dark: true },
        { c: compA, name: "H1-list.png", dark: true },
        { c: compB, name: "H2-cover.png", dark: true },
        { c: compC, name: "H3-primary.png", dark: true },
        { c: compSet, name: "S1-settings.png", dark: true },
        { c: compA, name: "H1L-list-light.png", dark: false }
    ]

    // 串行状态机：挂载 → 等布局定型 → 抓图 → 回调回来后再进下一步。
    // 之前用固定间隔的 two timers 并行推进，grabToImage 的回调偶尔晚于下一次挂载，
    // 那一张就静默丢了（实测 H2/H3 交替缺失，取决于机器忙闲）。
    function shootStep() {
        if (win.step >= win.steps.length) {
            Qt.quit();
            return;
        }
        const s = win.steps[win.step];
        win.step++;
        prefs.darkAppearance = s.dark;
        pendingName = s.name;
        stage.sourceComponent = s.c;
        settle.restart();
    }

    property string pendingName: ""

    Component.onCompleted: shootStep()

    Timer {
        id: settle
        interval: 380
        repeat: false
        onTriggered: {
            if (!stage.item) {
                console.log("EMPTY STAGE for " + win.pendingName);
                advance.restart();
                return;
            }
            const w = Math.round(stage.item.width * 2);
            const h = Math.round(stage.item.height * 2);
            stage.item.grabToImage(function (result) {
                result.saveToFile(win.outDir + win.pendingName);
                console.log("saved " + win.pendingName + " " + w + "x" + h);
                advance.restart();
            }, Qt.size(w, h));
        }
    }

    Timer {
        id: advance
        interval: 260
        repeat: false
        onTriggered: win.shootStep()
    }
}