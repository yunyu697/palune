import QtQuick
import "../tokens"

// L1：设置页里的比例滑杆（0–1）。与 VolumeBar 同一套视觉：2px 轨道 + 9px 圆点。
// 只负责「拖动 → 发值」，不夹取范围：下限这类与明暗相关的规则属于令牌层，不在这里判。
Item {
    id: slider
    property real value: 0.92
    // 拖动步数：默认 20 段（0.05）。十段均衡这类要量化到 0.5 dB 的档位自己传更大值，
    // 不然一个 24 dB 的行程只有 20 个落点，听感上等于只能大步跳。
    property int steps: 20
    signal valuePicked(real value)
    // 双击回到默认位（十段均衡器用它把单段归零）。不发值，由调用方决定"默认"是什么。
    signal doublePicked()
    // 0 = 默认短滑杆（96）；>0 = 钉死宽度（SettingRow 统一控件列会给这个值）。
    property int slotWidth: 0

    implicitWidth: slotWidth > 0 ? slotWidth : tokens.sliderW
    implicitHeight: tokens.seekH

    readonly property real ratio: Math.min(1, Math.max(0, slider.value))

    Tokens { id: tokens }

    Rectangle {
        id: track
        anchors.verticalCenter: parent.verticalCenter
        width: parent.width
        height: tokens.trackThickness
        radius: height / 2
        color: tokens.track
    }
    Rectangle {
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(0, track.width * slider.ratio)
        height: tokens.trackThickness
        radius: height / 2
        color: tokens.accent
    }
    Rectangle {
        width: tokens.knobSize
        height: tokens.knobSize
        radius: width / 2
        color: tokens.accent
        anchors.verticalCenter: parent.verticalCenter
        x: Math.min(track.width - width, Math.max(0, track.width * slider.ratio - width / 2))
    }
    MouseArea {
        anchors.fill: parent
        cursorShape: Qt.PointingHandCursor
        onPressed: function (mouse) { emitFrom(mouse.x) }
        onPositionChanged: function (mouse) { if (pressed) emitFrom(mouse.x) }
        onDoubleClicked: slider.doublePicked()
        function emitFrom(x) {
            const raw = Math.max(0, Math.min(1, x / track.width))
            slider.valuePicked(Math.round(raw * slider.steps) / slider.steps)
        }
    }
}