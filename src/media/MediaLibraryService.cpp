#include "media/MediaLibraryService.h"

#include "core/AppPaths.h"
#include "core/CredentialStore.h"
#include "diag/Log.h"
#include "media/JellyfinAdapter.h"
#include "media/PlexAdapter.h"
#include "media/ThumbnailProvider.h"
#include "settings/Settings.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QProcess>
#include <QRunnable>
#include <QSaveFile>
#include <QThread>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>

#include <algorithm>
#include <functional>

namespace palune {

namespace {

// 系统凭据存储里的固定条目：保存最近一次认证的会话（多服务器另有按配置的条目）。
// 凭据 target 名：测试可通过环境变量隔离，避免读写真实的 Palune/media-server。
QString credentialService()
{
    const QString override = qEnvironmentVariable("PALUNE_MEDIA_CREDENTIAL_SERVICE");
    return override.isEmpty() ? QStringLiteral("Palune") : override;
}
const QString kCredentialAccount = QStringLiteral("media-server");

MediaServerAdapter::Kind kindFromId(const QString &kind)
{
    if (kind == QLatin1String("plex"))
        return MediaServerAdapter::Kind::Plex;
    if (kind == QLatin1String("emby"))
        return MediaServerAdapter::Kind::Emby;
    if (kind == QLatin1String("zhispace"))
        return MediaServerAdapter::Kind::ZhiSpace;
    if (kind == QLatin1String("feiniu"))
        return MediaServerAdapter::Kind::FeiNiu;
    if (kind == QLatin1String("jellyfin-compat"))
        return MediaServerAdapter::Kind::OtherJellyfin;
    return MediaServerAdapter::Kind::Jellyfin;
}

bool kindSupported(const QString &kind)
{
    return kind == QLatin1String("jellyfin") || kind == QLatin1String("emby")
        || kind == QLatin1String("jellyfin-compat") || kind == QLatin1String("zhispace")
        || kind == QLatin1String("feiniu") || kind == QLatin1String("plex");
}

// 按稳定 id 构造适配器：Plex 有独立协议，其余都是 Jellyfin 协议族。
std::shared_ptr<MediaServerAdapter> createAdapter(const QString &kind)
{
    if (kind == QLatin1String("plex"))
        return std::make_shared<PlexAdapter>();
    return std::make_shared<JellyfinAdapter>(kindFromId(kind));
}

// 设置页/启动恢复共用：Plex 的 secret 是 X-Plex-Token，其余走 Jellyfin 协议。
MediaServerAdapter::AuthResult authenticateAdapter(const std::shared_ptr<MediaServerAdapter> &adapter,
                                                   const QString &kind, const QUrl &url,
                                                   const QString &user, const QString &secret,
                                                   const QString &authMode)
{
    if (kind == QLatin1String("plex"))
        return adapter->authenticate(url, QString(), secret);
    if (authMode == QLatin1String("apikey")) {
        auto jellyfin = std::static_pointer_cast<JellyfinAdapter>(adapter);
        return jellyfin->authenticateWithApiKey(url, secret);
    }
    return adapter->authenticate(url, user, secret);
}

void restoreAdapterSession(const std::shared_ptr<MediaServerAdapter> &adapter, const QString &kind,
                           const QUrl &url, const QString &userId, const QString &token)
{
    if (kind == QLatin1String("plex")) {
        auto plex = std::static_pointer_cast<PlexAdapter>(adapter);
        plex->restoreSession(url, token);
        return;
    }
    auto jellyfin = std::static_pointer_cast<JellyfinAdapter>(adapter);
    jellyfin->restoreSession(url, userId, token);
}

// 本地库只有后缀可用：把音频和视频分开，供媒体库的「视频/音频」筛选。
QString profileCredentialAccount(const QString &id)
{
    return QStringLiteral("media-server:") + id;
}

QString profileIdFor(const QString &kind, const QString &url, const QString &user)
{
    const QByteArray raw = (kind + QLatin1Char('|') + url + QLatin1Char('|') + user).toUtf8();
    return QString::fromLatin1(
        QCryptographicHash::hash(raw, QCryptographicHash::Sha1).toHex().left(16));
}

QJsonArray readServerProfiles(Settings *settings)
{
    if (!settings)
        return {};
    return QJsonDocument::fromJson(
               settings->value(QStringLiteral("media.servers")).toString().toUtf8())
        .array();
}

void writeServerProfiles(Settings *settings, const QJsonArray &profiles)
{
    if (!settings)
        return;
    settings->setValue(QStringLiteral("media.servers"),
                       QString::fromUtf8(QJsonDocument(profiles).toJson(QJsonDocument::Compact)));
    settings->save();
}

QString mediaTypeForSuffix(const QString &suffix)
{
    static const QStringList audio = {
        QStringLiteral("mp3"),  QStringLiteral("flac"), QStringLiteral("wav"),
        QStringLiteral("aac"),  QStringLiteral("m4a"),  QStringLiteral("ogg"),
        QStringLiteral("opus"), QStringLiteral("wma"),  QStringLiteral("ape"),
        QStringLiteral("alac"),
    };
    return audio.contains(suffix.toLower()) ? QStringLiteral("audio") : QStringLiteral("video");
}

// 设置页状态口径：认证失败与不可达分开显示，避免「密码错」被说成「连不上」。
QString failureText(const QString &error)
{
    if (error.startsWith(QStringLiteral("认证失败")))
        return error;
    if (error.contains(QStringLiteral("HTTP 401")) || error.contains(QStringLiteral("HTTP 403"))
        || error.contains(QStringLiteral("API Key")))
        return QStringLiteral("认证失败：%1").arg(error);
    return QStringLiteral("无法连接（不可达）：%1").arg(error);
}

// 服务器默认展示名：用户没起别名时用 host[:port]，比协议名更能区分多台设备。
QString serverHostPort(const QString &url)
{
    const QUrl parsed(url);
    if (parsed.host().isEmpty())
        return url;
    if (parsed.port() > 0)
        return QStringLiteral("%1:%2").arg(parsed.host()).arg(parsed.port());
    return parsed.host();
}

// 扫描上限：索引不至于无限增长，海报墙一次也不会取上万张贴图。
constexpr int kMaxItems = 2000;
// 每轮扫描最多补多少张缩略图，避免首次扫描长时间占满工作线程。
constexpr int kMaxThumbsPerScan = 160;
// 缩略图批量回推粒度：每生成这么多张就把 poster 推给界面一次，边扫边出图。
constexpr int kThumbBatch = 8;
// 小于该字节数的文件不可能是真实视频（测试桩/占位文件）。直接跳过缩略图，
// 否则 Shell 缩略图处理器会对每个无效文件反复重试，200 个文件能耗掉一分多钟。
constexpr qint64 kMinThumbSourceBytes = 4096;

const QStringList kMediaSuffixes = {
    QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("mov"), QStringLiteral("webm"),
    QStringLiteral("avi"), QStringLiteral("ts"), QStringLiteral("m2ts"), QStringLiteral("flv"),
    QStringLiteral("wmv"), QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("ogv"),
    QStringLiteral("m4a"), QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("wav"),
    QStringLiteral("aac"), QStringLiteral("opus")
};

QStringList mediaPatterns()
{
    QStringList patterns;
    patterns.reserve(kMediaSuffixes.size());
    for (const QString &suffix : kMediaSuffixes)
        patterns << QStringLiteral("*.") + suffix;
    return patterns;
}

QString itemId(const QString &absolutePath)
{
    const QByteArray hash = QCryptographicHash::hash(absolutePath.toUtf8(), QCryptographicHash::Sha1);
    return QString::fromLatin1(hash.toHex().left(16));
}

QString humanSize(qint64 bytes)
{
    if (bytes <= 0)
        return QStringLiteral("-");
    const double mb = static_cast<double>(bytes) / (1024.0 * 1024.0);
    if (mb >= 1024.0)
        return QString::number(mb / 1024.0, 'f', 2) + QStringLiteral(" GB");
    if (mb >= 1.0)
        return QString::number(mb, 'f', 1) + QStringLiteral(" MB");
    return QString::number(static_cast<double>(bytes) / 1024.0, 'f', 0) + QStringLiteral(" KB");
}

qint64 dirTotalBytes(const QString &path)
{
    qint64 total = 0;
    QDir dir(path);
    if (!dir.exists())
        return 0;
    const QFileInfoList entries = dir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo &info : entries) {
        if (info.isDir())
            total += dirTotalBytes(info.absoluteFilePath());
        else
            total += info.size();
    }
    return total;
}

// 按修改时间从旧到新删除，直到目录总量回到上限以下；返回删除个数。
int pruneThumbDir(const QString &path, qint64 limitBytes)
{
    if (limitBytes <= 0)
        return 0;
    QDir dir(path);
    if (!dir.exists())
        return 0;
    QFileInfoList files = dir.entryInfoList(QDir::Files, QDir::Time | QDir::Reversed);
    qint64 total = 0;
    for (const QFileInfo &info : files)
        total += info.size();
    int removed = 0;
    for (const QFileInfo &info : files) {
        if (total <= limitBytes)
            break;
        const qint64 size = info.size();
        if (QFile::remove(info.absoluteFilePath())) {
            total -= size;
            ++removed;
        }
    }
    return removed;
}

void clearDirectory(const QString &path)
{
    QDir dir(path);
    if (!dir.exists())
        return;
    dir.removeRecursively();
    dir.mkpath(QStringLiteral("."));
}

class FunctionTask : public QRunnable
{
public:
    explicit FunctionTask(std::function<void()> fn) : m_fn(std::move(fn)) {}
    void run() override { m_fn(); }

private:
    std::function<void()> m_fn;
};

QVariantList readIndexFile(const QString &path)
{
    QFile file(path);
    if (!file.exists() || !file.open(QIODevice::ReadOnly))
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll());
    if (!doc.isObject())
        return {};
    const QJsonArray items = doc.object().value(QStringLiteral("items")).toArray();
    QVariantList out;
    out.reserve(items.size());
    for (const QJsonValue &value : items) {
        const QJsonObject obj = value.toObject();
        const QString filePath = obj.value(QStringLiteral("path")).toString();
        if (filePath.isEmpty() || !QFileInfo::exists(filePath))
            continue;
        QVariantMap item = obj.toVariantMap();
        const QString poster = obj.value(QStringLiteral("poster")).toString();
        item.insert(QStringLiteral("poster"),
                    !poster.isEmpty() && QFileInfo::exists(poster)
                        ? QUrl::fromLocalFile(poster).toString() : QString());
        out << item;
    }
    return out;
}

} // namespace

MediaLibraryService::MediaLibraryService(QObject *parent)
    : QObject(parent)
{
    // UI-08：在线态会陈旧——服务器掉线后界面一直写着「在线」，只有人工点一次才会更新。
    // 5 分钟做一次安静体检：应用在前台、库开着、且没有刷新在跑时才做；
    // 走 quiet 路径，不动「正在拉取媒体库…」这类总状态文案，只在每台卡片上更新状态与时间。
    m_serverWatchTimer.setInterval(5 * 60 * 1000);
    connect(&m_serverWatchTimer, &QTimer::timeout, this, [this]() {
        if (!m_enabled || m_sessions.isEmpty() || m_serverBusy)
            return;
        if (QGuiApplication::applicationState() != Qt::ApplicationActive)
            return;
        refreshAllServers(/*quiet=*/true);
    });
}

MediaLibraryService::~MediaLibraryService()
{
    // 让仍在轮询 PIN 的工作线程尽快退出；它只持有这个共享标志，不访问 this。
    if (m_plexCancel)
        m_plexCancel->store(true);
}

void MediaLibraryService::setSettings(Settings *settings)
{
    m_settings = settings;
}

QString MediaLibraryService::hiddenItemKey(const QString &path)
{
    QString key = path.trimmed();
    if (key.isEmpty())
        return QString();
    if (key.contains(QStringLiteral("://")))
        return key;
    key = QDir::fromNativeSeparators(QDir::cleanPath(key));
#if defined(Q_OS_WIN)
    // Windows 路径不区分大小写：大小写不同不能算两条。
    key = key.toLower();
#endif
    return key;
}

void MediaLibraryService::load()
{
    if (m_settings) {
        // 总开关：缺键时按「已有目录或服务器配置」推断——已配过库的老用户保持开启，
        // 全新安装默认关闭（只想要一个本地播放器的人，不该在启动后台背一份索引扫描）。
        const QVariant storedEnabled = m_settings->value(QStringLiteral("library.enabled"));
        if (storedEnabled.isValid()) {
            m_enabled = storedEnabled.toBool();
        } else {
            const bool hasRoots =
                !m_settings->value(QStringLiteral("library.roots")).toStringList().isEmpty();
            const bool hasServer =
                !readServerProfiles(m_settings).isEmpty()
                || !m_settings->value(QStringLiteral("media.server.url")).toString().isEmpty();
            m_enabled = hasRoots || hasServer;
        }
        m_roots = m_settings->value(QStringLiteral("library.roots")).toStringList();
        m_hiddenPaths.clear();
        const QStringList hidden =
            m_settings->value(QStringLiteral("library.hiddenPaths")).toStringList();
        for (const QString &raw : hidden) {
            const QString key = hiddenItemKey(raw);
            if (!key.isEmpty())
                m_hiddenPaths.insert(key);
        }
        const QString mode = m_settings->value(QStringLiteral("library.viewMode")).toString();
        if (mode == QLatin1String("list") || mode == QLatin1String("poster"))
            m_viewMode = mode;
    }
    for (int i = m_roots.size() - 1; i >= 0; --i) {
        if (m_roots.at(i).trimmed().isEmpty() || !QFileInfo(m_roots.at(i)).isDir())
            m_roots.removeAt(i);
    }
    emit rootsChanged();
    emit viewModeChanged();

    m_localItems = readIndexFile(indexFile());
    rebuildItems();
    emit libraryChanged();

    // 多服务器：恢复全部已保存配置，启动后统一拉取并聚合展示。
    if (m_settings) {
        m_serverPlaybackMode =
            m_settings->value(QStringLiteral("media.server.playbackMode")).toString();
        if (m_serverPlaybackMode.isEmpty())
            m_serverPlaybackMode = QStringLiteral("auto");
        m_serverLibraryId =
            m_settings->value(QStringLiteral("media.server.libraryId")).toString();
        m_serverProfileId = m_settings->value(QStringLiteral("media.server.id")).toString();

        // token 只从系统凭据存储读取；旧版本的明文键迁移后立即从 settings.toml 删除。
        QString legacyToken = credential::read(credentialService(), kCredentialAccount);
        const QString plainToken = m_settings->value(QStringLiteral("media.server.token")).toString();
        if (!plainToken.isEmpty()) {
            QString credentialError;
            if (credential::write(credentialService(), kCredentialAccount, plainToken,
                                  &credentialError)) {
                m_settings->removeValue(QStringLiteral("media.server.token"));
                m_settings->save();
                Log::info(QStringLiteral("媒体服务器 token 已迁移至系统凭据存储，"
                                         "并从 settings.toml 删除"));
            } else {
                Log::warn(QStringLiteral("媒体服务器 token 迁移失败（%1），"
                                         "本次仍使用旧值，明文键暂不删除")
                              .arg(credentialError));
            }
            legacyToken = plainToken;
        }

        const QString legacyKind = m_settings->value(QStringLiteral("media.server.kind")).toString();
        const QString legacyUrl = m_settings->value(QStringLiteral("media.server.url")).toString();
        const QString legacyUserId = m_settings->value(QStringLiteral("media.server.userId")).toString();
        const QString legacyAccount = m_settings->value(QStringLiteral("media.server.user")).toString();
        QString legacyAuthMode = m_settings->value(QStringLiteral("media.server.authMode")).toString();
        if (legacyAuthMode.isEmpty())
            legacyAuthMode = QStringLiteral("password");

        QJsonArray profiles = readServerProfiles(m_settings);
        // 旧版只有单条 media.server.* 键：迁入 profiles，后续统一按多配置恢复。
        if (profiles.isEmpty() && !legacyKind.isEmpty() && !legacyUrl.isEmpty()) {
            const QString id = m_serverProfileId.isEmpty()
                ? profileIdFor(legacyKind, legacyUrl, legacyAccount)
                : m_serverProfileId;
            QJsonObject profile{
                {QStringLiteral("id"), id},
                {QStringLiteral("kind"), legacyKind},
                {QStringLiteral("url"), legacyUrl},
                {QStringLiteral("user"), legacyAccount},
                {QStringLiteral("userId"), legacyUserId},
                {QStringLiteral("account"), legacyAccount},
                {QStringLiteral("authMode"), legacyAuthMode},
            };
            profiles.append(profile);
            writeServerProfiles(m_settings, profiles);
            m_serverProfileId = id;
        }

        m_sessions.clear();
        for (const QJsonValue &value : profiles) {
            const QJsonObject profile = value.toObject();
            ServerSession session;
            session.profileId = profile.value(QStringLiteral("id")).toString();
            if (session.profileId.isEmpty())
                continue;
            session.kind = profile.value(QStringLiteral("kind")).toString();
            session.url = profile.value(QStringLiteral("url")).toString();
            session.alias = profile.value(QStringLiteral("alias")).toString();
            session.account = profile.value(QStringLiteral("account")).toString();
            if (session.account.isEmpty())
                session.account = profile.value(QStringLiteral("user")).toString();
            session.user = profile.value(QStringLiteral("userId")).toString();
            session.authMode = profile.value(QStringLiteral("authMode")).toString();
            if (session.authMode.isEmpty())
                session.authMode = QStringLiteral("password");
            session.displayName = createAdapter(session.kind)->displayName();
            if (session.kind == QLatin1String("plex"))
                session.user = QUrl(session.url).host();

            QString token = credential::read(credentialService(),
                                             profileCredentialAccount(session.profileId));
            if (token.isEmpty() && session.profileId == m_serverProfileId)
                token = legacyToken;
            if (token.isEmpty()) {
                session.failure = QStringLiteral("缺少凭据，请重新输入密码或 Token");
                m_sessions.append(session);
                continue;
            }
            session.adapter = createAdapter(session.kind);
            if (auto jellyfin = std::dynamic_pointer_cast<JellyfinAdapter>(session.adapter))
                jellyfin->setPlaybackMode(m_serverPlaybackMode);
            restoreAdapterSession(session.adapter, session.kind, QUrl(session.url),
                                  session.user, token);
            m_sessions.append(session);
        }

        if (!m_sessions.isEmpty()) {
            if (!sessionFor(m_serverProfileId))
                m_serverProfileId = m_sessions.first().profileId;
            if (auto *primary = primarySession())
                primary->libraryId = m_serverLibraryId;
            syncPrimaryLegacyKeys();
            recomputeServerState();
            // 延后一拍统一拉取，不抢窗口创建与首帧的 I/O；库已关闭时直接不发。
            if (m_enabled) {
                QTimer::singleShot(800, this, [this]() {
                    if (m_enabled)
                        refreshAllServers();
                });
                m_serverWatchTimer.start();
            }
        } else {
            m_serverFailed = false;
            setServerStatus(QString());
        }
        emit serverStatusChanged();
    }

    if (m_enabled && !m_roots.isEmpty()) {
        // 启动后的首轮扫描延后一拍，不抢窗口创建与首帧的 I/O。
        QTimer::singleShot(600, this, [this]() {
            if (m_enabled)
                scanInBackground();
        });
    }

    emit enabledChanged();
}

void MediaLibraryService::setEnabled(bool enabled)
{
    if (m_enabled == enabled)
        return;
    m_enabled = enabled;
    if (m_settings) {
        m_settings->setValue(QStringLiteral("library.enabled"), enabled);
        m_settings->save();
    }
    if (!enabled) {
        // 中止在跑的扫描：工作线程看这个原子量提前退出，回来时不发布结果。
        m_scanAbort->store(true);
        // 服务器侧：代次 +1 让在途回包作废，不再往已关闭的库里写数据。
        ++m_serverGeneration;
        m_serverWatchTimer.stop();
        setServerBusy(false);
        setServerStatus(QString());
        if (m_scanning)
            setScanning(false);
        setScanStatus(QString());
        m_scanFound = 0;
        m_scanTotal = 0;
        m_scanDone = 0;
        emit scanProgressChanged();
        Log::info(QStringLiteral("媒体库已关闭：停止扫描与服务器拉取，配置与凭据保留"));
    } else {
        m_scanAbort->store(false);
        Log::info(QStringLiteral("媒体库已开启：恢复本地扫描与服务器连接"));
        if (!m_sessions.isEmpty()) {
            refreshAllServers();
            m_serverWatchTimer.start();
        }
        if (!m_roots.isEmpty()) {
            QTimer::singleShot(0, this, [this]() {
                if (m_enabled)
                    scanInBackground();
            });
        }
    }
    emit enabledChanged();
}

void MediaLibraryService::rebuildItems()
{
    // 隐藏集合在 rebuildItems 这一处统一过滤：items / localItems / serverItems 三个属性
    // 必须同时生效，只过滤其中一个会让「本地」或「服务器」页签继续露出已移除条目。
    const auto visibleOf = [this](const QVariantList &source) {
        if (m_hiddenPaths.isEmpty())
            return source;
        QVariantList out;
        out.reserve(source.size());
        for (const QVariant &entry : source) {
            const QString path = entry.toMap().value(QStringLiteral("path")).toString();
            if (!path.isEmpty() && m_hiddenPaths.contains(hiddenItemKey(path)))
                continue;
            out.append(entry);
        }
        return out;
    };
    m_visibleLocalItems = visibleOf(m_localItems);
    m_visibleRemoteItems = visibleOf(m_remoteItems);
    m_items = m_visibleLocalItems;
    m_items.append(m_visibleRemoteItems);
    emit itemsChanged();
}

void MediaLibraryService::applyPosterUpdates(const QVariantList &updates)
{
    if (updates.isEmpty())
        return;
    QHash<QString, QString> posters;
    posters.reserve(updates.size());
    for (const QVariant &entry : updates) {
        const QVariantMap update = entry.toMap();
        const QString id = update.value(QStringLiteral("id")).toString();
        if (!id.isEmpty())
            posters.insert(id, update.value(QStringLiteral("poster")).toString());
    }
    if (posters.isEmpty())
        return;
    bool changed = false;
    for (QVariant &entry : m_localItems) {
        QVariantMap item = entry.toMap();
        const QString id = item.value(QStringLiteral("id")).toString();
        const auto it = posters.constFind(id);
        if (it == posters.constEnd())
            continue;
        item.insert(QStringLiteral("poster"), it.value());
        entry = item;
        changed = true;
    }
    if (!changed)
        return;
    rebuildItems();
}

void MediaLibraryService::setServerStatus(const QString &status)
{
    if (m_serverStatus == status)
        return;
    m_serverStatus = status;
    emit serverStatusChanged();
}

void MediaLibraryService::setServerFailure(const QString &error)
{
    m_serverFailed = true;
    setServerStatus(failureText(error));
}

bool MediaLibraryService::connectServer(const QUrl &baseUrl, const QString &kind,
                                        const QString &user, const QString &secret,
                                        const QString &authMode, QString *error)
{
    if (!kindSupported(kind)) {
        const QString message = QStringLiteral("不支持的服务器类型：%1").arg(kind);
        m_serverFailed = true;
        setServerStatus(message);
        if (error)
            *error = message;
        return false;
    }
    auto adapter = createAdapter(kind);
    if (auto jellyfin = std::dynamic_pointer_cast<JellyfinAdapter>(adapter))
        jellyfin->setPlaybackMode(m_serverPlaybackMode);
    const auto auth = authenticateAdapter(adapter, kind, baseUrl, user, secret, authMode);
    if (!auth.ok) {
        setServerFailure(auth.error);
        if (error)
            *error = auth.error;
        return false;
    }

    if (!adoptServerSession(adapter, kind, baseUrl, user, auth.userId, authMode, auth.token,
                            adapter->capabilities().serverVersion, error))
        return false;

    refreshAllServers();
    return true;
}

bool MediaLibraryService::testServerConnection(const QString &kind, const QString &url,
                                               const QString &user, const QString &secret,
                                               const QString &authMode)
{
    if (!kindSupported(kind)) {
        m_serverFailed = true;
        setServerStatus(QStringLiteral("不支持的服务器类型：%1").arg(kind));
        return false;
    }
    auto adapter = createAdapter(kind);
    const auto auth = authenticateAdapter(adapter, kind, QUrl(url), user, secret, authMode);
    if (!auth.ok) {
        setServerFailure(auth.error);
        return false;
    }
    m_serverFailed = false;
    setServerStatus(QStringLiteral("连接成功：%1 %2（未保存）")
                        .arg(adapter->displayName(), adapter->capabilities().serverVersion));
    return true;
}

bool MediaLibraryService::saveServerConnection(const QString &kind, const QString &url,
                                               const QString &user, const QString &secret,
                                               const QString &authMode)
{
    QString error;
    return connectServer(QUrl(url), kind, user, secret, authMode, &error);
}

void MediaLibraryService::setServerBusy(bool busy)
{
    if (m_serverBusy == busy)
        return;
    m_serverBusy = busy;
    emit serverBusyChanged();
}

// 认证完成后统一落会话：凭据、配置、内存态一次写齐，失败就不留下半截配置。
bool MediaLibraryService::adoptServerSession(const std::shared_ptr<MediaServerAdapter> &adapter,
                                             const QString &kind, const QUrl &baseUrl,
                                             const QString &user, const QString &userId,
                                             const QString &authMode, const QString &token,
                                             const QString &serverVersion, QString *error)
{
    QString credentialError;
    if (!credential::write(credentialService(), kCredentialAccount, token, &credentialError)) {
        const QString message =
            QStringLiteral("保存失败：系统凭据存储不可用（%1）").arg(credentialError);
        m_serverFailed = true;
        setServerStatus(message);
        if (error)
            *error = message;
        return false;
    }

    // 作废仍在后台跑的旧结果：配置已变，旧会话的拉取结果不再适用。
    ++m_serverGeneration;
    const bool tokenMode = authMode == QLatin1String("apikey") || kind == QLatin1String("plex");
    m_serverProfileId = profileIdFor(kind, baseUrl.toString(), user);
    QString existingAlias;
    if (auto *existing = sessionFor(m_serverProfileId))
        existingAlias = existing->alias;
    if (m_settings) {
        m_settings->setValue(QStringLiteral("media.server.id"), m_serverProfileId);
        QJsonArray profiles = readServerProfiles(m_settings);
        int index = -1;
        for (int i = 0; i < profiles.size(); ++i) {
            if (profiles.at(i).toObject().value(QStringLiteral("id")).toString()
                != m_serverProfileId)
                continue;
            // 重新保存同一台服务器不能把用户起的别名冲掉。
            if (existingAlias.isEmpty())
                existingAlias =
                    profiles.at(i).toObject().value(QStringLiteral("alias")).toString();
            index = i;
            break;
        }
        QJsonObject profile{
            {QStringLiteral("id"), m_serverProfileId},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("url"), baseUrl.toString()},
            {QStringLiteral("user"), tokenMode ? QString() : user},
            {QStringLiteral("userId"), userId},
            {QStringLiteral("account"), tokenMode ? QString() : user},
            {QStringLiteral("authMode"), tokenMode ? QStringLiteral("apikey")
                                                   : QStringLiteral("password")},
        };
        if (!existingAlias.isEmpty())
            profile.insert(QStringLiteral("alias"), existingAlias);
        if (index >= 0)
            profiles.replace(index, profile);
        else
            profiles.append(profile);
        writeServerProfiles(m_settings, profiles);
        QString profileCredentialError;
        if (!credential::write(credentialService(), profileCredentialAccount(m_serverProfileId),
                               token, &profileCredentialError)) {
            Log::warn(QStringLiteral("保存服务器配置凭据失败：%1").arg(profileCredentialError));
        }
    }

    // 更新/插入该服务器的会话；其它已保存服务器保持连接，条目继续聚合。
    ServerSession session;
    session.profileId = m_serverProfileId;
    session.kind = kind;
    session.url = baseUrl.toString();
    session.user = kind == QLatin1String("plex") ? baseUrl.host() : userId;
    session.account = tokenMode ? QString() : user;
    session.authMode = tokenMode ? QStringLiteral("apikey") : QStringLiteral("password");
    session.alias = existingAlias;
    session.displayName = adapter->displayName();
    session.adapter = adapter;
    if (auto *existing = sessionFor(m_serverProfileId)) {
        // 沿用旧条目：刷新期间不闪空，拉取完成后再整体替换。
        session.items = existing->items;
        session.libraries = existing->libraries;
        session.libraryId = existing->libraryId;
        *existing = session;
    } else {
        m_sessions.append(session);
    }

    m_serverFailed = false;
    syncPrimaryLegacyKeys();
    if (auto *primary = primarySession()) {
        m_libraries = primary->libraries;
        m_serverLibraryId = primary->libraryId;
    }
    setServerStatus(QStringLiteral("已连接 %1 %2").arg(adapter->displayName(), serverVersion));
    emit serverStatusChanged();
    return true;
}

void MediaLibraryService::testServerConnectionAsync(const QString &kind, const QString &url,
                                                    const QString &user, const QString &secret,
                                                    const QString &authMode)
{
    if (m_serverBusy)
        return;
    if (!kindSupported(kind)) {
        m_serverFailed = true;
        setServerStatus(QStringLiteral("不支持的服务器类型：%1").arg(kind));
        return;
    }
    setServerBusy(true);
    setServerStatus(QStringLiteral("正在测试连接…"));

    QPointer<MediaLibraryService> self(this);
    QThreadPool::globalInstance()->start(
        new FunctionTask([self, kind, url, user, secret, authMode]() {
            auto adapter = createAdapter(kind);
            const auto auth = authenticateAdapter(adapter, kind, QUrl(url), user, secret, authMode);
            const QString display = adapter->displayName();
            const QString version = adapter->capabilities().serverVersion;
            if (!self)
                return;
            QMetaObject::invokeMethod(
                self.data(),
                [self, auth, display, version]() {
                    if (!self)
                        return;
                    self->setServerBusy(false);
                    if (!auth.ok) {
                        self->setServerFailure(auth.error);
                        return;
                    }
                    self->m_serverFailed = false;
                    self->setServerStatus(
                        QStringLiteral("连接成功：%1 %2（未保存）").arg(display, version));
                },
                Qt::QueuedConnection);
        }));
}

void MediaLibraryService::saveServerConnectionAsync(const QString &kind, const QString &url,
                                                    const QString &user, const QString &secret,
                                                    const QString &authMode)
{
    if (m_serverBusy)
        return;
    if (!kindSupported(kind)) {
        m_serverFailed = true;
        setServerStatus(QStringLiteral("不支持的服务器类型：%1").arg(kind));
        return;
    }
    setServerBusy(true);
    setServerStatus(QStringLiteral("正在保存并连接…"));

    QPointer<MediaLibraryService> self(this);
    QThreadPool::globalInstance()->start(
        new FunctionTask([self, kind, url, user, secret, authMode]() {
            auto adapter = createAdapter(kind);
            const auto auth = authenticateAdapter(adapter, kind, QUrl(url), user, secret, authMode);
            const QString version = adapter->capabilities().serverVersion;
            if (!self)
                return;
            QMetaObject::invokeMethod(
                self.data(),
                [self, auth, kind, url, user, authMode, version]() {
                    if (!self)
                        return;
                    if (!auth.ok) {
                        self->setServerBusy(false);
                        self->setServerFailure(auth.error);
                        return;
                    }
                    // 认证已在后台完成；这里只恢复会话并落盘，不再发起第二次认证。
                    auto session = createAdapter(kind);
                    if (auto jellyfin = std::dynamic_pointer_cast<JellyfinAdapter>(session))
                        jellyfin->setPlaybackMode(self->m_serverPlaybackMode);
                    const bool plex = kind == QLatin1String("plex");
                    const QString userId = plex ? QUrl(url).host() : auth.userId;
                    restoreAdapterSession(session, kind, QUrl(url), userId, auth.token);
                    QString error;
                    if (!self->adoptServerSession(session, kind, QUrl(url), user, userId,
                                                  plex ? QStringLiteral("apikey") : authMode,
                                                  auth.token, version, &error)) {
                        self->setServerBusy(false);
                        return;
                    }
                    self->refreshAllServers();
                },
                Qt::QueuedConnection);
        }));
}

void MediaLibraryService::removeServerConnection()
{
    if (!m_serverProfileId.isEmpty())
        removeServerProfile(m_serverProfileId);
    else
        disconnectServer();
}

void MediaLibraryService::startPlexPinLogin()
{
    if (m_plexAuthBusy)
        return;
    m_plexAuthBusy = true;
    m_plexAuthStatus = QStringLiteral("正在创建 Plex PIN…");
    m_plexAuthUrl.clear();
    m_plexAuthServers.clear();
    m_plexAuthTokens.clear();
    emit plexAuthChanged();

    auto cancel = std::make_shared<std::atomic_bool>(false);
    m_plexCancel = cancel;
    QPointer<MediaLibraryService> self(this);
    QThreadPool::globalInstance()->start(new FunctionTask([self, cancel]() {
        PlexAdapter plex;
        const PlexAdapter::Pin pin = plex.createPin();
        if (!self)
            return;
        QMetaObject::invokeMethod(
            self.data(),
            [self, pin]() {
                if (!self)
                    return;
                if (!pin.ok) {
                    self->m_plexAuthBusy = false;
                    self->m_plexAuthStatus =
                        QStringLiteral("Plex 登录失败：%1").arg(pin.error);
                    self->m_plexCancel.reset();
                    emit self->plexAuthChanged();
                    return;
                }
                self->m_plexAuthUrl = pin.authUrl;
                self->m_plexAuthStatus =
                    QStringLiteral("已在浏览器打开授权页，请登录并允许（PIN %1）").arg(pin.code);
                emit self->plexAuthChanged();
                QDesktopServices::openUrl(QUrl(pin.authUrl));
            },
            Qt::QueuedConnection);

        // 轮询约 5 分钟：每 2 秒一次，拿到 authToken 立即结束。
        QString token;
        QString error;
        for (int attempt = 0; attempt < 150; ++attempt) {
            if (cancel->load())
                return;
            QThread::msleep(2000);
            if (cancel->load())
                return;
            token = plex.pollPin(pin.id, pin.code, &error);
            if (!token.isEmpty())
                break;
        }
        if (token.isEmpty()) {
            if (cancel->load() || !self)
                return;
            QMetaObject::invokeMethod(
                self.data(),
                [self, error, cancel]() {
                    if (!self || cancel->load())
                        return;
                    self->m_plexAuthBusy = false;
                    self->m_plexAuthStatus =
                        QStringLiteral("Plex 授权未完成：%1").arg(error);
                    self->m_plexCancel.reset();
                    emit self->plexAuthChanged();
                },
                Qt::QueuedConnection);
            return;
        }

        QString serverError;
        const QList<PlexAdapter::ServerResource> servers = plex.listServers(token, &serverError);
        QVariantList entries;
        QStringList tokens;
        for (const PlexAdapter::ServerResource &server : servers) {
            if (server.uris.isEmpty())
                continue;
            const QString url = server.uris.first();
            entries.append(QVariantMap{
                {QStringLiteral("name"),
                 server.name.isEmpty() ? serverHostPort(url) : server.name},
                {QStringLiteral("url"), url},
                {QStringLiteral("remoteOnly"), server.remoteOnly},
            });
            tokens.append(server.accessToken);
        }
        if (!self)
            return;
        QMetaObject::invokeMethod(
            self.data(),
            [self, entries, tokens, serverError, cancel]() {
                if (!self || cancel->load())
                    return;
                self->m_plexAuthBusy = false;
                self->m_plexAuthServers = entries;
                self->m_plexAuthTokens = tokens;
                self->m_plexAuthStatus =
                    entries.isEmpty()
                        ? (serverError.isEmpty()
                               ? QStringLiteral("未发现可用的 Plex 服务器")
                               : QStringLiteral("发现服务器失败：%1").arg(serverError))
                        : QStringLiteral("已发现 %1 台服务器，选择一台保存并连接").arg(entries.size());
                self->m_plexCancel.reset();
                emit self->plexAuthChanged();
            },
            Qt::QueuedConnection);
    }));
}

void MediaLibraryService::cancelPlexPinLogin()
{
    if (!m_plexAuthBusy)
        return;
    if (m_plexCancel)
        m_plexCancel->store(true);
    m_plexCancel.reset();
    m_plexAuthBusy = false;
    m_plexAuthStatus = QStringLiteral("已取消 Plex 登录");
    emit plexAuthChanged();
}

void MediaLibraryService::reopenPlexAuthPage()
{
    if (!m_plexAuthUrl.isEmpty())
        QDesktopServices::openUrl(QUrl(m_plexAuthUrl));
}

void MediaLibraryService::savePlexServer(int index)
{
    if (index < 0 || index >= m_plexAuthServers.size() || index >= m_plexAuthTokens.size())
        return;
    const QVariantMap entry = m_plexAuthServers.at(index).toMap();
    const QString url = entry.value(QStringLiteral("url")).toString();
    const QString token = m_plexAuthTokens.at(index);
    if (url.isEmpty() || token.isEmpty())
        return;
    m_plexAuthStatus =
        QStringLiteral("正在保存 %1…").arg(entry.value(QStringLiteral("name")).toString());
    emit plexAuthChanged();
    // 令牌只从这里直接进入认证/凭据存储，不经过 QML。
    saveServerConnectionAsync(QStringLiteral("plex"), url, QString(), token,
                              QStringLiteral("apikey"));
}

void MediaLibraryService::disconnectServer()
{
    // 作废后台仍在进行的拉库：断开后旧结果不得再回填。
    ++m_serverGeneration;
    setServerBusy(false);
    m_sessions.clear();
    m_serverItems.clear();
    m_remoteItems.clear();
    m_playSessions.clear();
    QString credentialError;
    if (!credential::remove(credentialService(), kCredentialAccount, &credentialError))
        Log::warn(QStringLiteral("删除系统凭据失败：%1").arg(credentialError));
    clearLegacyServerKeys();
    m_serverProfileId.clear();
    if (m_settings) {
        m_settings->removeValue(QStringLiteral("media.server.id"));
        m_settings->save();
    }
    setServerStatus(QString());
    m_serverFailed = false;
    emit serverStatusChanged();
    rebuildItems();
    emit libraryChanged();
}

void MediaLibraryService::refreshServerLibrary()
{
    refreshAllServers();
}

void MediaLibraryService::refreshServerProfile(const QString &id)
{
    // 只动这一台：其它服务器保持现状，不因为某一台失败就被一起重拉。
    if (id.isEmpty()) {
        refreshAllServers();
        return;
    }
    refreshSession(id);
}

void MediaLibraryService::selectServerLibrary(const QString &libraryId)
{
    if (m_serverLibraryId == libraryId)
        return;
    m_serverLibraryId = libraryId;
    if (auto *primary = primarySession())
        primary->libraryId = libraryId;
    if (m_settings) {
        if (libraryId.isEmpty())
            m_settings->removeValue(QStringLiteral("media.server.libraryId"));
        else
            m_settings->setValue(QStringLiteral("media.server.libraryId"), libraryId);
        m_settings->save();
    }
    emit serverStatusChanged();
    // 库筛选只作用于主展示的那一台，其它服务器条目继续聚合。
    if (!m_serverProfileId.isEmpty())
        refreshSession(m_serverProfileId);
}

void MediaLibraryService::setServerPlaybackMode(const QString &mode)
{
    const QString normalized = (mode == QLatin1String("direct")
                                || mode == QLatin1String("transcode"))
        ? mode : QStringLiteral("auto");
    if (m_serverPlaybackMode == normalized)
        return;
    m_serverPlaybackMode = normalized;
    if (m_settings) {
        m_settings->setValue(QStringLiteral("media.server.playbackMode"), normalized);
        m_settings->save();
    }
    for (ServerSession &session : m_sessions) {
        if (auto jellyfin = std::dynamic_pointer_cast<JellyfinAdapter>(session.adapter))
            jellyfin->setPlaybackMode(normalized);
    }
    emit serverStatusChanged();
    refreshAllServers();
}

QVariantList MediaLibraryService::serverProfiles() const
{
    QVariantList out;
    const QJsonArray profiles = readServerProfiles(m_settings);
    for (const QJsonValue &value : profiles) {
        const QJsonObject profile = value.toObject();
        const QString id = profile.value(QStringLiteral("id")).toString();
        if (id.isEmpty())
            continue;
        const QString url = profile.value(QStringLiteral("url")).toString();
        const QString alias = profile.value(QStringLiteral("alias")).toString();
        const ServerSession *session = sessionFor(id);
        // 在线口径：有适配器且最近一次拉取没有失败；刷新中仍显示为在线。
        const bool online = session && session->adapter && session->failure.isEmpty();
        out << QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("kind"), profile.value(QStringLiteral("kind")).toString()},
            {QStringLiteral("url"), url},
            {QStringLiteral("alias"), alias},
            {QStringLiteral("name"), alias.isEmpty() ? serverHostPort(url) : alias},
            {QStringLiteral("active"), id == m_serverProfileId},
            {QStringLiteral("connected"), session && session->adapter},
            {QStringLiteral("online"), online},
            {QStringLiteral("busy"), session && session->busy},
            {QStringLiteral("failure"), session ? session->failure : QString()},
            {QStringLiteral("itemCount"), session ? session->items.size() : 0},
            // 上一次探测的时间（epoch ms，0 = 还没探过）；设置页据此写「最后检查 08:30」。
            {QStringLiteral("lastCheckedMs"), session ? session->lastCheckedMs : 0},
        };
    }
    return out;
}

bool MediaLibraryService::setServerAlias(const QString &id, const QString &alias)
{
    if (id.isEmpty())
        return false;
    const QString trimmed = alias.trimmed();
    QJsonArray profiles = readServerProfiles(m_settings);
    bool changed = false;
    for (int i = 0; i < profiles.size(); ++i) {
        QJsonObject profile = profiles.at(i).toObject();
        if (profile.value(QStringLiteral("id")).toString() != id)
            continue;
        if (trimmed.isEmpty())
            profile.remove(QStringLiteral("alias"));
        else
            profile.insert(QStringLiteral("alias"), trimmed);
        profiles.replace(i, profile);
        changed = true;
        break;
    }
    if (!changed)
        return false;
    writeServerProfiles(m_settings, profiles);
    if (ServerSession *session = sessionFor(id))
        session->alias = trimmed;
    // 媒体库角标/目录显示的是别名，改完同步重建。
    rebuildRemoteItems();
    emit serverStatusChanged();
    return true;
}

bool MediaLibraryService::selectServerProfile(const QString &id)
{
    ServerSession *session = sessionFor(id);
    if (!session) {
        // 会话缺失（例如启动时凭据缺失）：从配置与凭据重建这一台。
        QJsonObject profile;
        const QJsonArray profiles = readServerProfiles(m_settings);
        for (const QJsonValue &value : profiles) {
            if (value.toObject().value(QStringLiteral("id")).toString() == id) {
                profile = value.toObject();
                break;
            }
        }
        if (profile.isEmpty()) {
            setServerStatus(QStringLiteral("服务器配置不存在"));
            return false;
        }
        const QString kind = profile.value(QStringLiteral("kind")).toString();
        const QString url = profile.value(QStringLiteral("url")).toString();
        const QString userId = profile.value(QStringLiteral("userId")).toString();
        QString token = credential::read(credentialService(), profileCredentialAccount(id));
        if (token.isEmpty())
            token = credential::read(credentialService(), kCredentialAccount);
        if (token.isEmpty()) {
            setServerStatus(QStringLiteral("服务器配置缺少凭据，请重新输入密码或 Token"));
            return false;
        }
        ServerSession restored;
        restored.profileId = id;
        restored.kind = kind;
        restored.url = url;
        restored.user = kind == QLatin1String("plex") ? QUrl(url).host() : userId;
        restored.account = profile.value(QStringLiteral("account")).toString();
        restored.authMode = profile.value(QStringLiteral("authMode")).toString();
        restored.alias = profile.value(QStringLiteral("alias")).toString();
        if (restored.authMode.isEmpty())
            restored.authMode = QStringLiteral("password");
        restored.displayName = createAdapter(kind)->displayName();
        restored.adapter = createAdapter(kind);
        if (auto jellyfin = std::dynamic_pointer_cast<JellyfinAdapter>(restored.adapter))
            jellyfin->setPlaybackMode(m_serverPlaybackMode);
        restoreAdapterSession(restored.adapter, kind, QUrl(url), restored.user, token);
        m_sessions.append(restored);
        session = &m_sessions.last();
    }

    m_serverProfileId = id;
    if (m_settings) {
        m_settings->setValue(QStringLiteral("media.server.id"), id);
        m_settings->save();
    }
    syncPrimaryLegacyKeys();
    if (auto *primary = primarySession()) {
        m_libraries = primary->libraries;
        m_serverLibraryId = primary->libraryId;
    }
    m_serverFailed = false;
    recomputeServerState();
    emit serverStatusChanged();
    // 已经拉过库的服务器只切主展示；没有条目的才补拉一次。
    if (session->items.isEmpty() && session->adapter)
        refreshSession(id);
    return true;
}

void MediaLibraryService::removeServerProfile(const QString &id)
{
    QJsonArray profiles = readServerProfiles(m_settings);
    QJsonArray kept;
    for (const QJsonValue &value : profiles) {
        if (value.toObject().value(QStringLiteral("id")).toString() != id)
            kept.append(value);
    }
    writeServerProfiles(m_settings, kept);
    QString error;
    credential::remove(credentialService(), profileCredentialAccount(id), &error);

    // 只移除这一台；其它服务器继续聚合。
    for (int i = 0; i < m_sessions.size(); ++i) {
        if (m_sessions.at(i).profileId == id) {
            m_sessions.removeAt(i);
            break;
        }
    }
    if (id == m_serverProfileId) {
        m_serverProfileId = m_sessions.isEmpty() ? QString() : m_sessions.first().profileId;
        if (m_serverProfileId.isEmpty()) {
            clearLegacyServerKeys();
            m_libraries.clear();
            m_serverLibraryId.clear();
        } else {
            syncPrimaryLegacyKeys();
            if (auto *primary = primarySession()) {
                m_libraries = primary->libraries;
                m_serverLibraryId = primary->libraryId;
            }
        }
    }
    rebuildRemoteItems();
    recomputeServerState();
    emit serverStatusChanged();
    emit libraryChanged();
}

double MediaLibraryService::remoteResumePosition(const QString &path) const
{
    if (path.isEmpty())
        return -1.0;
    for (const ServerSession &session : m_sessions) {
        for (const MediaItem &item : session.items) {
            if (item.streamUrl.toString() == path)
                return item.resumeSeconds > 0.0 ? item.resumeSeconds : -1.0;
        }
    }
    return -1.0;
}

void MediaLibraryService::recordWatchProgress(const QString &path, double positionSeconds,
                                             double durationSeconds)
{
    if (path.isEmpty())
        return;
    // 与续播位置同一把钥匙：服务器地址先脱敏，配置目录里不留 api_key。
    const int before = m_watch.count();
    const QString key = canonicalPersistUrl(path);
    const double knownBefore = m_watch.entry(key).value(QStringLiteral("duration")).toDouble();
    m_watch.record(key, positionSeconds, durationSeconds);
    // 设置页那条「已记 N 条」只在第一次记下某个文件时变，不必每秒刷。
    // 但「时长这一列从无到有」也要发一次：队列里那一行就是靠它才从空白变成 1:23:45。
    const double knownAfter = m_watch.entry(key).value(QStringLiteral("duration")).toDouble();
    if (m_watch.count() != before || (knownBefore <= 0.0 && knownAfter > 0.0))
        emit watchHistoryChanged();
}

void MediaLibraryService::markWatched(const QString &path)
{
    if (path.isEmpty())
        return;
    const int before = m_watch.count();
    m_watch.markFinished(canonicalPersistUrl(path));
    if (m_watch.count() != before)
        emit watchHistoryChanged();
    Log::info(QStringLiteral("观看历史：记为看完 %1").arg(canonicalPersistUrl(path)));
}

int MediaLibraryService::watchHistoryCount() const
{
    return m_watch.count();
}

int MediaLibraryService::clearWatchHistory()
{
    const int removed = m_watch.count();
    if (removed <= 0)
        return 0;
    m_watch.clear();
    m_watch.flush();  // 清空也是状态跃迁：不能等下一次节流，否则退出前被杀就复活
    emit watchHistoryChanged();
    Log::info(QStringLiteral("观看历史：已清除 %1 条").arg(removed));
    return removed;
}

bool MediaLibraryService::watched(const QString &path) const
{
    return m_watch.isFinished(canonicalPersistUrl(path));
}

double MediaLibraryService::localResumeSeconds(const QString &path) const
{
    return m_watch.resumeSeconds(canonicalPersistUrl(path));
}

double MediaLibraryService::localKnownDuration(const QString &path) const
{
    return m_watch.entry(canonicalPersistUrl(path)).value(QStringLiteral("duration")).toDouble();
}

void MediaLibraryService::flushWatchHistory()
{
    m_watch.flush();
}

MediaLibraryService::ServerSession *MediaLibraryService::sessionFor(const QString &profileId)
{
    for (ServerSession &session : m_sessions) {
        if (session.profileId == profileId)
            return &session;
    }
    return nullptr;
}

const MediaLibraryService::ServerSession *MediaLibraryService::sessionFor(
    const QString &profileId) const
{
    for (const ServerSession &session : m_sessions) {
        if (session.profileId == profileId)
            return &session;
    }
    return nullptr;
}

MediaLibraryService::ServerSession *MediaLibraryService::primarySession()
{
    return sessionFor(m_serverProfileId);
}

const MediaLibraryService::ServerSession *MediaLibraryService::primarySession() const
{
    return sessionFor(m_serverProfileId);
}

QString MediaLibraryService::serverName() const
{
    if (const ServerSession *primary = primarySession())
        return primary->displayName;
    return m_serverKind.isEmpty() ? QString() : m_serverKind;
}

void MediaLibraryService::refreshAllServers(bool quiet)
{
    // 这里不按总开关拦：走到这里的都是「有人明确要求连一下」的路径（保存配置、重试某台），
    // 启动时的自动拉取由 load() 里的定时器把关就够了。拦在这里会让
    // 「刚保存的服务器明明配置对了却一直不出片」变成难查的哑失败。
    if (m_sessions.isEmpty()) {
        m_serverFailed = false;
        setServerStatus(QStringLiteral("未连接媒体服务器"));
        setServerBusy(false);
        return;
    }
    // 一次批量刷新共用一个代次；期间新增/删除配置会让旧结果自动作废。
    ++m_serverGeneration;
    m_serverQuietRefresh = quiet;
    if (!quiet) {
        setServerStatus(QStringLiteral("正在拉取媒体库…"));
        setServerBusy(true);
    }
    const QStringList ids = [this]() {
        QStringList out;
        for (const ServerSession &session : m_sessions)
            out << session.profileId;
        return out;
    }();
    for (const QString &id : ids)
        refreshSession(id, quiet);
}

void MediaLibraryService::refreshSession(const QString &profileId, bool quiet)
{
    ServerSession *session = sessionFor(profileId);
    if (!session) {
        recomputeServerState();
        return;
    }
    if (!session->adapter) {
        session->failure = QStringLiteral("缺少凭据，请重新输入密码或 Token");
        recomputeServerState();
        return;
    }

    session->busy = true;
    setServerBusy(true);
    if (!quiet)
        setServerStatus(QStringLiteral("正在拉取媒体库…"));

    const QString kind = session->kind;
    const QString base = session->url;
    const QString userId = session->user;
    const QString token = session->adapter->accessToken();
    const QString libraryId = session->libraryId;
    const bool needLibraries = session->libraries.isEmpty();
    const QString playbackMode = m_serverPlaybackMode;
    const quint64 generation = m_serverGeneration;
    QPointer<MediaLibraryService> self(this);

    QThreadPool::globalInstance()->start(new FunctionTask(
        [self, profileId, kind, base, userId, token, libraryId, needLibraries, playbackMode,
         generation]() {
            // 只做网络请求；MediaItem 拷回 UI 线程后再映射，避免跨线程读成员。
            auto adapter = createAdapter(kind);
            if (auto jellyfin = std::dynamic_pointer_cast<JellyfinAdapter>(adapter))
                jellyfin->setPlaybackMode(playbackMode);

            QString resolvedUserId = userId;
            QString failure;
            if (kind == QLatin1String("plex")) {
                restoreAdapterSession(adapter, kind, QUrl(base), QUrl(base).host(), token);
            } else if (resolvedUserId.isEmpty()) {
                // 旧配置只有凭据、没有 userId：先用 /Users/Me 反查。
                const auto probe = std::dynamic_pointer_cast<JellyfinAdapter>(adapter);
                const auto auth = probe->authenticateWithApiKey(QUrl(base), token);
                if (!auth.ok) {
                    failure = auth.error;
                } else {
                    resolvedUserId = auth.userId;
                    probe->restoreSession(QUrl(base), resolvedUserId, token);
                }
            } else {
                restoreAdapterSession(adapter, kind, QUrl(base), resolvedUserId, token);
            }

            QVariantList libraries;
            QList<MediaItem> all;
            if (failure.isEmpty() && needLibraries) {
                const auto fetched = adapter->fetchLibraries();
                for (const auto &library : fetched) {
                    libraries << QVariantMap{{QStringLiteral("id"), library.id},
                                             {QStringLiteral("name"), library.name}};
                }
            }
            if (failure.isEmpty()) {
                int offset = 0;
                bool hasMore = true;
                while (hasMore && all.size() < kMaxItems) {
                    const auto page = adapter->fetchItems(libraryId, offset, 200);
                    if (!page.error.isEmpty()) {
                        failure = page.error;
                        break;
                    }
                    all.append(page.items);
                    offset += page.items.size();
                    hasMore = page.hasMore && !page.items.isEmpty();
                }
            }

            if (!self)
                return;
            QMetaObject::invokeMethod(
                self.data(),
                [self, profileId, resolvedUserId, libraries, all, failure, generation]() {
                    if (!self)
                        return;
                    self->applyServerRefresh(profileId, resolvedUserId, libraries, all, failure,
                                             generation);
                },
                Qt::QueuedConnection);
        }));
}

void MediaLibraryService::rebuildRemoteItems()
{
    m_serverItems.clear();
    m_remoteItems.clear();
    for (const ServerSession &session : m_sessions) {
        const QString displayName =
            session.alias.isEmpty() ? serverHostPort(session.url) : session.alias;
        for (const MediaItem &item : session.items) {
            m_serverItems.append(item);
            m_remoteItems << mapRemoteItem(item, session.profileId, displayName);
        }
    }
    rebuildItems();
}

void MediaLibraryService::recomputeServerState()
{
    if (m_sessions.isEmpty()) {
        m_serverFailed = false;
        setServerStatus(QString());
        return;
    }
    int online = 0;
    int totalItems = 0;
    bool anyBusy = false;
    QString firstFailure;
    for (const ServerSession &session : m_sessions) {
        if (session.busy)
            anyBusy = true;
        totalItems += static_cast<int>(session.items.size());
        if (session.failure.isEmpty() && session.adapter) {
            ++online;
        } else if (firstFailure.isEmpty() && !session.failure.isEmpty()) {
            firstFailure = session.failure;
        }
    }
    if (anyBusy) {
        m_serverFailed = false;
        // 后台体检不动总状态文案：卡片上各自的「检查中」已经够说明问题了。
        if (!m_serverQuietRefresh)
            setServerStatus(QStringLiteral("正在拉取媒体库…（%1 台）").arg(m_sessions.size()));
        return;
    }
    if (online == 0) {
        m_serverFailed = true;
        setServerStatus(QStringLiteral("媒体服务器不可用：%1")
                            .arg(firstFailure.isEmpty() ? QStringLiteral("未连接") : firstFailure));
        return;
    }
    m_serverFailed = false;
    if (online < m_sessions.size())
        setServerStatus(QStringLiteral("已连接 %1/%2 台服务器 · %3 项")
                            .arg(online).arg(m_sessions.size()).arg(totalItems));
    else
        setServerStatus(QStringLiteral("已连接 %1 台服务器 · %2 项").arg(online).arg(totalItems));
}

void MediaLibraryService::syncPrimaryLegacyKeys()
{
    const ServerSession *primary = primarySession();
    if (!primary) {
        clearLegacyServerKeys();
        return;
    }
    m_serverKind = primary->kind;
    m_serverUrl = primary->url;
    m_serverUser = primary->user;
    m_serverAccount = primary->account;
    m_serverAuthMode = primary->authMode;
    m_serverLibraryId = primary->libraryId;
    m_libraries = primary->libraries;
    if (!m_settings)
        return;
    m_settings->setValue(QStringLiteral("media.server.id"), primary->profileId);
    m_settings->setValue(QStringLiteral("media.server.kind"), m_serverKind);
    m_settings->setValue(QStringLiteral("media.server.url"), m_serverUrl);
    m_settings->setValue(QStringLiteral("media.server.userId"), m_serverUser);
    m_settings->setValue(QStringLiteral("media.server.authMode"), m_serverAuthMode);
    if (m_serverAccount.isEmpty())
        m_settings->removeValue(QStringLiteral("media.server.user"));
    else
        m_settings->setValue(QStringLiteral("media.server.user"), m_serverAccount);
    if (m_serverLibraryId.isEmpty())
        m_settings->removeValue(QStringLiteral("media.server.libraryId"));
    else
        m_settings->setValue(QStringLiteral("media.server.libraryId"), m_serverLibraryId);
    // 明文键必须消失：token 只在系统凭据存储里。
    m_settings->removeValue(QStringLiteral("media.server.token"));
    m_settings->save();
}

void MediaLibraryService::clearLegacyServerKeys()
{
    m_serverKind.clear();
    m_serverUrl.clear();
    m_serverUser.clear();
    m_serverAccount.clear();
    m_serverAuthMode = QStringLiteral("password");
    m_libraries.clear();
    m_serverLibraryId.clear();
    if (!m_settings)
        return;
    m_settings->removeValue(QStringLiteral("media.server.kind"));
    m_settings->removeValue(QStringLiteral("media.server.url"));
    m_settings->removeValue(QStringLiteral("media.server.userId"));
    m_settings->removeValue(QStringLiteral("media.server.user"));
    m_settings->removeValue(QStringLiteral("media.server.authMode"));
    m_settings->removeValue(QStringLiteral("media.server.token"));
    m_settings->removeValue(QStringLiteral("media.server.libraryId"));
    m_settings->save();
}

QString MediaLibraryService::tokenForUrl(const QString &url) const
{
    const QUrl parsed(url);
    // 先按协议+主机+端口匹配，确保多服务器时用对令牌。
    for (const ServerSession &session : m_sessions) {
        if (!session.adapter)
            continue;
        const QUrl base(session.url);
        if (base.host().isEmpty())
            continue;
        if (base.host().compare(parsed.host(), Qt::CaseInsensitive) != 0)
            continue;
        if (base.port() != parsed.port())
            continue;
        const QString token = session.adapter->accessToken();
        if (!token.isEmpty())
            return token;
    }
    // 主机不匹配时不得借用其它服务器的令牌：占位 URL 可能来自已删除的配置。
    return QString();
}

void MediaLibraryService::applyServerRefresh(const QString &profileId, const QString &userId,
                                             const QVariantList &libraries,
                                             const QList<MediaItem> &items,
                                             const QString &failure, quint64 generation)
{
    // 配置已变：旧请求的结果直接丢弃。
    if (generation != m_serverGeneration)
        return;
    ServerSession *session = sessionFor(profileId);
    if (!session)
        return;
    session->busy = false;
    // 成功与失败都算「检查过」：卡片要能回答「这个在线状态是什么时候确认的」。
    session->lastCheckedMs = QDateTime::currentMSecsSinceEpoch();

    // 后台补查到的 userId 写回会话与配置，避免每次启动重复探测。
    if (!userId.isEmpty() && session->user != userId) {
        session->user = userId;
        if (m_settings) {
            QJsonArray profiles = readServerProfiles(m_settings);
            bool changed = false;
            for (int i = 0; i < profiles.size(); ++i) {
                QJsonObject profile = profiles.at(i).toObject();
                if (profile.value(QStringLiteral("id")).toString() != profileId)
                    continue;
                if (profile.value(QStringLiteral("userId")).toString() == userId)
                    break;
                profile.insert(QStringLiteral("userId"), userId);
                profiles.replace(i, profile);
                changed = true;
                break;
            }
            if (changed)
                writeServerProfiles(m_settings, profiles);
            if (profileId == m_serverProfileId) {
                m_settings->setValue(QStringLiteral("media.server.userId"), userId);
                m_settings->save();
            }
        }
    }

    if (!libraries.isEmpty())
        session->libraries = libraries;
    if (!session->libraries.isEmpty()) {
        bool found = session->libraryId.isEmpty();
        for (const QVariant &value : session->libraries) {
            if (value.toMap().value(QStringLiteral("id")).toString() == session->libraryId) {
                found = true;
                break;
            }
        }
        if (!found)
            session->libraryId.clear();
    }

    if (!failure.isEmpty()) {
        session->failure = failure;
        Log::warn(QStringLiteral("媒体服务器拉取失败（%1）：%2")
                      .arg(session->displayName, failure));
    } else {
        session->failure.clear();
        session->items = items;
        Log::info(QStringLiteral("媒体服务器媒体库：%1 项（%2）")
                      .arg(items.size()).arg(session->displayName));
    }

    rebuildRemoteItems();
    if (profileId == m_serverProfileId) {
        m_libraries = session->libraries;
        m_serverLibraryId = session->libraryId;
        if (m_settings) {
            if (m_serverLibraryId.isEmpty())
                m_settings->removeValue(QStringLiteral("media.server.libraryId"));
            else
                m_settings->setValue(QStringLiteral("media.server.libraryId"), m_serverLibraryId);
            m_settings->save();
        }
    }
    bool anyBusy = false;
    for (const ServerSession &entry : m_sessions) {
        if (entry.busy) {
            anyBusy = true;
            break;
        }
    }
    if (!anyBusy)
        setServerBusy(false);
    if (!anyBusy)
        m_serverQuietRefresh = false;
    recomputeServerState();
    emit libraryChanged();
}

QVariantMap MediaLibraryService::mapRemoteItem(const MediaItem &item, const QString &serverId,
                                               const QString &serverName) const
{
    const QString stream = item.streamUrl.toString();
    QString title = item.name;
    if (item.type == QLatin1String("episode") && !item.seriesName.isEmpty()) {
        title = QStringLiteral("%1 S%2E%3 — %4")
                    .arg(item.seriesName)
                    .arg(item.season, 2, 10, QLatin1Char('0'))
                    .arg(item.episode, 2, 10, QLatin1Char('0'))
                    .arg(item.name);
    }
    const int totalSeconds = static_cast<int>(item.durationSeconds);
    QVariantMap map;
    // 不同服务器的 ratingKey 可能相同：展示层 id 必须带配置前缀。
    map.insert(QStringLiteral("id"), serverId + QLatin1Char(':') + item.id);
    map.insert(QStringLiteral("serverId"), serverId);
    map.insert(QStringLiteral("title"), title);
    map.insert(QStringLiteral("fileName"), item.name);
    map.insert(QStringLiteral("path"), stream);
    map.insert(QStringLiteral("url"), item.posterUrl.toString());
    map.insert(QStringLiteral("folder"), serverName);
    map.insert(QStringLiteral("serverName"), serverName);
    map.insert(QStringLiteral("suffix"),
               item.container.isEmpty() ? QStringLiteral("stream") : item.container);
    map.insert(QStringLiteral("size"), qint64{0});
    map.insert(QStringLiteral("sizeText"),
               QStringLiteral("%1:%2").arg(totalSeconds / 60).arg(totalSeconds % 60, 2, 10,
                                                                 QLatin1Char('0')));
    map.insert(QStringLiteral("modified"), QString());
    map.insert(QStringLiteral("modifiedText"), QStringLiteral("—"));
    map.insert(QStringLiteral("thumb"), QString());
    map.insert(QStringLiteral("poster"), item.posterUrl.toString());
    map.insert(QStringLiteral("remote"), true);
    map.insert(QStringLiteral("type"), QStringLiteral("video"));
    map.insert(QStringLiteral("contentType"), item.type);
    map.insert(QStringLiteral("seriesId"), item.seriesId);
    map.insert(QStringLiteral("seriesName"), item.seriesName);
    map.insert(QStringLiteral("season"), item.season);
    map.insert(QStringLiteral("episode"), item.episode);
    map.insert(QStringLiteral("durationSeconds"), item.durationSeconds);
    map.insert(QStringLiteral("resumeSeconds"), item.resumeSeconds);
    map.insert(QStringLiteral("played"), item.played);
    map.insert(QStringLiteral("videoCodec"), item.videoCodec);
    map.insert(QStringLiteral("audioCodec"), item.audioCodec);
    // 检索元数据（T-37）。字符串列表转 QVariantList：QML 侧要能直接 .length / 下标，
    // QStringList 在 JS 里不是数组。服务器没给的项原样给出空数组 / 0，界面显示「未知」。
    QVariantList genres;
    genres.reserve(item.genres.size());
    for (const QString &genre : item.genres)
        genres.append(genre);
    QVariantList actors;
    actors.reserve(item.actors.size());
    for (const QString &actor : item.actors)
        actors.append(actor);
    map.insert(QStringLiteral("genres"), genres);
    map.insert(QStringLiteral("year"), item.year);
    map.insert(QStringLiteral("actors"), actors);
    map.insert(QStringLiteral("lastPlayedMs"), item.lastPlayedMs);
    return map;
}

bool MediaLibraryService::reportRemoteProgress(const QString &path, double positionSeconds,
                                               bool stopped)
{
    if (m_sessions.isEmpty() || path.isEmpty() || positionSeconds <= 0.0)
        return false;
    for (const ServerSession &session : m_sessions) {
        if (!session.adapter)
            continue;
        for (const MediaItem &item : session.items) {
        if (item.streamUrl.toString() != path)
            continue;
        QString &sessionId = m_playSessions[path];
        if (sessionId.isEmpty()) {
            sessionId = QStringLiteral("palune-%1-%2")
                            .arg(item.id)
                            .arg(QDateTime::currentMSecsSinceEpoch());
        }
        UserState state;
        state.itemId = item.id;
        state.positionSeconds = positionSeconds;
        state.played = stopped;
        const auto result = session.adapter->reportProgress(sessionId, item, state);
        if (stopped)
            m_playSessions.remove(path);
        if (result.ok) {
            Log::info(QStringLiteral("播放进度回写：%1s（%2）")
                          .arg(positionSeconds, 0, 'f', 1)
                          .arg(stopped ? QStringLiteral("stop") : QStringLiteral("progress")));
        } else {
            Log::warn(QStringLiteral("播放进度回写失败：%1").arg(result.error));
        }
        return result.ok;
        }
    }
    if (m_serverItems.isEmpty())
        return false; // 还在拉库或已在退出流程中拆除
    Log::warn(QStringLiteral("播放进度回写：未匹配到服务器条目 %1")
                  .arg(canonicalPersistUrl(path)));
    return false;
}

namespace {
const QString kTokenPlaceholder = QStringLiteral("PALUNE_TOKEN");

QString replaceApiKey(const QString &url, const QString &value)
{
    QUrl parsed(url);
    if (!parsed.isValid() || parsed.isLocalFile() || parsed.scheme().isEmpty())
        return url;
    QUrlQuery query(parsed);
    const auto items = query.queryItems();
    bool changed = false;
    QList<QPair<QString, QString>> replaced;
    replaced.reserve(items.size());
    for (const auto &item : items) {
        // Jellyfin 用 api_key，Plex 用 X-Plex-Token；两者都必须换成占位符，
        // 否则令牌会随队列/最近记录落盘。
        if (item.first.compare(QStringLiteral("api_key"), Qt::CaseInsensitive) == 0
            || item.first.compare(QStringLiteral("X-Plex-Token"), Qt::CaseInsensitive) == 0) {
            replaced.append({item.first, value});
            changed = true;
        } else {
            replaced.append(item);
        }
    }
    if (!changed)
        return url;
    query.setQueryItems(replaced);
    parsed.setQuery(query);
    return parsed.toString(QUrl::FullyEncoded);
}
} // namespace

QString MediaLibraryService::canonicalPersistUrl(const QString &url) const
{
    return replaceApiKey(url, kTokenPlaceholder);
}

QString MediaLibraryService::resolvePlaybackUrl(const QString &url) const
{
    if (!url.contains(kTokenPlaceholder))
        return url;
    const QString token = tokenForUrl(url);
    if (token.isEmpty())
        return QString();
    return replaceApiKey(url, token);
}

void MediaLibraryService::registerAdapter(std::shared_ptr<MediaServerAdapter> adapter)
{
    if (!adapter)
        return;
    for (const auto &existing : m_adapters) {
        if (existing->id() == adapter->id()) {
            Log::warn(QStringLiteral("媒体库适配器重复注册：%1").arg(adapter->id()));
            return;
        }
    }
    m_adapters.push_back(std::move(adapter));
    Log::info(QStringLiteral("媒体库适配器已注册：%1").arg(m_adapters.back()->id()));
    emit adaptersChanged();
}

void MediaLibraryService::unregisterAdapter(const QString &id)
{
    for (int i = 0; i < m_adapters.size(); ++i) {
        if (m_adapters.at(i)->id() == id) {
            m_adapters.removeAt(i);
            emit adaptersChanged();
            return;
        }
    }
}

void MediaLibraryService::refresh()
{
    if (!m_sessions.isEmpty())
        refreshAllServers();
    if (m_roots.isEmpty()) {
        emit libraryChanged();
        return;
    }
    scanInBackground();
}

void MediaLibraryService::addRoot()
{
    const QString start = m_roots.isEmpty() ? QDir::homePath() : m_roots.last();
    const QString dir = QFileDialog::getExistingDirectory(
        nullptr, QCoreApplication::translate("Palune", "选择视频目录"), start);
    if (dir.isEmpty())
        return;
    addRootPath(dir);
}

// 拖入/粘贴目录走这条路径：与对话框入口共用同一份去重与持久化逻辑。
// 返回值：0 = 已添加，1 = 已存在，2 = 路径无效或不是目录。
int MediaLibraryService::addRootPath(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty())
        return 2;
    const QFileInfo info(trimmed);
    if (!info.exists() || !info.isDir())
        return 2;
    // 归一化：粘贴来的路径常带尾分隔符（`D:\Movies\`）或是正斜杠写法，
    // 走 QDir::absolutePath 去掉尾分隔符，否则同一个目录会被当成两条。
    const QString normalized = QDir::fromNativeSeparators(QDir(trimmed).absolutePath());
    if (normalized.isEmpty())
        return 2;
    if (m_roots.contains(normalized))
        return 1;
    m_roots << normalized;
    emit rootsChanged();
    if (m_settings) {
        m_settings->setValue(QStringLiteral("library.roots"), m_roots);
        m_settings->save();
    }
    scanInBackground();
    return 0;
}

void MediaLibraryService::removeRoot(const QString &path)
{
    const QString normalized = QDir::fromNativeSeparators(path);
    const int index = m_roots.indexOf(normalized);
    if (index < 0)
        return;
    m_roots.removeAt(index);
    emit rootsChanged();
    if (m_settings) {
        m_settings->setValue(QStringLiteral("library.roots"), m_roots);
        m_settings->save();
    }
    scanInBackground();
}

void MediaLibraryService::hideItems(const QVariantList &paths)
{
    bool changed = false;
    for (const QVariant &entry : paths) {
        const QString key = hiddenItemKey(entry.toString());
        if (key.isEmpty() || m_hiddenPaths.contains(key))
            continue;
        m_hiddenPaths.insert(key);
        changed = true;
    }
    if (!changed)
        return;
    if (m_settings) {
        QStringList stored = m_hiddenPaths.values();
        stored.sort();
        m_settings->setValue(QStringLiteral("library.hiddenPaths"), stored);
        m_settings->save();
    }
    rebuildItems();
    Log::info(QStringLiteral("媒体库已隐藏 %1 条条目（文件未删除）").arg(m_hiddenPaths.size()));
}

bool MediaLibraryService::revealInExplorer(const QString &path)
{
    const QString trimmed = path.trimmed();
    if (trimmed.isEmpty() || trimmed.contains(QStringLiteral("://")))
        return false;
    const QFileInfo info(trimmed);
    if (!info.exists())
        return false;
    const QString native = QDir::toNativeSeparators(info.absoluteFilePath());
#if defined(Q_OS_WIN)
    return QProcess::startDetached(QStringLiteral("explorer.exe"),
                                   QStringList{QStringLiteral("/select,"), native});
#elif defined(Q_OS_MACOS)
    return QProcess::startDetached(QStringLiteral("open"),
                                   QStringList{QStringLiteral("-R"), native});
#else
    return QDesktopServices::openUrl(QUrl::fromLocalFile(info.absolutePath()));
#endif
}

void MediaLibraryService::rescan()
{
    scanInBackground();
}

void MediaLibraryService::cancelScan()
{
    if (!m_scanning)
        return;
    // 只中止，不删任何东西：已建索引留在盘上，下次扫描会接着用。
    m_scanAbort->store(true);
    setScanning(false);
    setScanStatus(QCoreApplication::translate("Palune", "已取消扫描（已建索引保留）"));
    m_scanTotal = 0;
    m_scanDone = 0;
    emit scanProgressChanged();
    Log::info(QStringLiteral("媒体库扫描已取消：索引停留在已发布的部分"));
}

void MediaLibraryService::setViewMode(const QString &mode)
{
    if (mode != QLatin1String("poster") && mode != QLatin1String("list"))
        return;
    if (m_viewMode == mode)
        return;
    m_viewMode = mode;
    emit viewModeChanged();
    if (m_settings) {
        m_settings->setValue(QStringLiteral("library.viewMode"), mode);
        m_settings->save();
    }
}

void MediaLibraryService::clearThumbCache()
{
    clearDirectory(thumbDir());
    // 索引里的 poster 指向已删除的文件，先清空，避免 QML 继续显示失效图片。
    for (QVariant &entry : m_items) {
        QVariantMap item = entry.toMap();
        if (item.value(QStringLiteral("remote")).toBool())
            continue;
        item.insert(QStringLiteral("poster"), QString());
        entry = item;
    }
    emit itemsChanged();
    setScanStatus(QStringLiteral("已清理缩略图缓存（可重建）"));
    Log::info(QStringLiteral("已清理缩略图缓存：%1").arg(thumbDir()));
    if (!m_roots.isEmpty())
        scanInBackground();
}

void MediaLibraryService::rebuildLibraryIndex()
{
    QFile::remove(indexFile());
    clearDirectory(thumbDir());
    m_localItems.clear();
    rebuildItems();
    emit libraryChanged();
    setScanStatus(QStringLiteral("索引已删除，正在重新扫描…"));
    Log::info(QStringLiteral("媒体库索引已重建：%1").arg(indexFile()));
    if (!m_roots.isEmpty())
        scanInBackground();
}

void MediaLibraryService::trimThumbCache()
{
    const int limitMb = m_settings
        ? qBound(100, m_settings->value(QStringLiteral("storage.thumbCacheLimitMb"), 2000).toInt(), 20000)
        : 2000;
    const int pruned = pruneThumbDir(thumbDir(), static_cast<qint64>(limitMb) * 1024 * 1024);
    setScanStatus(pruned > 0
        ? QStringLiteral("已按上限 %1 MB 清理 %2 个最旧缩略图").arg(limitMb).arg(pruned)
        : QStringLiteral("缩略图缓存未超过上限 %1 MB").arg(limitMb));
}

void MediaLibraryService::useShotSeriesFixture()
{
    // 一部两季共六集的剧，覆盖续播的三条分支：
    // S1E1 看完、S1E2 看完、S1E3 看了 15 分钟 → 应该是「继续 S1E3」。
    ServerSession session;
    session.profileId = QStringLiteral("shot-server");
    session.kind = QStringLiteral("jellyfin");
    session.url = QStringLiteral("http://shot.local:8096");
    session.account = QStringLiteral("shot");
    session.alias = QStringLiteral("家庭影音");
    session.displayName = session.alias;

    struct Row
    {
        int season;
        int episode;
        bool played;
        double resumeSeconds;
        const char *name;
    };
    const Row rows[] = {
        {1, 1, true, 0.0, "第一集 试播"},
        {1, 2, true, 0.0, "第二集 起因"},
        {1, 3, false, 900.0, "第三集 转折"},
        {1, 4, false, 0.0, "第四集 失序"},
        {2, 1, false, 0.0, "第五集 归途"},
        {2, 2, false, 0.0, "第六集 收束"},
    };
    int index = 0;
    for (const Row &row : rows) {
        MediaItem item;
        item.id = QStringLiteral("shot-%1").arg(++index);
        item.name = QString::fromUtf8(row.name);
        item.type = QStringLiteral("episode");
        item.seriesId = QStringLiteral("shot-series");
        item.seriesName = QStringLiteral("示例剧集");
        item.season = row.season;
        item.episode = row.episode;
        item.played = row.played;
        item.resumeSeconds = row.resumeSeconds;
        item.durationSeconds = 2700.0;
        item.container = QStringLiteral("mkv");
        item.streamUrl = QUrl(QStringLiteral("http://shot.local:8096/video/%1").arg(item.id));
        session.items.append(item);
    }

    m_sessions.clear();
    m_sessions.append(session);
    rebuildRemoteItems();
    setServerStatus(QStringLiteral("已连接"));
}

void MediaLibraryService::useShotMetaFixture()
{
    // 检索与去重取证（B4 / T-37）：三部服务器电影带类型/年份/演员/最近观看，
    // 其中「迷宫」与下面那条本地条目同片 —— 界面应只出现一条，并标「本机也有」。
    struct Row
    {
        const char *name;
        const char *genre;
        int year;
        const char *actor;
        qint64 lastPlayedMs;
    };
    const Row rows[] = {
        {"迷宫", "动画", 2024, "张三", 1766743200000LL}, // 2026-12-26T10:00Z
        {"长夜", "剧情", 2019, "王五", 1766656800000LL}, // 2026-12-25T10:00Z
        {"星际", "科幻", 2024, "张三", 0},
    };

    ServerSession session;
    session.profileId = QStringLiteral("shot-server");
    session.kind = QStringLiteral("jellyfin");
    session.url = QStringLiteral("http://shot.local:8096");
    session.account = QStringLiteral("shot");
    session.alias = QStringLiteral("家庭影音");
    session.displayName = session.alias;

    int index = 0;
    for (const Row &row : rows) {
        MediaItem item;
        item.id = QStringLiteral("shot-meta-%1").arg(++index);
        item.name = QString::fromUtf8(row.name);
        item.type = QStringLiteral("movie");
        item.durationSeconds = 6900.0;
        item.container = QStringLiteral("mkv");
        item.genres = QStringList{QString::fromUtf8(row.genre)};
        item.year = row.year;
        item.actors = QStringList{QString::fromUtf8(row.actor)};
        item.lastPlayedMs = row.lastPlayedMs;
        item.streamUrl = QUrl(QStringLiteral("http://shot.local:8096/video/%1").arg(item.id));
        session.items.append(item);
    }

    // 与「迷宫」同片的本地条目：本地扫描不认元数据，只认文件名 —— 判重靠归一化标题。
    QVariantMap local;
    local.insert(QStringLiteral("id"), QStringLiteral("local-shot-maze"));
    local.insert(QStringLiteral("title"), QString::fromUtf8("迷宫"));
    local.insert(QStringLiteral("fileName"), QStringLiteral("迷宫.2024.1080p.mkv"));
    local.insert(QStringLiteral("path"), QStringLiteral("D:/shot/迷宫.2024.1080p.mkv"));
    local.insert(QStringLiteral("folder"), QString::fromUtf8("本地影片"));
    local.insert(QStringLiteral("suffix"), QStringLiteral("mkv"));
    local.insert(QStringLiteral("size"), qint64{1288490188});
    local.insert(QStringLiteral("sizeText"), QStringLiteral("1.2 GB"));
    local.insert(QStringLiteral("modified"), QStringLiteral("2026-12-20T10:00:00"));
    local.insert(QStringLiteral("modifiedText"), QStringLiteral("2026-12-20"));
    local.insert(QStringLiteral("type"), QStringLiteral("video"));
    local.insert(QStringLiteral("remote"), false);
    m_localItems = QVariantList{local};

    m_sessions.clear();
    m_sessions.append(session);
    rebuildRemoteItems();
    rebuildItems();
    setServerStatus(QStringLiteral("已连接"));
}

void MediaLibraryService::openLibraryDir()
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(AppPaths::configDir() + QStringLiteral("/library")));
}

QString MediaLibraryService::indexFile() const
{
    return AppPaths::configDir() + QStringLiteral("/library/index.json");
}

QVariantMap MediaLibraryService::pickSeriesResume(const QVariantList &episodes) const
{
    struct Episode
    {
        int season = 0;
        int episode = 0;
        bool played = false;
        double resumeSeconds = 0.0;
        QString path;
        QString title;
    };

    QList<Episode> list;
    list.reserve(episodes.size());
    for (const QVariant &raw : episodes) {
        QVariantMap map = raw.toMap();
        const QString path = map.value(QStringLiteral("path")).toString();
        // 本地观看历史优先：服务器那份 played / resumeSeconds 在没有服务器账号闭环、
        // 或者被别的客户端改过的时候都不可靠；「这台机器刚把这一集演完了」是更强的事实。
        if (!path.isEmpty())
            WatchHistory::applyToEpisode(map, m_watch.entry(canonicalPersistUrl(path)));
        Episode e;
        e.season = map.value(QStringLiteral("season")).toInt();
        e.episode = map.value(QStringLiteral("episode")).toInt();
        e.played = map.value(QStringLiteral("played")).toBool();
        e.resumeSeconds = map.value(QStringLiteral("resumeSeconds")).toDouble();
        e.path = path;
        e.title = map.value(QStringLiteral("title")).toString();
        if (e.path.isEmpty())
            continue;
        list.append(e);
    }
    if (list.isEmpty())
        return {};

    // 季集顺序：服务器给的顺序不保证（多季混排、上限截断），续播必须按季 + 集排。
    std::sort(list.begin(), list.end(), [](const Episode &a, const Episode &b) {
        if (a.season != b.season)
            return a.season < b.season;
        if (a.episode != b.episode)
            return a.episode < b.episode;
        return a.path < b.path;
    });

    auto pack = [](const Episode &e, const QString &kind) {
        QVariantMap out;
        out.insert(QStringLiteral("kind"), kind);
        out.insert(QStringLiteral("path"), e.path);
        out.insert(QStringLiteral("title"), e.title);
        out.insert(QStringLiteral("season"), e.season);
        out.insert(QStringLiteral("episode"), e.episode);
        out.insert(QStringLiteral("seconds"), e.resumeSeconds);
        return out;
    };

    // 1) 有「看了一半」的一集：接着进度最靠后的那一集（同分取季集更靠后的）。
    int resumeIndex = -1;
    for (int i = 0; i < list.size(); ++i) {
        const Episode &e = list.at(i);
        if (e.played || e.resumeSeconds <= 0.0)
            continue;
        if (resumeIndex < 0)
            resumeIndex = i;
        else if (e.resumeSeconds > list.at(resumeIndex).resumeSeconds
                 || (e.resumeSeconds == list.at(resumeIndex).resumeSeconds))
            resumeIndex = i;
    }
    if (resumeIndex >= 0)
        return pack(list.at(resumeIndex), QStringLiteral("resume"));

    // 2) 已看完若干集：给顺序上的下一集；都看完了就找前面跳过没看的，仍没有则 none。
    int lastPlayed = -1;
    int firstUnplayed = -1;
    for (int i = 0; i < list.size(); ++i) {
        if (list.at(i).played) {
            lastPlayed = i;
        } else if (firstUnplayed < 0) {
            firstUnplayed = i;
        }
    }
    if (lastPlayed >= 0) {
        if (lastPlayed + 1 < list.size())
            return pack(list.at(lastPlayed + 1), QStringLiteral("next"));
        if (firstUnplayed >= 0)
            return pack(list.at(firstUnplayed), QStringLiteral("next"));
        QVariantMap out;
        out.insert(QStringLiteral("kind"), QStringLiteral("none"));
        return out;
    }

    // 3) 一集都没看过：从第一集开始（按钮文案与「继续」区分开）。
    return pack(list.first(), QStringLiteral("first"));
}

QString MediaLibraryService::thumbDir() const
{
    return AppPaths::configDir() + QStringLiteral("/library/thumbs");
}

void MediaLibraryService::scanInBackground()
{
    if (!m_enabled)
        return;
    if (m_scanning || m_roots.isEmpty())
        return;

    setScanning(true);
    setScanStatus(QCoreApplication::translate("Palune", "正在扫描…"));
    // 新一轮扫描从零开始计数；abort 也要复位——上一次「取消」留下的 true 不能让新一轮立刻退出。
    m_scanAbort->store(false);
    m_scanFound = 0;
    m_scanTotal = 0;
    m_scanDone = 0;
    emit scanProgressChanged();
    const QStringList roots = m_roots;
    const QString thumbs = thumbDir();
    // 缩略图缓存上限（MB）在扫描结束时按「最旧优先」淘汰；默认 2000 MB。
    const int limitMb = m_settings
        ? qBound(100, m_settings->value(QStringLiteral("storage.thumbCacheLimitMb"), 2000).toInt(), 20000)
        : 2000;
    const qint64 limitBytes = static_cast<qint64>(limitMb) * 1024 * 1024;
    // 中止标志：关闭媒体库时工作线程提前退出，不再空跑整个目录树。
    const auto abort = m_scanAbort;

    auto task = new FunctionTask([this, roots, thumbs, limitBytes, abort]() {
        QVariantList scanned;
        int skipped = 0;
        // 遍历阶段总量未知，只能报「已发现多少」。每 200 个文件回一次 UI 线程，
        // 既让数字在动，也不至于把事件队列刷爆。
        int found = 0;
        for (const QString &root : roots) {
            if (abort->load())
                return;
            if (!QFileInfo(root).isDir())
                continue;
            QDirIterator it(root, mediaPatterns(), QDir::Files | QDir::Readable | QDir::NoSymLinks,
                            QDirIterator::Subdirectories);
            while (it.hasNext()) {
                it.next();
                if (abort->load())
                    return;
                ++found;
                if (found % 200 == 0) {
                    const int snapshot = found;
                    QMetaObject::invokeMethod(
                        this,
                        [this, snapshot]() {
                            if (!m_scanning)
                                return;
                            m_scanFound = snapshot;
                            emit scanProgressChanged();
                        },
                        Qt::QueuedConnection);
                }
                if (scanned.size() >= kMaxItems) {
                    ++skipped;
                    continue;
                }
                const QFileInfo info = it.fileInfo();
                const QString absolute = QDir::fromNativeSeparators(info.absoluteFilePath());
                const QString id = itemId(absolute);
                const QString suffix = info.suffix().toLower();
                const QString modified = info.lastModified().toString(Qt::ISODate);
                const QString thumbPath = thumbs + QLatin1Char('/') + id + QLatin1Char('-')
                                          + QString::number(info.lastModified().toMSecsSinceEpoch())
                                          + QStringLiteral(".jpg");

                QVariantMap item;
                item.insert(QStringLiteral("id"), id);
                item.insert(QStringLiteral("title"), info.completeBaseName());
                item.insert(QStringLiteral("fileName"), info.fileName());
                item.insert(QStringLiteral("path"), absolute);
                item.insert(QStringLiteral("url"), QUrl::fromLocalFile(absolute).toString());
                item.insert(QStringLiteral("folder"), QDir::fromNativeSeparators(info.absolutePath()));
                item.insert(QStringLiteral("suffix"), suffix);
                item.insert(QStringLiteral("type"), mediaTypeForSuffix(suffix));
                item.insert(QStringLiteral("contentType"), mediaTypeForSuffix(suffix));
                item.insert(QStringLiteral("size"), static_cast<qint64>(info.size()));
                item.insert(QStringLiteral("sizeText"), humanSize(info.size()));
                item.insert(QStringLiteral("modified"), modified);
                item.insert(QStringLiteral("modifiedText"),
                            info.lastModified().toString(QStringLiteral("yyyy-MM-dd")));
                item.insert(QStringLiteral("thumb"), thumbPath);
                item.insert(QStringLiteral("poster"),
                            QFileInfo::exists(thumbPath)
                                ? QUrl::fromLocalFile(thumbPath).toString() : QString());
                scanned << item;
            }
        }

        std::sort(scanned.begin(), scanned.end(), [](const QVariant &a, const QVariant &b) {
            return a.toMap().value(QStringLiteral("title")).toString().toLower()
                 < b.toMap().value(QStringLiteral("title")).toString().toLower();
        });

        // 阶段一：索引整表先发布。poster 只带缓存里已存在的缩略图，
        // 媒体库列表/搜索/播放立刻可用，不再等缩略图全部生成完。
        const QString indexedStatus = skipped > 0
            ? QCoreApplication::translate("Palune", "已索引 %1 项（上限 %2），缩略图补全中…")
                  .arg(scanned.size()).arg(kMaxItems)
            : QCoreApplication::translate("Palune", "已索引 %1 项，缩略图补全中…")
                  .arg(scanned.size());
        QMetaObject::invokeMethod(
            this,
            [this, scanned, indexedStatus]() {
                // 关闭媒体库后回来的扫描结果不再写入，避免「已经关掉了还在长索引」。
                if (!m_enabled)
                    return;
                m_localItems = scanned;
                persistIndex(scanned);
                rebuildItems();
                emit libraryChanged();
                setScanStatus(indexedStatus);
                // 索引发完，进入缩略图阶段：总量此时才确定，进度条可以从「不确定」切到百分比。
                m_scanFound = static_cast<int>(scanned.size());
                m_scanTotal = static_cast<int>(scanned.size());
                m_scanDone = 0;
                emit scanProgressChanged();
                Log::info(QStringLiteral("媒体库索引已发布：%1 项，开始补缩略图")
                              .arg(scanned.size()));
            },
            Qt::QueuedConnection);

        // 阶段二：后台补缩略图，每 kThumbBatch 张回填一次 poster。
        int generated = 0;
        QVariantList pending;
        auto flushPosters = [this, &pending]() {
            if (pending.isEmpty())
                return;
            const QVariantList batch = pending;
            pending.clear();
            QMetaObject::invokeMethod(
                this, [this, batch]() { applyPosterUpdates(batch); }, Qt::QueuedConnection);
        };
        // 缩略图阶段的总量 = 索引条目数；每 8 条回一次进度，够顺滑又不刷爆队列。
        int processed = 0;
        for (const QVariant &entry : scanned) {
            ++processed;
            if (processed % 8 == 0) {
                const int snapshot = processed;
                QMetaObject::invokeMethod(
                    this,
                    [this, snapshot]() {
                        if (!m_scanning)
                            return;
                        m_scanDone = snapshot;
                        emit scanProgressChanged();
                    },
                    Qt::QueuedConnection);
            }
            const QVariantMap item = entry.toMap();
            const QString thumb = item.value(QStringLiteral("thumb")).toString();
            if (!item.value(QStringLiteral("poster")).toString().isEmpty()
                    || QFileInfo::exists(thumb)) {
                continue;
            }
            if (generated >= kMaxThumbsPerScan)
                continue;
            const QFileInfo source(item.value(QStringLiteral("path")).toString());
            if (!source.exists() || source.size() < kMinThumbSourceBytes)
                continue;
            if (ThumbnailProvider::save(item.value(QStringLiteral("path")).toString(), thumb,
                                        QSize(320, 180))) {
                QVariantMap update;
                update.insert(QStringLiteral("id"), item.value(QStringLiteral("id")));
                update.insert(QStringLiteral("poster"), QUrl::fromLocalFile(thumb).toString());
                pending << update;
                ++generated;
            }
            if (pending.size() >= kThumbBatch)
                flushPosters();
        }
        flushPosters();

        const QString status = skipped > 0
            ? QCoreApplication::translate("Palune", "已索引 %1 项（上限 %2），缩略图新增 %3")
                  .arg(scanned.size()).arg(kMaxItems).arg(generated)
            : QCoreApplication::translate("Palune", "已索引 %1 项，缩略图新增 %2")
                  .arg(scanned.size()).arg(generated);

        const int pruned = pruneThumbDir(thumbs, limitBytes);
        if (pruned > 0)
            Log::info(QStringLiteral("缩略图缓存超过上限（%1 MB），已清理 %2 个最旧文件")
                          .arg(static_cast<qint64>(limitBytes) / (1024 * 1024)).arg(pruned));

        QMetaObject::invokeMethod(
            this,
            [this, status]() {
                if (!m_enabled)
                    return;
                persistIndex(m_localItems);
                setScanStatus(status);
                setScanning(false);
                m_scanDone = m_scanTotal;
                emit scanProgressChanged();
                Log::info(QStringLiteral("媒体库扫描完成：%1 项").arg(m_localItems.size()));
            },
            Qt::QueuedConnection);
    });

    QThreadPool::globalInstance()->start(task);
}

void MediaLibraryService::persistIndex(const QVariantList &items) const
{
    const QString path = indexFile();
    QDir().mkpath(QFileInfo(path).absolutePath());
    QJsonArray array;
    for (const QVariant &entry : items) {
        const QVariantMap map = entry.toMap();
        QJsonObject obj;
        obj.insert(QStringLiteral("id"), map.value(QStringLiteral("id")).toString());
        obj.insert(QStringLiteral("title"), map.value(QStringLiteral("title")).toString());
        obj.insert(QStringLiteral("fileName"), map.value(QStringLiteral("fileName")).toString());
        obj.insert(QStringLiteral("path"), map.value(QStringLiteral("path")).toString());
        obj.insert(QStringLiteral("folder"), map.value(QStringLiteral("folder")).toString());
        obj.insert(QStringLiteral("suffix"), map.value(QStringLiteral("suffix")).toString());
        obj.insert(QStringLiteral("size"), map.value(QStringLiteral("size")).toDouble());
        obj.insert(QStringLiteral("sizeText"), map.value(QStringLiteral("sizeText")).toString());
        obj.insert(QStringLiteral("modified"), map.value(QStringLiteral("modified")).toString());
        obj.insert(QStringLiteral("modifiedText"), map.value(QStringLiteral("modifiedText")).toString());
        obj.insert(QStringLiteral("poster"), map.value(QStringLiteral("thumb")).toString());
        array << obj;
    }
    QJsonObject root;
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("roots"), QJsonArray::fromStringList(m_roots));
    root.insert(QStringLiteral("items"), array);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return;
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.commit();
}

void MediaLibraryService::setScanning(bool scanning)
{
    if (m_scanning == scanning)
        return;
    m_scanning = scanning;
    emit scanningChanged();
}

void MediaLibraryService::setScanStatus(const QString &status)
{
    if (m_scanStatus == status)
        return;
    m_scanStatus = status;
    emit scanStatusChanged();
}

} // namespace palune
