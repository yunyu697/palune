import QtQuick
import QtQuick.Controls.Basic
import "../tokens"

// 选项多到一行铺不下时的「多选一」：按钮显示当前值，点开是完整清单，点一条即生效。
// 两次点击（展开 + 选中），仍在「不超过两次」之内；三档以内的短选项请用 SettingSegments，
// 那里是一次点击。
// 不用 QtQuick.Controls 的 Menu：那套样式与本项目令牌对不上（圆角、行高、悬停色都要重写一遍）。
Item {
    id: select

    // [{ label: "...", value: ... }]；current 保存当前 value。
    property var options: []
    property var current: undefined
    signal picked(var value)
    // 走查用：PALUNE_SHOT_OPEN_SELECT 命中本键时自动展开，用来拍「清单展开」这一态。
    property string shotKey: ""
    // 0 = 按当前值文字定宽；>0 = 钉死宽度（SettingRow 统一控件列会给这个值）。
    property int slotWidth: 0

    readonly property var currentOption: {
        for (var i = 0; i < options.length; ++i) {
            if (options[i].value === current)
                return options[i]
        }
        return options.length > 0 ? options[0] : null
    }
    readonly property string currentLabel: currentOption ? currentOption.label : "—"
    readonly property int currentIndex: {
        for (var i = 0; i < options.length; ++i) {
            if (options[i].value === current)
                return i
        }
        return -1
    }

    implicitWidth: slotWidth > 0 ? slotWidth
                                 : Math.max(132, labelText.implicitWidth + tokens.spaceXL + tokens.spaceM * 2)
    implicitHeight: tokens.ctrlH
    activeFocusOnTab: true
    opacity: enabled ? 1 : 0.45

    readonly property QtObject tokens: Tokens

    Rectangle {
        id: selectPlate
        anchors.fill: parent
        radius: tokens.radiusS
        color: hoverArea.containsMouse && select.enabled ? tokens.stateHover : tokens.stateRest
        // 打开态仍是 2px 强调（那是「这次点开了」的状态，不是焦点），
        // 键盘焦点改由 FocusRing 叠层画（4.9.0 T-80）。
        border.width: popup.visible ? tokens.strokeFocus : tokens.stroke
        border.color: popup.visible ? tokens.accent : tokens.border

        FocusRing {
            target: select
            ringRadius: tokens.radiusS
        }
    }

    Text {
        id: labelText
        anchors.left: parent.left
        anchors.leftMargin: tokens.spaceM
        anchors.right: chevron.left
        anchors.rightMargin: tokens.spaceS
        anchors.verticalCenter: parent.verticalCenter
        text: select.currentLabel
        color: tokens.text
        font.pixelSize: tokens.fontM
        elide: Text.ElideRight
    }

    // 向下的角标：不用字符画箭头（「v」会被读成字母），也不引图标字体——
    // 两条描边拼一个 V，颜色跟 textFaint 走，深浅两套都够读。
    Item {
        id: chevron
        anchors.right: parent.right
        anchors.rightMargin: tokens.spaceM
        anchors.verticalCenter: parent.verticalCenter
        width: tokens.fontSmall
        height: tokens.fontSmall

        Canvas {
            anchors.fill: parent
            onPaint: {
                var ctx = getContext("2d")
                ctx.reset()
                ctx.strokeStyle = tokens.textFaint
                ctx.lineWidth = 1.4
                ctx.lineCap = "round"
                ctx.beginPath()
                ctx.moveTo(width * 0.18, height * 0.36)
                ctx.lineTo(width * 0.5, height * 0.68)
                ctx.lineTo(width * 0.82, height * 0.36)
                ctx.stroke()
            }
            // 主题切换后箭头颜色要跟着换：Canvas 不会自己重画。
            Connections {
                target: tokens
                function onDarkChanged() { chevronCanvas.requestPaint() }
            }
            Component.onCompleted: requestPaint()
            id: chevronCanvas
        }
    }

    MouseArea {
        id: hoverArea
        anchors.fill: parent
        hoverEnabled: true
        enabled: select.enabled
        cursorShape: select.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        onClicked: {
            select.forceActiveFocus()
            if (popup.visible)
                popup.close()
            else
                popup.open()
        }
    }

    Popup {
        id: popup
        parent: select
        padding: tokens.spaceXS
        width: Math.max(select.width, menuColumn.implicitWidth + tokens.spaceXS * 2)
        // 清单按「最多 7 行再滚」：声道有 14 档，全展开会顶穿 660 高的设置窗。
        // 取 7 而不是 8：8 行时最后一行正好压在圆角下沿被切掉半截，7 行落在整行边界上。
        height: Math.min(menuColumn.implicitHeight + tokens.spaceXS * 2, tokens.ctrlH * 7 + tokens.spaceXS * 2)
        modal: false
        focus: true
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        // 向上还是向下：窗口底下放不下就翻到上面去（设置窗最底部几行就在屏幕边缘）。
        function place() {
            var win = select.Window.window
            var winH = win ? win.height : 720
            var anchor = select.mapToItem(null, 0, 0)
            var wantBelow = anchor.y + select.height + tokens.spaceXS + height
            y = wantBelow > winH - tokens.spaceM ? -(height + tokens.spaceXS) : select.height + tokens.spaceXS
        }
        onAboutToShow: place()

        background: Rectangle {
            // token-exempt: 按钮本体是控件（radiusS 8），展开的清单是浮层（radiusM 12）——
            // 与本项目其它弹出层（SpeedMenu / AspectPopup）同一档，不是同一控件的两套圆角。
            radius: tokens.radiusM
            // 清单压在设置面板上，用浮在面板之上的那层色（比面板亮一档且不透明）：
            // 用 layerPopover 会与面板同色，边界消失、下一行文字从透明里透出来。
            color: tokens.layerFloating
            border.width: tokens.stroke
            border.color: tokens.borderStrong
        }

        contentItem: Flickable {
            id: menuFlick
            contentHeight: menuColumn.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds

            Column {
                id: menuColumn
                width: menuFlick.width

                Repeater {
                    model: select.options
                    delegate: Rectangle {
                        id: optionRow
                        required property int index
                        required property var modelData

                        readonly property bool active: select.currentIndex === index

                        width: menuColumn.width
                        height: tokens.ctrlH
                        radius: tokens.radiusS
                        color: rowHover.containsMouse ? tokens.stateHover : "transparent"

                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceM
                            anchors.right: parent.right
                            anchors.rightMargin: tokens.spaceS
                            anchors.verticalCenter: parent.verticalCenter
                            text: optionRow.modelData.label
                            color: optionRow.active ? tokens.accent : tokens.text
                            font.pixelSize: tokens.fontM
                            elide: Text.ElideRight
                        }

                        // 当前值：左侧一枚短竖条。只靠文字变色在长清单里不够醒目（声道 14 行）。
                        Rectangle {
                            visible: optionRow.active
                            anchors.left: parent.left
                            anchors.leftMargin: tokens.spaceXS
                            anchors.verticalCenter: parent.verticalCenter
                            width: tokens.spaceHair
                            height: tokens.fontM
                            radius: width / 2
                            color: tokens.accent
                        }

                        MouseArea {
                            id: rowHover
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                select.picked(optionRow.modelData.value)
                                popup.close()
                            }
                        }
                    }
                }
            }
        }
    }

    Keys.onPressed: function (event) {
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter || event.key === Qt.Key_Down) {
            popup.open()
            event.accepted = true
        }
    }

    Component.onCompleted: {
        if (shotKey !== "" && typeof settingsShotOpenSelect !== "undefined"
                && settingsShotOpenSelect === shotKey)
            Qt.callLater(popup.open)
    }
}
