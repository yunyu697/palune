import QtQuick
import "."
import "../tokens"
import "NameText.js" as NameText

// L1：空状态卡片。
// 主链路 A2：本地播放器的第一屏要能回答「我接下来能做什么」。两条主入口（打开文件 / 打开文件夹）
// 加一条拖入提示 +「继续上次：<文件名>」；媒体库与设置降为文字入口，按总开关门控
// （关掉媒体库后这一屏更要站得住）。
//
// 1.6.x 打磨：改前是四个等权胶囊按钮并排（打开文件 / 打开文件夹 / 设置 / 媒体库）。
// 第一屏的任务是「打开一个视频」，设置只是偏好地窖的入口、媒体库是另一种找片方式，
// 四者同档会让用户看不出下一步；现在只有「打开文件」带主色描边，其余按两级让位。
Rectangle {
    id: empty
    signal openRequested()

    Tokens { id: tokens }

    // 最近记录的第一条就是「上次看的」。服务器地址也在里面，所以这里只借它的 name/resumeText。
    readonly property var lastPlayed: {
        if (typeof win === "undefined" || !win.recentFiles || win.recentFiles.length === 0)
            return null;
        return win.recentFiles[0];
    }

    width: tokens.emptyCardW
    height: content.implicitHeight + tokens.space3XL * 2
    radius: tokens.radiusL
    color: tokens.glass
    border.width: tokens.stroke
    border.color: tokens.border

    Column {
        id: content
        anchors.centerIn: parent
        width: parent.width - tokens.space3XL * 2
        spacing: tokens.spaceL

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: "PALUNE"
            color: tokens.accent
            font.pixelSize: tokens.fontL
            font.letterSpacing: tokens.trackingL
            font.weight: Font.DemiBold
        }
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("将视频拖到这里，或选择一种打开方式")
            color: tokens.textMuted
            font.pixelSize: tokens.fontM
        }
        // UI-11：只说「能做什么」而不说「为什么这里空着」，用户会怀疑是加载失败。
        // 没有最近记录时补一句因果（还没播过），有记录时让位给下方的续播行。
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("还没有播放记录：打开一个视频后，这里会记住你上次看到哪。")
            color: tokens.textFaint
            // 10px 在 1440 宽屏上几乎读不出来，且这句话是「这里空着不是坏了」的唯一解释，
            // 降级不能降到看不清：与按钮文案同级的 11px 才够。
            font.pixelSize: tokens.fontS
            visible: empty.lastPlayed === null
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: tokens.spaceM
            PillButton {
                label: qsTr("打开文件")
                highlighted: true
                actionId: "openFile"
                onClicked: empty.openRequested()
            }
            // A3：打开文件夹 = 整夹入队 + 播第一个，语义在按钮与提示条上都写清楚。
            PillButton {
                label: qsTr("打开文件夹")
                actionId: "openFolder"
                onClicked: win.action("openFolder")
            }
        }
        // 第二级入口：文字链。「媒体库」是另一种找片方式，「设置」是偏好，都不是打开动作。
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: tokens.spaceL
            LinkButton {
                // 空态是「媒体库关闭」时最常看到的一屏：关掉后这里也不许留入口。
                visible: typeof win === "undefined" || win.libraryEnabled
                label: qsTr("媒体库")
                actionId: "openLibrary"
                onClicked: win.action("openLibrary")
            }
            LinkButton {
                label: qsTr("设置")
                actionId: "openSettings"
                onClicked: win.action("openSettings")
            }
        }
        // A10：续播入口放在第一屏。没有最近记录时整行收起，不留空壳。
        // token-exempt: 外层是卡片（radiusL，18）；这一行是 34 高的可点热区，圆角必须跟行高走（radiusS），
        // 用 18 会把它变成胶囊、与卡片的方角语义打架。
        Rectangle {
            id: resumeRow
            visible: empty.lastPlayed !== null
            width: parent.width
            height: tokens.rowHL
            radius: tokens.radiusS
            color: resumeHover.hovered ? tokens.stateHover : tokens.stateRest

            HoverHandler { id: resumeHover; cursorShape: Qt.PointingHandCursor }

            Row {
                anchors.verticalCenter: parent.verticalCenter
                anchors.left: parent.left
                anchors.leftMargin: tokens.spaceL
                anchors.right: parent.right
                anchors.rightMargin: tokens.spaceL
                spacing: tokens.spaceS

                Text {
                    text: qsTr("继续上次")
                    color: tokens.accent
                    font.pixelSize: tokens.fontSmall
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: empty.lastPlayed ? NameText.displayName(empty.lastPlayed.name) : ""
                    color: tokens.text
                    font.pixelSize: tokens.fontSmall
                    elide: Text.ElideMiddle
                    width: Math.min(implicitWidth, parent.width - 96)
                    anchors.verticalCenter: parent.verticalCenter
                }
                Text {
                    text: empty.lastPlayed ? empty.lastPlayed.resumeText : ""
                    color: tokens.textFaint
                    font.pixelSize: tokens.fontSmall
                    anchors.verticalCenter: parent.verticalCenter
                }
            }

            MouseArea {
                anchors.fill: parent
                cursorShape: Qt.PointingHandCursor
                onClicked: {
                    if (empty.lastPlayed)
                        win.openRecentFile(empty.lastPlayed.path);
                }
            }
        }
    }
}