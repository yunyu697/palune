import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"
import "../components/Dock.js" as Dock
import "../tokens"
import ".."

ColumnLayout {
    id: aboutPage
    // T-122：本页独立成文件按页懒加载，root 由 SettingsPanel Loader 传入。
    property var hostPanel: null
    property real hostWidth: 0
    readonly property Tokens tokens: Tokens
    width: hostWidth
    // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
    // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
    spacing: tokens.spaceL

    // 代理表单：手动模式保存为 manual:host:port，随 preferences 立即应用。
    property string proxyMode: "system"
    property string proxyManual: ""
    property bool proxyInvalid: false
    property bool openChannelsRequested: hostPanel.updateChannelsPending

    function consumeUpdateChannelsPending() {
        if (!hostPanel.updateChannelsPending)
            return
        hostPanel.updateChannelsPending = false
        // 页面刚由 Loader 建立时先让这一帧布局完，再展开下拉。
        Qt.callLater(function() { updateSection.openChannelMenu() })
    }
    onOpenChannelsRequestedChanged: if (openChannelsRequested) consumeUpdateChannelsPending()

    function syncProxyForm() {
        const value = prefs.updateProxy
        proxyMode = value.indexOf("manual:") === 0 ? "manual"
                  : (value === "none" ? "none" : "system")
        if (value.indexOf("manual:") === 0)
            proxyManual = value.substring(7)
        proxyInvalid = false
    }

    function applyManualProxy() {
        const endpoint = proxyManual.trim()
        const parts = endpoint.split(":")
        const port = parts.length === 2 ? Number(parts[1]) : 0
        if (parts.length !== 2 || parts[0] === ""
                || !(port > 0 && port <= 65535)) {
            proxyInvalid = true
            return false
        }
        proxyInvalid = false
        prefs.updateProxy = "manual:" + endpoint
        return true
    }

    onVisibleChanged: if (visible) syncProxyForm()
    Component.onCompleted: {
        syncProxyForm()
        if (hostPanel.updateChannelsPending)
            consumeUpdateChannelsPending()
    }

    // 品牌图标与窗口/任务栏/exe 共用同一份源（resources/brand）。
    Image {
        source: "qrc:/packaging/palune-256.png"
        Layout.preferredWidth: 64
        Layout.preferredHeight: 64
        fillMode: Image.PreserveAspectFit
        smooth: true
    }
    Text { text: "Palune " + hostPanel.appVersion; color: hostPanel.textColor; font.pixelSize: tokens.fontTitle; font.weight: Font.DemiBold }
    Text { text: "Qt " + (typeof win !== "undefined" && win.qtVersion ? win.qtVersion : Qt.application.version)
                 + (typeof player !== "undefined" ? " · " + player.backendVersion : "")
                 + qsTr(" · 渲染路径：") + Qt.platform.os
           color: hostPanel.mutedColor; font.pixelSize: tokens.fontBody
           wrapMode: Text.WordWrap; Layout.fillWidth: true; Layout.minimumWidth: 0 }
    Text {
        visible: hostPanel.hasWindow
        text: hostPanel.hasWindow
              ? qsTr("配置：") + win.configDir + qsTr("\n日志：") + win.logFile + qsTr("\n崩溃：") + win.crashDir
              : ""
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text { text: qsTr("更新"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    SettingRow {
        label: qsTr("更新通道")
        hint: qsTr("可选 stable / beta；beta 通道读取预发布指针 update-rc 的清单")
        tech: "[update] channel, update-rc/latest.json"
        SettingSegments {
            current: prefs.updateChannel
            options: [
                { label: qsTr("正式版"), value: "stable" },
                { label: qsTr("测试版"), value: "beta" }
            ]
            onPicked: function (v) { prefs.updateChannel = v }
        }
    }
    SettingRow {
        label: qsTr("启动时自动检查更新")
        hint: qsTr("默认开；启动 3 秒后静默检查，只提示下载，不自动安装")
        tech: "[update] autoCheck"
        SettingSwitch {
            checked: prefs.autoCheckUpdates
            onToggled: function (v) { prefs.autoCheckUpdates = v }
        }
    }
    SettingRow {
        label: qsTr("网络代理")
        hint: qsTr("默认跟随系统；手动时填 host:port，仅作用于更新检查与下载")
        tech: "[update] proxy, system / manual"
        SettingSegments {
            current: aboutPage.proxyMode
            options: [
                { label: qsTr("跟随系统"), value: "system" },
                { label: qsTr("不使用代理"), value: "none" },
                { label: qsTr("手动"), value: "manual" }
            ]
            onPicked: function (v) {
                aboutPage.proxyMode = v
                if (v === "manual") {
                    if (aboutPage.proxyManual !== "")
                        aboutPage.applyManualProxy()
                } else {
                    prefs.updateProxy = v
                }
            }
        }
    }
    RowLayout {
        visible: aboutPage.proxyMode === "manual"
        spacing: tokens.spaceM
        Text {
            text: qsTr("代理地址")
            color: hostPanel.textColor
            font.pixelSize: tokens.fontM
            Layout.preferredWidth: 64
        }
        TextField {
            id: proxyManualField
            Layout.preferredHeight: tokens.ctrlH
            placeholderText: "127.0.0.1:7890"
            placeholderTextColor: tokens.textFaint
            color: hostPanel.textColor
            font.pixelSize: tokens.fontBody
            selectByMouse: true
            leftPadding: tokens.spaceM
            rightPadding: tokens.spaceM
            text: aboutPage.proxyManual
            onTextEdited: {
                aboutPage.proxyManual = text
                aboutPage.proxyInvalid = false
            }
            onEditingFinished: aboutPage.applyManualProxy()
            background: Rectangle {
                radius: tokens.radiusS
                color: tokens.stateRest
                border.width: tokens.stroke
                border.color: proxyManualField.activeFocus ? hostPanel.accent
                                                           : hostPanel.lineColor
            }
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("应用")
            onClicked: aboutPage.applyManualProxy()
        }
    }
    Text {
        visible: aboutPage.proxyMode === "manual" && aboutPage.proxyInvalid
        text: qsTr("格式应为 host:port，端口范围 1–65535")
        color: tokens.dangerDim
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    SettingRow {
        label: qsTr("下载目录")
        hint: prefs.downloadDirEffective()
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("选择…")
            onClicked: prefs.chooseDownloadDir()
        }
    }
    SettingRow {
        label: qsTr("截图目录")
        hint: prefs.screenshotDirEffective()
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("选择…")
            onClicked: prefs.chooseScreenshotDir()
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("打开")
            actionId: "openScreenshotFolder"
            onClicked: win.action("openScreenshotFolder")
        }
    }
    UpdateSection {
        id: updateSection
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text { text: qsTr("许可与诊断"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    RowLayout {
        spacing: tokens.spaceM
        Item { Layout.fillWidth: true }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("查看许可与开源声明")
            onClicked: prefs.openLicense()
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("打开配置目录")
            onClicked: prefs.openConfigDir()
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("打开崩溃目录")
            onClicked: prefs.openCrashDir()
        }
    }
    Item { Layout.fillHeight: true }
}
