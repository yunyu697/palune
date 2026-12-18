#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace palune {

// 本地观看历史（configDir/watch-history.json）。
//
// 为什么要有它：续播位置（settings.toml 的 resume.<sha1>）只回答「上次停在第几秒」，
// 回答不了「这一集看完了没有」。剧集续播要靠「已看完」才能推到下一集，而服务器那份
// userData.Played / viewCount 在纯本地播放时根本不存在——没有这份历史，用户把一集
// 演到黑屏，钻取层还是只会说「接着看」。
//
// 一行记录 = 一个路径的 {seconds, duration, finished, updated}；路径一律先归一化
// （本地文件转绝对路径 + 正斜杠，网络地址原样保留），服务器地址由调用方先过
// MediaLibraryService::canonicalPersistUrl，保证 token 不会落到磁盘上。
class WatchHistory
{
public:
    explicit WatchHistory(QString filePath = QString());

    QString path() const { return m_file; }
    bool load(QString *error = nullptr);
    // 有改动才写盘；节流在 record() 内部（默认 10 秒一次）。
    bool flush(QString *error = nullptr);

    // 播放中周期调用：更新位置，够到片尾阈值就自动算「已看完」。
    void record(const QString &path, double position, double duration);
    // 播放到 EOF：不依赖时长阈值（短片、片尾花絮也要算看完）。
    void markFinished(const QString &path);
    void forget(const QString &path);
    void clear();

    QVariantMap entry(const QString &path) const; // 空表 = 没有记录
    double resumeSeconds(const QString &path) const;
    bool isFinished(const QString &path) const;
    int count() const;

    static QString normalizeKey(const QString &path);
    static bool looksFinished(double position, double duration);
    // 把本地记录盖到一条剧集条目上（本地优先于服务器：这台机器才是用户真在看的地方）。
    static void applyToEpisode(QVariantMap &episode, const QVariantMap &record);

private:
    void ensureLoaded() const;

    QString m_file;
    mutable QVariantMap m_records;
    mutable bool m_loaded = false;
    mutable bool m_dirty = false;
    qint64 m_lastWriteMs = 0;
};

} // namespace palune