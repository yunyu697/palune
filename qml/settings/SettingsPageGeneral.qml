import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"
import "../components/Dock.js" as Dock
import "../tokens"

ColumnLayout {
    id: generalPage
    // T-122：本页独立成文件按页懒加载，root 由 SettingsPanel Loader 传入。
    property var hostPanel: null
    property real hostWidth: 0
    readonly property Tokens tokens: Tokens
    width: hostWidth
    // 页容器的宽上下限钉在内容区上：ColumnLayout 会把自己的「内容最小宽」
    // 当成 Layout.minimumWidth 往上抛，窄窗（560）时算成 642/1061，
    // 结果整页比卡片还宽、hint 不换行、右侧「参数」被推出窗口
    // （2026-12-22 实测 panel=560 flick=536 column=520 但页宽 642）。
    spacing: tokens.spaceL

    Text {
        text: qsTr("外观")
        color: hostPanel.textColor
        font.pixelSize: tokens.fontSubtitle
        font.weight: Font.DemiBold
    }
    SettingRow {
        label: qsTr("明暗")
        hint: qsTr("跟随系统＝随系统的深色/浅色自动切换。浅色只换界面配色：压在画面上的控制条、窗口三键与封面徽标保持深色底板，白底素材上也看得清")
        tech: "[ui] appearance = auto / light / dark"
        SettingSegments {
            // 3.10.0：每档前面画一块 12×12 色样（底/字/主色，取自该档真实令牌）。
            // 「跟随系统」给两色（左浅右深）——不能跟「深色」一个样，否则三档里
            // 有两块完全相同的色板，等于用一个新歧义换掉旧的字面描述。
            options: [
                { label: qsTr("跟随系统"), value: "auto",
                  swatch: [tokens.swatchLightBg, tokens.swatchDarkBg] },
                { label: qsTr("浅色"), value: "light",
                  swatch: [tokens.swatchLightBg, tokens.swatchLightInk,
                           tokens.swatchLightAccent] },
                { label: qsTr("深色"), value: "dark",
                  swatch: [tokens.swatchDarkBg, tokens.swatchDarkInk,
                           tokens.swatchDarkAccent] }
            ]
            current: prefs.appearance
            onPicked: function (value) { prefs.appearance = value }
        }
    }
    Text {
        text: qsTr("布局")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontBody
    }
    Item {
        // 两张布局卡按内容区等分（上限 300）：早先钉死 108×66，1080 宽的
        // 设置窗里窄卡挤在左边、右侧空出大半行，示意图里的控制条与
        // 检查器条只有几像素高，A/C 的差别根本看不出来。
        // 窄内容区（560 窗）仍留 72 下限，再窄就整体不缩、交给后面的滚动。
        // 4.9.0-beta21（T-110）：B 移除后卡从三张变两张。张数变少时不把卡
        // 拉宽（300 已经能把控制条形态表达清楚，再宽高度按 66:108 一起长，
        // 会顶高整行），改成两张居中——留着左对齐会让右侧空出一大块。
        // 容器必须吃满内容区宽度：ColumnLayout 里不带 Layout.fillWidth 的 Item
        // 宽度是 0，下面 cardW 会夹到 72、Row 又按 0 宽居中，结果「经典」卡被
        // 推到内容区左侧外面，界面上只剩半截「沉浸」卡。
        Layout.fillWidth: true
        Layout.preferredHeight: themeRow.height
        Row {
        id: themeRow
        readonly property real cardW: Math.min(300,
            Math.max(72, (parent.width - 2 * tokens.spaceM - spacing) / 2))
        // 示意图按设计尺寸 108×66 画，再按卡宽等比放大（不拉扁：
        // 高宽比固定 66:108，卡变宽时高度一起长，才是真实窗口的形状）。
        readonly property real previewH: Math.round(cardW * 66 / 108)
        // 居中不再用 `x: (parent.width - width) / 2`：这个 Item 的宽度由
        // ColumnLayout 在下一帧才定下来，x 的绑定在首帧算出负值后被
        // `Math.max(spaceM, …)` 夹成 8，两张卡就贴在左边（beta21 实测）。
        // 锚点由布局每次重排时重算，不依赖一次性的父宽求值。
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: tokens.spaceL
        width: 2 * cardW + spacing
        height: previewH + tokens.spaceXS + Math.round(tokens.fontBody * 1.6)
        Repeater {
            model: typeof themeRegistry !== "undefined" ? themeRegistry.themes : []
            // 用 Item 包住「示意图 + 名称」，再让 MouseArea 铺满整块。
            // 之前 delegate 直接是 Column，MouseArea 作为 Column 子项写 anchors.fill: parent，
            // 位置器与锚点冲突导致命中区被算成 0 尺寸——点卡片完全不响应，
            // 这也是“布局 B/C 点了没反应”的直接原因。
            delegate: Item {
                id: themeCardItem
                required property string modelData
                width: themeRow.cardW
                height: themeRow.height
                readonly property bool selected: typeof themeRegistry !== "undefined"
                                              && themeRegistry.currentTheme === modelData
                Column {
                    anchors.fill: parent
                    spacing: tokens.spaceXS
                // 布局示意图：必须与实际布局一致（控制条位置、侧栏形态、信息密度）。
                Rectangle {
                    id: themePreview
                    width: parent.width
                    height: themeRow.previewH
                    radius: tokens.radiusS
                    color: tokens.bg
                    // 选中态用 strokeFocus（2px）：108 宽的时候 1px 描边换个色
                    // 还不够显眼，卡一放大更容易被当成普通卡片边框。
                    border.width: selected ? tokens.strokeFocus : tokens.stroke
                    border.color: selected ? hostPanel.accent : hostPanel.lineColor
                    // 示意图按设计稿 108×66 的比例画，再按卡宽等比放大：
                    // 尺寸常量都过一遍 k，否则卡变宽后控制条只剩几像素高。
                    readonly property real k: width / 108
                    readonly property real pad: Math.max(3, Math.round(4 * k))

                    // A：悬浮标题条 + 底部双行控制栏，无侧栏，信息密度低
                    Rectangle {
                        visible: modelData === "A"
                        anchors { top: parent.top; left: parent.left; right: parent.right; margins: themePreview.pad }
                        height: Math.round(7 * themePreview.k); radius: tokens.radiusXS; color: tokens.border
                    }
                    Rectangle {
                        visible: modelData === "A"
                        anchors { bottom: parent.bottom; left: parent.left; right: parent.right; margins: themePreview.pad }
                        height: Math.round(15 * themePreview.k); radius: tokens.radiusXS; color: tokens.stateRest
                        Rectangle { anchors { left: parent.left; right: parent.right; top: parent.top; margins: themePreview.pad } height: tokens.trackThickness; radius: tokens.radiusXS; color: hostPanel.accent }
                    }

                    // C：左上标题胶囊 + 右上窗口按钮 + 底部悬浮胶囊，无侧栏，信息密度最低
                    Rectangle {
                        visible: modelData === "C"
                        anchors { top: parent.top; left: parent.left; margins: themePreview.pad }
                        width: Math.round(30 * themePreview.k); height: Math.round(7 * themePreview.k); radius: height / 2; color: tokens.border
                    }
                    Row {
                        visible: modelData === "C"
                        anchors { top: parent.top; right: parent.right; margins: themePreview.pad }
                        spacing: Math.max(2, Math.round(tokens.spaceHair * themePreview.k))
                        Repeater {
                            model: 3
                            Rectangle {
                                width: Math.round(5 * themePreview.k); height: width
                                radius: width / 2; color: tokens.border
                            }
                        }
                    }
                    Rectangle {
                        visible: modelData === "C"
                        anchors { horizontalCenter: parent.horizontalCenter; bottom: parent.bottom; bottomMargin: themePreview.pad }
                        width: Math.round(68 * themePreview.k); height: Math.round(9 * themePreview.k); radius: height / 2; color: tokens.stateRest
                    }
                }
                Text {
                    id: themeLabel
                    anchors.horizontalCenter: parent.horizontalCenter
                    // 名称就是唯一标识。A/C 只是内部枚举（ThemeRegistry、
                    // ui.theme、currentTheme 仍是 A/C），不该出现在界面上——
                    // 用户要选的是「经典/沉浸」，那个字母对他们没有信息量。
                    text: modelData === "A" ? qsTr("经典") : qsTr("沉浸")
                    color: selected ? hostPanel.accent : hostPanel.textColor
                    // 卡放大后名称也跟着长一档（11 → 12），否则标签比卡小得太多。
                    font.pixelSize: tokens.fontBody
                    font.weight: selected ? Font.DemiBold : Font.Normal
                }
                } // Column
                MouseArea {
                    id: themeCardHit
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (hostPanel.hasWindow)
                            win.action("setTheme", modelData)
                    }
                    ToolTip.visible: themeCardHit.containsMouse
                    ToolTip.delay: 600
                    ToolTip.text: modelData === "A"
                                  ? qsTr("经典：顶部悬浮标题条 + 底部双行控制栏，无侧栏")
                                  : qsTr("沉浸：左上标题胶囊 + 底部悬浮胶囊，最少干扰")
                }
            }
        }
        }
    }
    Text {
        visible: typeof themeRegistry !== "undefined"
                 && themeRegistry.fallbackReason !== ""
        text: typeof themeRegistry !== "undefined" ? themeRegistry.fallbackReason : ""
        color: hostPanel.accent
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    Text {
        text: qsTr("配色只有深色 / 浅色两套，与布局无关；布局只有经典 / 沉浸两套，不设皮肤或主题包入口。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }

    // 其余页每个分区前都有一条 hairline；这一页原来只在「媒体库」前有，
    // 于是「外观 → 界面自定义」这一刀切得比别处浅，看着像同一段的副标题。
    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text {
        text: qsTr("界面自定义")
        color: hostPanel.textColor
        font.pixelSize: tokens.fontSubtitle
        font.weight: Font.DemiBold
    }
    SettingRow {
        label: qsTr("界面字号")
        hint: qsTr("小＝0.92 倍、大＝1.10 倍，只缩字号与配套行高，间距与控件高度不动；大档在 560 窄窗里也不换行")
        tech: "[ui] fontTier = small / standard / large"
        SettingSegments {
            current: prefs.fontTier
            options: [
                { label: qsTr("小"), value: "small" },
                { label: qsTr("标准"), value: "standard" },
                { label: qsTr("大"), value: "large" }
            ]
            onPicked: function (v) { prefs.fontTier = v }
        }
    }
    SettingRow {
        label: qsTr("界面动效")
        hint: qsTr("精简＝过渡压到 55%，无动效＝状态切换零时长；骨架脉冲与进度横扫保留最慢一档，压到 0 会变成满核空转。系统里关掉动画效果时，这里按精简执行")
        tech: "[ui] motionTier = full / reduced / off"
        SettingSegments {
            current: prefs.motionTier
            options: [
                { label: qsTr("完整"), value: "full" },
                { label: qsTr("精简"), value: "reduced" },
                // 不写「关闭」：SettingsPanel 里「关闭」已有译文 Close（按钮语义），
                // ts 只按 source 串查表，同一串两义会让英文界面把动效档显示成 Close。
                { label: qsTr("无动效"), value: "off" }
            ]
            onPicked: function (v) { prefs.motionTier = v }
        }
    }
    SettingRow {
        label: qsTr("强调色")
        hint: qsTr("只选一个种子色，对比度分两档收敛：选中块、开关轨道这类大色块与底色至少 3:1，文字与图标至少 4.5:1。色块是种子，界面里的实际色是收敛后的结果，所以深色下会比色块亮一档")
        tech: "[ui] accentSeed = #rrggbb (empty = default amber)"
        Row {
            spacing: tokens.spaceXS
            Repeater {
                // 0 号是「默认」（种子为空），1..8 是候选种子。
                model: tokens.accentPresets.length + 1
                delegate: Item {
                    id: swatch
                    width: tokens.minHit
                    height: tokens.minHit
                    readonly property bool isDefault: index === 0
                    readonly property color seedColor: isDefault
                        ? tokens.accentDefault : tokens.accentPresets[index - 1]
                    readonly property string seedValue: isDefault
                        ? "" : seedColor.toString().toLowerCase()
                    readonly property bool selected: isDefault
                        ? prefs.accentSeed === ""
                        : prefs.accentSeed.toLowerCase() === seedValue

                    Rectangle {
                        anchors.centerIn: parent
                        width: tokens.spaceXXL
                        height: tokens.spaceXXL
                        radius: width / 2
                        color: swatch.seedColor
                        border.width: tokens.stroke
                        border.color: tokens.border

                        Rectangle {
                            anchors.centerIn: parent
                            width: parent.width + tokens.spaceXS * 2
                            height: width
                            radius: width / 2
                            color: "transparent"
                            border.width: tokens.stroke
                            border.color: tokens.text
                            visible: swatch.selected
                        }
                    }
                    // 默认档加一道斜线：它不是「第九个颜色」，是「不选」。
                    Rectangle {
                        visible: swatch.isDefault
                        anchors.centerIn: parent
                        width: tokens.spaceXXL - tokens.spaceM
                        height: tokens.stroke
                        rotation: -45
                        color: tokens.bg
                    }
                    MouseArea {
                        anchors.fill: parent
                        cursorShape: Qt.PointingHandCursor
                        onClicked: prefs.accentSeed = swatch.seedValue
                    }
                }
            }
        }
    }
    SettingRow {
        label: qsTr("控制条样式")
        hint: qsTr("实色＝不透明底板；着色＝单色半透明；玻璃＝半透明加顶边受光。玻璃是伪玻璃：控制条压在原生视频子窗上，拿不到视频像素，真模糊要换整条渲染路径")
        tech: "[ui] chromeStyle = solid / tinted / glass"
        SettingSegments {
            current: prefs.chromeStyle
            options: [
                { label: qsTr("实色"), value: "solid" },
                { label: qsTr("着色"), value: "tinted" },
                { label: qsTr("玻璃"), value: "glass" }
            ]
            onPicked: function (v) { prefs.chromeStyle = v }
        }
    }
    SettingRow {
        label: qsTr("控制条背景不透明度")
        // 4.1.2：这一项只改「底板」的 alpha（tokens.chromePlate），
        // 按钮、图标与文字始终是实色，不跟着变淡。
        hint: qsTr("只改控制条底板的透明度，按钮、图标与文字保持实色。下限由对比度决定（深色 75%、浅色 55%）：再透下去，控制条压在白画面上就分不清字和画面，所以滑杆从下限起步。实色样式恒为 100%，这一项在实色下不可调，切到着色或玻璃才有行程")
        tech: "[ui] chromeOpacity = floor(tokens.chromeOpacityFloor)–1.00"
        Row {
            spacing: tokens.spaceS
            opacity: tokens.chromeStyleTier === "solid" ? 0.45 : 1
            SettingSlider {
                anchors.verticalCenter: parent.verticalCenter
                // 读用户值而不是夹取后的值：读 tokens.chromeOpacity 时，
                // 拖到下限以下松手会「弹回 floor」，看起来像滑杆失灵。
                value: tokens.chromeOpacityPref
                minValue: tokens.chromeOpacityFloor
                enabled: tokens.chromeStyleTier !== "solid"
                onValuePicked: function (v) { prefs.chromeOpacity = v }
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                width: tokens.minHit
                text: Math.round(tokens.chromeOpacity * 100) + "%"
                color: hostPanel.mutedColor
                font.pixelSize: tokens.fontCaption
                horizontalAlignment: Text.AlignRight
            }
        }
    }
    SettingRow {
        label: qsTr("进度条悬停预览")
        hint: qsTr("鼠标停在进度条上先浮出目标时间和落点线，按下才真正跳转。关掉后只有拖动时才出气泡")
        tech: "[ui] seekPreview = true / false"
        SettingSwitch {
            checked: prefs.seekPreview
            onToggled: function (v) { prefs.seekPreview = v }
        }
    }
    SettingRow {
        label: qsTr("进度条缩略图")
        hint: qsTr("鼠标停在进度条上时，气泡位置显示光标处的画面，定位不用靠时间猜画面；拖动时画面直接跟手，不再叠缩略图。由后台独立实例截帧，不动当前播放；关闭后只显示时间")
        tech: "[ui] seekThumb = true / false"
        SettingSwitch {
            checked: prefs.seekThumb
            onToggled: function (v) { prefs.seekThumb = v }
        }
    }
    SettingRow {
        label: qsTr("缩略图尺寸")
        hint: qsTr("小 %1 / 中 %2 / 大 %3 / 特大 %4 像素宽，高按片子长宽比定；关闭缩略图时这一项不生效")
                  .arg(tokens.seekThumbWSmall)
                  .arg(tokens.seekThumbWMedium)
                  .arg(tokens.seekThumbWLarge)
                  .arg(tokens.seekThumbWXLarge)
        tech: "[ui] seekThumbSize = small / medium / large / xlarge"
        SettingSegments {
            enabled: prefs.seekThumb
            current: prefs.seekThumbSize
            options: [
                { label: qsTr("小"), value: "small" },
                { label: qsTr("中"), value: "medium" },
                { label: qsTr("大"), value: "large" },
                { label: qsTr("特大"), value: "xlarge" }
            ]
            onPicked: function (v) { prefs.seekThumbSize = v }
        }
    }
    SettingRow {
        label: qsTr("播放队列宽度")
        hint: qsTr("窄 300 / 标准 360 / 宽 420；窗口窄时仍先保画面，列宽会被 %1 与「画面至少 %2」两道夹取")
                  .arg(Math.round(tokens.queueDockMaxRatio * 100) + "%")
                  .arg(tokens.queueDockMinVideo)
        tech: "[ui] queueDockWidthTier = narrow / standard / wide"
        SettingSegments {
            current: prefs.queueDockWidthTier
            options: [
                { label: qsTr("窄"), value: "narrow" },
                { label: qsTr("标准"), value: "standard" },
                { label: qsTr("宽"), value: "wide" }
            ]
            onPicked: function (v) { prefs.queueDockWidthTier = v }
        }
    }
    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text {
        text: qsTr("媒体库（可选）")
        color: hostPanel.textColor
        font.pixelSize: tokens.fontSubtitle
        font.weight: Font.DemiBold
    }
    SettingRow {
        label: qsTr("启用媒体库")
        hint: qsTr("关掉后不再扫描本地目录、不再连接服务器，界面里也不再出现媒体库入口；已保存的服务器与凭据保留，随时可以再打开")
        tech: "[library] enabled"
        SettingSwitch {
            checked: win.libraryEnabled
            onToggled: function (v) {
                win.libraryEnabled = v;
                // 2026-12-17 决策：关闭媒体库不做二次确认（不是破坏性操作），
                // 但必须当场说清「发生了什么、东西还在不在」，否则用户会以为服务器被删了。
                if (typeof win !== "undefined" && typeof win.showToast === "function") {
                    win.showToast(v
                        ? qsTr("媒体库已开启：入口会重新出现，服务器配置沿用之前的")
                        : qsTr("已切回纯本地播放器，服务器配置与凭据都保留，随时可以再打开"));
                }
            }
        }
    }
    Text {
        // 只当本地播放器也要好用：这句话是给「我不用 NAS」的人看的，不是免责声明。
        text: qsTr("只想要一个本地播放器时，可以一直关着它：打开文件、拖放、最近记录、字幕与音轨都不受影响。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text {
        text: qsTr("紧凑模式")
        color: hostPanel.textColor
        font.pixelSize: tokens.fontSubtitle
        font.weight: Font.DemiBold
    }
    Text {
        text: qsTr("当前：") + (hostPanel.compact ? qsTr("紧凑") : qsTr("常规"))
              + qsTr(" · 滞回 ±") + (typeof compactMode !== "undefined" ? compactMode.hysteresis : "-") + qsTr("px")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontBody
    }
    SettingRow {
        label: qsTr("紧凑断点")
        hint: qsTr("窗口宽度低于该值切到紧凑布局，即时生效（360–1600）")
        tech: "[ui.layout.<theme>] compactBelow"
        SettingStepper {
            value: prefs.compactBreakpoint
            minimum: 360
            maximum: 1600
            step: 20
            suffix: "px"
            onChanged: function (v) { prefs.compactBreakpoint = v }
        }
    }
    Text {
        visible: typeof compactMode !== "undefined" && compactMode.configNotice !== ""
        text: typeof compactMode !== "undefined" ? compactMode.configNotice : ""
        color: hostPanel.accent
        font.pixelSize: tokens.fontSmall
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text {
        text: qsTr("启动与系统")
        color: hostPanel.textColor
        font.pixelSize: tokens.fontSubtitle
        font.weight: Font.DemiBold
    }
    // 「系统集成」原本是独立一段，段里只剩「系统媒体控制」一行（mac/Linux 上
    // 不可用时连这一行都没有，只留个空标题）。媒体键、托盘、退出确认同属
    // 「与系统外壳打交道」，合到一段，通用页少一个孤立标题。
    SettingRow {
        visible: win.systemMediaControlsSupported
        label: qsTr("系统媒体控制")
        hint: qsTr("播放/暂停、上一集、下一集键，以及系统媒体面板与锁屏卡片都接管本进程；关掉即交还其它播放器")
        tech: "[integration] mediaControls"
        SettingSwitch {
            checked: prefs.systemMediaControls
            onToggled: function (v) { prefs.systemMediaControls = v }
        }
    }
    SettingRow {
        label: qsTr("恢复上次会话")
        hint: qsTr("启动时自动打开最近播放的文件，默认关")
        tech: "[ui] restoreLastSession"
        SettingSwitch {
            checked: prefs.restoreLastSession
            onToggled: function (v) { prefs.restoreLastSession = v }
        }
    }
    SettingRow {
        label: qsTr("启动时显示媒体库")
        hint: win.libraryEnabled
              ? qsTr("默认关；打开软件直接进海报墙（需已连接服务器或有目录）")
              : qsTr("默认关；媒体库当前已关闭，先在「通用 → 媒体库（可选）」里启用")
        tech: "[ui] startupShowLibrary"
        SettingSwitch {
            checked: prefs.startupShowLibrary
            enabled: win.libraryEnabled
            onToggled: function (v) { prefs.startupShowLibrary = v }
        }
    }
    SettingRow {
        label: qsTr("打开文件后自动播放")
        hint: qsTr("默认开")
        tech: "[ui] autoPlay"
        SettingSwitch {
            checked: prefs.autoPlay
            onToggled: function (v) { prefs.autoPlay = v }
        }
    }
    SettingRow {
        label: qsTr("贴合视频比例")
        hint: qsTr("默认开；宽度不变，按视频宽高比调整窗口高度（最大化/全屏时不生效）")
        tech: "[ui] fitWindowToVideo"
        SettingSwitch {
            checked: prefs.fitWindowToVideo
            onToggled: function (v) { prefs.fitWindowToVideo = v }
        }
    }
    SettingRow {
        label: qsTr("启动时最大化")
        hint: qsTr("默认关（下次启动生效）")
        tech: "[ui] startMaximized"
        SettingSwitch {
            checked: prefs.startMaximized
            onToggled: function (v) { prefs.startMaximized = v }
        }
    }
    SettingRow {
        label: qsTr("关闭窗口时留在托盘")
        hint: qsTr("默认关；托盘菜单「退出」始终真正退出")
        tech: "[ui] closeToTray"
        SettingSwitch {
            checked: prefs.closeToTray
            onToggled: function (v) { prefs.closeToTray = v }
        }
    }
    SettingRow {
        label: qsTr("最小化时隐藏到托盘")
        hint: qsTr("最小化到托盘，默认关")
        tech: "[ui] minimizeToTray"
        SettingSwitch {
            checked: prefs.minimizeToTray
            onToggled: function (v) { prefs.minimizeToTray = v }
        }
    }
    SettingRow {
        label: qsTr("退出前确认")
        hint: qsTr("退出前二次确认，默认关")
        tech: "[ui] confirmExit"
        SettingSwitch {
            checked: prefs.confirmExit
            onToggled: function (v) { prefs.confirmExit = v }
        }
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text {
        text: qsTr("诊断")
        color: hostPanel.textColor
        font.pixelSize: tokens.fontSubtitle
        font.weight: Font.DemiBold
    }
    SettingRow {
        label: qsTr("日志级别")
        hint: qsTr("即时生效；debug 仅用于排查，会产生大量日志")
        tech: "[diag] logLevel"
        SettingSegments {
            current: prefs.logLevel
            options: [
                { label: qsTr("调试"), value: "debug" },
                { label: qsTr("信息"), value: "info" },
                { label: qsTr("警告"), value: "warn" },
                { label: qsTr("错误"), value: "error" }
            ]
            onPicked: function (v) { prefs.logLevel = v }
        }
    }
    SettingRow {
        label: qsTr("界面语言")
        hint: qsTr("可选 system / zh_CN / en_US，默认跟随系统，重启后生效")
        tech: "[ui] language"
        SettingSegments {
            current: prefs.language
            options: [
                { label: qsTr("跟随系统"), value: "system" },
                { label: qsTr("简体中文"), value: "zh_CN" },
                { label: "English", value: "en_US" }
            ]
            onPicked: function (v) { prefs.language = v }
        }
    }
    Text {
        text: qsTr("当前生效：") + (prefs.language === "en_US" ? "English"
                              : prefs.language === "zh_CN" ? qsTr("简体中文")
                              : qsTr("跟随系统（当前界面文案）"))
              + qsTr(" · 切换语言需重启 Palune")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }

    Item { Layout.fillHeight: true }
}
