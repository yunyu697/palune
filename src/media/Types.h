#pragma once

#include <QDateTime>
#include <QList>
#include <QString>
#include <QStringList>
#include <QUrl>

namespace palune {

// 规范模型（M1 只定结构，不接任何服务器）。字段命名与 ARCHITECTURE §8 对齐。
struct MediaItem {
    QString id;
    QString libraryId;
    QString name;
    QString seriesId;
    QString seriesName;
    QString type; // movie | episode
    int season = 0;
    int episode = 0;
    double durationSeconds = 0.0;
    double resumeSeconds = 0.0;
    bool played = false;
    QString container;
    QString mediaSourceId;
    QString videoCodec;
    QString audioCodec;
    QUrl streamUrl;
    QUrl posterUrl;
    QUrl backdropUrl;
    bool directPlayable = false;

    // 检索用的元数据（B4 / T-37）：服务器给什么就存什么，服务器没给的一律留空/0，
    // 不用文件名猜年份、也不从标题里抠演员——猜出来的筛选结果比筛不出来更坏。
    // 本地目录扫描只认得文件本身，因此本地条目这几项恒为空，界面按「未知」处理。
    QStringList genres;
    int year = 0;
    QStringList actors;       // 只留演员，导演/编剧不进这一列
    qint64 lastPlayedMs = 0;  // 最近一次观看（UTC 毫秒，0 = 从未看过）
};

struct UserState {
    QString itemId;
    double positionSeconds = 0.0;
    bool played = false;
    QDateTime lastPlayedAtUtc;
};

enum class PlaybackMode {
    DirectPlay,
    Remux,
    Transcode,
    FileFallback,
};

struct MediaCapability {
    bool auth = false;
    bool catalog = false;
    bool playback = false;
    bool progress = false;
    bool images = false;
    bool supportsHttps = false;
    QString serverVersion;
    QStringList audioCodecs;
    QStringList subtitleFormats;
};

} // namespace palune
