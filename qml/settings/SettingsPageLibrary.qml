import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import "../components"
import "../components/Dock.js" as Dock
import "../tokens"

ColumnLayout {
    id: serverForm
    // T-122：本页独立成文件按页懒加载，root 由 SettingsPanel Loader 传入。
    property var hostPanel: null
    property real hostWidth: 0
    readonly property Tokens tokens: Tokens
    width: hostWidth
    // 页容器宽上下限钉在内容区（同通用页说明）：不钉的话它会把自己的
    // 内容最小宽往上抛，窄窗下整页比卡片宽、hint 不换行。
    spacing: tokens.spaceL

    // 表单状态挂在 serverForm 上，子项必须用 serverForm.xxx 访问：
    // QML 的作用域只到「本对象 + 组件根对象 + id」，中间对象的属性对后代不可见。
    property string serverKindValue: "jellyfin"
    property string serverAuthValue: "password"
    property string serverBusyText: ""
    property bool confirmRemove: false
    // 表单里装的是「已保存的服务器」还是「正在新建」。只有前者才需要「新建服务器」出口。
    property bool editingExisting: false
    // 只在明确是 API Key 模式时才切明文输入，其余一律按密码掩码。
    readonly property bool apiKeyMode: serverAuthValue === "apikey"

    function syncServerForm() {
        confirmRemove = false
        // 表单跟着当前选中的服务器走；没有选中任何一台就是新建态。
        editingExisting = library.serverUrl !== ""
        if (library.serverUrl !== "")
            serverUrlField.text = library.serverUrl
        if (library.serverAccount !== "")
            serverUserField.text = library.serverAccount
        // 切换服务器时不沿用上一台的密钥/密码。
        serverSecretField.text = ""
        var kind = library.serverKind
        if (kind === "zhispace" || kind === "feiniu")
            kind = "jellyfin-compat"
        // 存储里可能是空串或缺省值：必须落回受支持的稳定 id，
        // 否则会把 undefined 传给服务层，认证前就被判为「不支持的类型」。
        serverKindValue = (kind === "jellyfin" || kind === "emby"
                           || kind === "jellyfin-compat"
                           || kind === "plex") ? kind : "jellyfin"
        serverAuthValue = library.serverAuthMode === "apikey" ? "apikey" : "password"
        // Plex 只支持 X-Plex-Token，没有用户名密码登录。
        if (serverKindValue === "plex")
            serverAuthValue = "apikey"
    }
    onVisibleChanged: if (visible) syncServerForm()
    Component.onCompleted: if (visible) syncServerForm()

    // 「添加服务器」：清空表单回到新建态；保存时按 kind|url|user 生成新配置。
    function resetForNew() {
        confirmRemove = false
        editingExisting = false
        serverUrlField.text = ""
        serverUserField.text = ""
        serverSecretField.text = ""
        serverKindValue = "jellyfin"
        serverAuthValue = "password"
    }

    Text { text: qsTr("账户"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    // 原实现这里直接把版本规划写进了界面（「1.1 之后显式延后，不计入 1.0.0 范围」），
    // 用户看到的是内部计划而不是自己能做什么。界面只讲本机行为。
    Text {
        text: qsTr("不需要账户也能用：播放、媒体库与设置都在本机完成，不上传任何数据。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    // 媒体服务器连接表单：认证成功后立即拉库；token 只进系统凭据存储。
    Text { text: qsTr("媒体服务器（Jellyfin / Emby / Plex）"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    Text {
        // 默认面只留用户要做的判断；凭据存储实现与各品牌兼容清单收进类型选项与文档。
        text: qsTr("已保存的服务器会同时连接，条目汇入同一个媒体库；密码只存在系统凭据存储，不写入配置文件。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }

    // 已保存的服务器：全部同时连接并聚合展示；
    // 每行可改名/编辑/两段确认删除，"当前"为主展示的那一台。
    ColumnLayout {
        visible: library.serverProfiles.length > 0
        spacing: tokens.spaceS

        Text {
            text: qsTr("已保存的服务器")
            color: hostPanel.mutedColor
            font.pixelSize: tokens.fontBody
        }

        Repeater {
            model: library.serverProfiles
            delegate: Rectangle {
                id: profileCard
                required property var modelData
                implicitHeight: profileColumn.implicitHeight + 2 * tokens.spaceM
                radius: tokens.radiusS
                color: modelData.active ? tokens.stateRow : tokens.stateRest
                border.width: tokens.stroke
                border.color: modelData.active ? tokens.accentBorder
                                               : hostPanel.lineColor
                property bool confirmDelete: false
                // 失败详情默认折叠：Plex/网络错误常常一次吐三四行，
                // 摊开会把「重试这台」挤到卡片外（体验走查 EX-08）。
                property bool failureOpen: false

                ColumnLayout {
                    id: profileColumn
                    anchors.fill: parent
                    anchors.margins: tokens.spaceM
                    spacing: tokens.spaceXS

                    RowLayout {
                        spacing: tokens.spaceS
                        // 真实在线状态：有适配器且最近一次拉取未失败。
                        Rectangle {
                            width: 8
                            height: 8
                            radius: width / 2
                            Layout.alignment: Qt.AlignVCenter
                            color: profileCard.modelData.online ? tokens.accent
                                   : (String(profileCard.modelData.failure || "") !== ""
                                      ? tokens.danger : tokens.textFaint)
                        }
                        Text {
                            text: String(profileCard.modelData.name
                                         || profileCard.modelData.id)
                            color: hostPanel.textColor
                            font.pixelSize: tokens.fontBody
                            font.weight: profileCard.modelData.active
                                         ? Font.DemiBold : Font.Normal
                            elide: Text.ElideRight
                        }
                        Text {
                            visible: profileCard.modelData.active
                            text: qsTr("当前")
                            color: tokens.accent
                            font.pixelSize: tokens.fontCaption
                        }
                        // 圆点只有颜色，没说是"在线"还是"失败"，也不说是哪一台在查；补一句文字说明。
                        // 「正在检查」这一态必须有：后台每 5 分钟安静体检一次，
                        // 只说「在线」会让「刚才那次到底跑没跑」无从判断。
                        Text {
                            text: profileCard.modelData.busy === true
                                  ? qsTr("正在检查…")
                                  : (profileCard.modelData.online === true
                                     ? qsTr("在线")
                                     : (String(profileCard.modelData.failure || "") !== ""
                                        ? qsTr("连接失败") : qsTr("未连接")))
                            color: profileCard.modelData.online === true
                                   ? tokens.accent
                                   : (String(profileCard.modelData.failure || "") !== ""
                                      ? tokens.dangerDim : tokens.textFaint)
                            font.pixelSize: tokens.fontCaption
                        }
                        PillButton {
                            height: tokens.ctrlH
                            Layout.preferredHeight: tokens.ctrlH
                            label: qsTr("编辑")
                            onClicked: {
                                library.selectServerProfile(
                                    String(profileCard.modelData.id))
                                serverForm.syncServerForm()
                            }
                        }
                        PillButton {
                            height: tokens.ctrlH
                            Layout.preferredHeight: tokens.ctrlH
                            visible: !profileCard.confirmDelete
                            label: qsTr("删除")
                            onClicked: profileCard.confirmDelete = true
                        }
                        PillButton {
                            height: tokens.ctrlH
                            Layout.preferredHeight: tokens.ctrlH
                            visible: profileCard.confirmDelete
                            label: qsTr("取消")
                            onClicked: profileCard.confirmDelete = false
                        }
                        PillButton {
                            height: tokens.ctrlH
                            Layout.preferredHeight: tokens.ctrlH
                            visible: profileCard.confirmDelete
                            label: qsTr("确认删除")
                            highlighted: true
                            onClicked: {
                                profileCard.confirmDelete = false
                                library.removeServerProfile(
                                    String(profileCard.modelData.id))
                            }
                        }
                    }

                    Text {
                        text: hostPanel.serverKindLabel(
                                  String(profileCard.modelData.kind || ""))
                              + " · " + String(profileCard.modelData.url || "")
                              + " · " + qsTr("%1 项")
                                  .arg(Number(profileCard.modelData.itemCount || 0))
                              // UI-08：状态是什么时候确认的，写在同一行，
                              // 不让用户对着一个陈旧的「在线」猜。
                              + (Number(profileCard.modelData.lastCheckedMs || 0) > 0
                                 ? " · " + qsTr("最后检查 %1").arg(
                                       Qt.formatTime(new Date(Number(
                                           profileCard.modelData.lastCheckedMs)), "HH:mm"))
                                 : "")
                        color: hostPanel.mutedColor
                        font.pixelSize: tokens.fontSmall
                        elide: Text.ElideRight
                    }
                    // 失败详情：默认只留一行摘要，需要时再展开整段报错。
                    RowLayout {
                        visible: String(profileCard.modelData.failure || "") !== ""
                        spacing: tokens.spaceS
                        Text {
                            // 状态词由卡片角标承担（DPP §7.4 SP6：同一事实只留一个常驻表达位），
                            // 这里只补原因，不再重复「连接失败」。
                            text: {
                                var failure = String(profileCard.modelData.failure || "")
                                return profileCard.failureOpen
                                    ? failure : failure.split("\n")[0]
                            }
                            color: tokens.dangerDim
                            font.pixelSize: tokens.fontSmall
                            wrapMode: profileCard.failureOpen ? Text.WordWrap : Text.NoWrap
                            elide: profileCard.failureOpen ? Text.ElideNone : Text.ElideRight
                        }
                        PillButton {
                            height: tokens.ctrlH
                            Layout.preferredHeight: tokens.ctrlH
                            label: profileCard.failureOpen ? qsTr("收起") : qsTr("详情")
                            onClicked: profileCard.failureOpen = !profileCard.failureOpen
                        }
                    }

                    // 连不上时给一个当场可用的出路：之前只有一行红字，没有任何重试入口（EX-08）。
                    // 现在只重连这一台——原来点一下会把所有服务器一起重拉，
                    // 已经连着的那几台跟着抖一次，用户看不出来是谁在查。
                    PillButton {
                        height: tokens.ctrlH
                        Layout.preferredHeight: tokens.ctrlH
                        visible: String(profileCard.modelData.failure || "") !== ""
                                 && !profileCard.confirmDelete
                        label: qsTr("重试这台")
                        highlighted: true
                        enabled: !library.serverBusy
                        opacity: enabled ? 1 : 0.5
                        onClicked: library.refreshServerProfile(
                                       String(profileCard.modelData.id))
                    }

                    // 别名输入只在「当前」这张卡上常驻：每台都摆一个输入框会把列表撑成表单
                    // （体验走查 EX-08）。
                    RowLayout {
                        visible: profileCard.modelData.active === true
                        spacing: tokens.spaceS
                        Text {
                            text: qsTr("别名")
                            color: hostPanel.mutedColor
                            font.pixelSize: tokens.fontSmall
                            Layout.preferredWidth: 40
                        }
                        TextField {
                            id: aliasField
                            Layout.preferredHeight: 26
                            text: String(profileCard.modelData.alias || "")
                            placeholderText: qsTr("留空则显示地址")
                            placeholderTextColor: tokens.textFaint
                            color: hostPanel.textColor
                            font.pixelSize: tokens.fontSmall
                            selectByMouse: true
                            leftPadding: tokens.spaceS
                            rightPadding: tokens.spaceS
                            // 失焦/回车时落盘；空串恢复地址显示。
                            onEditingFinished: library.setServerAlias(
                                String(profileCard.modelData.id), text)
                            background: Rectangle {
                                radius: tokens.radiusS
                                color: tokens.stateRest
                                border.width: tokens.stroke
                                border.color: aliasField.activeFocus
                                              ? hostPanel.accent
                                              : hostPanel.lineColor
                            }
                        }
                    }
                }
            }
        }
    }

    RowLayout {
        // 表单已经在新建态时这个按钮点了没有任何可见变化，只会清空用户刚输入的内容；
        // 只有当前表单指向一台已保存的服务器时才需要「新建服务器」这个出口。
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            visible: serverForm.editingExisting
            label: qsTr("新建服务器")
            highlighted: true
            onClicked: serverForm.resetForNew()
        }
        Item { Layout.fillWidth: true }
    }

    RowLayout {
        spacing: tokens.spaceM
        Text { text: qsTr("类型"); color: hostPanel.textColor; font.pixelSize: tokens.fontM; Layout.preferredWidth: 64 }
        SettingSelect {
            id: serverKindCycle
            current: serverForm.serverKindValue
            options: [
                { label: "Jellyfin", value: "jellyfin" },
                { label: "Emby", value: "emby" },
                { label: "Plex", value: "plex" },
                { label: qsTr("其他 Jellyfin（极空间 / 飞牛）"), value: "jellyfin-compat" }
            ]
            onPicked: function(value) {
                serverForm.serverKindValue = value
                // Plex 使用 X-Plex-Token，强制切到密钥输入。
                if (value === "plex")
                    serverForm.serverAuthValue = "apikey"
            }
        }
        Item { Layout.fillWidth: true }
    }

    // 登录方式单独一行：以前和「类型」挤在同一行，一行里出现两个标签、
    // 两个下拉，读起来像两行被压扁了（2.2.4）。
    RowLayout {
        spacing: tokens.spaceM
        visible: serverForm.serverKindValue !== "plex"
        Text { text: qsTr("登录方式"); color: hostPanel.textColor; font.pixelSize: tokens.fontM; Layout.preferredWidth: 64 }
        SettingSegments {
            id: serverAuthCycle
            visible: serverForm.serverKindValue !== "plex"
            current: serverForm.serverAuthValue
            options: [
                { label: qsTr("用户名 + 密码"), value: "password" },
                { label: qsTr("API Key"), value: "apikey" }
            ]
            onPicked: function(value) { serverForm.serverAuthValue = value }
        }
        Item { Layout.fillWidth: true }
    }

    RowLayout {
        spacing: tokens.spaceM
        Text { text: qsTr("服务器地址"); color: hostPanel.textColor; font.pixelSize: tokens.fontM; Layout.preferredWidth: 64 }
        TextField {
            id: serverUrlField
            Layout.preferredHeight: tokens.ctrlH
            placeholderText: "http://jellyfin.local:8096"
            placeholderTextColor: tokens.textFaint
            color: hostPanel.textColor
            font.pixelSize: tokens.fontBody
            selectByMouse: true
            leftPadding: tokens.spaceM
            rightPadding: tokens.spaceM
            background: Rectangle {
                radius: tokens.radiusS
                color: tokens.stateRest
                border.width: tokens.stroke
                border.color: serverUrlField.activeFocus ? hostPanel.accent : hostPanel.lineColor
            }
        }
    }

    RowLayout {
        spacing: tokens.spaceM
        visible: serverForm.serverAuthValue !== "apikey"
        Text { text: qsTr("用户名"); color: hostPanel.textColor; font.pixelSize: tokens.fontM; Layout.preferredWidth: 64 }
        TextField {
            id: serverUserField
            Layout.preferredHeight: tokens.ctrlH
            placeholderText: qsTr("Jellyfin 用户名")
            placeholderTextColor: tokens.textFaint
            color: hostPanel.textColor
            font.pixelSize: tokens.fontBody
            selectByMouse: true
            leftPadding: tokens.spaceM
            rightPadding: tokens.spaceM
            background: Rectangle {
                radius: tokens.radiusS
                color: tokens.stateRest
                border.width: tokens.stroke
                border.color: serverUserField.activeFocus ? hostPanel.accent : hostPanel.lineColor
            }
        }
    }

    RowLayout {
        spacing: tokens.spaceM
        Text {
            text: serverForm.serverKindValue === "plex"
                  ? qsTr("令牌")
                  : (serverForm.apiKeyMode ? qsTr("API Key") : qsTr("密码"))
            color: hostPanel.textColor
            font.pixelSize: tokens.fontM
            Layout.preferredWidth: 64
        }
        TextField {
            id: serverSecretField
            Layout.preferredHeight: tokens.ctrlH
            placeholderText: serverForm.serverKindValue === "plex"
                             ? qsTr("可留空，改用下方「Plex 登录」授权")
                             : (serverForm.apiKeyMode
                                ? qsTr("控制台 → 高级 → API 密钥")
                                : qsTr("密码"))
            placeholderTextColor: tokens.textFaint
            color: hostPanel.textColor
            font.pixelSize: tokens.fontBody
            echoMode: serverForm.apiKeyMode ? TextField.Normal : TextField.Password
            selectByMouse: true
            leftPadding: tokens.spaceM
            rightPadding: tokens.spaceM
            background: Rectangle {
                radius: tokens.radiusS
                color: tokens.stateRest
                border.width: tokens.stroke
                border.color: serverSecretField.activeFocus ? hostPanel.accent : hostPanel.lineColor
            }
        }
    }

    // Plex 登录：PIN 配对（创建 PIN → 浏览器授权 → 轮询 → 服务器列表），
    // 省去让用户手工查找 X-Plex-Token；令牌由 C++ 直接进凭据存储。
    ColumnLayout {
        visible: serverForm.serverKindValue === "plex"
        spacing: tokens.spaceS

        RowLayout {
            spacing: tokens.spaceM
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                label: library.plexAuthBusy ? qsTr("等待授权…")
                                            : qsTr("Plex 登录")
                highlighted: true
                enabled: !library.plexAuthBusy && !library.serverBusy
                opacity: enabled ? 1 : 0.5
                onClicked: library.startPlexPinLogin()
            }
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                visible: library.plexAuthBusy
                label: qsTr("重新打开授权页")
                onClicked: library.reopenPlexAuthPage()
            }
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                visible: library.plexAuthBusy
                label: qsTr("取消")
                onClicked: library.cancelPlexPinLogin()
            }
            Item { Layout.fillWidth: true }
        }

        Text {
            visible: library.plexAuthStatus !== ""
            text: library.plexAuthStatus
            color: hostPanel.mutedColor
            font.pixelSize: tokens.fontBody
            wrapMode: Text.WordWrap
        }

        // 发现多台服务器时逐个列出：直连地址优先，只有远程地址的会标出 Plex Pass。
        Repeater {
            model: library.plexServers
            delegate: RowLayout {
                required property var modelData
                required property int index
                spacing: tokens.spaceM
                Text {
                    text: String(modelData.name)
                          + (modelData.remoteOnly
                             ? qsTr("（仅远程，需 Plex Pass）") : "")
                    color: hostPanel.textColor
                    font.pixelSize: tokens.fontBody
                    elide: Text.ElideRight
                }
                PillButton {
                    height: tokens.ctrlH
                    Layout.preferredHeight: tokens.ctrlH
                    // 与表单底部的「保存并连接」区分：这颗只负责「用这一台发现的服务器」。
                    label: qsTr("连接这台")
                    highlighted: true
                    enabled: !library.serverBusy
                    opacity: enabled ? 1 : 0.5
                    onClicked: library.savePlexServer(index)
                }
            }
        }

        // 「仅远程 / 需 Plex Pass」原来只是一句括号话，没有原因也没有出路。
        Text {
            visible: {
                const list = library.plexServers
                for (let i = 0; i < list.length; ++i) {
                    if (list[i] && list[i].remoteOnly)
                        return true
                }
                return false
            }
            text: qsTr("「仅远程」表示这台服务器只能用 Plex 中继访问，需要 Plex Pass；在 Plex 服务端打开「远程访问」后可直接连接，不再需要中继。")
            color: hostPanel.mutedColor
            font.pixelSize: tokens.fontSmall
            wrapMode: Text.WordWrap
        }
    }

    RowLayout {
        spacing: tokens.spaceM
        Item { Layout.fillWidth: true }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("测试连接")
            enabled: !library.serverBusy
            opacity: enabled ? 1 : 0.5
            onClicked: {
                serverForm.serverBusyText = qsTr("正在测试连接…")
                library.testServerConnectionAsync(serverForm.serverKindValue,
                                                  serverUrlField.text,
                                                  serverUserField.text,
                                                  serverSecretField.text,
                                                  serverForm.serverAuthValue)
            }
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("保存并连接")
            enabled: !library.serverBusy
            opacity: enabled ? 1 : 0.5
            onClicked: {
                serverForm.serverBusyText = qsTr("正在保存并拉取媒体库…")
                library.saveServerConnectionAsync(serverForm.serverKindValue,
                                                  serverUrlField.text,
                                                  serverUserField.text,
                                                  serverSecretField.text,
                                                  serverForm.serverAuthValue)
            }
        }
        // 破坏性动作放最右并单独上色：三个同形按钮里点错一个就删了配置与凭据。
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("删除连接")
            danger: true
            enabled: !library.serverBusy
            opacity: enabled ? 1 : 0.5
            onClicked: serverForm.confirmRemove = true
        }
    }

    // 删除会连同系统凭据一起清掉，必须二次确认。
    RowLayout {
        visible: serverForm.confirmRemove
        spacing: tokens.spaceM
        Text {
            text: qsTr("将删除该服务器配置与已保存凭据，确认？")
            color: tokens.dangerDim
            font.pixelSize: tokens.fontBody
            wrapMode: Text.WordWrap
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("取消")
            onClicked: serverForm.confirmRemove = false
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("删除")
            highlighted: true
            onClicked: {
                serverForm.confirmRemove = false
                serverForm.serverBusyText = ""
                library.removeServerConnection()
                serverSecretField.text = ""
                serverUserField.text = ""
            }
        }
    }

    Connections {
        target: library
        function onServerBusyChanged() {
            if (!library.serverBusy)
                serverForm.serverBusyText = ""
        }
        function onServerStatusChanged() {
            if (library.serverConnected && !library.serverFailed
                    && !library.serverBusy) {
                serverSecretField.text = ""
                serverUserField.text = library.serverAccount
            }
        }
    }

    // 服务器库选择：连接成功后由 /Views 返回；空值代表全部库。
    RowLayout {
        visible: library.serverLibraries.length > 0
        spacing: tokens.spaceM
        Text {
            text: qsTr("媒体库")
            color: hostPanel.textColor
            font.pixelSize: tokens.fontM
            Layout.preferredWidth: 64
        }
        SettingSelect {
            current: library.serverLibraryId
            options: {
                let out = [{ label: qsTr("全部库"), value: "" }]
                for (let i = 0; i < library.serverLibraries.length; ++i) {
                    const lib = library.serverLibraries[i]
                    out.push({ label: lib.name, value: lib.id })
                }
                return out
            }
            onPicked: function (value) { library.selectServerLibrary(value) }
        }
        Item { Layout.fillWidth: true }
    }

    RowLayout {
        spacing: tokens.spaceM
        Text {
            text: qsTr("播放方式")
            color: hostPanel.plexPrimary ? tokens.textFaint : hostPanel.textColor
            font.pixelSize: tokens.fontM
            Layout.preferredWidth: 64
        }
        SettingSegments {
            current: library.serverPlaybackMode
            // Plex 只走直连 Play：置灰并禁用点击，避免用户以为能转码。
            enabled: !hostPanel.plexPrimary
            opacity: enabled ? 1 : 0.5
            options: [
                { label: qsTr("自动（优先直连）"), value: "auto" },
                { label: qsTr("强制直连"), value: "direct" },
                { label: qsTr("强制转码（HLS）"), value: "transcode" }
            ]
            onPicked: function (value) { library.setServerPlaybackMode(value) }
        }
        Item { Layout.fillWidth: true }
    }

    Text {
        visible: hostPanel.plexPrimary
        text: qsTr("Plex 仅支持直连播放（Direct Play），不会转码；播放方式对 Plex 无效。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }

    // 状态单独占一行：与按钮同排时会被 RowLayout 压成 0 宽而不显示。
    Text {
        id: serverStatusText
        text: qsTr("状态：") + (library.serverBusy
                      ? (serverForm.serverBusyText !== "" ? serverForm.serverBusyText
                                                          : qsTr("正在连接…"))
                      : (library.serverStatus === "" ? qsTr("未连接") : library.serverStatus))
        color: library.serverFailed && !library.serverBusy ? tokens.dangerDim : hostPanel.mutedColor
        font.pixelSize: tokens.fontBody
        wrapMode: Text.WordWrap
    }

    Rectangle { Layout.fillWidth: true; Layout.preferredHeight: 1; color: hostPanel.lineColor }

    Text { text: qsTr("媒体库"); color: hostPanel.textColor; font.pixelSize: tokens.fontSubtitle; font.weight: Font.DemiBold }
    Text {
        text: qsTr("条目 %1 · 根目录 %2 · 状态：%3")
              .arg(library.itemCount).arg(library.roots.length)
              .arg(library.scanStatus === "" ? qsTr("就绪") : library.scanStatus)
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontBody
        wrapMode: Text.WordWrap
    }
    // 扫描进度：遍历阶段总量未知（走不确定态），缩略图阶段总量已知（走百分比）。
    // 两种态都可能要等上几十秒，所以必须给「取消」——否则用户只能等它跑完。
    ColumnLayout {
        spacing: tokens.spaceXS
        visible: library.scanning

        Rectangle {
            id: scanTrack
            Layout.preferredHeight: tokens.spaceHair * 2
            radius: height / 2
            color: tokens.stateRest
            clip: true
            readonly property bool determinate: library.scanTotal > 0

            // 已知总量：按比例填充。
            Rectangle {
                visible: scanTrack.determinate
                height: parent.height
                radius: height / 2
                color: tokens.accent
                width: scanTrack.determinate
                       ? Math.max(scanTrack.radius * 2,
                                  scanTrack.width * Math.min(1, library.scanDone
                                                              / Math.max(1, library.scanTotal)))
                       : 0
                Behavior on width {
                    NumberAnimation {
                        duration: tokens.motionDur4
                        easing.type: tokens.easingStandard
                        easing.bezierCurve: tokens.easingStandardCurve
                    }
                }
            }

            // 未知总量：一段来回走的光条，表明「在动，但说不准还剩多少」。
            Rectangle {
                id: scanPulse
                visible: !scanTrack.determinate
                height: parent.height
                width: Math.max(48, scanTrack.width * 0.3)
                radius: height / 2
                color: tokens.accent
                SequentialAnimation on x {
                    running: scanPulse.visible
                    loops: Animation.Infinite
                    NumberAnimation {
                        from: 0
                        to: Math.max(0, scanTrack.width - scanPulse.width)
                        duration: tokens.durationPulse
                        easing.type: tokens.easingPulse
                    }
                    NumberAnimation {
                        from: Math.max(0, scanTrack.width - scanPulse.width)
                        to: 0
                        duration: tokens.durationPulse
                        easing.type: tokens.easingPulse
                    }
                }
            }
        }

        RowLayout {
            spacing: tokens.spaceM
            Text {
                text: library.scanTotal > 0
                      ? qsTr("缩略图 %1 / %2").arg(library.scanDone).arg(library.scanTotal)
                      : qsTr("已发现 %1 项，正在整理…").arg(library.scanFound)
                color: hostPanel.mutedColor
                font.pixelSize: tokens.fontSmall
                elide: Text.ElideRight
            }
            PillButton {
                height: tokens.ctrlH
                Layout.preferredHeight: tokens.ctrlH
                label: qsTr("取消扫描")
                onClicked: library.cancelScan()
            }
        }
    }

    Text {
        // 索引文件是生成物：没生成就不占位，生成后才有「它在哪」这个信息。
        visible: library.available
        text: qsTr("索引文件：") + library.indexFile
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        elide: Text.ElideMiddle
    }
    RowLayout {
        // 本页其余动作组（存储 / 关于）都贴右缘：一组工具栏留在左边，
        // 同一页就出现两条动作列，眼睛要来回找。
        spacing: tokens.spaceM
        Item { Layout.fillWidth: true }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("添加目录…")
            onClicked: library.addRoot()
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("重新扫描")
            onClicked: library.rescan()
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("打开媒体库")
            onClicked: { if (hostPanel.hasWindow) win.action("openLibrary") }
        }
        PillButton {
            height: tokens.ctrlH
            Layout.preferredHeight: tokens.ctrlH
            label: qsTr("打开索引目录")
            onClicked: library.openLibraryDir()
        }
    }
    SettingRow {
        label: qsTr("默认视图")
        hint: qsTr("可选 poster / list，即时生效，重启后保持")
        tech: "[library] viewMode"
        SettingSegments {
            current: library.viewMode
            options: [
                { label: qsTr("海报墙"), value: "poster" },
                { label: qsTr("列表"), value: "list" }
            ]
            onPicked: function (v) { library.setViewMode(v) }
        }
    }

    SettingRow {
        label: qsTr("播放队列形态")
        hint: qsTr("只作用于播放队列，且两档都会给队列让出右侧列（顶栏与控制条收窄）。跟随皮肤＝经典用卡片、沉浸用通高列；卡片＝浮起带圆角与描边；通高列＝贴死窗口右缘。媒体库不受这一项影响——它是覆盖式大面板。")
        tech: "[ui] panelDock"
        SettingSegments {
            current: prefs.panelDock
            options: [
                { label: qsTr("跟随皮肤"), value: "auto" },
                { label: qsTr("卡片"), value: "float" },
                { label: qsTr("通高列"), value: "squeeze" }
            ]
            onPicked: function (v) { prefs.panelDock = v }
        }
    }

    Text {
        visible: library.roots.length === 0
        text: qsTr("还没有添加视频目录。点击「添加目录…」后会扫描并生成缩略图。")
        color: hostPanel.mutedColor
        font.pixelSize: tokens.fontSmall
        wrapMode: Text.WordWrap
    }
    ColumnLayout {
        spacing: tokens.spaceS
        Repeater {
            model: library.roots
            delegate: RowLayout {
                required property string modelData
                spacing: tokens.spaceM
                Text {
                    text: modelData
                    color: hostPanel.textColor
                    font.pixelSize: tokens.fontSmall
                    elide: Text.ElideMiddle
                }
                PillButton {
                    height: tokens.ctrlH
                    Layout.preferredHeight: tokens.ctrlH
                    label: qsTr("移除")
                    onClicked: library.removeRoot(modelData)
                }
            }
        }
    }
    Item { Layout.fillHeight: true }
}
