import QtQuick
import QtQuick.Layouts
import "."
import "../tokens"
import "NameText.js" as NameText

// L1：空状态卡片。
// 主链路 A2：本地播放器的第一屏要能回答「我接下来能做什么」。两条主入口（打开文件 / 打开文件夹）
// 加一条拖入提示 +「最近播放」列表；媒体库与设置收成卡片右上角两枚图标。
//
// 3.7（H3）：原来的「继续上次：<文件名>」一条文字行换成「最近播放」三行。
// 用户的原话是「整个界面几乎全是文字，可视化的内容太少了」——所以每一条都带封面帧：
// 首条 80×45 + 进度轨，后两条 48×27。封面由 C++ 在播放时抓帧缓存
// （WindowController::tryCaptureThumbnail），取不到就回落类型图标，不留黑砖。
//
// 溢出：老实现把文件名的上限写成 parent.width - 96，而 parent 是那个由子项撑开的 Row，
// 等于拿循环依赖当上限，进度文字一撞就顶出卡片右缘。现在全部走 RowLayout：
// 名称 fillWidth + ElideMiddle，右侧动作列固定宽，谁也不会越界。
//
// token-exempt: 这个文件里并存三档圆角，但它们是三个族：卡片 18（容器）、
// 列表行 8（可点热区）、封面图 4（45 高的小图位，用 8 会读成按钮）。硬统一会把其中两个改坏。
Rectangle {
    id: empty
    signal openRequested()

    readonly property QtObject tokens: Tokens

    readonly property var recent: (typeof win !== "undefined" && win.recentFiles)
                                  ? win.recentFiles : []
    // 主界面只列最近几条：空态第一屏的主角仍是「打开文件」，记录多了会把它挤走。
    readonly property int visibleCount: Math.min(compact ? 2 : 3, recent.length)
    readonly property bool compact: typeof compactMode !== "undefined" && compactMode.compact

    width: tokens.emptyCardW
    height: content.implicitHeight + tokens.space3XL * 2
    radius: tokens.radiusL
    color: tokens.glass
    border.width: tokens.stroke
    border.color: tokens.border

    // 第二级入口：媒体库是另一种找片方式，设置是偏好，都不是打开动作，收成右上角图标。
    Row {
        anchors.top: parent.top
        anchors.right: parent.right
        anchors.topMargin: tokens.spaceM
        anchors.rightMargin: tokens.spaceM
        spacing: tokens.spaceXS

        IconButton {
            // 空态是「媒体库关闭」时最常看到的一屏：关掉后这里也不许留入口。
            visible: typeof win === "undefined" || win.libraryEnabled
            label: qsTr("媒体库")
            icon: "qrc:/resources/icons/library.svg"
            actionId: "emptyLibrary"
            buttonSize: 28
            iconSize: tokens.iconM
            onClicked: win.action("openLibrary")
        }
        IconButton {
            label: qsTr("设置")
            icon: "qrc:/resources/icons/settings.svg"
            actionId: "emptySettings"
            buttonSize: 28
            iconSize: tokens.iconM
            onClicked: win.action("openSettings")
        }
    }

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
        // 没有最近记录时补一句因果（还没播过），有记录时让位给下方的最近播放列表。
        Text {
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: qsTr("还没有播放记录：打开一个视频后，这里会记住你上次看到哪。")
            color: tokens.textFaint
            font.pixelSize: tokens.fontS
            visible: empty.recent.length === 0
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
        // A10：最近播放放在第一屏。没有记录时整块收起，不留空壳。
        Column {
            width: parent.width
            spacing: tokens.spaceXS
            visible: empty.visibleCount > 0

            Item {
                width: parent.width
                height: tokens.rowH

                Text {
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    text: qsTr("最近播放")
                    color: tokens.textMuted
                    font.pixelSize: tokens.fontSmall
                }
                LinkButton {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    height: tokens.rowH
                    label: qsTr("全部 ›")
                    actionId: "recentAll"
                    onClicked: win.action("openRecent")
                }
            }

            Repeater {
                model: empty.visibleCount
                delegate: Item {
                    id: row
                    required property int index
                    readonly property var record: empty.recent[index] || ({})
                    readonly property bool primary: index === 0

                    width: content.width
                    height: primary ? tokens.emptyRecentPrimaryH : tokens.emptyRecentRowH

                    // 整行可点＝续播。这一层必须最先声明（z 最低），
                    // 否则它盖在「续播」「×」上面，两个显式动作全被吞掉。
                    MouseArea {
                        anchors.fill: parent
                        acceptedButtons: Qt.LeftButton
                        onClicked: win.openRecentFile(row.record.path || "")
                    }

                    Rectangle {
                        anchors.fill: parent
                        radius: tokens.radiusS
                        color: row.primary
                               // HoverHandler 的属性是 hovered；containsMouse 只有 MouseArea 有
                               // （写成 containsMouse 时 qmllint 报 missing-property，运行时静默不生效）。
                               ? (hover.hovered ? tokens.stateHover : tokens.stateRow)
                               : (hover.hovered ? tokens.stateRest : "transparent")
                    }

                    // 封面帧：有缩略图就铺满，没有就退回类型图标（不留黑砖）。
                    Rectangle {
                        id: cover
                        anchors.left: parent.left
                        anchors.leftMargin: tokens.spaceM
                        anchors.verticalCenter: parent.verticalCenter
                        width: row.primary ? 104 : 52
                        height: row.primary ? 59 : 30
                        radius: tokens.radiusXS
                        color: tokens.layerSunken
                        clip: true

                        Image {
                            anchors.fill: parent
                            source: row.record.coverPath || ""
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true
                            visible: source.toString() !== ""
                        }
                        TintedIcon {
                            anchors.centerIn: parent
                            size: row.primary ? tokens.iconL : tokens.iconM
                            // 必须带上父项的 id：coverImageReady 声明在封面容器（cover）上，
                            // QML 不会沿着父项自动解析属性名，裸写就是每次实例化抛
                            // ReferenceError: coverImageReady is not defined —— 绑定失败后
                            // visible 保持默认 true，有封面时占位图标会盖在封面之上。
                            visible: !cover.coverImageReady
                            color: tokens.textMuted
                            iconOpacity: 0.55
                            source: row.record.type === "audio"
                                    ? "qrc:/resources/icons/audio-track.svg"
                                    : "qrc:/resources/icons/media.svg"
                        }
                        readonly property bool coverImageReady: row.record.coverPath !== undefined
                                                               && row.record.coverPath !== ""
                    }

                    // 名称 + 进度：首条在名称下再给一条 2px 进度轨，进度的「多少」看得见。
                    ColumnLayout {
                        anchors.left: cover.right
                        anchors.leftMargin: tokens.spaceL
                        anchors.right: actions.left
                        anchors.rightMargin: tokens.spaceL
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: row.primary ? tokens.spaceXS : 0

                        Text {
                            Layout.fillWidth: true
                            text: NameText.displayName(row.record.name || "")
                            color: tokens.text
                            font.pixelSize: row.primary ? tokens.fontBodyL : tokens.fontBody
                            elide: Text.ElideRight
                        }
                        Text {
                            Layout.fillWidth: true
                            text: row.record.finished
                                  ? qsTr("已看完")
                                  : (row.record.positionText
                                     ? row.record.positionText + " / " + (row.record.durationText || "")
                                     : "")
                            color: tokens.textFaint
                            font.pixelSize: row.primary ? tokens.fontSmall : tokens.fontCaption
                            elide: Text.ElideRight
                        }
                        // 三条都给进度轨：文字只说明「到哪」，轨说明「多少」。
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.topMargin: row.primary ? tokens.spaceXS : 0
                            height: tokens.spaceHair
                            radius: height / 2
                            color: tokens.layerSunken
                            Rectangle {
                                width: parent.width * Math.max(0, Math.min(1, row.record.progress || 0))
                                height: parent.height
                                radius: height / 2
                                color: tokens.accent
                            }
                        }
                    }

                    RowLayout {
                        id: actions
                        anchors.right: parent.right
                        anchors.rightMargin: tokens.spaceM
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: tokens.spaceXS

                        PillButton {
                            label: qsTr("续播")
                            actionId: "resume" + row.index
                            visible: row.primary
                            onClicked: win.openRecentFile(row.record.path || "")
                        }
                        LinkButton {
                            label: qsTr("续播")
                            actionId: "resume" + row.index
                            visible: !row.primary
                            width: tokens.space3XL * 2
                            height: tokens.rowH
                            onClicked: win.openRecentFile(row.record.path || "")
                        }
                        IconButton {
                            label: qsTr("从最近播放移除")
                            icon: "qrc:/resources/icons/close.svg"
                            actionId: "removeRecent" + row.index
                            buttonSize: 24
                            iconSize: tokens.iconM
                            onClicked: win.removeRecentFile(row.record.path || "")
                        }
                    }

                    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
                }
            }
        }
    }
}
