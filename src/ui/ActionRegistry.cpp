#include "ui/ActionRegistry.h"

#include <QMap>
#include <QStringList>
#include <QVector>

namespace palune {

namespace {

QString modifierPrefix(int modifiers)
{
    QStringList parts;
    if (modifiers & Qt::ControlModifier)
        parts << QStringLiteral("Ctrl");
    // 顺序必须与 platformKeySpec 生成绑定时的写法一致：macOS 把 Ctrl 改写成 Meta 后
    // Meta 仍在最前，若这里把 Meta 排到最后，Meta+Shift+O 会拼成 Shift+Meta 而查不到。
    if (modifiers & Qt::MetaModifier)
        parts << QStringLiteral("Meta");
    if (modifiers & Qt::ShiftModifier)
        parts << QStringLiteral("Shift");
    if (modifiers & Qt::AltModifier)
        parts << QStringLiteral("Alt");
    return parts.join(QLatin1Char('+'));
}

} // namespace

QString ActionRegistry::platformKeySpec(const QString &keys, const QString &platform)
{
    // 默认键位统一用 Ctrl 书写；macOS 的等价修饰键是 Meta（Command）。
    if (platform == QLatin1String("macos"))
        return QString(keys).replace(QLatin1String("Ctrl+"), QLatin1String("Meta+"));
    return keys;
}

const QVector<ActionRegistry::Action> &ActionRegistry::actionTable()
{
    static const QVector<Action> table = {
        // 传输（14）
        {QStringLiteral("playPause"), QStringLiteral("播放/暂停"), QStringLiteral("Play/Pause"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("Space")},
        {QStringLiteral("stop"), QStringLiteral("停止"), QStringLiteral("Stop"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("S")},
        {QStringLiteral("seekForward10"), QStringLiteral("快进 10 秒"), QStringLiteral("Seek forward 10s"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("Right")},
        {QStringLiteral("seekBack10"), QStringLiteral("后退 10 秒"), QStringLiteral("Seek back 10s"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("Left")},
        {QStringLiteral("seekForward60"), QStringLiteral("快进 60 秒"), QStringLiteral("Seek forward 60s"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("Shift+Right")},
        {QStringLiteral("seekBack60"), QStringLiteral("后退 60 秒"), QStringLiteral("Seek back 60s"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("Shift+Left")},
        {QStringLiteral("seekForward1"), QStringLiteral("快进 1 秒"), QStringLiteral("Seek forward 1s"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("Shift+.")},
        {QStringLiteral("seekBack1"), QStringLiteral("后退 1 秒"), QStringLiteral("Seek back 1s"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("Shift+,")},
        {QStringLiteral("frameStepForward"), QStringLiteral("下一帧"), QStringLiteral("Step frame forward"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral(".")},
        {QStringLiteral("frameStepBack"), QStringLiteral("上一帧"), QStringLiteral("Step frame back"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral(",")},
        {QStringLiteral("abLoopCycle"), QStringLiteral("A-B 循环"), QStringLiteral("A-B loop"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("[")},
        {QStringLiteral("abLoopClear"), QStringLiteral("取消 A-B 循环"), QStringLiteral("Clear A-B loop"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("]")},
        {QStringLiteral("nextEpisode"), QStringLiteral("下一集"), QStringLiteral("Next episode"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("N")},
        {QStringLiteral("prevEpisode"), QStringLiteral("上一集"), QStringLiteral("Previous episode"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("P")},
        {QStringLiteral("seekToStart"), QStringLiteral("回到开头"), QStringLiteral("Go to start"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("Home")},
        {QStringLiteral("seekToEnd"), QStringLiteral("跳到结尾"), QStringLiteral("Go to end"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("End")},
        // 循环与跳片头/片尾：三个档位（关/单个/队列）共用一条 L 键循环，
        // 片头与片尾用 I / Shift+I，和「按一下跳到哪儿」的习惯一致。
        {QStringLiteral("toggleLoop"), QStringLiteral("循环播放"), QStringLiteral("Loop"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("L")},
        {QStringLiteral("skipIntro"), QStringLiteral("跳过片头"), QStringLiteral("Skip intro"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("I")},
        {QStringLiteral("skipOutro"), QStringLiteral("跳到片尾"), QStringLiteral("Skip to end credits"), QStringLiteral("transport"), QStringLiteral("global"), QStringLiteral("Shift+I")},
        // 音量与轨道（5）
        {QStringLiteral("volumeUp"), QStringLiteral("音量 +5"), QStringLiteral("Volume +5"), QStringLiteral("audio"), QStringLiteral("global"), QStringLiteral("Up")},
        {QStringLiteral("volumeDown"), QStringLiteral("音量 -5"), QStringLiteral("Volume -5"), QStringLiteral("audio"), QStringLiteral("global"), QStringLiteral("Down")},
        {QStringLiteral("toggleMute"), QStringLiteral("静音"), QStringLiteral("Mute"), QStringLiteral("audio"), QStringLiteral("global"), QStringLiteral("M")},
        {QStringLiteral("cycleAudio"), QStringLiteral("切换音轨"), QStringLiteral("Cycle audio track"), QStringLiteral("audio"), QStringLiteral("global"), QStringLiteral("A")},
        {QStringLiteral("cycleSubtitle"), QStringLiteral("切换字幕"), QStringLiteral("Cycle subtitle track"), QStringLiteral("subtitle"), QStringLiteral("global"), QStringLiteral("V")},
        // 字幕（3）
        {QStringLiteral("toggleSubtitle"), QStringLiteral("显示/隐藏字幕"), QStringLiteral("Toggle subtitles"), QStringLiteral("subtitle"), QStringLiteral("global"), QStringLiteral("Shift+V")},
        {QStringLiteral("subtitleDelayUp"), QStringLiteral("字幕提前 0.1s"), QStringLiteral("Subtitle delay +0.1s"), QStringLiteral("subtitle"), QStringLiteral("global"), QStringLiteral("Shift+Z")},
        {QStringLiteral("subtitleDelayDown"), QStringLiteral("字幕延后 0.1s"), QStringLiteral("Subtitle delay -0.1s"), QStringLiteral("subtitle"), QStringLiteral("global"), QStringLiteral("Shift+X")},
        // 双字幕：第二条字幕单独一条通路，主字幕的 V / Shift+V 不受影响。
        {QStringLiteral("cycleSecondarySubtitle"), QStringLiteral("切换第二字幕"), QStringLiteral("Cycle secondary subtitle"), QStringLiteral("subtitle"), QStringLiteral("global"), QStringLiteral("Shift+B")},
        {QStringLiteral("toggleSecondarySubtitle"), QStringLiteral("显示/隐藏第二字幕"), QStringLiteral("Toggle secondary subtitles"), QStringLiteral("subtitle"), QStringLiteral("global"), QStringLiteral("Ctrl+Shift+V")},
        // 速度（3）
        {QStringLiteral("speedUp"), QStringLiteral("加速"), QStringLiteral("Speed up"), QStringLiteral("speed"), QStringLiteral("global"), QStringLiteral("Shift+]")},
        {QStringLiteral("speedDown"), QStringLiteral("减速"), QStringLiteral("Speed down"), QStringLiteral("speed"), QStringLiteral("global"), QStringLiteral("Shift+[")},
        {QStringLiteral("speedReset"), QStringLiteral("恢复 1x"), QStringLiteral("Reset speed"), QStringLiteral("speed"), QStringLiteral("global"), QStringLiteral("0")},
        // 主题与窗口（9）
        {QStringLiteral("themeA"), QStringLiteral("主题 A"), QStringLiteral("Theme A"), QStringLiteral("theme"), QStringLiteral("ui"), QStringLiteral("1")},
        {QStringLiteral("themeB"), QStringLiteral("主题 B"), QStringLiteral("Theme B"), QStringLiteral("theme"), QStringLiteral("ui"), QStringLiteral("2")},
        {QStringLiteral("themeC"), QStringLiteral("主题 C"), QStringLiteral("Theme C"), QStringLiteral("theme"), QStringLiteral("ui"), QStringLiteral("3")},
        {QStringLiteral("cycleTheme"), QStringLiteral("切换布局"), QStringLiteral("Cycle layout"), QStringLiteral("theme"), QStringLiteral("ui"), QStringLiteral("T")},
        {QStringLiteral("toggleChrome"), QStringLiteral("显示/隐藏控件"), QStringLiteral("Toggle chrome"), QStringLiteral("window"), QStringLiteral("ui"), QStringLiteral("C")},
        {QStringLiteral("toggleFullscreen"), QStringLiteral("全屏"), QStringLiteral("Fullscreen"), QStringLiteral("window"), QStringLiteral("window"), QStringLiteral("F11")},
        {QStringLiteral("toggleMaximize"), QStringLiteral("最大化"), QStringLiteral("Maximize"), QStringLiteral("window"), QStringLiteral("window"), QStringLiteral("F10")},
        {QStringLiteral("windowScaleUp"), QStringLiteral("窗口放大"), QStringLiteral("Scale window up"), QStringLiteral("window"), QStringLiteral("window"), QStringLiteral("Shift+=")},
        {QStringLiteral("windowScaleDown"), QStringLiteral("窗口缩小"), QStringLiteral("Scale window down"), QStringLiteral("window"), QStringLiteral("window"), QStringLiteral("Shift+-")},
        {QStringLiteral("toggleAlwaysOnTop"), QStringLiteral("窗口置顶"), QStringLiteral("Always on top"), QStringLiteral("window"), QStringLiteral("global"), QStringLiteral("Ctrl+T")},
        // 迷你模式：同一条窗口换成小窗壳层、置顶、独立几何记忆，进出不重开文件。
        {QStringLiteral("toggleMiniMode"), QStringLiteral("迷你模式"), QStringLiteral("Mini player"), QStringLiteral("window"), QStringLiteral("global"), QStringLiteral("Ctrl+Shift+M")},
        // 打开与面板（6）
        {QStringLiteral("openFile"), QStringLiteral("打开文件"), QStringLiteral("Open file"), QStringLiteral("file"), QStringLiteral("ui"), QStringLiteral("Ctrl+O")},
        {QStringLiteral("openFolder"), QStringLiteral("打开文件夹"), QStringLiteral("Open folder"), QStringLiteral("file"), QStringLiteral("ui"), QStringLiteral("Shift+O")},
        {QStringLiteral("openRecent"), QStringLiteral("最近打开"), QStringLiteral("Recent files"), QStringLiteral("file"), QStringLiteral("ui"), QStringLiteral("Ctrl+R")},
        {QStringLiteral("openSettings"), QStringLiteral("设置"), QStringLiteral("Settings"), QStringLiteral("ui"), QStringLiteral("ui"), QStringLiteral("Ctrl+,")},
        {QStringLiteral("openLibrary"), QStringLiteral("媒体库"), QStringLiteral("Library"), QStringLiteral("ui"), QStringLiteral("ui"), QStringLiteral("Ctrl+L")},
        {QStringLiteral("exit"), QStringLiteral("退出"), QStringLiteral("Exit"), QStringLiteral("ui"), QStringLiteral("ui"), QStringLiteral("Ctrl+Q")},
        // 播放队列与画面（8）
        {QStringLiteral("openQueue"), QStringLiteral("播放队列"), QStringLiteral("Play queue"), QStringLiteral("queue"), QStringLiteral("ui"), QStringLiteral("Ctrl+Shift+Q")},
        {QStringLiteral("addToQueue"), QStringLiteral("添加到队列"), QStringLiteral("Add to queue"), QStringLiteral("queue"), QStringLiteral("ui"), QStringLiteral("Ctrl+Shift+O")},
        {QStringLiteral("clearQueue"), QStringLiteral("清空队列"), QStringLiteral("Clear queue"), QStringLiteral("queue"), QStringLiteral("ui"), QString()},
        {QStringLiteral("saveQueue"), QStringLiteral("保存队列"), QStringLiteral("Save queue"), QStringLiteral("queue"), QStringLiteral("ui"), QString()},
        {QStringLiteral("loadQueue"), QStringLiteral("载入队列"), QStringLiteral("Load queue"), QStringLiteral("queue"), QStringLiteral("ui"), QString()},
        {QStringLiteral("cycleAspect"), QStringLiteral("切换画面比例"), QStringLiteral("Cycle aspect ratio"), QStringLiteral("video"), QStringLiteral("global"), QStringLiteral("Shift+A")},
        // 画面方向：竖屏素材与投影场景。旋转只走四档，镜像只翻左右。
        {QStringLiteral("rotateVideo"), QStringLiteral("旋转画面 90°"), QStringLiteral("Rotate picture 90°"), QStringLiteral("video"), QStringLiteral("global"), QStringLiteral("Shift+R")},
        {QStringLiteral("toggleMirror"), QStringLiteral("左右镜像"), QStringLiteral("Mirror horizontally"), QStringLiteral("video"), QStringLiteral("global"), QStringLiteral("Shift+M")},
        {QStringLiteral("resetOrientation"), QStringLiteral("复位画面方向"), QStringLiteral("Reset picture orientation"), QStringLiteral("video"), QStringLiteral("global"), QString()},
        {QStringLiteral("screenshot"), QStringLiteral("截图"), QStringLiteral("Screenshot"), QStringLiteral("video"), QStringLiteral("global"), QStringLiteral("Ctrl+S")},
        {QStringLiteral("openScreenshotFolder"), QStringLiteral("打开截图目录"), QStringLiteral("Open screenshot folder"), QStringLiteral("video"), QStringLiteral("global"), QStringLiteral("Ctrl+Shift+S")},
        {QStringLiteral("chapterPrev"), QStringLiteral("上一章"), QStringLiteral("Previous chapter"), QStringLiteral("chapter"), QStringLiteral("global"), QStringLiteral("PageUp")},
        {QStringLiteral("chapterNext"), QStringLiteral("下一章"), QStringLiteral("Next chapter"), QStringLiteral("chapter"), QStringLiteral("global"), QStringLiteral("PageDown")},
        {QStringLiteral("showChapterMenu"), QStringLiteral("打开章节菜单"), QStringLiteral("Open chapter menu"), QStringLiteral("chapter"), QStringLiteral("global"), QStringLiteral("Ctrl+Shift+C")},
        // 音轨/字幕菜单：三个主题的控制条都用 actionId 指它们，必须登记，
        // 否则布局上的"音轨/字幕"按钮只是长得像按钮，跨主题焦点恢复与快捷键都找不到动作。
        {QStringLiteral("showAudioMenu"), QStringLiteral("打开音轨菜单"), QStringLiteral("Open audio menu"), QStringLiteral("audio"), QStringLiteral("global"), QString()},
        {QStringLiteral("showSubtitleMenu"), QStringLiteral("打开字幕菜单"), QStringLiteral("Open subtitle menu"), QStringLiteral("subtitle"), QStringLiteral("global"), QString()},
        // 画面比例：控制条上的档位菜单入口（与 cycleAspect 的循环切换是两条路，
        // 一个用来挑具体档位、一个用来一键跳过当前档）。
        {QStringLiteral("showAspectMenu"), QStringLiteral("打开画面比例菜单"), QStringLiteral("Open aspect ratio menu"), QStringLiteral("video"), QStringLiteral("global"), QString()},
        {QStringLiteral("openUrl"), QStringLiteral("打开网络地址"), QStringLiteral("Open URL"), QStringLiteral("file"), QStringLiteral("ui"), QStringLiteral("Ctrl+U")},
        // 书签：B 加一条、Ctrl+B 打开列表。键位避开已占用的 Shift+B（切次级字幕）
        // 与章节那一组 PageUp/PageDown/Ctrl+Shift+C。
        {QStringLiteral("addBookmark"), QStringLiteral("在当前位置加书签"), QStringLiteral("Add bookmark here"), QStringLiteral("chapter"), QStringLiteral("global"), QStringLiteral("B")},
        {QStringLiteral("showBookmarks"), QStringLiteral("打开书签菜单"), QStringLiteral("Open bookmark menu"), QStringLiteral("chapter"), QStringLiteral("global"), QStringLiteral("Ctrl+B")},
        // 音色：一个入口开菜单，一个键当场 A/B 旁通。旁通是试听动作、不落盘，
        // 所以它给独立快捷键——比对「均衡开」与「原声」只差一次按键。
        {QStringLiteral("showToneMenu"), QStringLiteral("打开音色菜单"), QStringLiteral("Open tone menu"), QStringLiteral("audio"), QStringLiteral("global"), QStringLiteral("Ctrl+E")},
        {QStringLiteral("toggleEqBypass"), QStringLiteral("均衡旁通（试听原声）"), QStringLiteral("Bypass equalizer"), QStringLiteral("audio"), QStringLiteral("global"), QStringLiteral("E")},
    };
    return table;
}

const QVector<ActionRegistry::KeyPreset> &ActionRegistry::presetTable()
{
    // 每个预设只登记「与该类播放器习惯不同、且在本仓库里确认不撞键」的动作。
    // 不追求全量复刻：循环音轨、截图组合键这些没法一一对上，
    // 硬凑只会让预设本身撞键（本仓库撞键的表现是「后注册的那个动作永远不触发」）。
    // 档名只用键位习惯描述（品牌卫生门禁不允许出现外部播放器产品名）。
    static const QVector<KeyPreset> presets = {
        {QStringLiteral("palune"), QStringLiteral("Palune 默认"), QStringLiteral("Palune default"),
         QStringLiteral("出厂键位，清掉所有自定义覆盖"), {}},
        {QStringLiteral("mpv"), QStringLiteral("mpv"), QStringLiteral("mpv"),
         QStringLiteral("方向键跳转、0/9 调音量、f 全屏、s 截图；停止键不设（与 s 同键）"),
         {{QStringLiteral("seekForward60"), QStringLiteral("Up")},
          {QStringLiteral("seekBack60"), QStringLiteral("Down")},
          {QStringLiteral("seekForward1"), QStringLiteral("Shift+Right")},
          {QStringLiteral("seekBack1"), QStringLiteral("Shift+Left")},
          {QStringLiteral("volumeUp"), QStringLiteral("0")},
          {QStringLiteral("volumeDown"), QStringLiteral("9")},
          {QStringLiteral("speedUp"), QStringLiteral("]")},
          {QStringLiteral("speedDown"), QStringLiteral("[")},
          {QStringLiteral("speedReset"), QStringLiteral("Backspace")},
          {QStringLiteral("abLoopCycle"), QStringLiteral("Ctrl+[")},
          {QStringLiteral("abLoopClear"), QStringLiteral("Ctrl+]")},
          {QStringLiteral("toggleFullscreen"), QStringLiteral("f")},
          {QStringLiteral("screenshot"), QStringLiteral("s")},
          {QStringLiteral("stop"), QString()},
          {QStringLiteral("exit"), QStringLiteral("q")}}},
        {QStringLiteral("vlc"), QStringLiteral("VLC"), QStringLiteral("VLC"),
         QStringLiteral("Ctrl+方向键跳 60 秒、f 全屏、Shift+S 截图、= 复位倍速；停止键仍在 S"),
         {{QStringLiteral("seekForward60"), QStringLiteral("Ctrl+Right")},
          {QStringLiteral("seekBack60"), QStringLiteral("Ctrl+Left")},
          {QStringLiteral("seekForward1"), QStringLiteral("Shift+Right")},
          {QStringLiteral("seekBack1"), QStringLiteral("Shift+Left")},
          {QStringLiteral("speedUp"), QStringLiteral("]")},
          {QStringLiteral("speedDown"), QStringLiteral("[")},
          {QStringLiteral("speedReset"), QStringLiteral("=")},
          {QStringLiteral("abLoopCycle"), QStringLiteral("Ctrl+[")},
          {QStringLiteral("abLoopClear"), QStringLiteral("Ctrl+]")},
          {QStringLiteral("toggleFullscreen"), QStringLiteral("f")},
          {QStringLiteral("screenshot"), QStringLiteral("Shift+S")}}},
        {QStringLiteral("classic"), QStringLiteral("经典键位"), QStringLiteral("Classic"),
         QStringLiteral("回车全屏、PageUp/PageDown 跳 60 秒（章节让到 Ctrl+同键），其余保持默认"),
         {{QStringLiteral("toggleFullscreen"), QStringLiteral("Return")},
          {QStringLiteral("seekForward60"), QStringLiteral("PageUp")},
          {QStringLiteral("seekBack60"), QStringLiteral("PageDown")},
          {QStringLiteral("chapterPrev"), QStringLiteral("Ctrl+PageUp")},
          {QStringLiteral("chapterNext"), QStringLiteral("Ctrl+PageDown")}}},
        // 3.6.0：两档都只按「键位习惯」描述，不带外部播放器产品名（品牌卫生门禁）。
        // 媒体键是唯一一组「以前根本绑不上」的键：keyToken 不认 Qt::Key_Media*，
        // 改键时按下去判空，预设也没处登记。
        {QStringLiteral("media"), QStringLiteral("媒体键"), QStringLiteral("Media keys"),
         QStringLiteral("键盘多媒体键接管播放/暂停、上一集、下一集、停止；播放/暂停不再用空格"),
         {{QStringLiteral("playPause"), QStringLiteral("MediaTogglePlayPause")},
          {QStringLiteral("nextEpisode"), QStringLiteral("MediaNext")},
          {QStringLiteral("prevEpisode"), QStringLiteral("MediaPrevious")},
          {QStringLiteral("stop"), QStringLiteral("MediaStop")}}},
        // JKL 是网页/短视频播放器的通用三键；本仓库默认 L 是「循环播放」，
        // 不给它解绑就会出现「按 L 没快进、反而开始循环」——这条必须写进差异摘要。
        {QStringLiteral("jkl"), QStringLiteral("JKL 键"), QStringLiteral("JKL keys"),
         QStringLiteral("J 后退 10 秒、K 播放/暂停、L 快进 10 秒；循环播放让出 L 键（解绑）"),
         {{QStringLiteral("seekBack10"), QStringLiteral("J")},
          {QStringLiteral("playPause"), QStringLiteral("K")},
          {QStringLiteral("seekForward10"), QStringLiteral("L")},
          {QStringLiteral("toggleLoop"), QString()}}}
    };
    return presets;
}

ActionRegistry::ActionRegistry(QObject *parent)
    : QObject(parent)
{
    buildBindings();
}

int ActionRegistry::count() const
{
    return actionTable().size();
}

QString ActionRegistry::currentPlatform()
{
#if defined(Q_OS_WIN)
    return QStringLiteral("windows");
#elif defined(Q_OS_MACOS)
    return QStringLiteral("macos");
#else
    return QStringLiteral("linux");
#endif
}

QVariantList ActionRegistry::actions() const
{
    QVariantList list;
    for (const Action &action : actionTable()) {
        QVariantMap entry;
        entry.insert(QStringLiteral("id"), action.id);
        entry.insert(QStringLiteral("zh"), action.zh);
        entry.insert(QStringLiteral("en"), action.en);
        entry.insert(QStringLiteral("group"), action.group);
        entry.insert(QStringLiteral("scope"), action.scope);
        QVariantMap keys;
        for (const QString &platform : {QStringLiteral("windows"), QStringLiteral("macos"),
                                        QStringLiteral("linux")})
            keys.insert(platform, effectiveKeyFor(action.id, platform));
        entry.insert(QStringLiteral("keys"), keys);
        list.append(entry);
    }
    return list;
}

QString ActionRegistry::defaultKeyFor(const QString &id, const QString &platform) const
{
    for (const Action &action : actionTable()) {
        if (action.id == id)
            return platformKeySpec(action.keys, platform);
    }
    return {};
}

QString ActionRegistry::effectiveKeyFor(const QString &id, const QString &platform) const
{
    if (m_overrides.contains(id))
        return m_overrides.value(id).toString();
    return defaultKeyFor(id, platform);
}

QVariantList ActionRegistry::conflicts() const
{
    QVariantList result;
    for (const QString &platform : {QStringLiteral("windows"), QStringLiteral("macos"),
                                    QStringLiteral("linux")}) {
        QMap<QString, QString> seen; // scope|key -> id
        for (const Action &action : actionTable()) {
            const QString key = effectiveKeyFor(action.id, platform);
            if (key.isEmpty())
                continue; // 解绑的动作不占键位，也不会冲突
            const QString slot = action.scope + QLatin1Char('|') + key;
            const QString previous = seen.value(slot);
            if (!previous.isEmpty()) {
                QVariantMap conflict;
                conflict.insert(QStringLiteral("platform"), platform);
                conflict.insert(QStringLiteral("keys"), key);
                conflict.insert(QStringLiteral("scope"), action.scope);
                conflict.insert(QStringLiteral("first"), previous);
                conflict.insert(QStringLiteral("second"), action.id);
                result.append(conflict);
            } else {
                seen.insert(slot, action.id);
            }
        }
    }
    return result;
}

QString ActionRegistry::keysFor(const QString &id, const QString &platform) const
{
    return effectiveKeyFor(id, platform);
}

void ActionRegistry::setOverrides(const QVariantMap &overrides)
{
    m_overrides = overrides;
    buildBindings();
}

QString ActionRegistry::specForKey(int key, int modifiers) const
{
    const QString token = keyToken(key);
    if (token.isEmpty())
        return {};
    const QString mods = modifierPrefix(modifiers);
    return mods.isEmpty() ? token : mods + QLatin1Char('+') + token;
}

void ActionRegistry::buildBindings()
{
    m_bindings.clear();
    for (const QString &platform : {QStringLiteral("windows"), QStringLiteral("macos"),
                                    QStringLiteral("linux")}) {
        for (const Action &action : actionTable()) {
            const QString spec = effectiveKeyFor(action.id, platform);
            if (spec.isEmpty())
                continue;
            m_bindings[platform][spec] = action.id;
        }
    }
}

QString ActionRegistry::keyToken(int key)
{
    if (key >= Qt::Key_A && key <= Qt::Key_Z)
        return QString(QChar(key));
    if (key >= Qt::Key_0 && key <= Qt::Key_9)
        return QString(QChar(key));
    if (key >= Qt::Key_F1 && key <= Qt::Key_F35)
        return QStringLiteral("F%1").arg(key - Qt::Key_F1 + 1);

    switch (key) {
    case Qt::Key_Space: return QStringLiteral("Space");
    case Qt::Key_Return: return QStringLiteral("Return");
    case Qt::Key_Enter: return QStringLiteral("Enter");
    case Qt::Key_Escape: return QStringLiteral("Escape");
    case Qt::Key_Tab: return QStringLiteral("Tab");
    case Qt::Key_Backspace: return QStringLiteral("Backspace");
    case Qt::Key_Up: return QStringLiteral("Up");
    case Qt::Key_Down: return QStringLiteral("Down");
    case Qt::Key_Left: return QStringLiteral("Left");
    case Qt::Key_Right: return QStringLiteral("Right");
    case Qt::Key_Home: return QStringLiteral("Home");
    case Qt::Key_End: return QStringLiteral("End");
    case Qt::Key_PageUp: return QStringLiteral("PageUp");
    case Qt::Key_PageDown: return QStringLiteral("PageDown");
    case Qt::Key_Period: return QStringLiteral(".");
    case Qt::Key_Comma: return QStringLiteral(",");
    case Qt::Key_Semicolon: return QStringLiteral(";");
    case Qt::Key_Apostrophe: return QStringLiteral("'");
    case Qt::Key_Slash: return QStringLiteral("/");
    case Qt::Key_Backslash: return QStringLiteral("\\");
    case Qt::Key_BracketLeft: return QStringLiteral("[");
    case Qt::Key_BracketRight: return QStringLiteral("]");
    case Qt::Key_Equal: return QStringLiteral("=");
    case Qt::Key_Minus: return QStringLiteral("-");
    case Qt::Key_Plus: return QStringLiteral("+");
    case Qt::Key_Less: return QStringLiteral("<");
    case Qt::Key_Greater: return QStringLiteral(">");
    // 键盘多媒体键（3.6.0）：外接键盘与部分笔记本把这排做成独立键，
    // 以前 keyToken 不认，改键流程按下去直接判空、预设也没法登记。
    case Qt::Key_MediaTogglePlayPause: return QStringLiteral("MediaTogglePlayPause");
    case Qt::Key_MediaPlay: return QStringLiteral("MediaPlay");
    case Qt::Key_MediaPause: return QStringLiteral("MediaPause");
    case Qt::Key_MediaStop: return QStringLiteral("MediaStop");
    case Qt::Key_MediaNext: return QStringLiteral("MediaNext");
    case Qt::Key_MediaPrevious: return QStringLiteral("MediaPrevious");
    case Qt::Key_MediaRecord: return QStringLiteral("MediaRecord");
    case Qt::Key_VolumeUp: return QStringLiteral("VolumeUp");
    case Qt::Key_VolumeDown: return QStringLiteral("VolumeDown");
    case Qt::Key_VolumeMute: return QStringLiteral("VolumeMute");
    default: return {};
    }
}

bool ActionRegistry::parseKeySpec(const QString &spec, int *key, int *modifiers)
{
    // "+" 本身是分隔符，单独作为键位时直接判定，避免被 split 吞掉。
    if (spec == QLatin1String("+")) {
        if (key) *key = Qt::Key_Plus;
        if (modifiers) *modifiers = 0;
        return true;
    }
    QStringList parts = spec.split(QLatin1Char('+'), Qt::SkipEmptyParts);
    if (parts.isEmpty())
        return false;
    int mods = 0;
    for (int i = 0; i < parts.size() - 1; ++i) {
        const QString part = parts.at(i);
        if (part == QLatin1String("Ctrl"))
            mods |= Qt::ControlModifier;
        else if (part == QLatin1String("Shift"))
            mods |= Qt::ShiftModifier;
        else if (part == QLatin1String("Alt"))
            mods |= Qt::AltModifier;
        else if (part == QLatin1String("Meta"))
            mods |= Qt::MetaModifier;
        else
            return false;
    }
    const QString token = parts.last();
    int code = 0;
    if (token.size() == 1 && token.at(0).isLetter())
        code = Qt::Key_A + (token.at(0).toUpper().unicode() - 'A');
    else if (token.size() == 1 && token.at(0).isDigit())
        code = Qt::Key_0 + (token.at(0).unicode() - '0');
    else if (token.startsWith(QLatin1Char('F')) && token.size() <= 4)
        code = Qt::Key_F1 + token.mid(1).toInt() - 1;
    else if (token == QLatin1String("Space"))
        code = Qt::Key_Space;
    else if (token == QLatin1String("Return"))
        code = Qt::Key_Return;
    else if (token == QLatin1String("Enter"))
        code = Qt::Key_Enter;
    else if (token == QLatin1String("Escape"))
        code = Qt::Key_Escape;
    else if (token == QLatin1String("Tab"))
        code = Qt::Key_Tab;
    else if (token == QLatin1String("Backspace"))
        code = Qt::Key_Backspace;
    else if (token == QLatin1String("Up"))
        code = Qt::Key_Up;
    else if (token == QLatin1String("Down"))
        code = Qt::Key_Down;
    else if (token == QLatin1String("Left"))
        code = Qt::Key_Left;
    else if (token == QLatin1String("Right"))
        code = Qt::Key_Right;
    else if (token == QLatin1String("Home"))
        code = Qt::Key_Home;
    else if (token == QLatin1String("End"))
        code = Qt::Key_End;
    else if (token == QLatin1String("PageUp"))
        code = Qt::Key_PageUp;
    else if (token == QLatin1String("PageDown"))
        code = Qt::Key_PageDown;
    else if (token == QLatin1String("."))
        code = Qt::Key_Period;
    else if (token == QLatin1String(","))
        code = Qt::Key_Comma;
    else if (token == QLatin1String(";"))
        code = Qt::Key_Semicolon;
    else if (token == QLatin1String("'"))
        code = Qt::Key_Apostrophe;
    else if (token == QLatin1String("/"))
        code = Qt::Key_Slash;
    else if (token == QLatin1String("\\"))
        code = Qt::Key_Backslash;
    else if (token == QLatin1String("["))
        code = Qt::Key_BracketLeft;
    else if (token == QLatin1String("]"))
        code = Qt::Key_BracketRight;
    else if (token == QLatin1String("="))
        code = Qt::Key_Equal;
    else if (token == QLatin1String("-"))
        code = Qt::Key_Minus;
    else if (token == QLatin1String("+"))
        code = Qt::Key_Plus;
    else if (token == QLatin1String("<"))
        code = Qt::Key_Less;
    else if (token == QLatin1String(">"))
        code = Qt::Key_Greater;
    // 多媒体键：与 keyToken 一一对应，两处漏一处就会出现「改了键但按下去没反应」。
    else if (token == QLatin1String("MediaTogglePlayPause"))
        code = Qt::Key_MediaTogglePlayPause;
    else if (token == QLatin1String("MediaPlay"))
        code = Qt::Key_MediaPlay;
    else if (token == QLatin1String("MediaPause"))
        code = Qt::Key_MediaPause;
    else if (token == QLatin1String("MediaStop"))
        code = Qt::Key_MediaStop;
    else if (token == QLatin1String("MediaNext"))
        code = Qt::Key_MediaNext;
    else if (token == QLatin1String("MediaPrevious"))
        code = Qt::Key_MediaPrevious;
    else if (token == QLatin1String("MediaRecord"))
        code = Qt::Key_MediaRecord;
    else if (token == QLatin1String("VolumeUp"))
        code = Qt::Key_VolumeUp;
    else if (token == QLatin1String("VolumeDown"))
        code = Qt::Key_VolumeDown;
    else if (token == QLatin1String("VolumeMute"))
        code = Qt::Key_VolumeMute;
    else
        return false;

    if (key)
        *key = code;
    if (modifiers)
        *modifiers = mods;
    return true;
}

QString ActionRegistry::actionForKey(int key, int modifiers, const QString &platform) const
{
    const QString mods = modifierPrefix(modifiers);
    const QString token = keyToken(key);
    if (token.isEmpty())
        return {};
    const QString spec = mods.isEmpty() ? token : mods + QLatin1Char('+') + token;
    const auto it = m_bindings.find(platform);
    if (it == m_bindings.end())
        return {};
    return it->second.count(spec) ? QString(it->second.at(spec)) : QString();
}

bool ActionRegistry::has(const QString &id) const
{
    for (const Action &action : actionTable()) {
        if (action.id == id)
            return true;
    }
    return false;
}

bool ActionRegistry::handleKey(int key, int modifiers)
{
    const QString id = actionForKey(key, modifiers, currentPlatform());
    if (id.isEmpty())
        return false;
    return dispatch(id, QVariant());
}

bool ActionRegistry::dispatch(const QString &id, const QVariant &value)
{
    if (!has(id))
        return false;
    emit dispatched(id, value);
    if (m_invoker)
        m_invoker(id, value);
    return true;
}

} // namespace palune
