import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "tokens"
import "components"
import "components/TimeText.js" as TimeText

// 播放内二级菜单：音轨 / 字幕 / 章节共用，A/B/C 三套布局都通过
// win.action("showTrackMenu", "audio|subtitle|chapters") 打开。
Popup {
    id: trackMenu
    parent: Overlay.overlay
    width: Math.min(440, (parent ? parent.width : 440) - 48)
    // 音轨/字幕/章节三个触发器都挤在控制条右端，菜单跟到同侧右下角；
    // 原来按窗口水平居中，菜单中心离按钮差出约三分之一屏宽（UI-09）。
    x: parent ? Math.round(Math.max(tokens.spaceXL, parent.width - width - tokens.spaceXL * 2)) : 0
    y: parent ? Math.max(24, parent.height - height - 110) : 24
    padding: tokens.spaceL
    modal: true
    dim: false
    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

    Tokens { id: tokens }

    property string menuKind: "audio"
    readonly property var rows: menuKind === "audio"
                                 ? (typeof player !== "undefined" ? player.audioTracks : [])
                                 : menuKind === "subtitle"
                                   ? (typeof player !== "undefined" ? player.subtitleTracks : [])
                                   : menuKind === "bookmarks"
                                     ? win.bookmarks
                                     : (typeof player !== "undefined" ? player.chapters : [])
    // 当前章节由播放位置推导：后端章节表本身不带 selected 标记。
    // 归属阈值由播放器统一计算，避免与「上一章/下一章」判断不一致。
    readonly property int currentChapter: {
        if (menuKind !== "chapters" || rows.length === 0 || typeof player === "undefined")
            return -1
        return player.currentChapter
    }

    // 双字幕：第二字幕列表 = 「关闭」行 + 所有非主字幕轨。
    // 主字幕已占着的那条不再列出来——同一个 sid 挂两次等于没开双字幕。
    readonly property var secondaryRows: {
        if (menuKind !== "subtitle" || typeof player === "undefined")
            return []
        const others = player.subtitleTracks.filter(function (t) { return t.selected !== true })
        return [{ closeRow: true, id: -1 }].concat(others)
    }

    // 打开章节列表时直接定位到当前章，长章节列表不再每次都从头开始。
    onOpened: {
        if (menuKind === "subtitle" && fontStepper) {
            // SettingStepper 点一次就会写掉自己的 value，声明处的绑定随之失效；
            // 每次打开都按 prefs 现状重置，避免在设置页改过之后这里还显示旧值。
            fontStepper.value = prefs.subtitleFontSize
            outlineStepper.value = prefs.subtitleOutline
            positionStepper.value = prefs.subtitlePosition
        }
        if (menuKind !== "chapters")
            return
        Qt.callLater(function () {
            if (rowList.count > 0)
                rowList.positionViewAtIndex(Math.max(0, trackMenu.currentChapter),
                                            ListView.Center)
        })
    }

    function openFor(kind) {
        menuKind = kind === "subtitle" || kind === "chapters" || kind === "bookmarks"
                  ? kind : "audio"
        open()
    }

    function titleFor(kind) {
        return kind === "audio" ? qsTr("音轨")
             : kind === "subtitle" ? qsTr("字幕")
             : kind === "bookmarks" ? qsTr("书签")
             : qsTr("章节")
    }

    function timeText(seconds) {
        // 换算规则收在 components/TimeText.js（与媒体库、队列共用一份）。
        return TimeText.clock(seconds)
    }

    background: Rectangle {
        color: tokens.layerPopover
        radius: tokens.radiusL
        border.width: tokens.stroke
        border.color: tokens.border
    }

    contentItem: ColumnLayout {
        width: trackMenu.availableWidth
        spacing: tokens.spaceS

        Text {
            Layout.fillWidth: true
            text: trackMenu.titleFor(trackMenu.menuKind)
            color: tokens.text
            font.pixelSize: tokens.fontSubtitle
            font.weight: Font.DemiBold
        }

        Text {
            Layout.fillWidth: true
            visible: trackMenu.rows.length === 0
            text: trackMenu.menuKind === "chapters"
                  ? qsTr("当前文件没有章节")
                  : trackMenu.menuKind === "bookmarks"
                    ? qsTr("这部片还没有书签（播放中按 B 加一条）")
                    : qsTr("当前文件没有可选轨道")
            color: tokens.textMuted
            font.pixelSize: tokens.fontS
        }

        ListView {
            id: rowList
            Layout.fillWidth: true
            // ColumnLayout 会按 implicitHeight 布局子项；这里必须用
            // Layout.preferredHeight，直接写 height 会被压成 0（章节列表整段消失）。
            Layout.preferredHeight: Math.min(trackMenu.rows.length * 42, 320)
            clip: true
            model: trackMenu.rows
            boundsBehavior: Flickable.StopAtBounds

            delegate: Rectangle {
                width: rowList.width
                height: 42
                radius: tokens.radiusS
                color: trackMenu.menuKind === "chapters" && index === trackMenu.currentChapter
                       ? tokens.accentSoft
                       : (rowMouse.containsMouse ? tokens.stateHover : "transparent")

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: tokens.spaceM
                    anchors.right: meta.left
                    anchors.rightMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    text: trackMenu.menuKind === "chapters"
                          ? (modelData.title || qsTr("章节"))
                          : trackMenu.menuKind === "bookmarks"
                            ? (modelData.label !== "" ? modelData.label : modelData.time)
                            : win.trackLabel(modelData)
                    color: tokens.text
                    font.pixelSize: tokens.fontS
                    elide: Text.ElideRight
                }

                Text {
                    id: meta
                    anchors.right: bookmarkDelete.left
                    anchors.rightMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, 110)
                    visible: trackMenu.menuKind !== "bookmarks" || modelData.label !== ""
                    text: trackMenu.menuKind === "chapters"
                          ? trackMenu.timeText(modelData.time)
                          : trackMenu.menuKind === "bookmarks"
                            ? modelData.time
                            : [modelData.default === true ? qsTr("默认") : "",
                               modelData.external === true ? qsTr("外挂") : ""].filter(function (v) { return v }).join(" · ")
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontCaption
                    elide: Text.ElideRight
                    horizontalAlignment: Text.AlignRight
                }

                // 书签行自带删除：不弹确认、不留对话框——删错了再按一次 B 就是。
                Text {
                    id: bookmarkDelete
                    anchors.right: check.left
                    anchors.rightMargin: tokens.spaceS
                    anchors.verticalCenter: parent.verticalCenter
                    width: 18
                    visible: trackMenu.menuKind === "bookmarks"
                    text: "×"
                    color: deleteMouse.containsMouse ? tokens.danger : tokens.textFaint
                    font.pixelSize: tokens.fontCaption
                    horizontalAlignment: Text.AlignHCenter

                    MouseArea {
                        id: deleteMouse
                        anchors.fill: parent
                        anchors.margins: -tokens.spaceS
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: win.action("removeBookmark", index)
                    }
                }

                Text {
                    id: check
                    anchors.right: parent.right
                    anchors.rightMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    width: 18
                    text: trackMenu.menuKind === "chapters"
                          ? (index === trackMenu.currentChapter ? "▶" : "")
                          : (modelData.selected === true ? "✓" : "")
                    color: tokens.accent
                    font.pixelSize: tokens.fontS
                }

                MouseArea {
                    id: rowMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (trackMenu.menuKind === "audio")
                            win.action("audioSet", modelData.id)
                        else if (trackMenu.menuKind === "subtitle")
                            win.action("subtitleSet", modelData.id)
                        else if (trackMenu.menuKind === "bookmarks")
                            win.action("jumpBookmark", index)
                        else
                            win.action("setChapter", modelData.index)
                        trackMenu.close()
                    }
                }
            }
        }

        // 双字幕：第二条字幕一行一条，位置与样式沿用全局字幕设置；
        // 只有一条字幕时不显示这一段（没有可对照的第二条）。
        Text {
            Layout.fillWidth: true
            visible: trackMenu.menuKind === "subtitle" && trackMenu.rows.length > 1
            text: qsTr("第二字幕")
            color: tokens.textMuted
            font.pixelSize: tokens.fontCaption
        }

        ListView {
            id: secondaryList
            Layout.fillWidth: true
            visible: trackMenu.menuKind === "subtitle" && trackMenu.rows.length > 1
            Layout.preferredHeight: Math.min(trackMenu.secondaryRows.length * 42, 126)
            clip: true
            model: trackMenu.secondaryRows
            boundsBehavior: Flickable.StopAtBounds

            delegate: Rectangle {
                width: secondaryList.width
                height: 42
                radius: tokens.radiusS
                color: secMouse.containsMouse ? tokens.stateHover : "transparent"

                Text {
                    anchors.left: parent.left
                    anchors.leftMargin: tokens.spaceM
                    anchors.right: secCheck.left
                    anchors.rightMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    text: modelData.closeRow === true ? qsTr("关闭第二字幕")
                                                      : win.trackLabel(modelData)
                    color: modelData.closeRow === true ? tokens.textMuted : tokens.text
                    font.pixelSize: tokens.fontS
                    elide: Text.ElideRight
                }

                Text {
                    id: secCheck
                    anchors.right: parent.right
                    anchors.rightMargin: tokens.spaceM
                    anchors.verticalCenter: parent.verticalCenter
                    width: 18
                    text: (typeof player !== "undefined" && player.secondarySubtitleId === modelData.id)
                          ? "✓" : ""
                    color: tokens.accent
                    font.pixelSize: tokens.fontS
                }

                MouseArea {
                    id: secMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        win.action("secondarySubtitleSet", modelData.id)
                        trackMenu.close()
                    }
                }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: trackMenu.menuKind === "chapters"
            spacing: tokens.spaceS

            PillButton {
                label: qsTr("上一章")
                enabled: trackMenu.currentChapter > 0
                opacity: enabled ? 1 : 0.5
                onClicked: win.action("chapterPrev")
            }
            PillButton {
                label: qsTr("下一章")
                // 首章起点之前（currentChapter == -1）仍可跳到第 1 章。
                enabled: trackMenu.currentChapter < trackMenu.rows.length - 1
                opacity: enabled ? 1 : 0.5
                onClicked: win.action("chapterNext")
            }
            Item { Layout.fillWidth: true }
            Text {
                text: trackMenu.currentChapter >= 0
                      ? qsTr("第 %1/%2 章").arg(trackMenu.currentChapter + 1)
                            .arg(trackMenu.rows.length)
                      : ""
                color: tokens.textFaint
                font.pixelSize: tokens.fontCaption
            }
        }

        // 书签：列表里就地加、就地删，不用回右键菜单。
        RowLayout {
            Layout.fillWidth: true
            visible: trackMenu.menuKind === "bookmarks"
            spacing: tokens.spaceS

            PillButton {
                label: qsTr("在当前位置加书签")
                onClicked: win.action("addBookmark")
            }
            Item { Layout.fillWidth: true }
            Text {
                text: qsTr("%1 条").arg(trackMenu.rows.length)
                color: tokens.textFaint
                font.pixelSize: tokens.fontCaption
            }
        }

        // A6：样式就地调，改完立刻在画面里看到结果。设置窗会盖住画面，
        // 「改一下试试」只能在播放窗内完成；这里直接读写同一份 prefs，
        // 后端 setSubtitleStyle 同步写 mpv 属性，下一帧重绘即变。
        GridLayout {
            Layout.fillWidth: true
            visible: trackMenu.menuKind === "subtitle"
            columns: 3
            columnSpacing: tokens.spaceS
            rowSpacing: tokens.spaceXS

            Text {
                text: qsTr("字号")
                color: tokens.textMuted
                font.pixelSize: tokens.fontCaption
            }
            Text {
                text: qsTr("描边")
                color: tokens.textMuted
                font.pixelSize: tokens.fontCaption
            }
            Text {
                text: qsTr("底部位置")
                color: tokens.textMuted
                font.pixelSize: tokens.fontCaption
            }
            SettingStepper {
                id: fontStepper
                value: prefs.subtitleFontSize
                minimum: 8
                maximum: 64
                step: 1
                onChanged: function (v) { prefs.subtitleFontSize = v }
            }
            SettingStepper {
                id: outlineStepper
                value: prefs.subtitleOutline
                minimum: 0
                maximum: 6
                step: 0.5
                decimals: 1
                onChanged: function (v) { prefs.subtitleOutline = v }
            }
            SettingStepper {
                id: positionStepper
                value: prefs.subtitlePosition
                minimum: 0
                maximum: 40
                step: 2
                suffix: "%"
                onChanged: function (v) { prefs.subtitlePosition = v }
            }
        }

        RowLayout {
            Layout.fillWidth: true
            visible: trackMenu.menuKind === "subtitle"
            spacing: tokens.spaceS

            PillButton {
                label: qsTr("关闭字幕")
                onClicked: {
                    win.action("subtitleSet", -1)
                    trackMenu.close()
                }
            }
            PillButton {
                label: qsTr("加载字幕文件…")
                onClicked: {
                    win.openSubtitleFile()
                    trackMenu.close()
                }
            }
            // A2：本机没有、片源也没内嵌时，这是唯一能救场的入口。
            // 走 subtitleSearch 弹层，而不是直接开浏览器，是因为挂载要靠它下载。
            PillButton {
                label: qsTr("在线搜索…")
                onClicked: {
                    trackMenu.close()
                    subtitleSearch.open()
                }
            }
            Item { Layout.fillWidth: true }
        }
    }
}
