import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"
import "../components/Dock.js" as Dock
import "../tokens"

                    ColumnLayout {
                        id: associationsPage
                        // T-122：本页独立成文件按页懒加载，root 由 SettingsPanel Loader 传入。
                        property var hostPanel: null
                        property real hostWidth: 0
                        readonly property Tokens tokens: Tokens
                        width: hostWidth
                        // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
                        // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
                        spacing: tokens.spaceL

                        Text {
                            text: qsTr("设为默认播放器")
                            color: hostPanel.textColor
                            font.pixelSize: tokens.fontSubtitle
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: qsTr("只写入 Palune 自己的 ProgID 与 RegisteredApplications，不伪造 Windows UserChoice；默认程序由你在系统设置里确认。")
                            color: hostPanel.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                        }
                        // 动作按钮一律贴右：整页的「值/动作」都在同一条右缘上，
                        // 左对齐的单颗按钮会像漏排了一项（2.2.4）。
                        RowLayout {
                            Item { Layout.fillWidth: true }
                            PillButton {
                                height: tokens.ctrlH
                                Layout.preferredHeight: tokens.ctrlH
                                label: qsTr("设为默认播放器…")
                                onClicked: win.useAsDefaultPlayer()
                            }
                        }

                        Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

ColumnLayout {
                            spacing: tokens.spaceS
                            Text {
                                text: qsTr("关联格式（视频）")
                                color: hostPanel.textColor
                                font.pixelSize: tokens.fontSubtitle
                                font.weight: Font.DemiBold
                            }
                            Repeater {
                                model: win.associationFormatRows("video")
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.preferredHeight: tokens.ctrlH
                                    color: "transparent"
                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: tokens.spaceS
                                        Text {
                                            text: "." + modelData.suffix
                                            color: hostPanel.textColor
                                            font.pixelSize: tokens.fontSmall
                                            Layout.preferredWidth: 56
                                        }
                                        Text {
                                            text: modelData.handler !== ""
                                                  ? qsTr("当前默认：") + (modelData.handlerLabel !== ""
                                                                          ? modelData.handlerLabel
                                                                          : modelData.handler)
                                                  : qsTr("当前默认：未设置")
                                            color: hostPanel.mutedColor
                                            font.pixelSize: tokens.fontCaption
                                            elide: Text.ElideRight
                                            // 原始 ProgID 只放进 tooltip：长串 AppX 标识直接铺在行里
                                            // 会把按钮挤走，看起来也像坏数据。
                                            ToolTip.visible: handlerHover.containsMouse && modelData.handler !== ""
                                            ToolTip.delay: 600
                                            ToolTip.text: modelData.handler
                                            MouseArea {
                                                id: handlerHover
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                acceptedButtons: Qt.NoButton
                                            }
                                        }
                                        PillButton {
                                            height: tokens.ctrlH
                                            Layout.preferredHeight: tokens.ctrlH
                                            // 固定宽度：二十来个格式在「关联/已关联」两种字数之间切换，
                                            // 不定宽会让右缘参差成一排锯齿。
                                            width: 84
                                            label: prefs.associationFormats.indexOf(modelData.suffix) >= 0
                                                   ? qsTr("已关联") : qsTr("关联")
                                            onClicked: hostPanel.toggleAssociation(modelData.suffix)
                                        }
                                    }
                                }
                            }
                        }
                        ColumnLayout {
                            spacing: tokens.spaceS
                            Text {
                                text: qsTr("关联格式（音频）")
                                color: hostPanel.textColor
                                font.pixelSize: tokens.fontSubtitle
                                font.weight: Font.DemiBold
                            }
                            Repeater {
                                model: win.associationFormatRows("audio")
                                delegate: Rectangle {
                                    required property var modelData
                                    Layout.preferredHeight: tokens.ctrlH
                                    color: "transparent"
                                    RowLayout {
                                        anchors.fill: parent
                                        spacing: tokens.spaceS
                                        Text {
                                            text: "." + modelData.suffix
                                            color: hostPanel.textColor
                                            font.pixelSize: tokens.fontSmall
                                            Layout.preferredWidth: 56
                                        }
                                        Text {
                                            text: modelData.handler !== ""
                                                  ? qsTr("当前默认：") + (modelData.handlerLabel !== ""
                                                                          ? modelData.handlerLabel
                                                                          : modelData.handler)
                                                  : qsTr("当前默认：未设置")
                                            color: hostPanel.mutedColor
                                            font.pixelSize: tokens.fontCaption
                                            elide: Text.ElideRight
                                            // 原始 ProgID 只放进 tooltip：长串 AppX 标识直接铺在行里
                                            // 会把按钮挤走，看起来也像坏数据。
                                            ToolTip.visible: handlerHoverAudio.containsMouse && modelData.handler !== ""
                                            ToolTip.delay: 600
                                            ToolTip.text: modelData.handler
                                            MouseArea {
                                                id: handlerHoverAudio
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                acceptedButtons: Qt.NoButton
                                            }
                                        }
                                        PillButton {
                                            height: tokens.ctrlH
                                            Layout.preferredHeight: tokens.ctrlH
                                            width: 84
                                            label: prefs.associationFormats.indexOf(modelData.suffix) >= 0
                                                   ? qsTr("已关联") : qsTr("关联")
                                            onClicked: hostPanel.toggleAssociation(modelData.suffix)
                                        }
                                    }
                                }
                            }
                        }

                        Text {
                            text: qsTr("只写「打开方式」候选；不修改 .ext 默认值与 UserChoice。取消勾选会撤销已写的键。")
                            color: hostPanel.mutedColor
                            font.pixelSize: tokens.fontSmall
                            wrapMode: Text.WordWrap
                        }

                        Item { Layout.fillHeight: true }
                    }
