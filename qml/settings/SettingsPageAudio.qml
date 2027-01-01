import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"
import "../components/Dock.js" as Dock
import "../tokens"

ColumnLayout {
    id: audioPage
    // T-122：本页独立成文件按页懒加载，root 由 SettingsPanel Loader 传入。
    property var hostPanel: null
    property real hostWidth: 0
    readonly property Tokens tokens: Tokens
    width: hostWidth
    // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
    // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
    spacing: tokens.spaceL

    // 音量段以前是「跨宽滑块 + 另起一行的静音按钮 + 常驻说明」，
    // 与全站「标签在左、值在右」的两列制度不是一套：滑块顶到左缘、
    // 按钮单独一行、说明又占一行，进这页要重新学一遍排版（2.2.4）。
    Text { text: qsTr("音量与静音"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    SettingRow {
        label: qsTr("音量")
        hint: qsTr("退出时写入 [audio] volume，下次启动恢复；静音状态下拖动只改音量、不自动取消静音")
        tech: "[audio] volume, 0–100"
        VolumeBar {
            value: player.muted ? 0 : player.volume
            onVolumeSet: function (v) { win.action("volumeSet", v) }
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: Math.round(player.volume) + "%" + (player.muted ? qsTr("（静音）") : "")
            color: hostPanel.mutedColor
            font.pixelSize: tokens.fontM
        }
    }
    SettingRow {
        label: qsTr("静音")
        hint: qsTr("等同于按 M；与音量一起写入 [audio] muted，下次启动恢复")
        tech: "[audio] muted"
        SettingSwitch {
            checked: player.muted
            onToggled: function (v) {
                if (v !== player.muted)
                    win.action("toggleMute")
            }
        }
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text { text: qsTr("音频轨道"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    ColumnLayout {
        spacing: tokens.spaceXS
        Repeater {
            model: player.audioTracks
            delegate: Rectangle {
                required property var modelData
                implicitHeight: 24
                radius: tokens.radiusS
                color: modelData.selected ? tokens.accentFaint : "transparent"
                border.width: tokens.stroke
                border.color: modelData.selected ? hostPanel.accent : hostPanel.lineColor
                Text {
                    anchors.fill: parent
                    anchors.leftMargin: tokens.spaceM
                    verticalAlignment: Text.AlignVCenter
                    text: (modelData.selected ? "● " : "○ ") + win.trackLabel(modelData)
                    color: modelData.selected ? hostPanel.accent : hostPanel.mutedColor
                    font.pixelSize: tokens.fontSmall
                }
                MouseArea {
                    anchors.fill: parent
                    cursorShape: Qt.PointingHandCursor
                    onClicked: win.action("audioSet", modelData.id)
                }
            }
        }
    }
    Text {
        visible: player.audioTracks.length === 0
        text: qsTr("当前文件没有音频轨道。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontBody
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text { text: qsTr("输出"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    SettingRow {
        label: qsTr("输出设备")
        hint: qsTr("默认跟随系统，即时生效；列表由 mpv 提供")
        tech: "[audio] device, audio-device-list"
        SettingSelect {
            current: prefs.audioDevice
            options: {
                var list = [{ label: qsTr("自动（系统默认）"), value: "auto" }]
                var devices = prefs.audioDevices()
                for (var i = 0; i < devices.length; ++i)
                    list.push({ label: devices[i].label, value: devices[i].value })
                return list
            }
            onPicked: function (v) { prefs.audioDevice = v }
        }
    }
    SettingRow {
        label: qsTr("声道")
        hint: qsTr("默认原样输出。耳机用「立体声」，接功放或回音壁按实际摆位选；把 5.1 压成立体声会丢环绕信息，反过来把立体声拆成 5.1 只是把声音分到更多喇叭。列表只含本机 mpv 认的布局，全景声高度声道（5.1.2 / 7.1.4）这一版不支持。")
        tech: "[audio] channels → mpv audio-channels"
        SettingSelect {
            shotKey: "channels"
            current: prefs.audioChannels
            options: [
                { label: qsTr("自动（原样）"), value: "auto" },
                { label: qsTr("单声道"), value: "mono" },
                { label: qsTr("立体声"), value: "stereo" },
                { label: "2.1", value: "2.1" },
                { label: "3.0", value: "3.0" },
                { label: "4.0", value: "4.0" },
                { label: qsTr("四方声（quad）"), value: "quad" },
                { label: "5.0", value: "5.0" },
                { label: "5.1", value: "5.1" },
                { label: qsTr("5.1（侧环绕）"), value: "5.1(side)" },
                { label: "6.1", value: "6.1" },
                { label: "7.0", value: "7.0" },
                { label: "7.1", value: "7.1" },
                { label: qsTr("7.1（宽）"), value: "7.1(wide)" }
            ]
            onPicked: function (v) { prefs.audioChannels = v }
        }
    }
    // 4.1.0：声道图。放在行下、右缘与控件列对齐——
    // 控件列只有 320 宽，声场要读角度，塞进控件槽里会和下拉抢地方；
    // 跨整行又会被标签列截断，所以挂在行下、右对齐，视觉上仍属于这一行。
    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: tokens.audioFieldH
        // 收紧一档：图属于上面那一行，不该按「两个独立行」的间距摆开。
        Layout.topMargin: -tokens.spaceXS
        ChannelField {
            width: Math.min(tokens.audioFigureW, parent.width)
            height: tokens.audioFieldH
            anchors.right: parent.right
            layout: prefs.audioChannels
        }
    }
    SettingRow {
        label: qsTr("下混归一化")
        hint: qsTr("默认关。把 5.1 / 7.1 压成立体声耳机听时打开，mpv 会按功率归一而不是直接相加，避免人声一起就爆音；上混和原样直出不受影响。图左为处理前、右为开启后。")
        tech: "[audio] normalizeDownmix → mpv audio-normalize-downmix"
        SettingSwitch {
            checked: prefs.audioNormalizeDownmix
            onToggled: function (v) { prefs.audioNormalizeDownmix = v }
        }
    }
    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: tokens.audioDynH
        Layout.topMargin: -tokens.spaceXS
        DynamicsPreview {
            width: Math.min(tokens.audioFigureW, parent.width)
            height: tokens.audioDynH
            anchors.right: parent.right
            mode: "downmix"
            active: prefs.audioNormalizeDownmix
        }
    }
    SettingRow {
        label: qsTr("音频直通（SPDIF / HDMI）")
        hint: qsTr("默认关。开给功放或回音壁上：AC3 / E-AC3 / DTS 的原码流交给它解，本机不再解码。耳机和普通音箱听不出区别，别为它们打开；切换后从下一个文件开始算。")
        tech: "[audio] spdif → mpv audio-spdif"
        SettingSwitch {
            checked: prefs.audioSpdif
            onToggled: function (v) { prefs.audioSpdif = v }
        }
    }
    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: tokens.audioChainH
        Layout.topMargin: -tokens.spaceXS
        BypassChain {
            width: Math.min(tokens.audioFigureW, parent.width)
            height: tokens.audioChainH
            anchors.right: parent.right
            active: prefs.audioSpdif
        }
    }
    SettingRow {
        label: qsTr("音频延迟")
        hint: qsTr("默认 0.0s；音画不同步时微调，即时生效")
        tech: "[audio] delay"
        SettingStepper {
            value: prefs.audioDelay
            minimum: -10
            maximum: 10
            step: 0.05
            decimals: 2
            suffix: "s"
            onChanged: function (v) { prefs.audioDelay = v }
        }
    }
    SettingRow {
        label: qsTr("音频增益")
        hint: qsTr("单位 dB（-20…+20），即时生效；关闭时写盘")
        tech: "[audio] gain"
        SettingStepper {
            value: prefs.audioGain
            minimum: -20
            maximum: 20
            step: 0.5
            decimals: 1
            suffix: " dB"
            onChanged: function (v) { prefs.audioGain = v }
        }
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text { text: qsTr("响度"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    SettingRow {
        label: qsTr("音量归一化")
        hint: qsTr("默认关。把忽大忽小的响度拉到同一水平，连播和混装片源时不用来回调音量；代价是极安静处的细节会被抬起来一点。图左为片源原样、右为开启后。")
        tech: "[audio] normalize → mpv af lavfi dynaudnorm"
        SettingSwitch {
            checked: prefs.audioNormalize
            onToggled: function (v) { prefs.audioNormalize = v }
        }
    }
    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: tokens.audioDynLoudH
        Layout.topMargin: -tokens.spaceXS
        DynamicsPreview {
            width: Math.min(tokens.audioFigureW, parent.width)
            height: tokens.audioDynLoudH
            anchors.right: parent.right
            mode: "loudness"
            active: prefs.audioNormalize
        }
    }
    SettingRow {
        label: qsTr("夜间模式")
        hint: qsTr("默认关。压缩动态范围：突发巨响被压低、对白相对抬起，夜里看片不吵人；音乐片和讲究原味动态的片源别开。与归一化同开时先归一化再压缩。图左为原始动态、右为开启后。")
        tech: "[audio] night → mpv af lavfi acompressor"
        SettingSwitch {
            checked: prefs.audioNightMode
            onToggled: function (v) { prefs.audioNightMode = v }
        }
    }
    Item {
        Layout.fillWidth: true
        Layout.preferredHeight: tokens.audioDynLoudH
        Layout.topMargin: -tokens.spaceXS
        DynamicsPreview {
            width: Math.min(tokens.audioFigureW, parent.width)
            height: tokens.audioDynLoudH
            anchors.right: parent.right
            mode: "night"
            active: prefs.audioNightMode
        }
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text { text: qsTr("均衡器"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    SettingRow {
        label: qsTr("音色预设")
        hint: qsTr("默认不使用。前四条是固定曲线，一键换音色：「人声清晰」削低频抬齿音区，对白听不清时用；「低音增强」抬下潜；「影院」低频厚、高频亮；「清亮」收低频染色。选「自定义」后下面出现十段滑杆，逐段 ±12 dB，从 31 Hz 到 16 kHz")
        tech: "[audio] eq = off / vocal / bass / cinema / bright / custom"
        SettingSelect {
            current: prefs.audioEq
            options: [
                // 「关闭」读起来像关闭按钮（同一屏右上角就有个「关闭」），
                // 而这里是「不用任何预设曲线」，不是关掉这一页（2.2.5）。
                { label: qsTr("不使用"), value: "off" },
                { label: qsTr("人声清晰"), value: "vocal" },
                { label: qsTr("低音增强"), value: "bass" },
                { label: qsTr("影院"), value: "cinema" },
                { label: qsTr("清亮"), value: "bright" },
                { label: qsTr("自定义"), value: "custom" }
            ]
            onPicked: function (v) { prefs.audioEq = v }
        }
    }

    // 十段滑杆：只在「自定义」出现。频段表来自 prefs.audioEqBandCenters()
    // （与拼链同一份），界面不另抄频率；值域 ±12 dB、步进 0.5。
    ColumnLayout {
        visible: prefs.audioEq === "custom"
        spacing: tokens.spaceXS

        RowLayout {
            id: eqHeaderRow
            spacing: tokens.spaceM
            Text {
                text: qsTr("十段增益")
                color: hostPanel.textColor
                font.pixelSize: tokens.fontM
            }
            Item {
                id: eqHeaderBadge
                Layout.alignment: Qt.AlignVCenter
                implicitWidth: tokens.fontCaption + tokens.spaceS
                implicitHeight: implicitWidth
                width: implicitWidth
                height: implicitHeight

                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: "transparent"
                    border.width: tokens.stroke
                    border.color: eqHeaderHover.containsMouse ? tokens.accent : tokens.border
                }
                Text {
                    anchors.centerIn: parent
                    text: "?"
                    color: eqHeaderHover.containsMouse ? tokens.accent : tokens.textFaint
                    font.pixelSize: tokens.fontCaption
                }
                MouseArea {
                    id: eqHeaderHover
                    anchors.fill: parent
                    anchors.margins: -Math.max(0, (tokens.minHit - eqHeaderBadge.width) / 2)
                    hoverEnabled: true
                    cursorShape: Qt.ArrowCursor
                }
                ToolTip {
                    visible: eqHeaderHover.containsMouse
                    delay: 250
                    padding: tokens.spaceL
                    contentItem: Text {
                        width: Math.max(220, Math.min(380, hostPanel.width - 2 * tokens.spaceXL))
                        text: qsTr("拖动调该段增益，步进 0.5 dB；双击某一段直接归零（其余段不动）。「全部归零」清掉十段，「存为曲线」把当前十段记下来，之后可在下面点回来；▲▼ 调整曲线的先后，× 删除。「旁通」只让试听回到原声，十段值与当前档位都不动，关掉立刻恢复")
                        color: hostPanel.textColor
                        font.pixelSize: tokens.fontSmall
                        wrapMode: Text.WordWrap
                    }
                }
            }
            Item { Layout.fillWidth: true }
            // 旁通：只听不改。开着的状态只能靠按钮自身的高亮看出来，不加说明行。
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                label: qsTr("旁通")
                highlighted: prefs.audioEqBypass
                onClicked: prefs.setAudioEqBypass(!prefs.audioEqBypass)
            }
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                label: qsTr("全部归零")
                onClicked: prefs.resetAudioEqBands()
            }
        }

        // 存曲线：名字输入 + 保存。同名覆盖，最多 16 条（上限在偏好层管）。
        RowLayout {
            Layout.preferredHeight: tokens.ctrlH
            spacing: tokens.spaceM

            TextField {
                id: eqCurveName
                Layout.maximumWidth: 240
                Layout.preferredHeight: tokens.ctrlH
                placeholderText: qsTr("给这组十段起个名字")
                placeholderTextColor: tokens.textFaint
                color: hostPanel.textColor
                font.pixelSize: tokens.fontBody
                selectByMouse: true
                leftPadding: tokens.spaceM
                rightPadding: tokens.spaceM
                maximumLength: prefs.audioEqCurveNameLimit
                onAccepted: eqCurveSave.clicked()
                background: Rectangle {
                    radius: tokens.radiusS
                    color: tokens.stateRest
                    border.width: tokens.stroke
                    border.color: eqCurveName.activeFocus ? hostPanel.accent : hostPanel.lineColor
                }
            }
            PillButton {
                id: eqCurveSave
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                // 按钮文案就是这一次点击的后果：同名改叫「覆盖」，新名字才叫「存为新曲线」。
                // 否则用户改个名字再点，会以为改名了，其实多了一条一模一样的曲线。
                readonly property string trimmedName: eqCurveName.text.trim()
                readonly property bool overwrites: {
                    const list = prefs.audioEqCurves
                    for (let i = 0; i < list.length; ++i) {
                        if (list[i].name === trimmedName)
                            return true
                    }
                    return false
                }
                label: overwrites ? qsTr("覆盖") : qsTr("存为新曲线")
                // 存满之后只放过「覆盖」：新名字存不进去，按钮就别亮着。
                enabled: trimmedName !== ""
                         && (overwrites
                             || prefs.audioEqCurves.length < prefs.audioEqCurveLimit)
                onClicked: {
                    if (prefs.saveAudioEqCurve(eqCurveName.text))
                        eqCurveName.text = ""
                }
            }
            Item { Layout.fillWidth: true }
        }

        // 导出/导入：只搬曲线（名字 + 十段），一份 JSON 拿去换机器或发给别人。
        // 结果就地写成一行，不弹窗——导入最常见的结局是「几条」而不是「成功」。
        RowLayout {
            Layout.preferredHeight: tokens.ctrlH
            spacing: tokens.spaceM

            Item { Layout.fillWidth: true }
            // 导出/导入的分寸收进「?」：常态不给这一行加说明文字。
            Item {
                id: eqTransferBadge
                Layout.alignment: Qt.AlignVCenter
                implicitWidth: tokens.fontCaption + tokens.spaceS
                implicitHeight: implicitWidth
                width: implicitWidth
                height: implicitHeight

                Rectangle {
                    anchors.fill: parent
                    radius: width / 2
                    color: "transparent"
                    border.width: tokens.stroke
                    border.color: eqTransferHover.containsMouse ? tokens.accent : tokens.border
                }
                Text {
                    anchors.centerIn: parent
                    text: "?"
                    color: eqTransferHover.containsMouse ? tokens.accent : tokens.textFaint
                    font.pixelSize: tokens.fontCaption
                }
                MouseArea {
                    id: eqTransferHover
                    anchors.fill: parent
                    anchors.margins: -Math.max(0, (tokens.minHit - eqTransferBadge.width) / 2)
                    hoverEnabled: true
                    cursorShape: Qt.ArrowCursor
                }
                ToolTip {
                    visible: eqTransferHover.containsMouse
                    delay: 250
                    padding: tokens.spaceL
                    contentItem: Text {
                        width: Math.max(220, Math.min(380, hostPanel.width - 2 * tokens.spaceXL))
                        text: qsTr("曲线可以存成一份 JSON 带走：导出曲线把已存的全部写成文件，导入曲线读回来（同名覆盖，总数仍最多 16 条）。只搬名字与十段，不带本机路径，也不动其它设置")
                        color: hostPanel.textColor
                        font.pixelSize: tokens.fontSmall
                        wrapMode: Text.WordWrap
                    }
                }
            }
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                label: qsTr("导出曲线…")
                enabled: prefs.audioEqCurves.length > 0
                onClicked: prefs.chooseExportAudioEqCurves()
            }
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                label: qsTr("导入曲线…")
                onClicked: prefs.chooseImportAudioEqCurves()
            }
        }
        Text {
            visible: prefs.audioEqNotice !== ""
            text: prefs.audioEqNotice
            color: hostPanel.accent
            font.pixelSize: tokens.fontSmall
            wrapMode: Text.WordWrap
        }

        // 已存曲线：点名字应用（会顺带把音色预设切到「自定义」），▲▼ 调整顺序，× 删除。
        Flow {
            spacing: tokens.spaceXS
            visible: prefs.audioEqCurves.length > 0

            Repeater {
                model: prefs.audioEqCurves

                delegate: RowLayout {
                    id: eqCurveChip
                    required property var modelData
                    required property int index
                    spacing: tokens.spaceXS

                    // 一组曲线内部的间距用 spaceXS，组与组之间靠行尾这段留白拉开：
                    // Flow 的 spacing 是均一的，只能这样区分「同一组的按钮」与「下一条曲线」。
                    readonly property bool canMoveUp: eqCurveChip.index > 0
                    readonly property bool canMoveDown: eqCurveChip.index < prefs.audioEqCurves.length - 1

                    PillButton {
                        height: tokens.ctrlH
                        Layout.preferredHeight: tokens.ctrlH
                        label: eqCurveChip.modelData.name
                        highlighted: prefs.audioEq === "custom"
                                     && prefs.audioEqBands === eqCurveChip.modelData.bands
                        onClicked: prefs.applyAudioEqCurve(eqCurveChip.modelData.name)
                    }
                    // 排序与删除都不做成胶囊：一排曲线后面挂两三个红圈会把这一页最静的地方弄成警告墙。
                    // 常态只是淡色字形，悬停才提亮（删除转红，同窗口控制钮的处理方式）。
                    Item {
                        Layout.preferredWidth: tokens.ctrlH
                        Layout.preferredHeight: tokens.ctrlH
                        opacity: eqCurveChip.canMoveUp ? 1.0 : 0.3

                        Text {
                            anchors.centerIn: parent
                            text: qsTr("▲")
                            color: eqCurveArrowUp.containsMouse ? tokens.text : tokens.textFaint
                            font.pixelSize: tokens.fontSmall
                        }
                        MouseArea {
                            id: eqCurveArrowUp
                            anchors.fill: parent
                            enabled: eqCurveChip.canMoveUp
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: prefs.moveAudioEqCurve(eqCurveChip.modelData.name, -1)
                        }
                    }
                    Item {
                        Layout.preferredWidth: tokens.ctrlH
                        Layout.preferredHeight: tokens.ctrlH
                        opacity: eqCurveChip.canMoveDown ? 1.0 : 0.3

                        Text {
                            anchors.centerIn: parent
                            text: qsTr("▼")
                            color: eqCurveArrowDown.containsMouse ? tokens.text : tokens.textFaint
                            font.pixelSize: tokens.fontSmall
                        }
                        MouseArea {
                            id: eqCurveArrowDown
                            anchors.fill: parent
                            enabled: eqCurveChip.canMoveDown
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: prefs.moveAudioEqCurve(eqCurveChip.modelData.name, 1)
                        }
                    }
                    Item {
                        Layout.preferredWidth: tokens.ctrlH
                        Layout.preferredHeight: tokens.ctrlH

                        Text {
                            anchors.centerIn: parent
                            text: qsTr("×")
                            color: eqCurveDeleteHover.containsMouse ? tokens.danger : tokens.textFaint
                            font.pixelSize: tokens.fontM
                        }
                        MouseArea {
                            id: eqCurveDeleteHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: prefs.removeAudioEqCurve(eqCurveChip.modelData.name)
                        }
                    }
                    Item {
                        Layout.preferredWidth: tokens.spaceM
                        Layout.preferredHeight: 1
                    }
                }
            }
        }

        Repeater {
            model: prefs.audioEqBandCenters

            delegate: RowLayout {
                id: eqBandRow
                required property int index
                required property var modelData
                Layout.preferredHeight: tokens.ctrlH
                spacing: tokens.spaceM

                // 读数从同一个字符串里取，避免"滑杆一个值、右侧数字另一个值"。
                readonly property real gain: {
                    const parts = (prefs.audioEqBands || "").split(",")
                    const raw = parts.length > eqBandRow.index ? Number(parts[eqBandRow.index]) : 0
                    return isNaN(raw) ? 0 : raw
                }

                Text {
                    text: eqBandRow.modelData >= 1000
                          ? (eqBandRow.modelData / 1000) + qsTr(" kHz")
                          : eqBandRow.modelData + qsTr(" Hz")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontCaption
                    Layout.preferredWidth: 56
                }
                SettingSlider {
                    Layout.minimumWidth: 80
                    Layout.alignment: Qt.AlignVCenter
                    // 十段行程 ±12 dB：48 段落点正好 0.5 dB 一档。
                    steps: 48
                    value: (eqBandRow.gain + 12) / 24
                    // 双击单段归零：调乱了想回到 0 不用先把滑杆拖准。
                    onDoublePicked: prefs.setAudioEqBand(eqBandRow.index, 0)
                    onValuePicked: function (v) {
                        // 0..1 → −12..+12，步进 0.5 dB（与滑块步数对齐）
                        const gain = Math.round((v * 24 - 12) * 2) / 2
                        prefs.setAudioEqBand(eqBandRow.index, gain)
                    }
                }
                Text {
                    text: (eqBandRow.gain > 0 ? "+" : "") + eqBandRow.gain.toFixed(1) + qsTr(" dB")
                    color: eqBandRow.gain === 0 ? tokens.textFaint : tokens.text
                    font.pixelSize: tokens.fontCaption
                    horizontalAlignment: Text.AlignRight
                    Layout.preferredWidth: 56
                }
            }
        }
    }

    Item { Layout.fillHeight: true }
}
