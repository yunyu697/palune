import QtQuick
import QtQuick.Window
import "../../../qml/tokens"

// OSD 设计稿的稿侧渲染台：把 AdjustOsd 摆在一块「测试画面」上，逐张 grabToImage 存 PNG。
// 走 qml.exe 跑，不进正式构建（tools/ 不被门禁扫、也不进 qrc）。
// 用法：qml.exe tools/qa/osd/main.qml --out=D:\palune-osd\shots
Window {
    id: win
    width: 1280
    height: 800
    visible: true
    color: "#000000"
    title: "Palune OSD preview"

    // 令牌层只认这八个偏好字段；预览里给一组默认值，darkAppearance 由每张稿切换。
    QtObject {
        id: prefs
        property bool darkAppearance: true
        property string fontTier: "standard"
        property string motionTier: "full"
        property string chromeAutoHide: "2.5s"
        property string chromeStyle: "tinted"
        property real chromeOpacity: 0.92
        property string accentSeed: ""
        property string queueDockWidthTier: "standard"
    }

    Tokens { id: tokens }

    readonly property var shots: [
        { file: "osd-dark-rail-volume.png",  dark: true,  variant: "readout", gauge: "rail",
          icon: "volume.svg",      value: "62",  unit: "%",  ratio: 0.62 },
        { file: "osd-light-rail-volume.png", dark: false, variant: "readout", gauge: "rail",
          icon: "volume.svg",      value: "62",  unit: "%",  ratio: 0.62 },
        { file: "osd-dark-ring-volume.png",  dark: true,  variant: "readout", gauge: "ring",
          icon: "",                value: "62",  unit: "%",  ratio: 0.62, caption: "音量" },
        { file: "osd-light-ring-volume.png", dark: false, variant: "readout", gauge: "ring",
          icon: "",                value: "62",  unit: "%",  ratio: 0.62, caption: "音量" },
        { file: "osd-dark-rail-seek.png",    dark: true,  variant: "readout", gauge: "rail",
          icon: "",                value: "01:23", unit: "", secondary: "/ 1:58:00", ratio: 0.35 },
        { file: "osd-dark-action-subtitle.png", dark: true, variant: "action",
          icon: "subtitle.svg",    action: "字幕  2 / 5" },
        { file: "osd-light-action-subtitle.png", dark: false, variant: "action",
          icon: "subtitle.svg",    action: "字幕  2 / 5" },
        { file: "osd-dark-action-loop.png",  dark: true,  variant: "action",
          icon: "repeat.svg",      action: "循环：整个队列" }
    ]

    property int shotIndex: 0
    // qml.exe 会把额外参数当成待加载文件，所以输出目录写死在这里（QA 台，不进正式构建）。
    readonly property string outDir: "D:/palune-osd/shots"

    Component.onCompleted: applyShot()

    function applyShot() {
        const s = shots[shotIndex]
        prefs.darkAppearance = s.dark
        osd.variant = s.variant
        osd.gauge = s.gauge || "rail"
        osd.iconSource = s.icon ? "file:///D:/Users/Tyler%20Zhang/Documents/Trae-CN/temp_20261106_08/palune/resources/icons/" + s.icon : ""
        osd.value = s.value || ""
        osd.unit = s.unit || ""
        osd.secondary = s.secondary || ""
        osd.caption = s.caption || ""
        osd.actionText = s.action || ""
        osd.ratio = s.ratio !== undefined ? s.ratio : 0
        settle.restart()
    }

    Timer {
        id: settle
        interval: 220
        onTriggered: scene.grabToImage(function (res) {
            const path = win.outDir + "/" + win.shots[win.shotIndex].file
            const ok = res.saveToFile(path)
            console.log("OSD shot " + (ok ? "OK " : "FAIL ") + path)
            if (win.shotIndex + 1 < win.shots.length) {
                win.shotIndex += 1
                win.applyShot()
            } else {
                Qt.quit()
            }
        })
    }

    // ---------- 测试画面：合成的「影片帧」，只为给浮层一个明暗参照 ----------
    Rectangle {
        id: scene
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0; color: "#101520" }
            GradientStop { position: 0.55; color: "#0a0d13" }
            GradientStop { position: 1.0; color: "#05070a" }
        }

        // 右上一团冷光（像窗外天光）
        Rectangle {
            width: 760; height: 620; radius: 310
            x: 620; y: -160
            color: "#2c3d55"; opacity: 0.20
        }
        Rectangle {
            width: 460; height: 380; radius: 190
            x: 760; y: -60
            color: "#39506d"; opacity: 0.18
        }
        // 左下一团暖光（像灯）
        Rectangle {
            width: 520; height: 420; radius: 210
            x: -120; y: 470
            color: "#6b4526"; opacity: 0.22
        }
        Rectangle {
            width: 260; height: 220; radius: 110
            x: 20; y: 560
            color: "#8a5a2e"; opacity: 0.20
        }
        // 底部压暗，模拟调色后的黑位
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 320
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#00000000" }
                GradientStop { position: 1.0; color: "#cc000000" }
            }
        }

        AdjustOsd {
            id: osd
            anchors.horizontalCenter: parent.horizontalCenter
            // 中心偏上：中心线上移画面高度的 8%（800 高的窗口上就是 64）
            y: Math.round(scene.height / 2 - scene.height * 0.08 - height / 2)
        }
    }
}