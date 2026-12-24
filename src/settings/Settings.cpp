#include "settings/Settings.h"

#include "core/AppPaths.h"
#include "diag/Log.h"
#include "settings/Toml.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

namespace palune {

namespace {
const QString kTheme = QStringLiteral("ui.theme");
const QString kLogLevel = QStringLiteral("diag.logLevel");
const QString kWinX = QStringLiteral("window.x");
const QString kWinY = QStringLiteral("window.y");
const QString kWinW = QStringLiteral("window.width");
const QString kWinH = QStringLiteral("window.height");
const QString kWinMax = QStringLiteral("window.maximized");
const QString kRecent = QStringLiteral("files.recent");
const QString kHistoryEnabled = QStringLiteral("history.enabled");
const QString kHistoryExcludes = QStringLiteral("history.excludes");
const QString kResumePrefix = QStringLiteral("resume.");

QString defaultTheme()
{
    // 缺省主题：A（回退目标，静态检查与单测依赖这个约定）。
    return QStringLiteral("A");
}
} // namespace

Settings::Settings(QString path)
    : m_path(path.isEmpty() ? AppPaths::settingsFile() : std::move(path))
{
}

bool Settings::load(QString *error)
{
    m_values.clear();
    m_firstRun = true;
    m_parseFailed = false;
    QFile file(m_path);
    if (!file.exists()) {
        m_firstRun = true;
        if (error) *error = QString();
        return true;
    }
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_parseFailed = true;
        if (error) *error = QStringLiteral("无法读取 %1：%2").arg(m_path, file.errorString());
        return false;
    }
    QString parseError;
    const QVariantMap parsed = Toml::parse(QString::fromUtf8(file.readAll()), &parseError);
    file.close();
    if (!parseError.isEmpty()) {
        m_parseFailed = true;
        if (error) *error = QStringLiteral("settings.toml 解析失败：%1").arg(parseError);
        return false;
    }
    m_values = parsed;
    m_firstRun = false;
    if (error) *error = QString();
    return true;
}

bool Settings::save(QString *error)
{
    QDir().mkpath(QFileInfo(m_path).absolutePath());
    QString text = QStringLiteral("# Palune 配置文件（M1 起格式冻结，未知键会保留）\n");
    text += Toml::serialize(m_values);
    // 原子写：先写临时文件再替换，避免断电/崩溃留下半份配置。
    QSaveFile file(m_path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) *error = QStringLiteral("无法写入 %1：%2").arg(m_path, file.errorString());
        return false;
    }
    file.write(text.toUtf8());
    if (!file.commit()) {
        if (error) *error = QStringLiteral("保存失败：%1").arg(file.errorString());
        return false;
    }
    m_firstRun = false;
    return true;
}

QVariant Settings::value(const QString &key, const QVariant &fallback) const
{
    auto it = m_values.constFind(key);
    return it == m_values.constEnd() ? fallback : it.value();
}

void Settings::setValue(const QString &key, const QVariant &value)
{
    m_values.insert(key, value);
}

void Settings::removeValue(const QString &key)
{
    m_values.remove(key);
}

QString Settings::rawTheme() const
{
    return value(kTheme).toString();
}

bool Settings::setTheme(const QString &themeId)
{
    const QString current = rawTheme();
    setValue(kTheme, themeId);
    return current != themeId;
}

QString Settings::rawLogLevel() const
{
    return value(kLogLevel, QStringLiteral("info")).toString();
}

bool Settings::hasWindowGeometry() const
{
    return value(kWinW).toInt() > 0 && value(kWinH).toInt() > 0;
}

QRect Settings::windowGeometry() const
{
    return QRect(value(kWinX).toInt(), value(kWinY).toInt(),
                 value(kWinW).toInt(), value(kWinH).toInt());
}

void Settings::setWindowGeometry(const QRect &rect)
{
    setValue(kWinX, rect.x());
    setValue(kWinY, rect.y());
    setValue(kWinW, rect.width());
    setValue(kWinH, rect.height());
}

void Settings::setWindowMaximized(bool maximized)
{
    setValue(kWinMax, maximized);
}

bool Settings::windowMaximized() const
{
    return value(kWinMax, false).toBool();
}

QStringList Settings::recentFiles() const
{
    return value(kRecent).toStringList();
}

void Settings::addRecentFile(const QString &path, int limit)
{
    if (path.isEmpty())
        return;
    QStringList files = recentFiles();
    files.removeAll(path);
    files.prepend(path);
    while (files.size() > qMax(1, limit))
        files.removeLast();
    setValue(kRecent, files);
}

void Settings::removeRecentFile(const QString &path)
{
    if (path.isEmpty())
        return;
    QStringList files = recentFiles();
    if (files.removeAll(path) > 0)
        setValue(kRecent, files);
}

void Settings::clearRecentFiles()
{
    setValue(kRecent, QStringList());
}

bool Settings::historyEnabled() const
{
    // 缺键即开：老配置升上来时不该突然不再记历史（用户没关过它）。
    return value(kHistoryEnabled, true).toBool();
}

void Settings::setHistoryEnabled(bool enabled)
{
    setValue(kHistoryEnabled, enabled);
}

QStringList Settings::historyExcludes() const
{
    QStringList dirs;
    for (const QString &raw : value(kHistoryExcludes).toStringList()) {
        const QString dir = raw.trimmed();
        if (!dir.isEmpty() && !dirs.contains(dir))
            dirs << dir;
    }
    return dirs;
}

void Settings::setHistoryExcludes(const QStringList &dirs)
{
    setValue(kHistoryExcludes, dirs);
}

bool Settings::historyAllowed(const QString &path) const
{
    if (!historyEnabled() || path.isEmpty())
        return false;
    // 排除目录是本地文件系统上的概念；服务器地址没有目录树，交给总开关管。
    if (path.contains(QStringLiteral("://")))
        return true;
    const QString target = QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath());
    if (target.isEmpty())
        return true;
    for (const QString &raw : historyExcludes()) {
        // 排除项与待判路径必须用同一套归一（absoluteFilePath）：只做分隔符转换时，
        // 相对路径或跨平台迁移过来的配置项会停在另一个坐标系里，比较永远不成立。
        QString dir = QDir::fromNativeSeparators(QFileInfo(raw).absoluteFilePath());
        while (dir.size() > 1 && dir.endsWith(QLatin1Char('/')))
            dir.chop(1);
        if (dir.isEmpty())
            continue;
        if (target.compare(dir, Qt::CaseInsensitive) == 0)
            return false;
        const QString prefix = dir + QLatin1Char('/');
        if (target.startsWith(prefix, Qt::CaseInsensitive))
            return false;
    }
    return true;
}

void Settings::clearResumePositions()
{
    // m_values 是扁平键表（"resume.<sha1>"），序列化时才摊成 [resume] 表；
    // 先收键再删，别在遍历里改容器。
    QStringList keys;
    for (auto it = m_values.constBegin(); it != m_values.constEnd(); ++it) {
        if (it.key().startsWith(kResumePrefix))
            keys << it.key();
    }
    for (const QString &key : keys)
        m_values.remove(key);
}

qint64 Settings::coverCacheMaxBytes()
{
    // 一张 320 宽的 jpg 约 20–40 KB，200 MB 够存几千部片的首帧。
    // 上限不进设置页：它是缓存，用户只需要看到占用、需要时能清掉。
    return qint64(200) * 1024 * 1024;
}

int Settings::pruneCoverCacheIn(const QString &dir, qint64 maxBytes)
{
    QDir d(dir);
    if (!d.exists() || maxBytes < 0)
        return 0;
    // 只认 *.jpg：同一目录将来若混进别的文件，不该被缓存淘汰顺手删掉。
    const QFileInfoList files = d.entryInfoList(QStringList{QStringLiteral("*.jpg")}, QDir::Files,
                                                QDir::Time | QDir::Reversed);
    qint64 total = 0;
    for (const QFileInfo &info : files)
        total += info.size();
    // QDir::Time 是「最近修改在前」，配 Reversed 后最旧在前：先淘汰最久没被写过的。
    int removed = 0;
    for (const QFileInfo &info : files) {
        if (total <= maxBytes)
            break;
        const qint64 size = info.size();
        if (QFile::remove(info.absoluteFilePath())) {
            total -= size;
            ++removed;
        }
    }
    return removed;
}

int Settings::pruneCoverCache() const
{
    const int removed = pruneCoverCacheIn(
        AppPaths::configDir() + QStringLiteral("/thumbs"), coverCacheMaxBytes());
    if (removed > 0)
        Log::info(QStringLiteral("播放封面缓存超上限：按最旧优先清理 %1 张").arg(removed));
    return removed;
}

int Settings::clearCoverCache() const
{
    QDir d(AppPaths::configDir() + QStringLiteral("/thumbs"));
    if (!d.exists())
        return 0;
    int removed = 0;
    const QFileInfoList files = d.entryInfoList(QDir::Files);
    for (const QFileInfo &info : files) {
        if (QFile::remove(info.absoluteFilePath()))
            ++removed;
    }
    if (removed > 0)
        Log::info(QStringLiteral("播放封面缓存：已清空 %1 张").arg(removed));
    return removed;
}

int Settings::panelWidth(const QString &themeId) const
{
    const int width = value(QStringLiteral("ui.layout.%1.panelWidth").arg(themeId)).toInt();
    return width > 0 ? width : 320;
}

void Settings::setPanelWidth(const QString &themeId, int width)
{
    setValue(QStringLiteral("ui.layout.%1.panelWidth").arg(themeId), qMax(0, width));
}

double Settings::resumePosition(const QString &path) const
{
    if (path.isEmpty())
        return 0.0;
    // 调用方可能传 Windows 原生分隔符（--open）或 QUrl 的正斜杠路径，统一归一化后再哈希。
    const QString normalized = QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath());
    const QString id = QString::fromLatin1(
        QCryptographicHash::hash(normalized.toUtf8(), QCryptographicHash::Sha1).toHex());
    // 序列化时 "resume.<id>" 会写成 [resume] 表；解析后键又拼回扁平形式。
    return value(QStringLiteral("resume.") + id).toDouble();
}

void Settings::setResumePosition(const QString &path, double seconds)
{
    if (path.isEmpty() || seconds <= 0.0)
        return;
    const QString normalized = QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath());
    const QString id = QString::fromLatin1(
        QCryptographicHash::hash(normalized.toUtf8(), QCryptographicHash::Sha1).toHex());
    setValue(QStringLiteral("resume.") + id, seconds);
}

} // namespace palune
