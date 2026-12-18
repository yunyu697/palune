#include "subtitle/SubtitleFinder.h"

#include "core/AppPaths.h"
#include "diag/Log.h"
#include "settings/Preferences.h"
#include "subtitle/SubtitleSearch.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>
#include <QUrlQuery>

#include <algorithm>

namespace palune {
namespace {

const QString kApiHost = QStringLiteral("https://api.opensubtitles.com/api/v1");
const QString kUserAgent = QStringLiteral("Palune v1.1.0");
// 本地搜索的边界：一部剧的字幕目录通常就一两个层级，超过这个量级说明用户把
// 整个影库目录都挂进来了，这时候要的是「收窄」，不是「全量遍历」。
constexpr int kLocalMaxDepth = 3;
constexpr int kLocalMaxFiles = 400;

QString guessLanguage(const QString &name)
{
    const QString lower = name.toLower();
    if (lower.contains(QStringLiteral("chs")) || lower.contains(QStringLiteral("zh-cn"))
        || lower.contains(QStringLiteral("简体")) || lower.contains(QStringLiteral("简中"))
        || lower.contains(QStringLiteral("简繁")) || lower.contains(QStringLiteral("中字")))
        return QStringLiteral("zh-cn");
    if (lower.contains(QStringLiteral("cht")) || lower.contains(QStringLiteral("zh-tw"))
        || lower.contains(QStringLiteral("繁体")) || lower.contains(QStringLiteral("繁中")))
        return QStringLiteral("zh-tw");
    if (lower.contains(QStringLiteral("eng")) || lower.contains(QStringLiteral("english")))
        return QStringLiteral("en");
    return QString();
}

} // namespace

SubtitleFinder::SubtitleFinder(QObject *parent)
    : QObject(parent)
    , m_network(new QNetworkAccessManager(this))
{
}

void SubtitleFinder::setPreferences(Preferences *preferences)
{
    if (m_preferences == preferences)
        return;
    m_preferences = preferences;
    emit onlineEnabledChanged();
}

QString SubtitleFinder::apiKey() const
{
    return m_preferences ? m_preferences->openSubtitleApiKey().trimmed() : QString();
}

QString SubtitleFinder::subtitleCacheDir() const
{
    return QDir(AppPaths::configDir()).filePath(QStringLiteral("subtitles"));
}

void SubtitleFinder::setBusy(bool busy)
{
    if (m_busy == busy)
        return;
    m_busy = busy;
    emit busyChanged();
}

void SubtitleFinder::setStatus(const QString &status)
{
    if (m_status == status)
        return;
    m_status = status;
    emit statusChanged();
}

void SubtitleFinder::clear()
{
    if (!m_results.isEmpty()) {
        m_results.clear();
        emit resultsChanged();
    }
    setStatus(QString());
}

QString SubtitleFinder::suggestQuery(const QString &mediaPath) const
{
    if (mediaPath.isEmpty())
        return QString();
    const MediaName parsed = parseMediaName(mediaPath);
    return subtitleQuery(parsed.title);
}

void SubtitleFinder::search(const QString &query, const QString &mediaPath)
{
    if (m_reply) {
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }

    const QString trimmed = query.trimmed();
    m_results.clear();
    m_pendingIndex = -1;

    if (trimmed.isEmpty()) {
        setStatus(QStringLiteral("先输入片名"));
        emit resultsChanged();
        return;
    }

    const MediaName parsed = mediaPath.isEmpty() ? MediaName() : parseMediaName(mediaPath);
    collectLocal(trimmed, parsed.season, parsed.episode, mediaPath);
    // 本地结果必须先推给界面：在线请求要等网络，如果等请求回来才发 resultsChanged，
    // 用户在「正在搜索在线字幕…」那几秒里看到的是一片空白，误以为本地也什么都没有。
    emit resultsChanged();

    if (apiKey().isEmpty()) {
        setStatus(m_results.isEmpty()
                      ? QStringLiteral("没找到本地字幕；配置 OpenSubtitles API Key 后可搜在线")
                      : QStringLiteral("本地找到 %1 条；配置 OpenSubtitles API Key 后可搜在线")
                            .arg(m_results.size()));
        emit resultsChanged();
        return;
    }
    startOnlineSearch(trimmed, parsed.season, parsed.episode);
}

void SubtitleFinder::collectLocal(const QString &query, int season, int episode,
                                  const QString &mediaPath)
{
    QStringList roots;
    const QString mediaDir = QFileInfo(mediaPath).absolutePath();
    if (!mediaPath.isEmpty() && QFileInfo(mediaPath).isFile() && !mediaDir.isEmpty())
        roots << mediaDir;
    roots << subtitleCacheDir();

    int scanned = 0;
    for (const QString &root : roots) {
        if (root.isEmpty() || !QDir(root).exists())
            continue;
        QDirIterator it(root, QDir::Files | QDir::NoSymLinks,
                        QDirIterator::Subdirectories);
        while (it.hasNext()) {
            const QString path = it.next();
            // 只在本目录与一层子目录里找：再深就属于「用户希望的整库搜索」，
            // 那是另一个功能（索引），不是这个入口的职责。
            const QString relative = QDir(root).relativeFilePath(path);
            if (relative.count(QChar('/')) > kLocalMaxDepth)
                continue;
            if (!isSubtitlePath(path))
                continue;
            if (++scanned > kLocalMaxFiles)
                break;

            const QString base = QFileInfo(path).completeBaseName();
            const int score = scoreSubtitleCandidate(base, query, season, episode);
            if (score < 0)
                continue;

            QVariantMap row;
            row.insert(QStringLiteral("source"), QStringLiteral("local"));
            row.insert(QStringLiteral("path"), path);
            row.insert(QStringLiteral("fileName"), QFileInfo(path).fileName());
            row.insert(QStringLiteral("release"), QDir(root).relativeFilePath(QFileInfo(path).absolutePath()));
            row.insert(QStringLiteral("language"), guessLanguage(base));
            row.insert(QStringLiteral("downloads"), 0);
            row.insert(QStringLiteral("score"), score);
            row.insert(QStringLiteral("zip"), false);
            m_results.append(row);
        }
    }
}

void SubtitleFinder::startOnlineSearch(const QString &query, int season, int episode)
{
    QUrl url(kApiHost + QStringLiteral("/subtitles"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("query"), subtitleQuery(query));
    q.addQueryItem(QStringLiteral("languages"), QStringLiteral("zh-cn,zh-tw,en"));
    q.addQueryItem(QStringLiteral("order_by"), QStringLiteral("download_count"));
    q.addQueryItem(QStringLiteral("page"), QStringLiteral("1"));
    if (season > 0)
        q.addQueryItem(QStringLiteral("season_number"), QString::number(season));
    if (episode > 0)
        q.addQueryItem(QStringLiteral("episode_number"), QString::number(episode));
    url.setQuery(q);

    QNetworkRequest request(url);
    request.setRawHeader("Api-Key", apiKey().toUtf8());
    request.setRawHeader("User-Agent", kUserAgent.toUtf8());
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(15000);

    setBusy(true);
    setStatus(m_results.isEmpty()
                  ? QStringLiteral("正在搜索在线字幕…")
                  : QStringLiteral("本地已找到 %1 条，正在搜在线…").arg(m_results.size()));
    m_reply = m_network->get(request);
    connect(m_reply, &QNetworkReply::finished, this, [this, query, season, episode] {
        handleSearchReply(query, season, episode);
    });
}

void SubtitleFinder::handleSearchReply(const QString &query, int season, int episode)
{
    QNetworkReply *reply = m_reply;
    m_reply = nullptr;
    setBusy(false);
    if (!reply)
        return;
    reply->deleteLater();

    if (reply->error() != QNetworkReply::NoError) {
        const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        QString message;
        if (code == 401 || code == 403)
            message = QStringLiteral("在线字幕源拒绝了这次请求：API Key 无效或配额用完");
        else if (code == 429)
            message = QStringLiteral("在线字幕源限流了，过一会儿再试");
        else
            message = QStringLiteral("在线搜索失败：%1").arg(reply->errorString());
        Log::warn(QStringLiteral("字幕在线搜索失败：%1（HTTP %2）").arg(reply->errorString()).arg(code));
        setStatus(m_results.isEmpty() ? message
                                      : QStringLiteral("本地找到 %1 条；%2").arg(m_results.size()).arg(message));
        emit resultsChanged();
        return;
    }

    const QVariantList online = parseOpenSubtitlesSearch(reply->readAll());
    int added = 0;
    for (const QVariant &item : online) {
        QVariantMap row = item.toMap();
        if (row.value(QStringLiteral("zip")).toBool())
            continue; // 压缩包暂不支持自动解压，宁可不列出来让人白点
        const QString name = row.value(QStringLiteral("fileName")).toString();
        const QString release = row.value(QStringLiteral("release")).toString();
        const int score = qMax(scoreSubtitleCandidate(name, query, season, episode),
                               scoreSubtitleCandidate(release, query, season, episode));
        if (score < 0)
            continue;
        row.insert(QStringLiteral("score"), score + 1); // 在线结果略微优先于本地旧文件
        m_results.append(row);
        ++added;
    }

    std::sort(m_results.begin(), m_results.end(), [](const QVariant &a, const QVariant &b) {
        return a.toMap().value(QStringLiteral("score")).toInt()
               > b.toMap().value(QStringLiteral("score")).toInt();
    });

    const int localCount = m_results.size() - added;
    setStatus(added == 0
                  ? (localCount == 0
                         ? QStringLiteral("本地和在线都没搜到，换个片名试试")
                         : QStringLiteral("本地找到 %1 条，在线没有新增").arg(localCount))
                  : QStringLiteral("本地 %1 条 · 在线 %2 条").arg(localCount).arg(added));
    emit resultsChanged();
}

void SubtitleFinder::pick(int index)
{
    if (index < 0 || index >= m_results.size())
        return;
    const QVariantMap row = m_results.at(index).toMap();
    if (row.value(QStringLiteral("source")).toString() == QStringLiteral("local")) {
        const QString path = row.value(QStringLiteral("path")).toString();
        if (!path.isEmpty())
            emit fileReady(path);
        return;
    }
    if (apiKey().isEmpty()) {
        emit failed(QStringLiteral("在线字幕需要先配置 OpenSubtitles API Key"));
        return;
    }
    requestDownload(index);
}

void SubtitleFinder::requestDownload(int index)
{
    if (m_reply)
        return;
    const QVariantMap row = m_results.at(index).toMap();
    const int fileId = row.value(QStringLiteral("fileId")).toInt();
    if (fileId <= 0) {
        emit failed(QStringLiteral("这条字幕没有可下载的文件"));
        return;
    }
    m_pendingIndex = index;

    QJsonObject body;
    body.insert(QStringLiteral("file_id"), fileId);
    QNetworkRequest request(QUrl(kApiHost + QStringLiteral("/download")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/json"));
    request.setRawHeader("Api-Key", apiKey().toUtf8());
    request.setRawHeader("User-Agent", kUserAgent.toUtf8());
    request.setRawHeader("Accept", "application/json");
    request.setTransferTimeout(20000);

    setBusy(true);
    setStatus(QStringLiteral("正在领取下载链接…"));
    m_reply = m_network->post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));
    connect(m_reply, &QNetworkReply::finished, this, [this] {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        if (!reply)
            return;
        reply->deleteLater();
        const QByteArray payload = reply->readAll();
        const int index = m_pendingIndex;
        if (reply->error() != QNetworkReply::NoError) {
            setBusy(false);
            const int code = reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
            Log::warn(QStringLiteral("字幕下载票据失败：%1（HTTP %2）").arg(reply->errorString()).arg(code));
            emit failed(code == 406 || code == 401 || code == 403
                            ? QStringLiteral("下载被拒：API Key 无效或当日配额用完")
                            : QStringLiteral("下载失败：%1").arg(reply->errorString()));
            setStatus(QStringLiteral("下载失败"));
            return;
        }
        handleDownloadTicket(index, payload);
    });
}

void SubtitleFinder::handleDownloadTicket(int index, const QByteArray &json)
{
    if (index < 0 || index >= m_results.size()) {
        setBusy(false);
        return;
    }
    const QVariantMap ticket = parseOpenSubtitlesDownload(json);
    const QString link = ticket.value(QStringLiteral("link")).toString();
    if (link.isEmpty()) {
        setBusy(false);
        setStatus(QStringLiteral("没有拿到下载链接"));
        emit failed(QStringLiteral("没有拿到下载链接，换一条试试"));
        return;
    }
    const QString fileName = ticket.value(QStringLiteral("fileName")).toString();
    fetchSubtitleFile(index, link, fileName);
}

void SubtitleFinder::fetchSubtitleFile(int index, const QString &link, const QString &fileName)
{
    QNetworkRequest request{QUrl(link)};
    request.setRawHeader("User-Agent", kUserAgent.toUtf8());
    request.setTransferTimeout(30000);
    setStatus(QStringLiteral("正在下载字幕…"));
    m_reply = m_network->get(request);
    connect(m_reply, &QNetworkReply::finished, this, [this, index] {
        QNetworkReply *reply = m_reply;
        m_reply = nullptr;
        if (!reply)
            return;
        reply->deleteLater();
        setBusy(false);
        if (reply->error() != QNetworkReply::NoError) {
            setStatus(QStringLiteral("下载失败"));
            emit failed(QStringLiteral("字幕下载失败：%1").arg(reply->errorString()));
            return;
        }
        saveSubtitleFile(index, reply->readAll());
    });
    Q_UNUSED(fileName);
}

void SubtitleFinder::saveSubtitleFile(int index, const QByteArray &bytes)
{
    if (bytes.isEmpty()) {
        setStatus(QStringLiteral("下载到的字幕是空的"));
        emit failed(QStringLiteral("下载到的字幕是空的"));
        return;
    }
    // ZIP 本地头：在线源里仍有压缩包结果，不判断就会把 zip 当字幕喂给 mpv。
    if (bytes.startsWith("PK\x03\x04")) {
        setStatus(QStringLiteral("这条是压缩包"));
        emit failed(QStringLiteral("这条字幕是压缩包，暂不支持自动解压"));
        return;
    }

    const QVariantMap row = m_results.at(index).toMap();
    QString ext = subtitleExtension(row.value(QStringLiteral("fileName")).toString());
    if (ext.isEmpty())
        ext = QStringLiteral(".srt");

    const QString dir = subtitleCacheDir();
    QDir().mkpath(dir);
    const QString name = subtitleFileName(row.value(QStringLiteral("title")).toString(),
                                          row.value(QStringLiteral("season")).toInt(),
                                          row.value(QStringLiteral("episode")).toInt(),
                                          row.value(QStringLiteral("language")).toString(), ext);
    const QString path = QDir(dir).filePath(name);

    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        setStatus(QStringLiteral("字幕写不进缓存目录"));
        emit failed(QStringLiteral("字幕写不进缓存目录：%1").arg(path));
        return;
    }
    file.write(bytes);
    file.close();
    Log::info(QStringLiteral("在线字幕已保存：%1").arg(path));
    setStatus(QStringLiteral("已下载：%1").arg(name));
    emit fileReady(path);
}

} // namespace palune