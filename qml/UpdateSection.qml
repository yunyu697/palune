import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "tokens"

ColumnLayout {
    id: root
    // 输入上限：整块嵌在设置页里，窄窗（560）内容区只有 520 宽，
    // 「当前版本 / 上次检查 / 两个按钮」一行按隐式宽能到 579，会把整页顶宽。
    Layout.minimumWidth: 0
    spacing: tokens.spaceL

    readonly property QtObject tokens: Tokens

    readonly property color accent: tokens.accent
    readonly property color textColor: tokens.text
    readonly property color mutedColor: tokens.textMuted
    readonly property color lineColor: tokens.border

    // 截图/自检用：把下载通道下拉打开（正常由点胶囊触发）。
    function openChannelMenu() { channelPopup.open() }

    // 常驻：左列「当前版本 / 上次检查」+ 状态，右侧两个按钮。
    // 状态以前独占一行挂在按钮下方：它描述的是「检查更新」的结果，却被甩到
    // 页面最左边、与按钮隔了半个屏幕，读起来像另一段的说明。
    RowLayout {
        Layout.fillWidth: true
        Layout.minimumWidth: 0
        spacing: tokens.spaceM

        ColumnLayout {
            Layout.fillWidth: true
            Layout.minimumWidth: 0
            spacing: tokens.spaceHair

            RowLayout {
                Layout.minimumWidth: 0
                spacing: tokens.spaceM

                Text {
                    Layout.minimumWidth: 0
                    text: qsTr("当前版本 ") + updater.currentVersion
                    color: root.textColor
                    font.pixelSize: tokens.fontBody
                    elide: Text.ElideRight
                }

                Text {
                    Layout.minimumWidth: 0
                    text: qsTr("上次检查：") + updater.lastCheckedText
                    color: root.mutedColor
                    font.pixelSize: tokens.fontSmall
                    elide: Text.ElideRight
                }

                Item { Layout.fillWidth: true }
            }

            Text {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                text: updater.statusText
                color: (updater.state === "error" || updater.state === "nomanifest") ? tokens.danger : root.mutedColor
                font.pixelSize: tokens.fontSmall
                wrapMode: Text.WordWrap
            }
        }

        UButton {
            Layout.alignment: Qt.AlignVCenter
            label: updater.busy ? qsTr("检查中…") : qsTr("检查更新")
            enabled: !updater.busy
            onClicked: updater.checkForUpdates()
        }

        UButton {
            Layout.alignment: Qt.AlignVCenter
            label: qsTr("打开主页")
            onClicked: updater.openHomePage()
        }
    }

    // 发现新版本的详细信息
    Rectangle {
        visible: updater.updateAvailable
        Layout.fillWidth: true
        implicitHeight: infoColumn.implicitHeight + 28
        radius: tokens.radiusM
        color: tokens.stateRest
        border.width: tokens.stroke
        border.color: root.lineColor

        ColumnLayout {
            id: infoColumn
            anchors.fill: parent
            anchors.margins: tokens.spaceL
            spacing: tokens.spaceM

            RowLayout {
                spacing: tokens.spaceL
                Text {
                    text: qsTr("新版本 ") + updater.availableVersion
                    color: root.accent
                    font.pixelSize: tokens.fontSubtitle
                    font.weight: Font.DemiBold
                }
                Text {
                    text: qsTr("发布 ") + updater.publishedAt.substring(0, 10) + " · " + updater.sizeText
                    color: root.mutedColor
                    font.pixelSize: tokens.fontSmall
                }
            }

            Text {
                Layout.fillWidth: true
                text: updater.notes
                color: tokens.textMuted
                font.pixelSize: tokens.fontBody
                wrapMode: Text.WordWrap
                Layout.minimumWidth: 0
            }
        }
    }

    // 下载通道：收进下拉。列表里只留「标题 + 测速」，网址只在选中那一行出现。
    // 为什么要收：通道从 1 条变 6 条之后，常驻列表把「更新」按钮挤到屏幕外，
    // 而每行那句长网址只有排障时才有人看，平时纯属噪声。
    ColumnLayout {
        id: channelBox
        visible: updater.updateAvailable
        Layout.fillWidth: true
        spacing: tokens.spaceS

        readonly property var current: {
            const list = updater.mirrors
            const i = updater.mirrorIndex
            return (list && i >= 0 && i < list.length) ? list[i] : null
        }

        function probeText(entry) {
            if (!entry)
                return ""
            return entry.probe ? entry.probe : qsTr("未测")
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: tokens.spaceM

            Text {
                text: qsTr("下载通道")
                color: root.textColor
                font.pixelSize: tokens.fontBody
            }

            Item { Layout.fillWidth: true }

            // 与 PillButton 同形（radiusS / stateRest / stroke / fontM），只是允许文字省略：
            // 窄窗下「proxy.gitwarp.com 加速 · 27.9 s」比可用宽度长，胶囊不能跟着撑破布局。
            Rectangle {
                id: channelPill
                implicitWidth: Math.min(pillLabel.implicitWidth + tokens.spaceXXL,
                                        channelBox.width * 0.68)
                implicitHeight: tokens.ctrlH
                radius: tokens.radiusS
                color: pillArea.containsMouse ? tokens.stateHover : tokens.stateRest
                border.width: tokens.stroke
                border.color: tokens.border
                activeFocusOnTab: true

                Text {
                    id: pillLabel
                    anchors.fill: parent
                    anchors.leftMargin: tokens.spaceM
                    anchors.rightMargin: tokens.spaceM
                    text: (channelBox.current ? channelBox.current.name : "")
                          + "  ·  " + channelBox.probeText(channelBox.current) + "  ▾"
                    color: tokens.text
                    font.pixelSize: tokens.fontM
                    verticalAlignment: Text.AlignVCenter
                    elide: Text.ElideRight
                }

                MouseArea {
                    id: pillArea
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        channelPill.forceActiveFocus()
                        channelPopup.open()
                    }
                }
            }
        }

        // 网址：只跟着当前选择走一行，不进下拉列表。
        Text {
            Layout.fillWidth: true
            text: channelBox.current ? channelBox.current.url : ""
            color: tokens.textFaint
            font.pixelSize: tokens.fontCaption
            elide: Text.ElideMiddle
        }

        Text {
            Layout.fillWidth: true
            text: qsTr("测速为实测的 2 MiB 安装包分段下载耗时，越短越快；镜像只影响下载速度，SHA-256 与 Ed25519 签名校验始终基于内置公钥。")
            color: tokens.textFaint
            font.pixelSize: tokens.fontCaption
            wrapMode: Text.WordWrap
            Layout.minimumWidth: 0
        }
    }

    Popup {
        id: channelPopup
        // 挂在胶囊上而不是整块通道区：通道区含网址与说明两行，按它的高度算 y 会把这两行盖住。
        parent: channelPill
        x: channelPill.width - width
        // 默认在胶囊下方展开；下方放不下（窄窗里通道行常贴底）就翻到胶囊上方，避免菜单被窗口底边裁掉。
        y: {
            const gap = tokens.spaceS
            const winH = channelPill.Window.window ? channelPill.Window.window.height : 900
            const pillBottom = channelPill.mapToItem(null, 0, channelPill.height).y
            return (pillBottom + gap + height > winH)
                    ? -(height + gap)
                    : channelPill.height + gap
        }
        width: Math.max(240, Math.min(360, Math.round(channelBox.width * 0.52)))
        padding: tokens.spaceS
        modal: true
        dim: false
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: tokens.layerPopover
            radius: tokens.radiusM
            border.width: tokens.stroke
            border.color: tokens.border
        }

        contentItem: ColumnLayout {
            width: channelPopup.availableWidth
            spacing: tokens.spaceHair

            Repeater {
                model: updater.mirrors
                delegate: Rectangle {
                    id: channelRow
                    required property int index
                    required property var modelData
                    readonly property bool selected: index === updater.mirrorIndex

                    Layout.fillWidth: true
                    implicitHeight: tokens.ctrlH
                    radius: tokens.radiusS
                    color: rowArea.containsMouse || selected ? tokens.stateHover : "transparent"

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: tokens.spaceM
                        anchors.rightMargin: tokens.spaceM
                        spacing: tokens.spaceM

                        Text {
                            Layout.fillWidth: true
                            text: channelRow.modelData.name
                            color: channelRow.selected ? tokens.accent : tokens.text
                            font.pixelSize: tokens.fontS
                            elide: Text.ElideRight
                        }

                        Text {
                            text: channelBox.probeText(channelRow.modelData)
                            color: channelRow.selected ? tokens.accent : tokens.textMuted
                            font.pixelSize: tokens.fontCaption
                        }
                    }

                    MouseArea {
                        id: rowArea
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            updater.selectMirror(channelRow.index)
                            channelPopup.close()
                        }
                    }
                }
            }
        }
    }

        // 下载进度
    ColumnLayout {
        visible: updater.state === "downloading"
        Layout.fillWidth: true
        spacing: tokens.spaceS

        Rectangle {
            Layout.fillWidth: true
            height: 7
            radius: tokens.radiusXS
            color: tokens.stateRest
            Rectangle {
                height: parent.height
                radius: tokens.radiusXS
                width: parent.width * Math.max(0, Math.min(100, updater.progress)) / 100
                color: root.accent
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Text {
                text: updater.progress + "%"
                color: root.textColor
                font.pixelSize: tokens.fontSmall
            }
            Item { Layout.fillWidth: true }
            Text {
                text: updater.speedText + "   " + updater.etaText
                color: root.mutedColor
                font.pixelSize: tokens.fontSmall
            }
        }
    }

    // 操作按钮：只有发现新版本时才出现「更新」与「仅下载」
    RowLayout {
        Layout.fillWidth: true
        spacing: tokens.spaceM

        UButton {
            visible: updater.state === "available"
            label: qsTr("更新")
            primary: true
            onClicked: updater.startUpdate()
        }
        UButton {
            visible: updater.state === "available"
            label: qsTr("仅下载")
            onClicked: updater.startDownloadOnly()
        }
        UButton {
            visible: updater.state === "downloaded"
            label: qsTr("安装")
            primary: true
            onClicked: updater.installDownloaded()
        }
        UButton {
            visible: updater.state === "error"
            label: qsTr("重试")
            onClicked: updater.retry()
        }
        UButton {
            visible: updater.state === "downloading"
            label: qsTr("取消下载")
            onClicked: updater.cancelDownload()
        }

        Item { Layout.fillWidth: true }
    }

    component UButton: Rectangle {
        id: button
        property string label: ""
        property bool primary: false
        property bool enabled: true
        signal clicked()
        implicitWidth: buttonLabel.implicitWidth + 30
        implicitHeight: 32
        radius: tokens.radiusS
        opacity: enabled ? 1 : 0.55
        color: primary ? (hover.containsMouse ? tokens.accentHover : tokens.accent)
                       : (hover.containsMouse ? tokens.stateHover : tokens.stateRest)
        border.width: primary ? 0 : tokens.stroke
        border.color: tokens.border

        Text {
            id: buttonLabel
            anchors.centerIn: parent
            text: button.label
            color: button.primary ? tokens.accentOn : tokens.text
            font.pixelSize: tokens.fontBody
            font.weight: button.primary ? Font.DemiBold : Font.Normal
        }

        MouseArea {
            id: hover
            anchors.fill: parent
            hoverEnabled: true
            enabled: button.enabled
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }
}
