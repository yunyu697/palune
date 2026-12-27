#include "media/JellyfinAdapter.h"

#include "media/MediaServerHttp.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QUrlQuery>

namespace palune {
namespace {

QString kindId(MediaServerAdapter::Kind kind)
{
    switch (kind) {
    case MediaServerAdapter::Kind::Jellyfin:
        return QStringLiteral("jellyfin");
    case MediaServerAdapter::Kind::Emby:
        return QStringLiteral("emby");
    case MediaServerAdapter::Kind::ZhiSpace:
        return QStringLiteral("zhispace");
    case MediaServerAdapter::Kind::FeiNiu:
        return QStringLiteral("feiniu");
    case MediaServerAdapter::Kind::OtherJellyfin:
        return QStringLiteral("jellyfin-compat");
    case MediaServerAdapter::Kind::Plex:
        return QStringLiteral("plex");
    }
    return QStringLiteral("jellyfin");
}

QString joinUrl(const QUrl &base, const QString &path)
{
    return base.toString() + path;
}

double ticksToSeconds(qint64 ticks)
{
    return static_cast<double>(ticks) / 10000000.0;
}

QString firstMediaSourceId(const QJsonObject &item)
{
    const QJsonArray sources = item.value(QLatin1String("MediaSources")).toArray();
    if (sources.isEmpty())
        return {};
    return sources.first().toObject().value(QLatin1String("Id")).toString();
}

// 服务器时间戳转 UTC 毫秒。.NET 的 ISO 时间带 7 位小数秒（2026-12-26T10:00:00.1234567Z），
// Qt 的 ISODateWithMs 只认 3 位，直接喂进去会 isValid()==false 而静默丢成 0——
// 「最近观看」全变 0 后按时间排序就成了随机顺序，所以这里先把小数截到毫秒。
qint64 isoToMs(const QString &value)
{
    if (value.isEmpty())
        return 0;
    QString text = value;
    const int dot = text.indexOf(QLatin1Char('.'));
    if (dot >= 0) {
        int end = dot + 1;
        while (end < text.size() && text.at(end).isDigit())
            ++end;
        if (end - dot - 1 > 3)
            text = text.left(dot + 4) + text.mid(end);
    }
    const QDateTime dt = QDateTime::fromString(text, Qt::ISODateWithMs);
    if (dt.isValid())
        return dt.toMSecsSinceEpoch();
    return QDateTime::fromString(text, Qt::ISODate).toMSecsSinceEpoch();
}

// 演员只收前 kMaxActors 位：列表里塞满配角等于没有筛选。
constexpr int kMaxActors = 3;

void readGenres(const QJsonObject &obj, QStringList *out)
{
    for (const auto &value : obj.value(QLatin1String("Genres")).toArray()) {
        const QString genre = value.toString();
        if (!genre.isEmpty() && !out->contains(genre))
            out->append(genre);
    }
}

void readActors(const QJsonObject &obj, QStringList *out)
{
    for (const auto &value : obj.value(QLatin1String("People")).toArray()) {
        const QJsonObject person = value.toObject();
        if (person.value(QLatin1String("Type")).toString() != QLatin1String("Actor"))
            continue;
        const QString name = person.value(QLatin1String("Name")).toString();
        if (name.isEmpty() || out->contains(name))
            continue;
        out->append(name);
        if (out->size() >= kMaxActors)
            break;
    }
}

} // namespace

JellyfinAdapter::JellyfinAdapter(Kind kind, QUrl baseUrl)
    : m_kind(kind)
    , m_base(std::move(baseUrl))
{
}

MediaServerAdapter::Kind JellyfinAdapter::kind() const
{
    return m_kind;
}

QString JellyfinAdapter::id() const
{
    return kindId(m_kind);
}

QString JellyfinAdapter::displayName() const
{
    switch (m_kind) {
    case Kind::Emby:
        return QStringLiteral("Emby");
    case Kind::ZhiSpace:
        return QStringLiteral("极空间（Jellyfin 协议）");
    case Kind::FeiNiu:
        return QStringLiteral("飞牛（Jellyfin 协议）");
    case Kind::OtherJellyfin:
        return QStringLiteral("其他 Jellyfin（极空间/飞牛）");
    case Kind::Jellyfin:
    case Kind::Plex:
        break;
    }
    return QStringLiteral("Jellyfin");
}

QString JellyfinAdapter::deviceId() const
{
    // 稳定设备标识：同一安装固定，服务端据此区分会话。
    return QStringLiteral("palune-desktop-1");
}

QByteArray JellyfinAdapter::authHeader() const
{
    const QString value = QStringLiteral(
                              "MediaBrowser Client=\"Palune\", Device=\"Windows\", "
                              "DeviceId=\"%1\", Version=\"1.0.0\"")
                              .arg(deviceId());
    return value.toUtf8();
}

void JellyfinAdapter::restoreSession(const QUrl &baseUrl, const QString &userId,
                                     const QString &token)
{
    m_base = baseUrl;
    m_userId = userId;
    m_token = token;
    m_caps.auth = !token.isEmpty();
    m_caps.catalog = m_caps.auth;
    m_caps.playback = m_caps.auth;
    m_caps.progress = m_caps.auth;
    m_caps.images = m_caps.auth;
    m_caps.supportsHttps = baseUrl.scheme() == QLatin1String("https");
}

MediaServerAdapter::AuthResult JellyfinAdapter::authenticate(const QUrl &baseUrl,
                                                             const QString &user,
                                                             const QString &secret)
{
    AuthResult out;
    QString urlError;
    const QUrl base = http::normalizeBase(baseUrl.toString(), &urlError);
    if (base.isEmpty()) {
        out.error = urlError;
        return out;
    }

    const QJsonObject payload{{QStringLiteral("Username"), user},
                              {QStringLiteral("Pw"), secret}};
    const http::Headers headers{
        {"Content-Type", "application/json"},
        {"X-Emby-Authorization", authHeader()},
    };
    const auto resp = http::request("POST", QUrl(joinUrl(base, QStringLiteral("/Users/AuthenticateByName"))),
                                    headers, QJsonDocument(payload).toJson(QJsonDocument::Compact));
    if (!resp.ok()) {
        // 有 HTTP 状态码就是服务器答复了（401/403 → 认证失败）；状态为 0 表示传输层
        // 根本没连上，交给设置页显示「不可达」。
        if (resp.status > 0) {
            out.error = QStringLiteral("认证失败（HTTP %1）").arg(resp.status);
            if (!resp.error.isEmpty())
                out.error += QStringLiteral("：%1").arg(resp.error);
        } else {
            out.error = resp.error.isEmpty() ? QStringLiteral("无法连接服务器") : resp.error;
        }
        return out;
    }

    const QJsonObject root = QJsonDocument::fromJson(resp.body).object();
    const QString token = root.value(QLatin1String("AccessToken")).toString();
    const QString userId = root.value(QLatin1String("User")).toObject()
                               .value(QLatin1String("Id")).toString();
    if (token.isEmpty() || userId.isEmpty()) {
        out.error = QStringLiteral("认证响应缺少 AccessToken/UserId");
        return out;
    }

    m_base = base;
    m_userId = userId;
    m_token = token;

    probeCapabilities(base, token);

    out.ok = true;
    out.userId = userId;
    out.token = token;
    return out;
}

void JellyfinAdapter::probeCapabilities(const QUrl &base, const QString &token)
{
    // 能力探测：/System/Info 需要鉴权，失败再退回 /System/Info/Public；失败不影响登录。
    QString version;
    const http::Headers authed{
        {"X-Emby-Authorization", authHeader()},
        {"X-Emby-Token", token.toUtf8()},
    };
    const auto info = http::request("GET", QUrl(joinUrl(base, QStringLiteral("/System/Info"))),
                                    authed);
    if (info.ok())
        version = QJsonDocument::fromJson(info.body).object()
                      .value(QLatin1String("Version")).toString();
    else {
        const auto pub = http::request(
            "GET", QUrl(joinUrl(base, QStringLiteral("/System/Info/Public"))));
        if (pub.ok())
            version = QJsonDocument::fromJson(pub.body).object()
                          .value(QLatin1String("Version")).toString();
    }

    m_caps.auth = true;
    m_caps.catalog = true;
    m_caps.playback = true;
    m_caps.progress = true;
    m_caps.images = true;
    m_caps.supportsHttps = base.scheme() == QLatin1String("https");
    m_caps.serverVersion = version;
    m_caps.audioCodecs = {QStringLiteral("aac"), QStringLiteral("ac3"),
                          QStringLiteral("eac3"), QStringLiteral("flac"),
                          QStringLiteral("dts")};
    m_caps.subtitleFormats = {QStringLiteral("srt"), QStringLiteral("ass"),
                              QStringLiteral("pgs")};
}

MediaServerAdapter::AuthResult JellyfinAdapter::authenticateWithApiKey(const QUrl &baseUrl,
                                                                       const QString &apiKey)
{
    AuthResult out;
    QString urlError;
    const QUrl base = http::normalizeBase(baseUrl.toString(), &urlError);
    if (base.isEmpty()) {
        out.error = urlError;
        return out;
    }
    const QString key = apiKey.trimmed();
    if (key.isEmpty()) {
        out.error = QStringLiteral("API Key 为空");
        return out;
    }

    const http::Headers headers{
        {"X-Emby-Authorization", authHeader()},
        {"X-Emby-Token", key.toUtf8()},
    };
    const auto me = http::request("GET", QUrl(joinUrl(base, QStringLiteral("/Users/Me"))),
                                  headers);
    if (!me.ok()) {
        if (me.status > 0) {
            out.error = QStringLiteral("认证失败（HTTP %1）").arg(me.status);
            if (!me.error.isEmpty())
                out.error += QStringLiteral("：%1").arg(me.error);
        } else {
            out.error = me.error.isEmpty() ? QStringLiteral("无法连接服务器") : me.error;
        }
        return out;
    }
    const QString userId = QJsonDocument::fromJson(me.body).object()
                               .value(QLatin1String("Id")).toString();
    if (userId.isEmpty()) {
        out.error = QStringLiteral("API Key 响应缺少 UserId");
        return out;
    }

    m_base = base;
    m_userId = userId;
    m_token = key;
    probeCapabilities(base, key);

    out.ok = true;
    out.userId = userId;
    out.token = key;
    return out;
}

QList<MediaServerAdapter::Library> JellyfinAdapter::fetchLibraries()
{
    QList<Library> libraries;
    if (m_token.isEmpty() || m_userId.isEmpty())
        return libraries;

    const QUrl url(joinUrl(m_base, QStringLiteral("/Users/%1/Views").arg(m_userId)));
    const http::Headers headers{{"X-Emby-Token", m_token.toUtf8()}};
    const auto resp = http::request("GET", url, headers);
    if (!resp.ok())
        return libraries;

    const QJsonArray items =
        QJsonDocument::fromJson(resp.body).object().value(QLatin1String("Items")).toArray();
    for (const auto &value : items) {
        const QJsonObject obj = value.toObject();
        const QString id = obj.value(QLatin1String("Id")).toString();
        const QString name = obj.value(QLatin1String("Name")).toString();
        if (!id.isEmpty() && !name.isEmpty())
            libraries.append(Library{id, name});
    }
    return libraries;
}

MediaServerAdapter::CatalogPage JellyfinAdapter::fetchItems(const QString &libraryId,
                                                            int offset, int limit)
{
    CatalogPage page;
    if (m_token.isEmpty() || m_userId.isEmpty()) {
        page.error = QStringLiteral("尚未登录");
        return page;
    }

    QUrl url(joinUrl(m_base, QStringLiteral("/Users/%1/Items").arg(m_userId)));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("Recursive"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("IncludeItemTypes"),
                   QStringLiteral("Movie,Episode"));
    q.addQueryItem(QStringLiteral("Fields"),
                   QStringLiteral("PrimaryImageAspectRatio,MediaSources,RunTimeTicks,"
                                  "SeriesId,SeriesName,SeriesPrimaryImageTag,IndexNumber,"
                                  "ParentIndexNumber,UserData,Genres,ProductionYear,People"));
    q.addQueryItem(QStringLiteral("ImageTypeLimit"), QStringLiteral("1"));
    q.addQueryItem(QStringLiteral("EnableImageTypes"), QStringLiteral("Primary"));
    q.addQueryItem(QStringLiteral("SortBy"), QStringLiteral("SortName"));
    q.addQueryItem(QStringLiteral("SortOrder"), QStringLiteral("Ascending"));
    q.addQueryItem(QStringLiteral("Limit"), QString::number(qMax(1, limit)));
    q.addQueryItem(QStringLiteral("StartIndex"), QString::number(qMax(0, offset)));
    if (!libraryId.isEmpty())
        q.addQueryItem(QStringLiteral("ParentId"), libraryId);
    url.setQuery(q);

    const http::Headers headers{{"X-Emby-Token", m_token.toUtf8()}};
    const auto resp = http::request("GET", url, headers);
    if (!resp.ok()) {
        page.error = resp.error.isEmpty()
                         ? QStringLiteral("拉取媒体库失败（HTTP %1）").arg(resp.status)
                         : resp.error;
        return page;
    }

    const QJsonObject root = QJsonDocument::fromJson(resp.body).object();
    const QJsonArray items = root.value(QLatin1String("Items")).toArray();
    for (const auto &value : items) {
        const QJsonObject obj = value.toObject();
        const QString type = obj.value(QLatin1String("Type")).toString();
        if (type != QLatin1String("Movie") && type != QLatin1String("Episode"))
            continue;

        MediaItem item;
        item.id = obj.value(QLatin1String("Id")).toString();
        item.libraryId = libraryId;
        item.name = obj.value(QLatin1String("Name")).toString();
        item.seriesId = obj.value(QLatin1String("SeriesId")).toString();
        item.seriesName = obj.value(QLatin1String("SeriesName")).toString();
        item.type = type == QLatin1String("Movie") ? QStringLiteral("movie")
                                                   : QStringLiteral("episode");
        item.season = obj.value(QLatin1String("ParentIndexNumber")).toInt();
        item.episode = obj.value(QLatin1String("IndexNumber")).toInt();
        item.durationSeconds =
            ticksToSeconds(static_cast<qint64>(obj.value(QLatin1String("RunTimeTicks"))
                                                   .toDouble()));
        const QJsonObject userData = obj.value(QLatin1String("UserData")).toObject();
        item.resumeSeconds =
            ticksToSeconds(static_cast<qint64>(userData.value(QLatin1String("PlaybackPositionTicks"))
                                                   .toDouble()));
        item.played = userData.value(QLatin1String("Played")).toBool();
        // 检索元数据：服务器给就给，没给就留空（不猜文件名里的年份/演员）。
        readGenres(obj, &item.genres);
        item.year = obj.value(QLatin1String("ProductionYear")).toInt();
        readActors(obj, &item.actors);
        item.lastPlayedMs =
            isoToMs(userData.value(QLatin1String("LastPlayedDate")).toString());
        const QJsonObject source =
            obj.value(QLatin1String("MediaSources")).toArray().first().toObject();
        item.container = source.value(QLatin1String("Container")).toString();
        item.mediaSourceId = source.value(QLatin1String("Id")).toString();
        for (const auto &stream : source.value(QLatin1String("MediaStreams")).toArray()) {
            const QJsonObject s = stream.toObject();
            const QString streamType = s.value(QLatin1String("Type")).toString();
            if (streamType == QLatin1String("Video") && item.videoCodec.isEmpty())
                item.videoCodec = s.value(QLatin1String("Codec")).toString();
            else if (streamType == QLatin1String("Audio") && item.audioCodec.isEmpty())
                item.audioCodec = s.value(QLatin1String("Codec")).toString();
        }
        item.directPlayable = source.value(QLatin1String("SupportsDirectPlay")).toBool(true);
        // 封面和流一样需要鉴权；token 只放在内存 URL 里，QML 不持久化海报地址。
        // 剧集优先用 Series 主图：Episodes 自带的 Primary 只是单集截图。
        QString posterItemId = item.id;
        QString posterTag;
        if (!item.seriesId.isEmpty()) {
            posterItemId = item.seriesId;
            posterTag = obj.value(QLatin1String("SeriesPrimaryImageTag")).toString();
        }
        QString posterPath =
            QStringLiteral("/Items/%1/Images/Primary?maxHeight=480&quality=90&api_key=%2")
                .arg(posterItemId, m_token);
        if (!posterTag.isEmpty())
            posterPath += QStringLiteral("&tag=%1").arg(posterTag);
        item.posterUrl = QUrl(joinUrl(m_base, posterPath));
        QString streamPath =
            QStringLiteral("/Videos/%1/stream?static=true&api_key=%2").arg(item.id, m_token);
        const QString sourceId = firstMediaSourceId(obj);
        if (!sourceId.isEmpty())
            streamPath += QStringLiteral("&MediaSourceId=%1").arg(sourceId);
        item.streamUrl = QUrl(joinUrl(m_base, streamPath));
        page.items.append(item);
    }

    const int total = root.value(QLatin1String("TotalRecordCount")).toInt();
    page.hasMore = total > 0 && (offset + page.items.size()) < total;
    return page;
}

QUrl JellyfinAdapter::playbackUrl(const MediaItem &item, PlaybackMode *mode) const
{
    // auto/direct 都优先直连；只有显式选「强制转码」才走 HLS，
    // 避免服务器没返回 SupportsDirectPlay 时被误判成必须转码。
    const bool transcode = m_playbackMode == QLatin1String("transcode");
    if (transcode) {
        if (mode)
            *mode = PlaybackMode::Transcode;
        QString path = QStringLiteral("/Videos/%1/master.m3u8?api_key=%2").arg(item.id, m_token);
        if (!item.mediaSourceId.isEmpty())
            path += QStringLiteral("&MediaSourceId=%1").arg(item.mediaSourceId);
        path += QStringLiteral("&VideoCodec=h264&AudioCodec=aac&TranscodingContainer=ts"
                               "&TranscodingProtocol=hls&Static=false");
        return QUrl(joinUrl(m_base, path));
    }
    if (mode)
        *mode = PlaybackMode::DirectPlay;
    if (!item.streamUrl.isEmpty())
        return item.streamUrl;
    QString streamPath =
        QStringLiteral("/Videos/%1/stream?static=true&api_key=%2").arg(item.id, m_token);
    if (!item.mediaSourceId.isEmpty())
        streamPath += QStringLiteral("&MediaSourceId=%1").arg(item.mediaSourceId);
    return QUrl(joinUrl(m_base, streamPath));
}

MediaServerAdapter::ProgressResult JellyfinAdapter::reportProgress(
    const QString &sessionId, const MediaItem &item, const UserState &state)
{
    ProgressResult out;
    if (m_token.isEmpty()) {
        out.error = QStringLiteral("尚未登录");
        return out;
    }

    const qint64 ticks =
        static_cast<qint64>(qMax(0.0, state.positionSeconds) * 10000000.0);
    QJsonObject payload{
        {QStringLiteral("ItemId"), item.id},
        {QStringLiteral("PlaySessionId"), sessionId},
        {QStringLiteral("PositionTicks"), ticks},
        {QStringLiteral("IsPaused"), false},
        {QStringLiteral("IsMuted"), false},
        {QStringLiteral("CanSeek"), true},
        {QStringLiteral("PlayMethod"), QStringLiteral("DirectPlay")},
        {QStringLiteral("EventName"), QStringLiteral("timeupdate")},
    };
    QString path = QStringLiteral("/Sessions/Playing/Progress");
    if (state.played) {
        path = QStringLiteral("/Sessions/Playing/Stopped");
        payload.insert(QStringLiteral("EventName"), QStringLiteral("stop"));
    }

    const http::Headers headers{
        {"Content-Type", "application/json"},
        {"X-Emby-Token", m_token.toUtf8()},
        {"X-Emby-Authorization", authHeader()},
    };
    // Jellyfin 只对已开始的播放会话更新 UserData：先补一条 start，
    // 否则 /Sessions/Playing/Progress 只进内存 playstate，不落库。
    if (!state.played && !m_startedSessions.contains(sessionId)) {
        QJsonObject start = payload;
        start.insert(QStringLiteral("EventName"), QStringLiteral("playbackstart"));
        const auto began = http::request("POST",
                                         QUrl(joinUrl(m_base, QStringLiteral("/Sessions/Playing"))),
                                         headers,
                                         QJsonDocument(start).toJson(QJsonDocument::Compact));
        if (!began.ok()) {
            out.error = began.error.isEmpty()
                            ? QStringLiteral("开始播放上报失败（HTTP %1）").arg(began.status)
                            : began.error;
            return out;
        }
        m_startedSessions.insert(sessionId);
    }
    if (state.played)
        m_startedSessions.remove(sessionId);

    const auto resp = http::request("POST", QUrl(joinUrl(m_base, path)), headers,
                                    QJsonDocument(payload).toJson(QJsonDocument::Compact));
    out.ok = resp.ok();
    if (!out.ok) {
        out.error = resp.error.isEmpty()
                        ? QStringLiteral("进度上报失败（HTTP %1）").arg(resp.status)
                        : resp.error;
    }
    return out;
}

} // namespace palune
