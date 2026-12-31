import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"
import "../components/Dock.js" as Dock
import "../tokens"

                    ColumnLayout {
                        id: subtitlePage
                        // T-122：本页独立成文件按页懒加载，root 由 SettingsPanel Loader 传入。
                        property var hostPanel: null
                        property real hostWidth: 0
                        readonly property Tokens tokens: Tokens
                        width: hostWidth
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        spacing: tokens.spaceM

                        // 表单草稿单独放一份：直接绑 prefs 的话，用户一边打字一边被写回，
                        // 光标会被拽到末尾；也让「保存」按钮能表达「有没有改动」。
                        property string keyDraft: ""
                        function syncKeyDraft() { keyDraft = prefs.openSubtitleApiKey }
                        function saveKey() {
                            prefs.openSubtitleApiKey = subtitlePage.keyDraft.trim()
                            subtitlePage.syncKeyDraft()
                        }
                        Component.onCompleted: subtitlePage.syncKeyDraft()
                        onVisibleChanged: if (visible) subtitlePage.syncKeyDraft()

                        Text { text: qsTr("字幕轨道"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        ColumnLayout {
                            spacing: tokens.spaceXS
                            Repeater {
                                model: player.subtitleTracks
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
                                        onClicked: win.action("subtitleSet", modelData.id)
                                    }
                                }
                            }
                        }
                        Text {
                            visible: player.subtitleTracks.length === 0
                            text: qsTr("当前文件没有内嵌字幕轨道。")
                            color: hostPanel.mutedColor
                            font.pixelSize: tokens.fontBody
                        }
                        PillButton {
                            height: tokens.ctrlH
                            Layout.preferredHeight: tokens.ctrlH
                            visible: player.subtitleTracks.length > 0
                            label: qsTr("关闭字幕")
                            onClicked: win.action("subtitleSet", -1)
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

                        Text { text: qsTr("字幕样式"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        SettingRow {
                            label: qsTr("字号")
                            hint: qsTr("默认 15，即时生效")
                            tech: "[sub] fontSize"
                            SettingStepper {
                                value: prefs.subtitleFontSize
                                minimum: 8
                                maximum: 64
                                step: 1
                                onChanged: function (v) { prefs.subtitleFontSize = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("颜色")
                            hint: qsTr("默认白，即时生效")
                            tech: "[sub] color"
                            SettingSegments {
                                current: prefs.subtitleColor
                                options: [
                                    { label: qsTr("白色"), value: "#ffffff" },
                                    { label: qsTr("黄色"), value: "#ffe082" },
                                    { label: qsTr("青色"), value: "#a5f3fc" },
                                    { label: qsTr("绿色"), value: "#bbf7d0" }
                                ]
                                onPicked: function (v) { prefs.subtitleColor = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("字体")
                            hint: qsTr("默认跟随系统；纯文本字幕生效，ASS 看下一条")
                            tech: "[sub] fontFamily"
                            SettingSelect {
                                current: prefs.subtitleFontFamily
                                options: [
                                    { label: qsTr("默认"), value: "" },
                                    { label: qsTr("微软雅黑"), value: "Microsoft YaHei" },
                                    { label: qsTr("宋体"), value: "SimSun" },
                                    { label: qsTr("楷体"), value: "KaiTi" },
                                    { label: qsTr("Arial"), value: "Arial" },
                                    { label: qsTr("Segoe UI"), value: "Segoe UI" }
                                ]
                                onPicked: function (v) { prefs.subtitleFontFamily = v }
                            }
                        }
                        // ASS/SSA 自带排版（字体、位置、特效）与上面的样式谁说了算。
                        // 默认跟随文件：字幕组的排版（双语、OP、特效）原样保留；
                        // 嫌某部片字幕太小时才切「统一我的样式」。
                        SettingRow {
                            label: qsTr("ASS 样式")
                            hint: qsTr("默认跟随文件（字幕组的排版与特效原样保留）；「统一我的样式」用上面的字号/颜色/描边盖掉文件样式表，但位置仍按文件；「只要文字」连位置一并丢")
                            tech: "[sub] assOverride → sub-ass-override"
                            SettingSegments {
                                current: prefs.subtitleAssOverride
                                options: [
                                    { label: qsTr("跟随文件"), value: "no" },
                                    { label: qsTr("统一我的样式"), value: "force" },
                                    { label: qsTr("只要文字"), value: "strip" }
                                ]
                                onPicked: function (v) { prefs.subtitleAssOverride = v }
                            }
                        }
                        // libass 的 VSFilter 颜色近似档：默认 1080p；广色域/高分辨率片源的 ASS 颜色跟画面
// 明显对不上时换「完整」档；反而偏色时可以关掉（no）。四档是 mpv 0.42 的实测枚举。
                        SettingRow {
                            label: qsTr("ASS 颜色换算")
                            hint: qsTr("默认 1080p（按 1080p 矩阵换算）；ASS 的 \\c 颜色与画面明显不符时试「完整」，仍偏色可关掉")
                            tech: "[sub] assColorCompat → sub-ass-vsfilter-color-compat"
                            SettingSegments {
                                current: prefs.subtitleAssColorCompat
                                options: [
                                    { label: qsTr("不做换算"), value: "no" },
                                    { label: qsTr("1080p"), value: "basic" },
                                    { label: qsTr("完整"), value: "full" },
                                    { label: qsTr("强制 601"), value: "force-601" }
                                ]
                                onPicked: function (v) { prefs.subtitleAssColorCompat = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("字重")
                            hint: qsTr("默认常规")
                            tech: "[sub] weight, sub-bold=yes"
                            SettingSegments {
                                current: prefs.subtitleWeight
                                options: [
                                    { label: qsTr("常规"), value: "normal" },
                                    { label: qsTr("粗体"), value: "bold" }
                                ]
                                onPicked: function (v) { prefs.subtitleWeight = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("背景")
                            hint: qsTr("默认透明")
                            tech: "[sub] background, #RRGGBBAA"
                            SettingSegments {
                                current: prefs.subtitleBackground
                                options: [
                                    { label: qsTr("透明"), value: "#00000000" },
                                    { label: qsTr("半透明黑"), value: "#00000099" },
                                    { label: qsTr("不透明黑"), value: "#000000ff" }
                                ]
                                onPicked: function (v) { prefs.subtitleBackground = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("阴影")
                            hint: qsTr("默认 0")
                            tech: "[sub] shadow, written as shadow × 2 px"
                            SettingStepper {
                                value: prefs.subtitleShadow
                                minimum: 0
                                maximum: 6
                                step: 0.5
                                decimals: 1
                                suffix: "px"
                                onChanged: function (v) { prefs.subtitleShadow = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("行距")
                            hint: qsTr("默认 0.5，即时生效")
                            tech: "[sub] spacing"
                            SettingStepper {
                                value: prefs.subtitleSpacing
                                minimum: 0
                                maximum: 10
                                step: 0.5
                                decimals: 1
                                onChanged: function (v) { prefs.subtitleSpacing = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("描边")
                            hint: qsTr("默认 1.0，即时生效；画面上的实际描边按 ×2 绘制")
                            tech: "[sub] outline, rendered at outline × 2"
                            SettingStepper {
                                value: prefs.subtitleOutline
                                minimum: 0
                                maximum: 6
                                step: 0.5
                                decimals: 1
                                suffix: "px"
                                onChanged: function (v) { prefs.subtitleOutline = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("延迟")
                            hint: qsTr("默认 0.0s，即时生效；正值为字幕推迟")
                            tech: "[sub] delay"
                            SettingStepper {
                                value: prefs.subtitleDelay
                                minimum: -10
                                maximum: 10
                                step: 0.1
                                decimals: 1
                                suffix: "s"
                                onChanged: function (v) { prefs.subtitleDelay = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("底部位置")
                            hint: qsTr("默认贴底 8%，即时生效")
                            tech: "[sub] position"
                            SettingStepper {
                                value: prefs.subtitlePosition
                                minimum: 0
                                maximum: 40
                                step: 2
                                suffix: "%"
                                onChanged: function (v) { prefs.subtitlePosition = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("第二字幕位置")
                            hint: qsTr("默认 18%；第二字幕挂在字幕菜单里，这里只调高度")
                            tech: "[sub] secondaryPos → mpv secondary-sub-pos"
                            SettingStepper {
                                value: prefs.secondarySubtitlePos
                                minimum: 0
                                maximum: 60
                                step: 2
                                suffix: "%"
                                onChanged: function (v) { prefs.secondarySubtitlePos = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("第二字幕延迟")
                            hint: qsTr("默认 0.0s；第二条轨（通常是另一套译文或听障轨）与主字幕不同步时单独校时，不动主字幕")
                            tech: "[sub] secondaryDelay → mpv secondary-sub-delay"
                            SettingStepper {
                                value: prefs.secondarySubtitleDelay
                                minimum: -10
                                maximum: 10
                                step: 0.1
                                decimals: 1
                                suffix: "s"
                                onChanged: function (v) { prefs.secondarySubtitleDelay = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("自动加载外挂字幕")
                            hint: qsTr("默认开（模糊匹配同名字幕）")
                            tech: "[sub] autoLoad"
                            SettingSwitch {
                                checked: prefs.autoLoadSubtitles
                                onToggled: function (v) { prefs.autoLoadSubtitles = v }
                            }
                        }
                        SettingRow {
                            label: qsTr("字幕编码")
                            hint: qsTr("默认自动检测；乱码时手动指定")
                            tech: "[sub] encoding"
                            SettingSegments {
                                current: prefs.subtitleEncoding
                                options: [
                                    { label: qsTr("自动"), value: "auto" },
                                    { label: "UTF-8", value: "utf-8" },
                                    { label: "GB18030", value: "gb18030" }
                                ]
                                onPicked: function (v) { prefs.subtitleEncoding = v }
                            }
                        }
                        RowLayout {
                            Item { Layout.fillWidth: true }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("加载外挂字幕…")
                                onClicked: prefs.chooseSubtitleFile()
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

                        // 在线字幕源：以前只能进字幕弹层里填 Key，设置页没有入口，
                        // 关掉弹层就找不到了。这里给一份同样写给 [sub] openSubtitlesApiKey 的表单。
                        Text { text: qsTr("在线字幕源"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
                        RowLayout {
                            spacing: tokens.spaceM
                            TextField {
                                id: subKeyField
                                Layout.preferredHeight: tokens.ctrlH
                                placeholderText: qsTr("OpenSubtitles API Key（留空则只用本地字幕）")
                                placeholderTextColor: tokens.textFaint
                                color: hostPanel.textColor
                                font.pixelSize: tokens.fontBody
                                selectByMouse: true
                                leftPadding: tokens.spaceM
                                rightPadding: tokens.spaceM
                                text: subtitlePage.keyDraft
                                onTextEdited: subtitlePage.keyDraft = text
                                onAccepted: subtitlePage.saveKey()
                                background: Rectangle {
                                    radius: tokens.radiusS
                                    color: tokens.stateRest
                                    border.width: tokens.stroke
                                    border.color: subKeyField.activeFocus ? hostPanel.accent : hostPanel.lineColor
                                }
                            }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("保存")
                                enabled: subtitlePage.keyDraft.trim() !== prefs.openSubtitleApiKey
                                opacity: enabled ? 1 : 0.5
                                onClicked: subtitlePage.saveKey()
                            }
                        }
                        Text {
                            text: prefs.openSubtitleApiKey !== ""
                                  ? qsTr("已配置 Key：字幕弹层里可以直接搜在线字幕")
                                  : qsTr("还没有配 Key：现在只能搜本地字幕。Key 在 opensubtitles.com 免费注册")
                            color: hostPanel.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                        }
                        Text {
                            text: qsTr("Key 明文保存在设置文件的 [sub] openSubtitlesApiKey 里；这里与字幕弹层填的是同一个值")
                            color: tokens.textFaint
                            font.pixelSize: tokens.fontCaption
                            wrapMode: Text.WordWrap
                        }

                        Rectangle {
                            Layout.preferredHeight: 84
                            radius: tokens.radiusS
                            // 同右栏预览：底板固定舞台深色，字幕是压在画面上，不跟设置页底色。
                            color: tokens.stageVideo
                            border.width: tokens.stroke
                            border.color: hostPanel.lineColor
                            clip: true
                            // 预览与实际设置联动：字号、颜色、描边、底部位置。
                            // 注意单位换算：播放器拿到的 sub-border-size = outline × 2（见播放器适配层），
                            // 预览必须用同一个「实际描边像素」值，否则设置 2.0 时实机 4px、预览只有 2px。
                            OutlinedText {
                                width: parent.width - 24
                                anchors.horizontalCenter: parent.horizontalCenter
                                y: parent.height - height - Math.max(4, parent.height * (prefs.subtitlePosition / 100))
                                text: qsTr("字幕预览：字号、颜色、描边、位置按左侧设置实时变化")
                                pixelSize: prefs.subtitleFontSize
                                textColor: prefs.subtitleColor
                                outline: prefs.subtitleOutline * 2
                                fontFamily: prefs.subtitleFontFamily
                                fontWeight: prefs.subtitleWeight === "bold" ? Font.Bold : Font.Normal
                                horizontalAlignment: Text.AlignHCenter
                            }
                        }

                        Item { Layout.fillHeight: true }
                    }
