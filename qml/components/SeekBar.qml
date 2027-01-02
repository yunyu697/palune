import QtQuick
import QtQuick.Effects
import QtQuick.Layouts
import "../tokens"
import "SeekScrub.js" as SeekScrub

// L1：进度条。位置与时长只读；真正拖动（位移 > 2px）时发 scrub* 把画面带到指针位置，
// 松手发 seekRequested 精确落点。
// 设计稿 8.2：轨道 2px、滑块 9px；时间标签左右对齐，整行固定 24px，
// 不再依赖 Controls Slider 的隐式高度（旧版在 ColumnLayout 里高度为 0，滑块压到按钮上）。
Item {
    id: seek
    property real position: 0
    property real duration: 0
    // 直播流：没有总时长、也不允许定位。右侧标签改说「直播」，拖动与章节点击一并失效。
    property bool live: false
    // 播放器章节列表，用于在轨道上画刻度。
    property var chapters: []
    // A-B 循环端点（秒，-1 表示未设）。两点都在时才画区间。
    property real abA: -1
    property real abB: -1
    // <0 表示当前不在拖动；>=0 时显示拖动中的预览位置。
    property real dragRatio: -1
    // 松手之后的落点（0..1，<0 表示没有）。播放器的 `position` 要等解码到位才变；
    // 这段时间滑块必须停在落点，否则会先弹回旧位置再跳到新位置——那一下就是用户说的
    //「拖完卡一下」。判据在 SeekScrub.js。
    property real pendingRatio: -1
    // 慢片源自适应切到关键帧即时续播：落点不再停在上一个目标上等精确帧。
    property bool fastSeek: false
    // 拖动预览（T-111）：按下后位移超过 2px 才进入，松手/取消退出。进入期间逐点发 scrubMoved
    // 把画面带到指针位置（win.action("seekScrubTo") → 播放器暂停态精确 seek），
    // 松手仍只发 seekRequested，由定位动作决定要不要再 seek 一次。
    property bool scrubActive: false
    // 落点设定的时刻（Date.now()）。与 pendingRatio 一起交给 SeekScrub 判超时。
    property real pendingAt: 0
    // 落点期间的时钟：绑定不会因为「时间流逝」自己重算，靠它推动超时判定。
    property double nowMs: 0
    // <0 表示鼠标不在轨道上；>=0 时显示悬停预览（设置里可关）。
    property real hoverRatio: -1
    // 截图取证用（T-113）：PALUNE_SHOT_PIN=seek-hover 时把悬停预览钉在 62% 处——
    // 锁屏会话里移不了真鼠标，只能从这里造出悬停这一帧。
    readonly property bool shotHoverPinned: typeof win !== "undefined"
        && typeof win.shotPin === "function" && win.shotPin("seek-hover")
    readonly property real hoverRatioShown: seek.shotHoverPinned ? 0.62 : seek.hoverRatio
    // 截图取证用（beta24）：PALUNE_SHOT_PIN=seek-drag 把拖动态钉在 62%——
    // 锁屏会话按不住鼠标，用这一帧证明「拖动期只出时间气泡，不叠缩略图」。
    readonly property bool shotDragPinned: typeof win !== "undefined"
        && typeof win.shotPin === "function" && win.shotPin("seek-drag")
    Component.onCompleted: if (seek.shotDragPinned) seek.dragRatio = 0.62
    // 悬停预览总开关（[ui] seekPreview）：关掉后只有拖动才出气泡。
    property bool previewEnabled: true
    // 画面缩略图开关（[ui] seekThumb，T-113）：开着时气泡换成「该时刻画面 + 时间条」。
    property bool thumbEnabled: true
    // 当前气泡的缩略图地址与所属整秒桶：桶对不上不换图，
    // 免得出现「时间已经指到新的落点、画面还停着上一格」。
    property string thumbUrl: ""
    // 已经解码完成、正在卡片上显示的地址；新图在后台解码完才替换，切格时卡片不空白。
    property string thumbShownUrl: ""
    property int thumbBucket: -1
    property bool thumbImageReady: false
    // 截图/取证用：不按下鼠标也能强制显示预览气泡。
    property bool forcePreview: false
    signal seekRequested(real value)
    // 拖动预览三连（T-111）：进入 / 指针新位置（秒）/ 退出（取消或改跳章节时用；正常松手由 seekRequested 收尾）。
    signal scrubStarted()
    signal scrubMoved(real value)
    signal scrubEnded()

    implicitHeight: tokens.seekH
    Layout.preferredHeight: tokens.seekH
    // 最小宽度是硬约束：进度条本身没有 implicitWidth，和图标按钮并排时会被压到 0 宽，
    // 左右两个时间标签（定宽 seekLabelW、锚在两端）就会溢出到相邻图标上——
    // 2026-12-18 主题 C 的「↻ 图标压着 00:00」就是这么来的。宁可让同行其它项收起，
    // 也不能让进度条被挤成 0。
    implicitWidth: tokens.seekLabelW * 2 + tokens.spaceM * 2 + tokens.seekTrackMin
    Layout.minimumWidth: implicitWidth

    readonly property real ratio: seek.duration > 0
        ? Math.min(1, Math.max(0, seek.position / seek.duration)) : 0
    // 这一帧该画的比例与该显示的时间：拖动 > 待落定 > 实时位置，三档只在这里判一次。
    readonly property var displayFrame: SeekScrub.frame(seek.dragRatio, seek.pendingRatio,
                                                       seek.pendingAt, seek.nowMs,
                                                       seek.position, seek.duration, seek.fastSeek)
    readonly property real shownRatio: seek.displayFrame.ratio
    // 预览位置：拖动优先，其次悬停；两者都没有时退回「这一帧该显示的位置」
    // （它已经含了松手后的落点，鼠标一离开轨道气泡不会跳回旧时间）。
    readonly property real previewRatio: seek.dragRatio >= 0
        ? seek.dragRatio
        : (seek.hoverRatioShown >= 0 ? seek.hoverRatioShown : seek.displayFrame.ratio)
    // T-120：预览相关的显示条件只在这里判一次，缩略图卡 / 时间气泡 / 竖线 / 滑块放大
    // 全部消费同一组派生位，不再各写一套条件（以前三者条件互不相同，会出现线在气泡不在）。
    // 拖动优先，其次悬停且总开关开着，最后是强制预览；直播与无时长一律不预览。
    readonly property bool previewActive: !seek.live && seek.duration > 0
        && (seek.dragRatio >= 0
            || (seek.previewEnabled && seek.hoverRatioShown >= 0)
            || seek.forcePreview)
    readonly property bool previewVisible: seek.previewActive
    // 悬停/拖动时滑块放大一档：热区和视觉同时"变胖"，抓得住的信号才明确。
    readonly property bool active: seek.previewActive

    // ---- 缩略图（T-113，beta24 收口）----
    // 只在「鼠标停在轨道上、没按下」时出缩略图：拖动时画面已经跟着指针走（T-111），
    // 同一位置再叠一张缩略图既重复又挡画面，所以拖动期只留时间气泡。
    readonly property bool thumbHovering: seek.previewActive && seek.dragRatio < 0
        && seek.previewEnabled && seek.hoverRatioShown >= 0
    // 气泡要的是哪一秒的缩略图（整秒桶，与时间标签向下取整一致）；<0 = 不要。
    readonly property int thumbWantedBucket: seek.thumbEnabled && seek.thumbHovering
        ? Math.floor(seek.hoverRatioShown * seek.duration) : -1
    // 图已就绪才把时间气泡换成缩略图卡；换格期间保留上一张已解码图，
    // 新图由 loader 解好再原子替换，不闪回纯时间气泡。
    readonly property bool thumbReady: seek.thumbWantedBucket >= 0
        && seek.thumbShownUrl !== "" && seek.thumbImageReady
    // 显示尺寸：按片子长宽比装进档位框（宽 seekThumbW、高 seekThumbH），竖屏不撑出画面。
    readonly property real thumbAspect: thumbImage.implicitWidth > 0 && thumbImage.implicitHeight > 0
        ? thumbImage.implicitHeight / thumbImage.implicitWidth : 9 / 16
    readonly property real thumbShowW: seek.thumbAspect >= tokens.seekThumbH / tokens.seekThumbW
        ? tokens.seekThumbW
        : Math.round(tokens.seekThumbH / seek.thumbAspect)
    readonly property real thumbShowH: Math.round(seek.thumbShowW * seek.thumbAspect)

    readonly property Tokens tokens: Tokens

    // 悬停停稳 30ms 后通知后台预热目标落点（影子内核提前精确解码），松手即可直接续播。
    function scheduleHoverPrewarm() {
        if (hoverPrewarmTimer.targetMs < 0 && seek.hoverRatio < 0)
            return
        if (seek.duration <= 0 || typeof win === "undefined")
            return
        hoverPrewarmTimer.targetMs = seek.hoverRatio * seek.duration
        hoverPrewarmTimer.restart()
    }
    Timer {
        id: hoverPrewarmTimer
        property real targetMs: -1
        interval: 30
        repeat: false
        onTriggered: {
            if (hoverPrewarmTimer.targetMs >= 0 && seek.hoverRatio >= 0
                    && seek.duration > 0 && typeof win !== "undefined")
                win.action("seekPrewarm", hoverPrewarmTimer.targetMs)
        }
    }

    // 换格不等待防抖：立刻向后台要目标格（无缓存约 50ms 出关键帧预览、随后补精确帧）。
    onThumbWantedBucketChanged: {
        if (seek.thumbWantedBucket < 0) {
            seek.thumbBucket = -1
            seek.thumbUrl = ""
            seek.thumbShownUrl = ""
            seek.thumbImageReady = false
            return
        }
        seek.requestThumb()
    }
    // 命中缓存时同步拿到地址；没命中则由后台生成后发 seekThumbReady 回来。
    function requestThumb() {
        const bucket = seek.thumbWantedBucket
        if (bucket < 0)
            return
        if (typeof win === "undefined" || win === null || typeof win.seekThumb !== "function")
            return
        const url = win.seekThumb(bucket)
        if (url && url.length > 0 && bucket === seek.thumbWantedBucket) {
            seek.thumbBucket = bucket
            seek.thumbUrl = url
        }
    }
    Connections {
        target: typeof win !== "undefined" && win !== null ? win : null
        function onSeekThumbReady(url, bucket) {
            if (bucket !== seek.thumbWantedBucket)
                return
            seek.thumbBucket = bucket
            seek.thumbUrl = url
        }
    }

    // 落点期间每 16ms 推一次时钟：超时是「时间流逝」判出来的，属性绑定不会自己重算。
    // 落定后立刻停表并把落点清掉，回到纯绑定状态。
    Timer {
        id: settleClock
        interval: 16
        repeat: true
        running: seek.pendingRatio >= 0
        onTriggered: {
            seek.nowMs = Date.now()
            if (SeekScrub.settled(seek.pendingRatio, seek.pendingAt, seek.nowMs,
                                  seek.position, seek.duration, seek.fastSeek))
                seek.pendingRatio = -1
        }
    }

    Text {
        id: currentText
        objectName: "currentText"
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        width: tokens.seekLabelW
        text: fmtTime(seek.displayFrame.time)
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
        text: seek.live ? qsTr("直播") : fmtTime(seek.duration)
        color: seek.live ? tokens.accent : tokens.textMuted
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
                width: tokens.stroke
                height: tokens.trackThickness + 6
                color: tokens.textFaint
                anchors.verticalCenter: parent.verticalCenter
                x: Math.round(trackBg.width
                              * Math.max(0, Math.min(1,
                                  Number(modelData.time || 0) / seek.duration)))
            }
        }

        // A-B 循环区间：轨道上加一条窄带 + 两个端点刻度。
        // 只在两点都设了才出现，且不移动滑块，避免让人以为播放位置被改了。
        readonly property bool abVisible: seek.abA >= 0 && seek.abB > seek.abA
                                          && seek.duration > 0
        readonly property real abX: abVisible
            ? trackBg.width * Math.max(0, Math.min(1, seek.abA / seek.duration)) : 0
        readonly property real abW: abVisible
            ? Math.max(0, trackBg.width * Math.max(0, Math.min(1, seek.abB / seek.duration)) - abX)
            : 0

        Rectangle {
            visible: trackArea.abVisible
            x: Math.round(trackArea.abX)
            width: Math.max(1, Math.round(trackArea.abW))
            height: tokens.trackThickness + 6
            radius: height / 2
            color: tokens.accent
            opacity: 0.32
            anchors.verticalCenter: parent.verticalCenter
        }

        Repeater {
            model: trackArea.abVisible ? [trackArea.abX, trackArea.abX + trackArea.abW] : []
            delegate: Rectangle {
                required property var modelData
                width: tokens.stroke
                height: tokens.trackThickness + 8
                color: tokens.accent
                anchors.verticalCenter: parent.verticalCenter
                x: Math.round(modelData)
            }
        }

        Rectangle {
            id: knob
            width: seek.active ? tokens.knobSize + 3 : tokens.knobSize
            height: width
            radius: width / 2
            color: tokens.accent
            anchors.verticalCenter: parent.verticalCenter
            x: Math.min(trackBg.width - width, Math.max(0, trackBg.width * seek.shownRatio - width / 2))
            Behavior on width {
                NumberAnimation { duration: tokens.motionDur2; easing.type: tokens.easingStandard; easing.bezierCurve: tokens.easingStandardCurve }
            }
        }

        // 缩略图卡（T-113）：画面在上，时间条压在画面下缘；圆角靠蒙版裁（矩形 radius 不裁子项），
        // 描边单独叠一层。画面尺寸由档位框与片子长宽比推出来，全部读令牌，不裸写像素。
        Item {
            id: thumbCard
            visible: seek.previewActive && seek.thumbReady
            z: 20
            width: seek.thumbShowW
            height: seek.thumbShowH
            y: -height - tokens.spaceXS
            x: Math.round(Math.min(trackBg.width - width,
                                   Math.max(0, trackBg.width * seek.previewRatio - width / 2)))

            // 后台预解码下一张：解好后才把显示地址切过去，卡片在切格时保持上一张不空白。
            Image {
                id: thumbLoader
                visible: false
                source: seek.thumbUrl
                asynchronous: true
                cache: true
                fillMode: Image.PreserveAspectFit
                onStatusChanged: {
                    if (status === Image.Ready) {
                        seek.thumbShownUrl = source
                        seek.thumbImageReady = true
                    }
                }
            }
            Image {
                id: thumbImage
                visible: false
                anchors.fill: parent
                source: seek.thumbShownUrl
                asynchronous: false
                cache: true
                smooth: true
                fillMode: Image.PreserveAspectFit
            }
            // 蒙版源必须自己开层：MultiEffect 的 maskSource 只认带纹理的项，
            // 只给 Rectangle 开 visible:false 的话遮罩拿不到内容，整张缩略图不画。
            Rectangle {
                id: thumbMask
                visible: false
                layer.enabled: true
                anchors.fill: parent
                radius: tokens.radiusS
                color: tokens.text
            }
            MultiEffect {
                anchors.fill: parent
                source: thumbImage
                maskEnabled: true
                maskSource: thumbMask
            }
            Rectangle {
                anchors.fill: parent
                radius: tokens.radiusS
                color: "transparent"
                border.width: tokens.stroke
                border.color: tokens.borderStrong
            }
            Rectangle {
                anchors.bottom: parent.bottom
                anchors.bottomMargin: tokens.spaceXS
                anchors.horizontalCenter: parent.horizontalCenter
                width: thumbTime.implicitWidth + tokens.spaceM * 2
                height: tokens.chipH
                radius: tokens.radiusS
                color: tokens.layerSolid
                border.width: tokens.stroke
                border.color: tokens.borderStrong
                Text {
                    id: thumbTime
                    anchors.centerIn: parent
                    text: fmtTime(seek.previewRatio * seek.duration)
                    color: tokens.text
                    font.pixelSize: tokens.fontS
                    font.family: tokens.fontMono
                }
            }
        }

        // 预览气泡（没有缩略图时的样子）：拖动中显示目标时间；开着悬停预览时，鼠标停在轨道上也显示。
        // 固定在轨道上方（不压住进度条），x 取整避免文字/描边发虚。
        Rectangle {
            id: previewBubble
            visible: seek.previewActive && !seek.thumbReady
            z: 20
            width: previewLabel.implicitWidth + tokens.spaceM * 2
            height: tokens.chipH
            radius: tokens.radiusS
            color: tokens.layerSolid
            border.width: tokens.stroke
            border.color: tokens.borderStrong
            y: -height - tokens.spaceXS
            x: Math.round(Math.min(trackBg.width - width,
                                   Math.max(0, trackBg.width * seek.previewRatio - width / 2)))
            Text {
                id: previewLabel
                anchors.centerIn: parent
                text: fmtTime(seek.previewRatio * seek.duration)
                color: tokens.text
                font.pixelSize: tokens.fontS
                font.family: tokens.fontMono
            }
        }

        // 悬停竖向指示线：气泡只给时间，落点还给一根 1px 的线，读得出"会跳到哪"。
        Rectangle {
            visible: seek.previewActive && seek.dragRatio < 0
            z: 19
            width: tokens.stroke
            height: tokens.trackThickness + 10
            color: tokens.accentBorder
            anchors.verticalCenter: parent.verticalCenter
            x: Math.round(trackBg.width * seek.previewRatio)
        }

        // 命中区域比轨道高，方便点击；拖动时改预览并把画面带过去（scrubMoved），松手精确落点。
        // 章节刻度同样可点：按在刻度附近且没拖动时直接跳章，否则仍按普通定位处理。
        MouseArea {
            id: trackMouse
            anchors.fill: parent
            // 直播源不可定位：留着手型光标会让人以为能拖，干脆连命中一起关掉。
            enabled: !seek.live
            cursorShape: seek.live ? Qt.ArrowCursor : Qt.PointingHandCursor
            hoverEnabled: true
            property int pressChapter: -1
            property real pressX: 0

            function ratioAt(x) {
                return Math.max(0, Math.min(1, x / Math.max(1, trackBg.width)))
            }

            // T-116：MouseArea.entered() 没有事件参数（Qt 6.9 头文件 entered()），
            // 以前写成 function (mouse) 取 mouse.x，进轨道那一刻抛 TypeError，悬停比例
            // 就没写上——光标停住不进 onPositionChanged 时干脆不出预览。改用 mouseX 属性。
            onEntered: {
                seek.hoverRatio = ratioAt(trackMouse.mouseX)
                if (!pressed)
                    seek.scheduleHoverPrewarm()
            }
            onExited: {
                seek.hoverRatio = -1
                hoverPrewarmTimer.stop()
            }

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
                hoverPrewarmTimer.stop()
                const ratio = ratioAt(mouse.x)
                seek.dragRatio = ratio
                // 单击只记落点：按住期间就朝落点发一次精确解码（不放声），松手立刻续播；
                // 真的拖动才取消它转关键帧预览。按在章节刻度上不预定位：那一下松手走 setChapter。
                seek.scrubActive = false
                if (pressChapter < 0 && seek.duration > 0 && typeof win !== "undefined")
                    win.action("seekPress", ratio * seek.duration)
            }
            onPositionChanged: function (mouse) {
                seek.hoverRatio = ratioAt(mouse.x)
                if (!pressed)
                    return seek.scheduleHoverPrewarm()
                hoverPrewarmTimer.stop()
                const ratio = ratioAt(mouse.x)
                seek.dragRatio = ratio
                // 点一下不挪（位移 ≤ 2px）不算拖动：不进预览，那一下松手本来就是一次精确 seek。
                if (!seek.scrubActive && Math.abs(mouse.x - pressX) > 2) {
                    seek.scrubActive = true
                    seek.scrubStarted()
                }
                if (seek.scrubActive)
                    seek.scrubMoved(ratio * seek.duration)
            }
            onReleased: function (mouse) {
                const chapter = pressChapter
                const wasScrub = seek.scrubActive
                pressChapter = -1
                seek.scrubActive = false
                const value = seek.dragRatio * seek.duration
                seek.dragRatio = -1
                // 悬停比例只由 trackMouse 的 onEntered / onPositionChanged / onExited 维护。
                // 以前这里补写 `hoverRatio = ratioAt(mouse.x)`，在上层热区吃掉悬停事件时
                // 伪装成「点一下才出图」，而且 onExited 收不到就永远清不掉。松手后指针若
                // 还在轨道上，hover 状态与比例本来就还在；离开轨道由 onExited 清零。
                if (chapter >= 0 && Math.abs(mouse.x - pressX) <= 5) {
                    // 拖动预览按住的内核要在跳章前放开，否则播放停在按下那一刻。
                    if (wasScrub)
                        seek.scrubEnded()
                    // 章节跳转同样要等播放器到位，否则滑块会先弹回旧位置。
                    seek.setPending(Number(seek.chapters[chapter].time || 0), seek.duration)
                    if (typeof win !== "undefined")
                        win.action("setChapter", chapter)
                    return
                }
                // 正在拖动预览时的松手：seekRequested → seekTo 动作会拿锚点判方向并负责结束预览
                // （预览已经落在目标上时它不再重解一次）。所以这里不先发 scrubEnded。
                seek.setPending(value, seek.duration)
                seek.seekRequested(value)
            }
            onCanceled: {
                pressChapter = -1
                seek.dragRatio = -1
                if (seek.scrubActive) {
                    seek.scrubActive = false
                    seek.scrubEnded()
                }
            }
        }
    }

    // 记下落点：松手后到播放器到位之前，进度条显示它而不是 `position`。
    // 参数是「目标时刻（秒）」与「总时长（秒）」，两者都有效才记。
    function setPending(seconds, total) {
        if (!(total > 0) || !(seconds >= 0)) {
            seek.pendingRatio = -1
            return
        }
        seek.pendingRatio = Math.max(0, Math.min(1, seconds / total))
        seek.pendingAt = Date.now()
        seek.nowMs = seek.pendingAt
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
