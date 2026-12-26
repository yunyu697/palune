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
#include "generated/ActionTable.inc"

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
        entry.insert(QStringLiteral("rank"), action.rank);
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
