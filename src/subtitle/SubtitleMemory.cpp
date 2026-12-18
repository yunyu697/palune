#include "subtitle/SubtitleMemory.h"

#include "diag/Log.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace palune {
namespace {

QString canonical(const QString &path)
{
    if (path.isEmpty())
        return QString();
    // 网络地址没有本地文件，canonicalFilePath() 会返回空串，必须原样保留。
    if (path.contains(QStringLiteral("://")))
        return path;
    const QFileInfo info(path);
    const QString resolved = info.canonicalFilePath();
    return resolved.isEmpty() ? info.absoluteFilePath() : resolved;
}

qint64 fileSize(const QString &path)
{
    if (path.contains(QStringLiteral("://")))
        return 0;
    return QFileInfo(path).size();
}

} // namespace

SubtitleMemory::SubtitleMemory(const QString &filePath)
    : m_file(filePath)
{
}

bool SubtitleMemory::load(QString *error)
{
    m_entries.clear();
    if (m_file.isEmpty())
        return true;
    QFile file(m_file);
    if (!file.exists())
        return true;
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    *this = fromJson(file.readAll(), m_file);
    prune();
    return true;
}

bool SubtitleMemory::save(QString *error) const
{
    if (m_file.isEmpty())
        return true;
    QSaveFile file(m_file);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(toJson());
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

QString SubtitleMemory::lookup(const QString &mediaPath)
{
    const QString key = canonical(mediaPath);
    if (key.isEmpty())
        return QString();

    const QString fileName = QFileInfo(mediaPath).fileName();
    const qint64 size = fileSize(mediaPath);

    int found = -1;
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).mediaPath == key) {
            found = i;
            break;
        }
    }
    // 路径没命中（搬过目录）：用「同名同大小」兜一层，命中即把路径改写成新位置。
    if (found < 0 && size > 0) {
        for (int i = 0; i < m_entries.size(); ++i) {
            const Entry &e = m_entries.at(i);
            if (e.fileName == fileName && e.size == size) {
                found = i;
                break;
            }
        }
    }
    if (found < 0)
        return QString();

    Entry &entry = m_entries[found];
    if (!QFileInfo::exists(entry.subtitlePath)) {
        // 字幕文件没了（用户清了缓存目录）：这条记录已经没有意义。
        m_entries.removeAt(found);
        return QString();
    }
    entry.at = QDateTime::currentSecsSinceEpoch();
    if (entry.mediaPath != key) {
        entry.mediaPath = key;
        entry.fileName = fileName;
        entry.size = size;
    }
    return entry.subtitlePath;
}

bool SubtitleMemory::bind(const QString &mediaPath, const QString &subtitlePath,
                          const QString &language)
{
    const QString key = canonical(mediaPath);
    const QString sub = canonical(subtitlePath);
    if (key.isEmpty() || sub.isEmpty())
        return false;

    const QString fileName = QFileInfo(mediaPath).fileName();
    const qint64 size = fileSize(mediaPath);
    const qint64 now = QDateTime::currentSecsSinceEpoch();

    for (int i = 0; i < m_entries.size(); ++i) {
        Entry &e = m_entries[i];
        const bool sameMedia = e.mediaPath == key
                               || (size > 0 && e.fileName == fileName && e.size == size);
        if (!sameMedia)
            continue;
        const bool changed = e.mediaPath != key || e.subtitlePath != sub || e.size != size
                             || (!language.isEmpty() && e.language != language);
        // 只是「又看了一遍同一部片」时时间戳会变，这种变化不值得刷磁盘，保留原值。
        const qint64 previousAt = changed ? now : e.at;
        e.mediaPath = key;
        e.fileName = fileName;
        e.size = size;
        e.subtitlePath = sub;
        e.language = language.isEmpty() ? e.language : language;
        e.at = previousAt;
        return changed;
    }

    Entry entry;
    entry.mediaPath = key;
    entry.fileName = fileName;
    entry.size = size;
    entry.subtitlePath = sub;
    entry.language = language;
    entry.at = now;
    m_entries.append(entry);
    // 每条都全校验一次代价太大（500 条就是 500 次 stat），只在上限附近才收敛。
    if (m_entries.size() > kMaxEntries)
        prune();
    return true;
}

void SubtitleMemory::prune()
{
    for (int i = m_entries.size() - 1; i >= 0; --i) {
        if (!QFileInfo::exists(m_entries.at(i).subtitlePath))
            m_entries.removeAt(i);
    }
    if (m_entries.size() <= kMaxEntries)
        return;
    std::sort(m_entries.begin(), m_entries.end(),
              [](const Entry &a, const Entry &b) { return a.at > b.at; });
    m_entries.resize(kMaxEntries);
}

QByteArray SubtitleMemory::toJson() const
{
    QJsonArray rows;
    for (const Entry &e : m_entries) {
        QJsonObject row;
        row.insert(QStringLiteral("media"), e.mediaPath);
        row.insert(QStringLiteral("name"), e.fileName);
        row.insert(QStringLiteral("size"), e.size);
        row.insert(QStringLiteral("subtitle"), e.subtitlePath);
        if (!e.language.isEmpty())
            row.insert(QStringLiteral("language"), e.language);
        row.insert(QStringLiteral("at"), e.at);
        rows.append(row);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("bindings"), rows);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

SubtitleMemory SubtitleMemory::fromJson(const QByteArray &json, const QString &filePath)
{
    SubtitleMemory memory(filePath);
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject())
        return memory;
    const QJsonArray rows = doc.object().value(QStringLiteral("bindings")).toArray();
    for (const QJsonValue &value : rows) {
        const QJsonObject row = value.toObject();
        Entry entry;
        entry.mediaPath = row.value(QStringLiteral("media")).toString();
        entry.fileName = row.value(QStringLiteral("name")).toString();
        entry.size = static_cast<qint64>(row.value(QStringLiteral("size")).toDouble());
        entry.subtitlePath = row.value(QStringLiteral("subtitle")).toString();
        entry.language = row.value(QStringLiteral("language")).toString();
        entry.at = static_cast<qint64>(row.value(QStringLiteral("at")).toDouble());
        if (entry.mediaPath.isEmpty() || entry.subtitlePath.isEmpty())
            continue;
        memory.m_entries.append(entry);
    }
    return memory;
}

} // namespace palune