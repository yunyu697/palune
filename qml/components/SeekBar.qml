import QtQuick
import QtQuick.Layouts
import "../tokens"

// L1：进度条。位置与时长只读，拖动结束后发 seekRequested。
// 设计稿 8.2：轨道 2px、滑块 9px；时间标签左右对齐，整行固定 24px，
// 不再依赖 Controls Slider 的隐式高度（旧版在 ColumnLayout 里高度为 0，滑块压到按钮上）。
Item {
    id: seek
    property real position: 0
    property real duration: 0
    // 章节列表（MpvClient.chapters），用于在轨道上画刻度。
    property var chapters: []
    // <0 表示当前不在拖动；>=0 时显示拖动中的预览位置。
    property real dragRatio: -1
    // 截图/取证用：不按下鼠标也能强制显示预览气泡。
    property bool forcePreview: false
    signal seekRequested(real value)

    implicitHeight: tokens.seekH
    Layout.preferredHeight: tokens.seekH

    readonly property real ratio: seek.duration > 0
        ? Math.min(1, Math.max(0, seek.position / seek.duration)) : 0
    readonly property real shownRatio: seek.dragRatio >= 0 ? seek.dragRatio : seek.ratio

    Tokens { id: tokens }

    Text {
        id: currentText
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        width: tokens.seekLabelW
        text: fmtTime(seek.dragRatio >= 0 ? seek.dragRatio * seek.duration : seek.position)
        color: tokens.text
        font.pixelSize: tokens.fontM
        font.family: tokens.fontMono
    }

    Text {
        id: totalText
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        width: tokens.seekLabelW
        horizontalAlignment: Text.AlignRight
        text: fmtTime(seek.duration)
        color: tokens.textMuted
        font.pixelSize: tokens.fontM
        font.family: tokens.fontMono
    }

    Item {
        id: trackArea
        anchors.left: currentText.right
        anchors.right: totalText.left
        anchors.leftMargin: tokens.spaceM
        anchors.rightMargin: tokens.spaceM
        anchors.verticalCenter: parent.verticalCenter
        height: tokens.trackHitH

        Rectangle {
            id: trackBg
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width
            height: tokens.trackThickness
            radius: height / 2
            color: tokens.track
        }

        Rectangle {
            id: trackFill
            anchors.verticalCenter: parent.verticalCenter
            width: Math.max(0, trackBg.width * seek.shownRatio)
            height: tokens.trackThickness
            radius: height / 2
            color: tokens.accent
        }

        Repeater {
            model: seek.chapters
            delegate: Rectangle {
                required property int index
                required property var modelData
                visible: index > 0 && seek.duration > 0
                width: 1
                height: tokens.trackThickness + 6
                radius: 0.5
                color: tokens.textFaint
                anchors.verticalCenter: parent.verticalCenter
                x: Math.round(trackBg.width
                              * Math.max(0, Math.min(1,
                                  Number(modelData.time || 0) / seek.duration)))
            }
        }

        Rectangle {
            id: knob
            width: tokens.knobSize
            height: tokens.knobSize
            radius: width / 2
            color: tokens.accent
            anchors.verticalCenter: parent.verticalCenter
            x: Math.min(trackBg.width - width, Math.max(0, trackBg.width * seek.shownRatio - width / 2))
        }

        // 拖动进度预览：滑块上方浮出目标时间，松手才真正 seek。
        // 固定在轨道上方（不压住 2px 进度条），x 取整避免文字/描边发虚。
        Rectangle {
            id: previewBubble
            visible: seek.dragRatio >= 0 || seek.forcePreview
            z: 20
            width: previewLabel.implicitWidth + tokens.spaceM * 2
            height: tokens.chipH
            radius: tokens.radiusS
            color: tokens.layerSolid
            border.width: tokens.stroke
            border.color: tokens.borderStrong
            y: -height - tokens.spaceXS
            x: Math.round(Math.min(trackBg.width - width,
                                   Math.max(0, trackBg.width * seek.shownRatio - width / 2)))
            Text {
                id: previewLabel
                anchors.centerIn: parent
                text: fmtTime((seek.dragRatio >= 0 ? seek.dragRatio : seek.ratio) * seek.duration)
                color: tokens.text
                font.pixelSize: tokens.fontS
                font.family: tokens.fontMono
            }
        }

        // 命中区域比轨道高，方便点击；拖动时只更新预览，松手才 seek。
        // 章节刻度同样可点：按在刻度附近且没拖动时直接跳章，否则仍按普通定位处理。
        MouseArea {
            id: trackMouse
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            property int pressChapter: -1
            property real pressX: 0

            function chapterAt(x) {
                if (!seek.chapters || seek.duration <= 0)
                    return -1
                let best = -1
                let bestDistance = 6
                for (let i = 1; i < seek.chapters.length; ++i) {
                    const time = Number(seek.chapters[i].time || 0)
                    const tickX = trackBg.width * Math.max(0, Math.min(1, time / seek.duration))
                    const distance = Math.abs(tickX - x)
                    if (distance <= bestDistance) {
                        best = i
                        bestDistance = distance
                    }
                }
                return best
            }

            onPressed: function (mouse) {
                pressChapter = chapterAt(mouse.x)
                pressX = mouse.x
                seek.dragRatio = Math.max(0, Math.min(1, mouse.x / trackBg.width))
            }
            onPositionChanged: function (mouse) {
                if (pressed)
                    seek.dragRatio = Math.max(0, Math.min(1, mouse.x / trackBg.width))
            }
            onReleased: function (mouse) {
                const chapter = pressChapter
                pressChapter = -1
                const value = seek.dragRatio * seek.duration
                seek.dragRatio = -1
                if (chapter >= 0 && Math.abs(mouse.x - pressX) <= 5) {
                    if (typeof win !== "undefined")
                        win.action("setChapter", chapter)
                    return
                }
                seek.seekRequested(value)
            }
            onCanceled: {
                pressChapter = -1
                seek.dragRatio = -1
            }
        }
    }

    function fmtTime(seconds) {
        if (!seconds || seconds <= 0)
            return "00:00"
        var total = Math.floor(seconds)
        var h = Math.floor(total / 3600)
        var m = Math.floor((total % 3600) / 60)
        var s = total % 60
        function pad(v) { return v < 10 ? "0" + v : "" + v }
        return (h > 0 ? h + ":" : "") + pad(m) + ":" + pad(s)
    }
}
