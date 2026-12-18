#include "media/WatchHistory.h"

#include "core/AppPaths.h"
#include "diag/Log.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <algorithm>

namespace palune {
namespace {

// 片尾不算「看完」的余量：片尾曲、字幕补丁、花絮都会留几十秒，
// 真看到 95% 就是看完了（Netflix 这类客户端也是这个口径）。
constexpr double kFinishedRatio = 0.95;
// 短于一分钟的片段（预告、片头）不用比例判，只看有没有播到 EOF。
constexpr double kFinishedMinDuration = 120.0;
// 低于这个秒数的位置视为「刚点开」，不建记录，免得列表里全是 1 秒的垃圾。
constexpr double kStartGrace = 3.0;
// 播放中最多 10 秒落一次盘：位置每秒都在动，每次都写 JSON 会把磁盘当草稿纸。
constexpr qint64 kWriteIntervalMs = 10000;
constexpr int kMaxEntries = 4000;

QString resolveDefaultFile()
{
    return AppPaths::configDir() + QStringLiteral("/watch-history.json");
}

} // namespace

WatchHistory::WatchHistory(QString filePath)
    : m_file(filePath.isEmpty() ? resolveDefaultFile() : std::move(filePath))
{
}

QString WatchHistory::normalizeKey(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty())
        return QString();
    // 网络地址没有本地文件，canonicalFilePath() 会返回空串，必须原样保留。
    if (trimmed.contains(QStringLiteral("://")))
        return trimmed;
    return QDir::fromNativeSeparators(QFileInfo(trimmed).absoluteFilePath());
}

bool WatchHistory::load(QString *error)
{
    m_records.clear();
    m_loaded = true;
    m_dirty = false;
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
    const QByteArray bytes = file.readAll();
    const QJsonDocument doc = QJsonDocument::fromJson(bytes);
    if (!doc.isObject()) {
        // 坏文件不能让播放器起不来：当作空历史，下一次写入会整份覆盖。
        Log::warn(QStringLiteral("观看历史无法解析，按空历史处理：%1").arg(m_file));
        return true;
    }
    const QJsonArray rows = doc.object().value(QStringLiteral("records")).toArray();
    for (const QJsonValue &value : rows) {
        const QJsonObject row = value.toObject();
        const QString key = row.value(QStringLiteral("path")).toString();
        if (key.isEmpty())
            continue;
        QVariantMap record;
        record.insert(QStringLiteral("seconds"), row.value(QStringLiteral("seconds")).toDouble());
        record.insert(QStringLiteral("duration"), row.value(QStringLiteral("duration")).toDouble());
        record.insert(QStringLiteral("finished"), row.value(QStringLiteral("finished")).toBool());
        record.insert(QStringLiteral("updated"),
                      static_cast<qint64>(row.value(QStringLiteral("updated")).toDouble()));
        m_records.insert(key, record);
    }
    return true;
}

void WatchHistory::ensureLoaded() const
{
    if (m_loaded)
        return;
    QString error;
    if (!const_cast<WatchHistory *>(this)->load(&error) && !error.isEmpty())
        Log::warn(QStringLiteral("观看历史读取失败：%1").arg(error));
}

bool WatchHistory::flush(QString *error)
{
    if (!m_dirty || m_file.isEmpty())
        return true;
    QDir().mkpath(QFileInfo(m_file).absolutePath());
    QJsonArray rows;
    for (auto it = m_records.cbegin(); it != m_records.cend(); ++it) {
        const QVariantMap record = it.value().toMap();
        QJsonObject row;
        row.insert(QStringLiteral("path"), it.key());
        row.insert(QStringLiteral("seconds"), record.value(QStringLiteral("seconds")).toDouble());
        row.insert(QStringLiteral("duration"), record.value(QStringLiteral("duration")).toDouble());
        row.insert(QStringLiteral("finished"), record.value(QStringLiteral("finished")).toBool());
        row.insert(QStringLiteral("updated"),
                   static_cast<double>(record.value(QStringLiteral("updated")).toLongLong()));
        rows.append(row);
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("records"), rows);

    QSaveFile file(m_file);
    if (!file.open(QIODevice::WriteOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Compact));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    m_dirty = false;
    m_lastWriteMs = QDateTime::currentMSecsSinceEpoch();
    return true;
}

bool WatchHistory::looksFinished(double position, double duration)
{
    if (duration <= 0.0 || position <= kStartGrace)
        return false;
    // 已经贴到片尾（最后 1.5 秒 / 2%）就算看完：EOF 事件并不总是能到——
    // 直播切片、网络流、keep-open 卡在最后一帧都可能没有 end-file，
    // 只认 EOF 会让「这一集看完了」永远落不下来。
    const double tail = std::max(1.5, duration * 0.02);
    if (position >= duration - tail)
        return true;
    // 长片留片尾曲余量：真看到 95% 就是看完了。
    if (duration < kFinishedMinDuration)
        return false;
    return position >= duration * kFinishedRatio;
}

void WatchHistory::record(const QString &path, double position, double duration)
{
    const QString key = normalizeKey(path);
    if (key.isEmpty() || position <= 0.0)
        return;
    ensureLoaded();

    const bool known = m_records.contains(key);
    if (!known && position < kStartGrace)
        return;

    QVariantMap record = m_records.value(key).toMap();
    const double previousSeconds = record.value(QStringLiteral("seconds")).toDouble();
    const double resolvedDuration =
        duration > 0.0 ? duration : record.value(QStringLiteral("duration")).toDouble();
    const bool wasFinished = record.value(QStringLiteral("finished")).toBool();

    // 重看：已经看完的条目又从头开始播，进度必须跟着新的一遍走，
    // 不然「看完了」会被永久钉死，用户重看第 1 集也永远只给第 2 集。
    const bool rewatching = wasFinished && position > kStartGrace;
    double seconds = rewatching ? position
                                : std::max(previousSeconds, position);
    bool finished = looksFinished(position, resolvedDuration);
    if (wasFinished && !rewatching)
        finished = true;

    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool changed = !known
                         || record.value(QStringLiteral("finished")).toBool() != finished
                         || qAbs(record.value(QStringLiteral("seconds")).toDouble() - seconds) > 0.5
                         || qAbs(record.value(QStringLiteral("duration")).toDouble()
                                 - resolvedDuration) > 0.5;
    if (!changed)
        return;

    record.insert(QStringLiteral("seconds"), seconds);
    record.insert(QStringLiteral("duration"), resolvedDuration);
    record.insert(QStringLiteral("finished"), finished);
    record.insert(QStringLiteral("updated"), now);
    m_records.insert(key, record);
    m_dirty = true;

    if (m_records.size() > kMaxEntries) {
        // 超上限按「最久没动过」淘汰，不按路径排序——名字没有时间含义。
        QList<QPair<qint64, QString>> order;
        order.reserve(m_records.size());
        for (auto it = m_records.cbegin(); it != m_records.cend(); ++it) {
            order.append({it.value().toMap().value(QStringLiteral("updated")).toLongLong(),
                          it.key()});
        }
        std::sort(order.begin(), order.end());
        const int drop = m_records.size() - kMaxEntries;
        for (int i = 0; i < drop; ++i)
            m_records.remove(order.at(i).second);
    }

    // 「看完了」是状态跃迁，不能等 10 秒节流：演到片尾后位置就不再变化，
    // 下一次 record() 可能永远不会来，进程被杀/崩溃时这条就丢了。
    if ((finished && !wasFinished) || now - m_lastWriteMs >= kWriteIntervalMs)
        flush();
}

void WatchHistory::markFinished(const QString &path)
{
    const QString key = normalizeKey(path);
    if (key.isEmpty())
        return;
    ensureLoaded();
    QVariantMap record = m_records.value(key).toMap();
    const double duration = record.value(QStringLiteral("duration")).toDouble();
    record.insert(QStringLiteral("finished"), true);
    record.insert(QStringLiteral("seconds"),
                  duration > 0.0 ? duration : record.value(QStringLiteral("seconds")).toDouble());
    record.insert(QStringLiteral("duration"), duration);
    record.insert(QStringLiteral("updated"), QDateTime::currentMSecsSinceEpoch());
    m_records.insert(key, record);
    m_dirty = true;
    flush();
}

void WatchHistory::forget(const QString &path)
{
    const QString key = normalizeKey(path);
    if (key.isEmpty())
        return;
    ensureLoaded();
    if (m_records.remove(key) > 0) {
        m_dirty = true;
        flush();
    }
}

void WatchHistory::clear()
{
    ensureLoaded();
    if (m_records.isEmpty())
        return;
    m_records.clear();
    m_dirty = true;
    flush();
}

QVariantMap WatchHistory::entry(const QString &path) const
{
    const QString key = normalizeKey(path);
    if (key.isEmpty())
        return {};
    ensureLoaded();
    return m_records.value(key).toMap();
}

double WatchHistory::resumeSeconds(const QString &path) const
{
    const QVariantMap record = entry(path);
    if (record.isEmpty() || record.value(QStringLiteral("finished")).toBool())
        return 0.0;
    return record.value(QStringLiteral("seconds")).toDouble();
}

bool WatchHistory::isFinished(const QString &path) const
{
    return entry(path).value(QStringLiteral("finished")).toBool();
}

int WatchHistory::count() const
{
    ensureLoaded();
    return m_records.size();
}

void WatchHistory::applyToEpisode(QVariantMap &episode, const QVariantMap &record)
{
    if (record.isEmpty())
        return;
    const bool finished = record.value(QStringLiteral("finished")).toBool();
    const double seconds = record.value(QStringLiteral("seconds")).toDouble();
    if (!finished && seconds <= kStartGrace)
        return;
    episode.insert(QStringLiteral("played"), finished);
    episode.insert(QStringLiteral("resumeSeconds"), finished ? 0.0 : seconds);
    // 留给界面判断「这一条是本机的进度，不是服务器回报的」。
    episode.insert(QStringLiteral("localProgress"), true);
}

} // namespace palune