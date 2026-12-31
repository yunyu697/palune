import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"
import "../components/Dock.js" as Dock
import "../tokens"

ColumnLayout {
    id: playbackPage
    // T-122：本页独立成文件按页懒加载，root 由 SettingsPanel Loader 传入。
    property var hostPanel: null
    property real hostWidth: 0
    readonly property Tokens tokens: Tokens
    width: hostWidth
    // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
    // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
    spacing: tokens.spaceM

    Text { text: qsTr("当前播放"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    Text { text: qsTr("文件：") + (player.filePath === "" ? qsTr("未打开") : player.filePath)
           color: hostPanel.mutedColor; font.pixelSize: tokens.fontBody; elide: Text.ElideMiddle; Layout.fillWidth: true }
    Text { text: qsTr("标题：") + (player.title === "" ? qsTr("未打开") : player.title)
           color: hostPanel.mutedColor; font.pixelSize: tokens.fontBody; elide: Text.ElideMiddle; Layout.fillWidth: true }
    Text { text: qsTr("状态：") + (player.paused ? qsTr("暂停") : qsTr("播放中"))
           color: hostPanel.mutedColor; font.pixelSize: tokens.fontBody }
    Text { text: qsTr("时长：") + Math.round(player.duration) + qsTr("s · 速度：") + player.speed + "x"
           color: hostPanel.mutedColor; font.pixelSize: tokens.fontBody }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text { text: qsTr("解码与渲染"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    Text { text: qsTr("渲染：libmpv（动态加载）· 输出：") + Qt.platform.os + qsTr(" 原生窗口")
           color: hostPanel.mutedColor; font.pixelSize: tokens.fontBody; wrapMode: Text.WordWrap; Layout.fillWidth: true; Layout.minimumWidth: 0 }
    SettingRow {
        label: qsTr("硬件解码")
        hint: qsTr("可选 auto / hardware / off，即时生效（切文件后重新初始化解码器）")
        tech: "[playback] hwdec"
        SettingSegments {
            current: prefs.hwdecMode
            options: [
                { label: qsTr("自动"), value: "auto" },
                { label: qsTr("强制硬解"), value: "hardware" },
                { label: qsTr("关闭（软解）"), value: "off" }
            ]
            onPicked: function (v) { prefs.hwdecMode = v }
        }
    }
    SettingRow {
        label: qsTr("缓存时长")
        hint: qsTr("可选 0 / 30 / 60 秒；0 表示 mpv 默认，下次打开文件生效")
        tech: "[playback] cacheSeconds"
        SettingSegments {
            current: prefs.cacheSeconds
            options: [
                { label: qsTr("默认"), value: 0 },
                { label: qsTr("30 秒"), value: 30 },
                { label: qsTr("60 秒"), value: 60 }
            ]
            onPicked: function (v) { prefs.cacheSeconds = v }
        }
    }
    SettingRow {
        label: qsTr("HDR 色调映射（BT.2390）")
        hint: qsTr("默认开；关闭时交给 mpv 选映射算法")
        tech: "[playback] toneMapping"
        SettingSwitch {
            checked: prefs.toneMapping
            onToggled: function (v) { prefs.toneMapping = v }
        }
    }
    SettingRow {
        label: qsTr("映射目标峰值")
        hint: qsTr("默认 1000 nits，即时生效；开了下面的「自动计算峰值」时本行不参与")
        tech: "[playback] targetPeakNits"
        SettingSegments {
            current: prefs.targetPeakNits
            options: [
                { label: "600 nits", value: 600 },
                { label: "800 nits", value: 800 },
                { label: "1000 nits", value: 1000 }
            ]
            onPicked: function (v) { prefs.targetPeakNits = v }
        }
    }
    SettingRow {
        label: qsTr("HDR 直通")
        hint: qsTr("开启后把 HDR 原始信号交给显示链，不做色调映射；显示器不支持 HDR 时不生效，画面仍按上面的映射参数处理")
        tech: "[playback] hdrPassthrough"
        SettingSwitch {
            checked: prefs.hdrPassthrough
            onToggled: function (v) { prefs.hdrPassthrough = v }
        }
    }
    SettingRow {
        label: qsTr("自动计算峰值")
        hint: qsTr("按画面实时亮度算峰值，比固定值准、多耗一点显卡；关闭时用上面的「映射目标峰值」")
        tech: "[playback] hdrComputePeak"
        SettingSwitch {
            checked: prefs.hdrComputePeak
            onToggled: function (v) { prefs.hdrComputePeak = v }
        }
    }
    SettingRow {
        label: qsTr("去隔行")
        hint: qsTr("可选 auto / on / off，即时生效")
        tech: "[playback] deinterlace"
        SettingSegments {
            current: prefs.deinterlace
            options: [
                { label: qsTr("自动"), value: "auto" },
                { label: qsTr("开启"), value: "on" },
                { label: qsTr("关闭"), value: "off" }
            ]
            onPicked: function (v) { prefs.deinterlace = v }
        }
    }

    SettingRow {
        label: qsTr("缩放算法")
        hint: qsTr("可选 auto / bilinear / spline36 / lanczos / ewa_lanczos，即时生效")
        tech: "[playback] scale"
        SettingSelect {
            shotKey: "scale"
            current: prefs.scaleAlgorithm
            options: [
                { label: qsTr("自动"), value: "auto" },
                { label: qsTr("Bilinear"), value: "bilinear" },
                { label: qsTr("Spline36"), value: "spline36" },
                { label: qsTr("Lanczos"), value: "lanczos" },
                { label: qsTr("EWA Lanczos"), value: "ewa_lanczos" }
            ]
            onPicked: function (v) { prefs.scaleAlgorithm = v }
        }
    }

    SettingRow {
        label: qsTr("画面比例")
        hint: qsTr("「填充」会同时开启 panscan，即时生效")
        tech: "[playback] video-aspect-override, panscan"
        SettingSelect {
            current: player.aspectRatio
            options: [
                { label: qsTr("自动"), value: "auto" },
                { label: "16:9", value: "16:9" },
                { label: "4:3", value: "4:3" },
                { label: "21:9", value: "21:9" },
                { label: "1:1", value: "1:1" },
                { label: qsTr("填充"), value: "fill" }
            ]
            onPicked: function (v) { win.action("setAspectRatio", v) }
        }
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text { text: qsTr("画面"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    SettingRow {
        label: qsTr("裁切上边")
        hint: qsTr("按画面高度的百分比裁掉上边（0–40%），删黑边用；四边全 0 即不裁，换片自动沿用。")
        tech: "[playback] cropTop → mpv video-crop"
        SettingStepper {
            value: prefs.cropTop
            minimum: 0
            maximum: 40
            step: 1
            decimals: 0
            suffix: "%"
            onChanged: function (v) { prefs.cropTop = v }
        }
    }
    SettingRow {
        label: qsTr("裁切下边")
        hint: qsTr("按画面高度的百分比裁掉下边；字幕在黑边里的片源别裁太多，字幕会一起没。")
        tech: "[playback] cropBottom → mpv video-crop"
        SettingStepper {
            value: prefs.cropBottom
            minimum: 0
            maximum: 40
            step: 1
            decimals: 0
            suffix: "%"
            onChanged: function (v) { prefs.cropBottom = v }
        }
    }
    SettingRow {
        label: qsTr("裁切左边")
        hint: qsTr("按画面宽度的百分比裁掉左边，处理老片两侧毛边。")
        tech: "[playback] cropLeft → mpv video-crop"
        SettingStepper {
            value: prefs.cropLeft
            minimum: 0
            maximum: 40
            step: 1
            decimals: 0
            suffix: "%"
            onChanged: function (v) { prefs.cropLeft = v }
        }
    }
    SettingRow {
        label: qsTr("裁切右边")
        hint: qsTr("按画面宽度的百分比裁掉右边；裁切不改变窗口比例，只重划画面内容。")
        tech: "[playback] cropRight → mpv video-crop"
        SettingStepper {
            value: prefs.cropRight
            minimum: 0
            maximum: 40
            step: 1
            decimals: 0
            suffix: "%"
            onChanged: function (v) { prefs.cropRight = v }
        }
    }
    SettingRow {
        label: qsTr("去色带")
        hint: qsTr("默认关。渐变天空、暗场里出现一圈圈色阶时开；强度越高去得越狠，代价是细节略糊、耗一点显卡。")
        tech: "[playback] deband / deband-iterations / deband-threshold / deband-grain"
        SettingSegments {
            current: prefs.debandStrength
            options: [
                { label: qsTr("关闭"), value: 0 },
                { label: qsTr("轻"), value: 1 },
                { label: qsTr("中"), value: 2 },
                { label: qsTr("强"), value: 3 }
            ]
            onPicked: function (v) { prefs.debandStrength = v }
        }
    }
    SettingRow {
        label: qsTr("亮度")
        hint: qsTr("默认 0（原样），每格 5，范围 -100…100；播放中即时预览，调到看着不对就先归 0。")
        tech: "[picture] brightness → mpv brightness"
        SettingStepper {
            value: prefs.videoBrightness
            minimum: -100
            maximum: 100
            step: 5
            decimals: 0
            onChanged: function (v) { prefs.videoBrightness = v }
        }
    }
    SettingRow {
        label: qsTr("对比度")
        hint: qsTr("默认 0（原样），每格 5；和亮度一起调，单拉对比度容易把暗部压死。")
        tech: "[picture] contrast → mpv contrast"
        SettingStepper {
            value: prefs.videoContrast
            minimum: -100
            maximum: 100
            step: 5
            decimals: 0
            onChanged: function (v) { prefs.videoContrast = v }
        }
    }
    SettingRow {
        label: qsTr("饱和度")
        hint: qsTr("默认 0（原样），每格 5；拉到 -100 是黑白。只影响画面，不影响字幕颜色。")
        tech: "[picture] saturation → mpv saturation"
        SettingStepper {
            value: prefs.videoSaturation
            minimum: -100
            maximum: 100
            step: 5
            decimals: 0
            onChanged: function (v) { prefs.videoSaturation = v }
        }
    }
    SettingRow {
        label: qsTr("伽马")
        hint: qsTr("默认 0（原样），每格 5；只抬中间调，黑位和高光比「亮度」稳，暗场发灰时先动它。")
        tech: "[picture] gamma → mpv gamma"
        SettingStepper {
            value: prefs.videoGamma
            minimum: -100
            maximum: 100
            step: 5
            decimals: 0
            onChanged: function (v) { prefs.videoGamma = v }
        }
    }
    SettingRow {
        label: qsTr("目标色域")
        hint: qsTr("默认自动（按显示器和片源判断）。广色域屏上觉得红色过艳/偏橙时才手动指定，选错会整体偏色。")
        tech: "[picture] targetPrim → mpv target-prim"
        SettingSelect {
            current: prefs.targetPrim
            options: [
                { label: qsTr("自动"), value: "auto" },
                { label: qsTr("BT.709"), value: "bt.709" },
                { label: qsTr("BT.2020"), value: "bt.2020" },
                { label: qsTr("DCI-P3"), value: "dci-p3" },
                { label: qsTr("Display-P3"), value: "display-p3" }
            ]
            onPicked: function (v) { prefs.targetPrim = v }
        }
    }
    SettingRow {
        label: qsTr("传输曲线")
        hint: qsTr("默认自动。显示器做 HDR 但画面发灰时试 PQ / HLG，也只在这几种屏上才有意义。")
        tech: "[picture] targetTrc → mpv target-trc"
        SettingSelect {
            current: prefs.targetTrc
            options: [
                { label: qsTr("自动"), value: "auto" },
                { label: qsTr("BT.1886"), value: "bt.1886" },
                { label: qsTr("sRGB"), value: "srgb" },
                { label: qsTr("PQ (HDR10)"), value: "pq" },
                { label: qsTr("HLG"), value: "hlg" }
            ]
            onPicked: function (v) { prefs.targetTrc = v }
        }
    }
    SettingRow {
        label: qsTr("锐化")
        hint: qsTr("默认关。低码率片、上采样到 4K 时开一档找回边缘；强档在白字边缘会有白边，字幕多的片源别用。")
        tech: "[picture] sharpenLevel → mpv sharpen（0 / 0.3 / 0.6 / 1.0）"
        SettingSegments {
            current: prefs.sharpenLevel
            options: [
                { label: qsTr("关闭"), value: 0 },
                { label: qsTr("轻"), value: 1 },
                { label: qsTr("中"), value: 2 },
                { label: qsTr("强"), value: 3 }
            ]
            onPicked: function (v) { prefs.sharpenLevel = v }
        }
    }
    SettingRow {
        label: qsTr("读取显示器配置")
        hint: qsTr("默认开：mpv 读系统里给当前显示器关联的 ICC 配置，广色域屏上颜色才准。手动指定了配置文件时以文件为准。")
        tech: "[picture] iccAuto → mpv icc-profile-auto"
        SettingSwitch {
            checked: prefs.iccAuto
            onToggled: function (v) { prefs.iccAuto = v }
        }
    }
    SettingRow {
        label: qsTr("ICC 配置文件")
        hint: prefs.iccProfile !== ""
              ? qsTr("当前：%1。选错文件会整体偏色，改回「未指定」即恢复默认。").arg(prefs.iccProfile.split(/[\\/]/).pop())
              : qsTr("默认未指定，交给系统和显示器自己决定。校过色的屏、或想让画面按某个色彩空间解释时，指定自己那份 .icc/.icm。")
        tech: "[picture] iccProfile → mpv icc-profile"
        RowLayout {
            spacing: tokens.spaceS
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                label: qsTr("选择…")
                onClicked: prefs.chooseIccProfile()
            }
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                label: qsTr("清除")
                enabled: prefs.iccProfile !== ""
                opacity: enabled ? 1 : 0.5
                onClicked: prefs.iccProfile = ""
            }
        }
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }
    Text { text: qsTr("播放行为"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    SettingRow {
        label: qsTr("断点续播")
        hint: qsTr("默认开；关闭后不再自动跳回上次位置")
        tech: "[playback] resume"
        SettingSwitch {
            checked: prefs.resumePlayback
            onToggled: function (v) { prefs.resumePlayback = v }
        }
    }
    SettingRow {
        label: qsTr("自动播放下一集")
        hint: qsTr("默认关；播完当前文件后顺序播放下一个同目录文件")
        tech: "[playback] autoNext"
        SettingSwitch {
            checked: prefs.autoNext
            onToggled: function (v) { prefs.autoNext = v }
        }
    }
    SettingRow {
        // 4.6.1 / T-27：拖入的默认语义。两档都常用，所以做成可配而不是硬选一边；
        // 另一档不必进设置——拖动时按住 Shift 就是取反，提示里写明。
        label: qsTr("拖入文件时")
        hint: qsTr("播放＝立刻播放拖进来的这批（队列换成它们）；只入队＝不打断正在看的。拖动时按住 Shift 取相反的一档。列表文件（m3u/m3u8）一律按条目展开")
        tech: "[playback] dropAction"
        SettingSegments {
            current: prefs.dropAction
            options: [
                { label: qsTr("播放"), value: "play" },
                { label: qsTr("只入队"), value: "append" }
            ]
            onPicked: function (v) { prefs.dropAction = v }
        }
    }
    SettingRow {
        label: qsTr("循环播放")
        hint: qsTr("关 / 单个文件 / 整个队列；整个队列在只有一项时等同单文件循环。快捷键 L")
        tech: "[playback] loop"
        SettingSegments {
            current: prefs.loopMode
            options: [
                { label: qsTr("关"), value: "off" },
                { label: qsTr("单个文件"), value: "one" },
                { label: qsTr("整个队列"), value: "all" }
            ]
            onPicked: function (v) { win.action("toggleLoop", v) }
        }
    }
    SettingRow {
        label: qsTr("跳过片头秒数")
        hint: qsTr("0 = 不跳；按 I 或右键菜单「跳过片头」跳到这个位置，最长 600 秒")
        tech: "[playback] introSkip"
        SettingStepper {
            value: prefs.introSkipSeconds
            minimum: 0
            maximum: 600
            step: 15
            suffix: qsTr(" 秒")
            onChanged: function (v) { prefs.introSkipSeconds = Math.round(v) }
        }
    }
    SettingRow {
        label: qsTr("跳片尾秒数")
        hint: qsTr("0 = 不跳；按 Shift+I 跳到「总时长 − 这个秒数」，用于跳过片尾字幕")
        tech: "[playback] outroSkip"
        SettingStepper {
            value: prefs.outroSkipSeconds
            minimum: 0
            maximum: 600
            step: 15
            suffix: qsTr(" 秒")
            onChanged: function (v) { prefs.outroSkipSeconds = Math.round(v) }
        }
    }
    Text { text: qsTr("播放速度在退出时写入 [playback] speed，下次启动恢复。")
           color: hostPanel.mutedColor; font.pixelSize: tokens.fontSmall; wrapMode: Text.WordWrap; Layout.fillWidth: true; Layout.minimumWidth: 0 }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    // 播放队列：队列本身是壳层浮窗（Ctrl+Shift+Q），这里只管"要不要自动维护它"。
    // 监控默认关：不做任何事的默认值最省心，想看才开。
    Text { text: qsTr("播放队列"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    SettingRow {
        label: qsTr("监控播放文件夹")
        hint: qsTr("开启后每分钟对齐一次：目录里新增的文件自动入队，已删除的文件自动出队")
        tech: "[queue] watchEnabled"
        SettingSwitch {
            checked: prefs.queueWatchEnabled
            onToggled: function (v) { prefs.queueWatchEnabled = v }
        }
    }
    Text {
        visible: prefs.queueWatchFolders.length === 0
        text: qsTr("还没有监控目录。加一个之后，这个目录下的新片会自动进播放队列。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    ColumnLayout {
        spacing: tokens.spaceXS
        Repeater {
            model: prefs.queueWatchFolders
            delegate: RowLayout {
                required property string modelData
                spacing: tokens.spaceS
                Text {
                    text: modelData
                    color: hostPanel.mutedColor
                    font.pixelSize: tokens.fontSmall
                    elide: Text.ElideMiddle
                }
                PillButton {
                    height: tokens.ctrlH
                    Layout.preferredHeight: tokens.ctrlH
                    label: qsTr("移除")
                    onClicked: prefs.removeQueueWatchFolder(modelData)
                }
            }
        }
    }
    RowLayout {
        spacing: tokens.spaceS
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("添加文件夹…")
            onClicked: win.pickQueueWatchFolder()
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("立即同步")
            visible: prefs.queueWatchEnabled && prefs.queueWatchFolders.length > 0
            onClicked: win.syncQueueFolders()
        }
        Item { Layout.fillWidth: true }
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    // —— 调整提示（OSD）：键鼠调节时的即时读数。三行都是「点一下就定」，不用循环切。
    Text { text: qsTr("调整提示"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    SettingRow {
        label: qsTr("显示调整提示")
        hint: qsTr("音量和倍速变化时在画面上浮出一行读数（图标 + 轨道 + 数值）；关闭后这些操作不再有任何浮层提示")
        tech: "[ui] osdEnabled"
        SettingSwitch {
            checked: prefs.osdEnabled
            onToggled: function (v) { prefs.osdEnabled = v }
        }
    }
    SettingRow {
        label: qsTr("出现位置")
        hint: qsTr("默认顶部居中——中心位置最容易压在画面主体上；底部档贴控制条上缘")
        tech: "[ui] osdPosition"
        SettingSegments {
            current: prefs.osdPosition
            options: [
                { label: qsTr("顶部居中"), value: "top" },
                { label: qsTr("正中"), value: "center" },
                { label: qsTr("底部居中"), value: "bottom" }
            ]
            onPicked: function (v) { prefs.osdPosition = v }
        }
    }
    SettingRow {
        label: qsTr("宽度")
        hint: qsTr("小 / 标准 / 大；只影响读数型（带轨道的那种），动作型按文字自适应")
        tech: "[ui] osdSize"
        SettingSegments {
            current: prefs.osdSize
            options: [
                { label: qsTr("小"), value: "narrow" },
                { label: qsTr("标准"), value: "standard" },
                { label: qsTr("大"), value: "wide" }
            ]
            onPicked: function (v) { prefs.osdSize = v }
        }
    }
    SettingRow {
        label: qsTr("边距")
        hint: qsTr("顶部档离窗口上缘、底部档离下缘的距离；贴边最省画面，宽松不压字幕。正中档垂直居中，不受这一项影响")
        tech: "[ui] osdMargin = tight / standard / loose"
        SettingSegments {
            slotWidth: 280
            current: prefs.osdMargin
            options: [
                { label: qsTr("贴边"), value: "tight" },
                { label: qsTr("标准"), value: "standard" },
                { label: qsTr("宽松"), value: "loose" }
            ]
            onPicked: function (v) { prefs.osdMargin = v }
        }
    }

    Item { Layout.fillHeight: true }
}
