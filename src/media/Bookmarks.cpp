#include "media/Bookmarks.h"

#include "diag/Log.h"

#include <QDateTime>
#include <QFile>
#include <QFileInfo>
#include <QHash>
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
    QString resolved = info.canonicalFilePath();
    if (resolved.isEmpty())
        resolved = info.absoluteFilePath();
    return resolved;
}

qint64 fileSize(const QString &path)
{
    if (path.contains(QStringLiteral("://")))
        return 0;
    return QFileInfo(path).size();
}

} // namespace

QString Bookmarks::keyFor(const QString &mediaPath)
{
    return canonical(mediaPath);
}

Bookmarks::Bookmarks(const QString &filePath)
    : m_file(filePath)
{
}

bool Bookmarks::load(QString *error)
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

bool Bookmarks::save(QString *error) const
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

bool Bookmarks::add(const QString &mediaPath, double seconds, const QString &label)
{
    const QString key = canonical(mediaPath);
    if (key.isEmpty() || seconds < 0)
        return false;
    const QString name = QFileInfo(mediaPath).fileName();
    const qint64 size = fileSize(mediaPath);
    const qint64 now = QDateTime::currentSecsSinceEpoch();

    int sameFileCount = 0;
    for (const Entry &e : m_entries) {
        if (e.media != key)
            continue;
        // 同一处反复按 B 不该堆出一串相差 0.3 秒的书签。
        if (qAbs(e.seconds - seconds) < kDuplicateWindow)
            return false;
        ++sameFileCount;
    }
    if (sameFileCount >= kMaxPerFile)
        return false;

    Entry entry;
    entry.media = key;
    entry.name = name;
    entry.size = size;
    entry.seconds = seconds;
    entry.label = label;
    entry.at = now;
    m_entries.append(entry);
    if (m_entries.size() > kMaxEntries)
        prune();
    return true;
}

bool Bookmarks::remove(const QString &mediaPath, int index)
{
    const QString key = canonical(mediaPath);
    if (key.isEmpty() || index < 0)
        return false;
    // items() 按时间排序返回，这里要按同一顺序找第 index 条再删原始行。
    QList<int> order;
    for (int i = 0; i < m_entries.size(); ++i) {
        if (m_entries.at(i).media == key)
            order.append(i);
    }
    std::sort(order.begin(), order.end(), [this](int a, int b) {
        return m_entries.at(a).seconds < m_entries.at(b).seconds;
    });
    if (index >= order.size())
        return false;
    m_entries.removeAt(order.at(index));
    return true;
}

QList<Bookmarks::Item> Bookmarks::items(const QString &mediaPath) const
{
    const QString key = canonical(mediaPath);
    const QString name = QFileInfo(mediaPath).fileName();
    const qint64 size = fileSize(mediaPath);

    QList<Item> result;
    for (const Entry &e : m_entries) {
        const bool sameFile = e.media == key
                              || (size > 0 && e.name == name && e.size == size);
        if (!sameFile)
            continue;
        Item item;
        item.seconds = e.seconds;
        item.label = e.label;
        result.append(item);
    }
    std::sort(result.begin(), result.end(),
              [](const Item &a, const Item &b) { return a.seconds < b.seconds; });
    return result;
}

int Bookmarks::count(const QString &mediaPath) const
{
    return items(mediaPath).size();
}

void Bookmarks::prune()
{
    // 单文件超上限：留最近的 40 条。全局超上限：按添加时间砍最老的。
    QHash<QString, int> perFile;
    for (int i = m_entries.size() - 1; i >= 0; --i) {
        const QString &key = m_entries.at(i).media;
        if (++perFile[key] > kMaxPerFile)
            m_entries.removeAt(i);
    }
    if (m_entries.size() <= kMaxEntries)
        return;
    std::sort(m_entries.begin(), m_entries.end(),
              [](const Entry &a, const Entry &b) { return a.at > b.at; });
    m_entries.resize(kMaxEntries);
}

QByteArray Bookmarks::toJson() const
{
    QJsonArray rows;
    for (const Entry &e : m_entries) {
        QJsonObject row;
        row.insert(QStringLiteral("media"), e.media);
        row.insert(QStringLiteral("name"), e.name);
        row.insert(QStringLiteral("size"), static_cast<double>(e.size));
        row.insert(QStringLiteral("seconds"), e.seconds);
        if (!e.label.isEmpty())
            row.insert(QStringLiteral("label"), e.label);
        row.insert(QStringLiteral("at"), static_cast<double>(e.at));
        rows.append(row);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("bookmarks"), rows);
    return QJsonDocument(root).toJson(QJsonDocument::Indented);
}

Bookmarks Bookmarks::fromJson(const QByteArray &json, const QString &filePath)
{
    Bookmarks store(filePath);
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject()) {
        Log::warn(QStringLiteral("书签文件解析失败，按空表处理：%1").arg(filePath));
        return store;
    }
    const QJsonArray rows = doc.object().value(QStringLiteral("bookmarks")).toArray();
    for (const QJsonValue &value : rows) {
        const QJsonObject row = value.toObject();
        Entry entry;
        entry.media = row.value(QStringLiteral("media")).toString();
        entry.name = row.value(QStringLiteral("name")).toString();
        entry.size = static_cast<qint64>(row.value(QStringLiteral("size")).toDouble());
        entry.seconds = row.value(QStringLiteral("seconds")).toDouble(-1);
        entry.label = row.value(QStringLiteral("label")).toString();
        entry.at = static_cast<qint64>(row.value(QStringLiteral("at")).toDouble());
        if (entry.media.isEmpty() || entry.seconds < 0)
            continue;
        store.m_entries.append(entry);
    }
    return store;
}

} // namespace palune