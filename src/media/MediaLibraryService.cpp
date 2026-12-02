#include "media/MediaLibraryService.h"

#include "core/AppPaths.h"
#include "core/CredentialStore.h"
#include "diag/Log.h"
#include "media/JellyfinAdapter.h"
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
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMetaObject>
#include <QPointer>
#include <QRunnable>
#include <QSaveFile>
#include <QThreadPool>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>
#include <QVariantMap>

#include <algorithm>
#include <functional>

namespace palune {

namespace {

// 系统凭据存储里的固定条目：同一安装只保存一台媒体服务器的会话。
const QString kCredentialService = QStringLiteral("Palune");
const QString kCredentialAccount = QStringLiteral("media-server");

MediaServerAdapter::Kind kindFromId(const QString &kind)
{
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
        || kind == QLatin1String("feiniu");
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
}

void MediaLibraryService::setSettings(Settings *settings)
{
    m_settings = settings;
}

void MediaLibraryService::load()
{
    if (m_settings) {
        m_roots = m_settings->value(QStringLiteral("library.roots")).toStringList();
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

    // 已保存的服务器会话：启动后延后一拍拉取，避免拖慢首帧。
    if (m_settings) {
        m_serverKind = m_settings->value(QStringLiteral("media.server.kind")).toString();
        m_serverUrl = m_settings->value(QStringLiteral("media.server.url")).toString();
        m_serverUser = m_settings->value(QStringLiteral("media.server.userId")).toString();
        m_serverAccount = m_settings->value(QStringLiteral("media.server.user")).toString();
        m_serverAuthMode = m_settings->value(QStringLiteral("media.server.authMode")).toString();
        if (m_serverAuthMode.isEmpty())
            m_serverAuthMode = QStringLiteral("password");
        m_serverPlaybackMode =
            m_settings->value(QStringLiteral("media.server.playbackMode")).toString();
        if (m_serverPlaybackMode.isEmpty())
            m_serverPlaybackMode = QStringLiteral("auto");
        m_serverLibraryId =
            m_settings->value(QStringLiteral("media.server.libraryId")).toString();
        m_serverProfileId =
            m_settings->value(QStringLiteral("media.server.id")).toString();

        // token 只从系统凭据存储读取；旧版本的明文键迁移后立即从 settings.toml 删除。
        QString token = credential::read(kCredentialService, kCredentialAccount);
        const QString legacyToken = m_settings->value(QStringLiteral("media.server.token")).toString();
        if (!legacyToken.isEmpty()) {
            QString credentialError;
            if (credential::write(kCredentialService, kCredentialAccount, legacyToken,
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
            token = legacyToken;
        }

        if (!m_serverKind.isEmpty() && !m_serverUrl.isEmpty() && !token.isEmpty()) {
            auto adapter = std::make_shared<JellyfinAdapter>(kindFromId(m_serverKind));
            adapter->setPlaybackMode(m_serverPlaybackMode);
            bool ready = true;
            if (m_serverUser.isEmpty()) {
                // 旧配置缺 userId（例如只保存了 API Key）：用 /Users/Me 补查。
                const auto auth = adapter->authenticateWithApiKey(QUrl(m_serverUrl), token);
                if (!auth.ok) {
                    setServerFailure(auth.error);
                    ready = false;
                } else {
                    m_serverUser = auth.userId;
                    m_settings->setValue(QStringLiteral("media.server.userId"), m_serverUser);
                    m_settings->save();
                }
            } else {
                adapter->restoreSession(QUrl(m_serverUrl), m_serverUser, token);
            }
            if (ready) {
                m_server = adapter;
                m_serverFailed = false;
                setServerStatus(QStringLiteral("已连接 %1").arg(adapter->displayName()));
                QTimer::singleShot(800, this, [this]() { refreshServer(); });
            }
            emit serverStatusChanged();
        } else {
            m_serverFailed = false;
            emit serverStatusChanged();
        }
    }

    if (!m_roots.isEmpty()) {
        // 启动后的首轮扫描延后一拍，不抢窗口创建与首帧的 I/O。
        QTimer::singleShot(600, this, [this]() { scanInBackground(); });
    }
}

void MediaLibraryService::rebuildItems()
{
    QVariantList merged = m_localItems;
    merged.append(m_remoteItems);
    m_items = merged;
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
    auto adapter = std::make_shared<JellyfinAdapter>(kindFromId(kind));
    adapter->setPlaybackMode(m_serverPlaybackMode);
    const bool apiKey = authMode == QLatin1String("apikey");
    const auto auth = apiKey ? adapter->authenticateWithApiKey(baseUrl, secret)
                             : adapter->authenticate(baseUrl, user, secret);
    if (!auth.ok) {
        setServerFailure(auth.error);
        if (error)
            *error = auth.error;
        return false;
    }

    if (!adoptServerSession(adapter, kind, baseUrl, user, auth.userId, authMode, auth.token,
                            adapter->capabilities().serverVersion, error))
        return false;

    refreshServer();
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
    auto adapter = std::make_shared<JellyfinAdapter>(kindFromId(kind));
    const auto auth = authMode == QLatin1String("apikey")
                          ? adapter->authenticateWithApiKey(QUrl(url), secret)
                          : adapter->authenticate(QUrl(url), user, secret);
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
    if (!credential::write(kCredentialService, kCredentialAccount, token, &credentialError)) {
        const QString message =
            QStringLiteral("保存失败：系统凭据存储不可用（%1）").arg(credentialError);
        m_serverFailed = true;
        setServerStatus(message);
        if (error)
            *error = message;
        return false;
    }

    ++m_serverGeneration;
    m_server = adapter;
    m_libraries.clear();
    m_serverProfileId = profileIdFor(kind, baseUrl.toString(), user);
    const bool apiKey = authMode == QLatin1String("apikey");
    if (m_settings) {
        m_settings->setValue(QStringLiteral("media.server.id"), m_serverProfileId);
        QJsonArray profiles = readServerProfiles(m_settings);
        QJsonObject profile{
            {QStringLiteral("id"), m_serverProfileId},
            {QStringLiteral("kind"), kind},
            {QStringLiteral("url"), baseUrl.toString()},
            {QStringLiteral("user"), user},
            {QStringLiteral("account"), apiKey ? QString() : user},
            {QStringLiteral("authMode"), apiKey ? QStringLiteral("apikey")
                                               : QStringLiteral("password")},
        };
        bool replaced = false;
        for (int i = 0; i < profiles.size(); ++i) {
            if (profiles.at(i).toObject().value(QStringLiteral("id")).toString()
                == m_serverProfileId) {
                profiles.replace(i, profile);
                replaced = true;
                break;
            }
        }
        if (!replaced)
            profiles.append(profile);
        writeServerProfiles(m_settings, profiles);
        QString profileCredentialError;
        if (!credential::write(kCredentialService, profileCredentialAccount(m_serverProfileId),
                               token, &profileCredentialError)) {
            Log::warn(QStringLiteral("保存服务器配置凭据失败：%1").arg(profileCredentialError));
        }
    }
    m_serverLibraryId = m_settings
        ? m_settings->value(QStringLiteral("media.server.libraryId")).toString() : QString();
    m_serverKind = kind;
    m_serverUrl = baseUrl.toString();
    m_serverUser = userId.isEmpty() ? user : userId;
    m_serverAccount = apiKey ? QString() : user;
    m_serverAuthMode = apiKey ? QStringLiteral("apikey") : QStringLiteral("password");
    if (m_settings) {
        m_settings->setValue(QStringLiteral("media.server.kind"), m_serverKind);
        m_settings->setValue(QStringLiteral("media.server.url"), m_serverUrl);
        m_settings->setValue(QStringLiteral("media.server.userId"), m_serverUser);
        m_settings->setValue(QStringLiteral("media.server.authMode"), m_serverAuthMode);
        if (m_serverAccount.isEmpty())
            m_settings->removeValue(QStringLiteral("media.server.user"));
        else
            m_settings->setValue(QStringLiteral("media.server.user"), m_serverAccount);
        // 明文键必须消失：token 只在系统凭据存储里。
        m_settings->removeValue(QStringLiteral("media.server.token"));
        m_settings->save();
    }
    m_serverFailed = false;
    setServerStatus(QStringLiteral("已连接 %1 %2").arg(adapter->displayName(), serverVersion));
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
            auto adapter = std::make_shared<JellyfinAdapter>(kindFromId(kind));
            const bool apiKey = authMode == QLatin1String("apikey");
            const auto auth = apiKey ? adapter->authenticateWithApiKey(QUrl(url), secret)
                                     : adapter->authenticate(QUrl(url), user, secret);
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
            auto adapter = std::make_shared<JellyfinAdapter>(kindFromId(kind));
            const bool apiKey = authMode == QLatin1String("apikey");
            const auto auth = apiKey ? adapter->authenticateWithApiKey(QUrl(url), secret)
                                     : adapter->authenticate(QUrl(url), user, secret);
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
                    auto session = std::make_shared<JellyfinAdapter>(kindFromId(kind));
                    session->setPlaybackMode(self->m_serverPlaybackMode);
                    session->restoreSession(QUrl(url), auth.userId, auth.token);
                    QString error;
                    if (!self->adoptServerSession(session, kind, QUrl(url), user, auth.userId,
                                                  authMode, auth.token, version, &error)) {
                        self->setServerBusy(false);
                        return;
                    }
                    self->refreshServer();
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

void MediaLibraryService::disconnectServer()
{
    // 作废后台仍在进行的拉库：断开后旧结果不得再回填。
    ++m_serverGeneration;
    setServerBusy(false);
    m_server.reset();
    m_serverItems.clear();
    m_remoteItems.clear();
    m_playSessions.clear();
    QString credentialError;
    if (!credential::remove(kCredentialService, kCredentialAccount, &credentialError))
        Log::warn(QStringLiteral("删除系统凭据失败：%1").arg(credentialError));
    m_serverKind.clear();
    m_serverUrl.clear();
    m_serverUser.clear();
    m_serverAccount.clear();
    m_serverAuthMode = QStringLiteral("password");
    m_libraries.clear();
    m_serverLibraryId.clear();
    m_serverProfileId.clear();
    if (m_settings) {
        m_settings->removeValue(QStringLiteral("media.server.kind"));
        m_settings->removeValue(QStringLiteral("media.server.url"));
        m_settings->removeValue(QStringLiteral("media.server.userId"));
        m_settings->removeValue(QStringLiteral("media.server.user"));
        m_settings->removeValue(QStringLiteral("media.server.authMode"));
        m_settings->removeValue(QStringLiteral("media.server.token"));
        m_settings->removeValue(QStringLiteral("media.server.libraryId"));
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
    refreshServer();
}

void MediaLibraryService::selectServerLibrary(const QString &libraryId)
{
    if (m_serverLibraryId == libraryId)
        return;
    m_serverLibraryId = libraryId;
    if (m_settings) {
        if (libraryId.isEmpty())
            m_settings->removeValue(QStringLiteral("media.server.libraryId"));
        else
            m_settings->setValue(QStringLiteral("media.server.libraryId"), libraryId);
        m_settings->save();
    }
    emit serverStatusChanged();
    refreshServer();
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
    if (auto jellyfin = std::dynamic_pointer_cast<JellyfinAdapter>(m_server))
        jellyfin->setPlaybackMode(normalized);
    emit serverStatusChanged();
    refreshServer();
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
        out << QVariantMap{
            {QStringLiteral("id"), id},
            {QStringLiteral("url"), url},
            {QStringLiteral("name"), QUrl(url).host().isEmpty() ? url : QUrl(url).host()},
            {QStringLiteral("active"), id == m_serverProfileId},
        };
    }
    return out;
}

bool MediaLibraryService::selectServerProfile(const QString &id)
{
    const QJsonArray profiles = readServerProfiles(m_settings);
    QJsonObject profile;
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
    const QString user = profile.value(QStringLiteral("user")).toString();
    const QString authMode = profile.value(QStringLiteral("authMode")).toString();
    QString token = credential::read(kCredentialService, profileCredentialAccount(id));
    if (token.isEmpty())
        token = credential::read(kCredentialService, kCredentialAccount);
    if (token.isEmpty()) {
        setServerStatus(QStringLiteral("服务器配置缺少凭据，请重新输入密码或 API Key"));
        return false;
    }

    auto adapter = std::make_shared<JellyfinAdapter>(kindFromId(kind));
    adapter->setPlaybackMode(m_serverPlaybackMode);
    if (user.isEmpty()) {
        const auto auth = adapter->authenticateWithApiKey(QUrl(url), token);
        if (!auth.ok) {
            setServerFailure(auth.error);
            return false;
        }
    } else {
        adapter->restoreSession(QUrl(url), user, token);
    }

    ++m_serverGeneration;
    m_server = adapter;
    m_serverProfileId = id;
    m_serverKind = kind;
    m_serverUrl = url;
    m_serverUser = adapter->userId();
    m_serverAccount = profile.value(QStringLiteral("account")).toString();
    m_serverAuthMode = authMode.isEmpty() ? QStringLiteral("password") : authMode;
    m_libraries.clear();
    if (m_settings) {
        m_settings->setValue(QStringLiteral("media.server.id"), m_serverProfileId);
        m_settings->setValue(QStringLiteral("media.server.kind"), m_serverKind);
        m_settings->setValue(QStringLiteral("media.server.url"), m_serverUrl);
        m_settings->setValue(QStringLiteral("media.server.userId"), m_serverUser);
        m_settings->setValue(QStringLiteral("media.server.user"), m_serverAccount);
        m_settings->setValue(QStringLiteral("media.server.authMode"), m_serverAuthMode);
        m_settings->save();
    }
    m_serverFailed = false;
    setServerStatus(QStringLiteral("已连接 %1").arg(adapter->displayName()));
    refreshServer();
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
    credential::remove(kCredentialService, profileCredentialAccount(id), &error);
    if (id == m_serverProfileId) {
        disconnectServer();
        m_serverProfileId.clear();
        if (m_settings)
            m_settings->removeValue(QStringLiteral("media.server.id"));
    }
    emit serverStatusChanged();
}

double MediaLibraryService::remoteResumePosition(const QString &path) const
{
    if (path.isEmpty())
        return -1.0;
    for (const MediaItem &item : m_serverItems) {
        if (item.streamUrl.toString() == path)
            return item.resumeSeconds > 0.0 ? item.resumeSeconds : -1.0;
    }
    return -1.0;
}

void MediaLibraryService::refreshServer()
{
    if (!m_server) {
        m_serverFailed = false;
        setServerStatus(QStringLiteral("未连接媒体服务器"));
        setServerBusy(false);
        return;
    }

    setServerBusy(true);
    setServerStatus(QStringLiteral("正在拉取媒体库…"));

    const QString kind = m_serverKind;
    const QString base = m_serverUrl;
    const QString userId = m_serverUser;
    const QString token = m_server->accessToken();
    const QString libraryId = m_serverLibraryId;
    const bool needLibraries = m_libraries.isEmpty();
    const quint64 generation = m_serverGeneration;
    QPointer<MediaLibraryService> self(this);

    QThreadPool::globalInstance()->start(new FunctionTask(
        [self, kind, base, userId, token, libraryId, needLibraries, generation]() {
            // 只做网络请求；MediaItem 拷回 UI 线程后再映射，避免跨线程读成员。
            auto adapter = std::make_shared<JellyfinAdapter>(kindFromId(kind));
            adapter->restoreSession(QUrl(base), userId, token);

            QVariantList libraries;
            if (needLibraries) {
                const auto fetched = adapter->fetchLibraries();
                for (const auto &library : fetched) {
                    libraries << QVariantMap{{QStringLiteral("id"), library.id},
                                             {QStringLiteral("name"), library.name}};
                }
            }

            QList<MediaItem> all;
            int offset = 0;
            bool hasMore = true;
            QString failure;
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
            const QString display = adapter->displayName();
            if (!self)
                return;
            QMetaObject::invokeMethod(
                self.data(),
                [self, libraries, all, failure, display, libraryId, generation]() {
                    if (!self)
                        return;
                    self->applyServerRefresh(libraries, all, failure, display, libraryId,
                                             generation);
                },
                Qt::QueuedConnection);
        }));
}

void MediaLibraryService::applyServerRefresh(const QVariantList &libraries,
                                             const QList<MediaItem> &items,
                                             const QString &failure,
                                             const QString &displayName,
                                             const QString &libraryId, quint64 generation)
{
    // 会话已切换/断开：旧请求的结果直接丢弃；忙碌态留给新请求收尾。
    if (generation != m_serverGeneration || !m_server)
        return;
    setServerBusy(false);

    if (!libraries.isEmpty()) {
        m_libraries = libraries;
        bool found = libraryId.isEmpty();
        for (const QVariant &value : m_libraries) {
            if (value.toMap().value(QStringLiteral("id")).toString() == libraryId) {
                found = true;
                break;
            }
        }
        if (!found)
            m_serverLibraryId.clear();
        emit serverStatusChanged();
    }

    if (!failure.isEmpty()) {
        m_serverFailed = true;
        setServerStatus(QStringLiteral("拉取媒体库失败：%1").arg(failure));
        Log::warn(QStringLiteral("媒体服务器拉取失败：%1").arg(failure));
        return;
    }

    m_serverItems = items;
    m_remoteItems.clear();
    for (const MediaItem &item : items)
        m_remoteItems << mapRemoteItem(item);
    rebuildItems();
    emit libraryChanged();
    m_serverFailed = false;
    setServerStatus(QStringLiteral("已连接 %1 · %2 项")
                        .arg(displayName)
                        .arg(items.size()));
    Log::info(QStringLiteral("媒体服务器媒体库：%1 项（%2）")
                  .arg(items.size()).arg(displayName));
}

QVariantMap MediaLibraryService::mapRemoteItem(const MediaItem &item) const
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
    map.insert(QStringLiteral("id"), item.id);
    map.insert(QStringLiteral("title"), title);
    map.insert(QStringLiteral("fileName"), item.name);
    map.insert(QStringLiteral("path"), stream);
    map.insert(QStringLiteral("url"), item.posterUrl.toString());
    map.insert(QStringLiteral("folder"), m_server ? m_server->displayName() : QString());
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
    return map;
}

bool MediaLibraryService::reportRemoteProgress(const QString &path, double positionSeconds,
                                               bool stopped)
{
    if (!m_server || path.isEmpty() || positionSeconds <= 0.0)
        return false;
    for (const MediaItem &item : m_serverItems) {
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
        const auto result = m_server->reportProgress(sessionId, item, state);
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
        if (item.first.compare(QStringLiteral("api_key"), Qt::CaseInsensitive) == 0) {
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
    const QString token = m_server ? m_server->accessToken() : QString();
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
    if (m_server)
        refreshServer();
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
    const QString normalized = QDir::fromNativeSeparators(QFileInfo(dir).absoluteFilePath());
    if (m_roots.contains(normalized))
        return;
    m_roots << normalized;
    emit rootsChanged();
    if (m_settings) {
        m_settings->setValue(QStringLiteral("library.roots"), m_roots);
        m_settings->save();
    }
    scanInBackground();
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

void MediaLibraryService::rescan()
{
    scanInBackground();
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

void MediaLibraryService::openLibraryDir()
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(AppPaths::configDir() + QStringLiteral("/library")));
}

QString MediaLibraryService::indexFile() const
{
    return AppPaths::configDir() + QStringLiteral("/library/index.json");
}

QString MediaLibraryService::thumbDir() const
{
    return AppPaths::configDir() + QStringLiteral("/library/thumbs");
}

void MediaLibraryService::scanInBackground()
{
    if (m_scanning || m_roots.isEmpty())
        return;

    setScanning(true);
    setScanStatus(QCoreApplication::translate("Palune", "正在扫描…"));
    const QStringList roots = m_roots;
    const QString thumbs = thumbDir();
    // 缩略图缓存上限（MB）在扫描结束时按「最旧优先」淘汰；默认 2000 MB。
    const int limitMb = m_settings
        ? qBound(100, m_settings->value(QStringLiteral("storage.thumbCacheLimitMb"), 2000).toInt(), 20000)
        : 2000;
    const qint64 limitBytes = static_cast<qint64>(limitMb) * 1024 * 1024;

    auto task = new FunctionTask([this, roots, thumbs, limitBytes]() {
        QVariantList scanned;
        int skipped = 0;
        for (const QString &root : roots) {
            if (!QFileInfo(root).isDir())
                continue;
            QDirIterator it(root, mediaPatterns(), QDir::Files | QDir::Readable | QDir::NoSymLinks,
                            QDirIterator::Subdirectories);
            while (it.hasNext()) {
                it.next();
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
                m_localItems = scanned;
                persistIndex(scanned);
                rebuildItems();
                emit libraryChanged();
                setScanStatus(indexedStatus);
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
        for (const QVariant &entry : scanned) {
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
                persistIndex(m_localItems);
                setScanStatus(status);
                setScanning(false);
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
