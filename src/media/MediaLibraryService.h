#pragma once

#include <QCoreApplication>
#include <QList>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include <memory>
#include <atomic>

#include "media/MediaServerAdapter.h"
#include "media/WatchHistory.h"

namespace palune {

class Settings;

// 本地媒体库（M4）：扫描本地目录、持久化索引、生成缩略图，
// 为 QML 提供海报墙与列表/表格两种形态的数据。
// 扫描与缩略图在工作线程执行，主线程只做结果替换，不阻塞播放。
class MediaLibraryService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY libraryChanged)
    Q_PROPERTY(bool paired READ paired NOTIFY libraryChanged)
    // 媒体库总开关：关掉后不再扫描目录、不再连服务器，配置与凭据原样保留。
    // 纯本地播放器用户不需要为一份用不到的索引付启动 I/O。
    Q_PROPERTY(bool enabled READ enabled WRITE setEnabled NOTIFY enabledChanged)
    Q_PROPERTY(QString emptyTitle READ emptyTitle CONSTANT)
    Q_PROPERTY(QString emptyHint READ emptyHint CONSTANT)
    Q_PROPERTY(QVariantList libraries READ libraries NOTIFY libraryChanged)
    Q_PROPERTY(int adapterCount READ adapterCount NOTIFY adaptersChanged)
    Q_PROPERTY(QVariantList items READ items NOTIFY itemsChanged)
    // 来源分组：QML 的「本地/服务器」页签直接绑定，不在 UI 线程反复 filter。
    Q_PROPERTY(QVariantList localItems READ localItems NOTIFY itemsChanged)
    Q_PROPERTY(QVariantList serverItems READ serverItems NOTIFY itemsChanged)
    Q_PROPERTY(int itemCount READ itemCount NOTIFY itemsChanged)
    Q_PROPERTY(int watchHistoryCount READ watchHistoryCount NOTIFY watchHistoryChanged)
    Q_PROPERTY(bool scanning READ scanning NOTIFY scanningChanged)
    Q_PROPERTY(QStringList roots READ roots NOTIFY rootsChanged)
    Q_PROPERTY(QString viewMode READ viewMode WRITE setViewMode NOTIFY viewModeChanged)
    Q_PROPERTY(QString indexFile READ indexFile CONSTANT)
    Q_PROPERTY(QString scanStatus READ scanStatus NOTIFY scanStatusChanged)
    // 扫描进度：发现数为「未知总量阶段」的唯一可报数字；缩略图阶段总量已知，可算百分比。
    Q_PROPERTY(int scanFound READ scanFound NOTIFY scanProgressChanged)
    Q_PROPERTY(int scanTotal READ scanTotal NOTIFY scanProgressChanged)
    Q_PROPERTY(int scanDone READ scanDone NOTIFY scanProgressChanged)
    Q_PROPERTY(QString serverStatus READ serverStatus NOTIFY serverStatusChanged)
    Q_PROPERTY(QString serverKind READ serverKind NOTIFY serverStatusChanged)
    Q_PROPERTY(QString serverUrl READ serverUrl NOTIFY serverStatusChanged)
    Q_PROPERTY(QString serverUser READ serverUser NOTIFY serverStatusChanged)
    Q_PROPERTY(QString serverAccount READ serverAccount NOTIFY serverStatusChanged)
    Q_PROPERTY(QString serverAuthMode READ serverAuthMode NOTIFY serverStatusChanged)
    Q_PROPERTY(bool serverConnected READ serverConnected NOTIFY serverStatusChanged)
    Q_PROPERTY(bool serverFailed READ serverFailed NOTIFY serverStatusChanged)
    Q_PROPERTY(QString serverName READ serverName NOTIFY serverStatusChanged)
    Q_PROPERTY(QVariantList serverLibraries READ serverLibraries NOTIFY serverStatusChanged)
    Q_PROPERTY(QString serverLibraryId READ serverLibraryId NOTIFY serverStatusChanged)
    Q_PROPERTY(QString serverPlaybackMode READ serverPlaybackMode NOTIFY serverStatusChanged)
    Q_PROPERTY(QVariantList serverProfiles READ serverProfiles NOTIFY serverStatusChanged)
    Q_PROPERTY(QString serverProfileId READ serverProfileId NOTIFY serverStatusChanged)
    Q_PROPERTY(bool serverBusy READ serverBusy NOTIFY serverBusyChanged)
    // Plex PIN 登录：状态文案、忙碌态与已发现的服务器（令牌只留在 C++）。
    Q_PROPERTY(QString plexAuthStatus READ plexAuthStatus NOTIFY plexAuthChanged)
    Q_PROPERTY(bool plexAuthBusy READ plexAuthBusy NOTIFY plexAuthChanged)
    Q_PROPERTY(QVariantList plexServers READ plexServers NOTIFY plexAuthChanged)

public:
    explicit MediaLibraryService(QObject *parent = nullptr);
    ~MediaLibraryService() override;

    void setSettings(Settings *settings);
    void load();

    void registerAdapter(std::shared_ptr<MediaServerAdapter> adapter);
    void unregisterAdapter(const QString &id);
    QList<std::shared_ptr<MediaServerAdapter>> adapters() const { return m_adapters; }

    bool available() const { return !m_items.isEmpty() || !m_roots.isEmpty(); }
    bool paired() const { return m_paired; }
    QString emptyTitle() const { return QCoreApplication::translate("Palune", "媒体库还是空的"); }
    QString emptyHint() const
    {
        return QCoreApplication::translate(
            "Palune", "添加本地视频目录后会自动扫描并生成缩略图；支持 MP4 / MKV / AVI / MOV / WEBM / TS 等格式。");
    }
    QVariantList libraries() const { return m_libraries; }
    int adapterCount() const { return static_cast<int>(m_adapters.size()); }

    QVariantList items() const { return m_items; }
    QVariantList localItems() const { return m_visibleLocalItems; }
    QVariantList serverItems() const { return m_visibleRemoteItems; }
    int itemCount() const { return static_cast<int>(m_items.size()); }
    bool scanning() const { return m_scanning; }
    bool enabled() const { return m_enabled; }
    // 关闭：中止在跑的扫描与服务器拉取，清掉进行中状态；开启：按原配置立即恢复。
    void setEnabled(bool enabled);
    QStringList roots() const { return m_roots; }
    QString viewMode() const { return m_viewMode; }
    QString indexFile() const;
    QString scanStatus() const { return m_scanStatus; }
    int scanFound() const { return m_scanFound; }
    // 缩略图阶段的总量与完成数；总量为 0 表示还在遍历目录、总量未知。
    int scanTotal() const { return m_scanTotal; }
    int scanDone() const { return m_scanDone; }
    QString serverStatus() const { return m_serverStatus; }
    QString serverKind() const { return m_serverKind; }
    QString serverUrl() const { return m_serverUrl; }
    QString serverUser() const { return m_serverUser; }
    // 登录名（表单回填用）；serverUser 是 Jellyfin 的 userId，两者不能混用。
    QString serverAccount() const { return m_serverAccount; }
    QString serverAuthMode() const { return m_serverAuthMode; }
    bool serverConnected() const { return !m_sessions.isEmpty(); }
    bool serverFailed() const { return m_serverFailed; }
    QString serverName() const;
    QVariantList serverLibraries() const { return m_libraries; }
    QString serverLibraryId() const { return m_serverLibraryId; }
    QString serverPlaybackMode() const { return m_serverPlaybackMode; }
    QVariantList serverProfiles() const;
    QString serverProfileId() const { return m_serverProfileId; }
    // 认证/拉库进行中：设置页据此禁用按钮并显示忙碌态。
    bool serverBusy() const { return m_serverBusy; }
    QString plexAuthStatus() const { return m_plexAuthStatus; }
    bool plexAuthBusy() const { return m_plexAuthBusy; }
    QVariantList plexServers() const { return m_plexAuthServers; }

    // 媒体服务器（Jellyfin 协议族）：认证成功后保存会话并拉取媒体库。
    // kind 取 jellyfin / emby / jellyfin-compat（极空间、飞牛）的稳定 id；
    // authMode 取 password（用户名+密码）或 apikey（Jellyfin 控制台生成的密钥）。
    bool connectServer(const QUrl &baseUrl, const QString &kind, const QString &user,
                       const QString &secret, const QString &authMode, QString *error = nullptr);
    void disconnectServer();

    // 设置页表单入口：测试不落盘；保存会写凭据存储并立即拉库；删除清空配置与会话。
    Q_INVOKABLE bool testServerConnection(const QString &kind, const QString &url,
                                          const QString &user, const QString &secret,
                                          const QString &authMode);
    Q_INVOKABLE bool saveServerConnection(const QString &kind, const QString &url,
                                          const QString &user, const QString &secret,
                                          const QString &authMode);
    // 设置页使用的异步入口：网络与拉库在工作线程执行，完成后回到 UI 线程更新状态。
    Q_INVOKABLE void testServerConnectionAsync(const QString &kind, const QString &url,
                                               const QString &user, const QString &secret,
                                               const QString &authMode);
    Q_INVOKABLE void saveServerConnectionAsync(const QString &kind, const QString &url,
                                               const QString &user, const QString &secret,
                                               const QString &authMode);
    Q_INVOKABLE void removeServerConnection();
    // Plex 登录（PIN 配对）：创建 PIN → 打开浏览器授权 → 轮询 token → 列出服务器。
    // 轮询在工作线程执行，设置页可随时取消；令牌只留在 C++，由 savePlexServer 落盘。
    Q_INVOKABLE void startPlexPinLogin();
    Q_INVOKABLE void cancelPlexPinLogin();
    Q_INVOKABLE void reopenPlexAuthPage();
    Q_INVOKABLE void savePlexServer(int index);
    // 选择要展示的服务器库；空串表示全部库。
    Q_INVOKABLE void selectServerLibrary(const QString &libraryId);
    // auto / direct / transcode；切换后重新拉取，因为流地址在拉取时生成。
    Q_INVOKABLE void setServerPlaybackMode(const QString &mode);
    // 多服务器配置：已保存的服务器会同时连接并聚合展示；
    // selectServerProfile 只切换设置页当前编辑/主展示的那一台，不再断开其它服务器。
    Q_INVOKABLE bool selectServerProfile(const QString &id);
    Q_INVOKABLE void removeServerProfile(const QString &id);
    // 设置页给服务器起别名；空串表示恢复为 host:port。
    Q_INVOKABLE bool setServerAlias(const QString &id, const QString &alias);
    // 服务器条目自带的续播位置（秒）；找不到返回 -1。
    Q_INVOKABLE double remoteResumePosition(const QString &path) const;
    // 播放进度回写：path 为条目播放地址；stopped 为真时发送停止事件。
    Q_INVOKABLE bool reportRemoteProgress(const QString &path, double positionSeconds,
                                          bool stopped = false);

    // 本地观看历史：续播位置只回答「停在第几秒」，历史还要回答「这一集看完了没有」。
    // 没有服务器时（纯本地用法）续播闭环全靠这一份：演到 EOF 记一次看完，
    // 下一集才推得出来。path 先过 canonicalPersistUrl，token 不落盘。
    Q_INVOKABLE void recordWatchProgress(const QString &path, double positionSeconds,
                                        double durationSeconds);
    Q_INVOKABLE void markWatched(const QString &path);
    Q_INVOKABLE bool watched(const QString &path) const;
    Q_INVOKABLE double localResumeSeconds(const QString &path) const;
    // 这个路径已知的时长（观看历史里那一列），不知道返回 0。
    // 队列用它给「播过的条目」标时长：不猜、不预扫描——没播过的文件时长未知，
    // 列表留空比给一个估算值诚实，也不会为了填一列去挨个打开 40 个文件。
    Q_INVOKABLE double localKnownDuration(const QString &path) const;
    // 历史是本机自己的数据，给设置页一个能清掉的入口：清之前先看得出有多少条。
    int watchHistoryCount() const;
    // 返回实际清掉的条数；文件立即落盘（不能等 10 秒节流的下一跳）。
    Q_INVOKABLE int clearWatchHistory();
    void flushWatchHistory();

    // 持久化 URL 与播放 URL 分离：
    // - canonicalPersistUrl() 把 URL 里的 api_key 换成占位符，队列/最近只保存它；
    // - resolvePlaybackUrl() 在真正播放前用当前会话 token 还原。
    // 本地路径原样返回；没有连接服务器时还原失败返回空串。
    QString canonicalPersistUrl(const QString &url) const;
    QString resolvePlaybackUrl(const QString &url) const;

    Q_INVOKABLE void refresh();
    // 只刷新服务器，不重新扫描本地目录。
    Q_INVOKABLE void refreshServerLibrary();
    // 只重连其中一台（B4）：失败卡片上的「重试这台」走这里，
    // 不去打扰其它已经连着的服务器。
    Q_INVOKABLE void refreshServerProfile(const QString &id);
    Q_INVOKABLE void addRoot();
    // 直接把一个已有目录加入媒体库（拖放 / 粘贴路径），不走系统选择框。
    // 返回 0 = 已添加，1 = 已存在，2 = 路径无效。
    Q_INVOKABLE int addRootPath(const QString &path);
    Q_INVOKABLE void removeRoot(const QString &path);
    // 从媒体库移除指定条目（只隐藏，不删除本机文件；重扫/重启后仍保持隐藏）。
    // 接受本地路径或服务器条目路径，供媒体库右键菜单与批量移除剧集复用。
    Q_INVOKABLE void hideItems(const QVariantList &paths);
    // 在系统文件管理器中定位本机文件；服务器地址、缺失文件返回 false。
    Q_INVOKABLE bool revealInExplorer(const QString &path);
    Q_INVOKABLE void rescan();
    // 取消在跑的扫描：已建索引保留，不再补缩略图。没有扫描在跑时是空操作。
    Q_INVOKABLE void cancelScan();
    Q_INVOKABLE void setViewMode(const QString &mode);

    // 存储整组：缩略图缓存只清可重建内容（缩略图），索引重建会同时清空缩略图。
    // 上限来自 settings.toml 的 storage.thumbCacheLimitMb（默认 2000 MB）。
    Q_INVOKABLE void clearThumbCache();
    Q_INVOKABLE void rebuildLibraryIndex();
    Q_INVOKABLE void trimThumbCache();
    Q_INVOKABLE void openLibraryDir();
    // 截图造数（只在 --ui-capture 路径调用）：塞入一部剧的服务器条目，
    // 让「剧集钻取 + 继续第 N 集」这一层能被拍到。正常运行不会走到这里。
    void useShotSeriesFixture();
    // 截图造数（B4 / T-37）：塞入几部带元数据的服务器电影，外加一条与其中一部同名的
    // 本地条目，用来拍「类型/年份/演员筛选」与「跨源同片只出一条」。正常启动不会走到这里。
    void useShotMetaFixture();    // 剧集续播（B3）：给「继续第 N 集」挑一集。输入是同一剧集（同一 seriesId/seriesName）
    // 的条目，输出 { kind, path, title, season, episode, seconds }。
    // kind：resume = 有未看完的一集（接着这一集）；next = 已看完若干，给顺序上的下一集；
    //       first = 一集都没看过；none = 全看完或没有可用条目（调用方不显示按钮）。
    Q_INVOKABLE QVariantMap pickSeriesResume(const QVariantList &episodes) const;
signals:
    void libraryChanged();
    void enabledChanged();
    void adaptersChanged();
    void itemsChanged();
    void scanningChanged();
    void rootsChanged();
    void viewModeChanged();
    void scanStatusChanged();
    void scanProgressChanged();
    void serverStatusChanged();
    void serverBusyChanged();
    void plexAuthChanged();
    void watchHistoryChanged();

private:
    void scanInBackground();
    void persistIndex(const QVariantList &items) const;
    // 缩略图后台补齐后，把 poster 分批回填到当前索引（只在 UI 线程执行）。
    void applyPosterUpdates(const QVariantList &updates);
    void setScanning(bool scanning);
    void setScanStatus(const QString &status);
    void setServerStatus(const QString &status);
    void setServerFailure(const QString &error);
    QString thumbDir() const;

    // 远端条目与本地索引合并；本地扫描完成时复用同一入口。
    void rebuildItems();
    // 一台已保存服务器的运行时状态：适配器 + 本次拉取结果。
    struct ServerSession {
        QString profileId;
        QString kind;
        QString url;
        QString user;    // Jellyfin userId（Plex 为 host）
        QString account; // 登录名（API Key / Plex Token 时为空）
        QString authMode;
        QString alias; // 用户起的名字；空串时界面回退到 host:port
        QString displayName;
        std::shared_ptr<MediaServerAdapter> adapter;
        QList<MediaItem> items;
        QVariantList libraries;
        QString libraryId;
        QString failure;
        bool busy = false;
        // 上一次真正探过这台的时间（成功失败都算）；0 表示还没探过。
        qint64 lastCheckedMs = 0;
    };
    ServerSession *sessionFor(const QString &profileId);
    const ServerSession *sessionFor(const QString &profileId) const;
    ServerSession *primarySession();
    const ServerSession *primarySession() const;
    // 所有已保存服务器同时拉取；单台刷新用于切换库/播放模式。
    // quiet=true 用于后台定时体检：不写「正在拉取媒体库…」这类总状态文案，
    // 只更新每台的在线/失败与最后检查时间，避免界面每几分钟闪一次提示。
    void refreshAllServers(bool quiet = false);
    void refreshSession(const QString &profileId, bool quiet = false);
    void rebuildRemoteItems();
    void recomputeServerState();
    void syncPrimaryLegacyKeys();
    void clearLegacyServerKeys();
    QString tokenForUrl(const QString &url) const;
    // 异步链路：后台只做网络，结果回到 UI 线程后落状态。
    void applyServerRefresh(const QString &profileId, const QString &userId,
                            const QVariantList &libraries, const QList<MediaItem> &items,
                            const QString &failure, quint64 generation);
    bool adoptServerSession(const std::shared_ptr<MediaServerAdapter> &adapter,
                            const QString &kind, const QUrl &baseUrl, const QString &user,
                            const QString &userId, const QString &authMode, const QString &token,
                            const QString &serverVersion, QString *error);
    void setServerBusy(bool busy);
    QVariantMap mapRemoteItem(const MediaItem &item, const QString &serverId,
                              const QString &serverName) const;

    QList<std::shared_ptr<MediaServerAdapter>> m_adapters;
    // 本地观看历史：跟着媒体库走（路径归一化、脱敏都在这一层），
    // 但媒体库关掉也照样能用——纯本地播放器也要记得看到哪儿。
    WatchHistory m_watch;
    QVariantList m_localItems;
    QVariantList m_remoteItems;
    // 去掉隐藏条目后的对外视图：items/localItems/serverItems 三处同源。
    QVariantList m_visibleLocalItems;
    QVariantList m_visibleRemoteItems;
    QSet<QString> m_hiddenPaths;
    static QString hiddenItemKey(const QString &path);
    QList<MediaItem> m_serverItems; // 所有服务器条目的并集（续播/进度回写用）
    QHash<QString, QString> m_playSessions;
    QList<ServerSession> m_sessions;
    QString m_serverStatus;
    QString m_serverKind;
    QString m_serverUrl;
    QString m_serverUser;
    QString m_serverAccount;
    QString m_serverAuthMode = QStringLiteral("password");
    QString m_serverLibraryId;
    QString m_serverPlaybackMode = QStringLiteral("auto");
    QString m_serverProfileId;
    bool m_serverFailed = false;
    bool m_serverBusy = false;
    // Plex PIN 登录的临时状态：授权页地址、状态文案、发现的服务器与对应令牌。
    QString m_plexAuthStatus;
    QString m_plexAuthUrl;
    bool m_plexAuthBusy = false;
    QVariantList m_plexAuthServers; // {name, url, remoteOnly}
    QStringList m_plexAuthTokens;   // 与 m_plexAuthServers 同序，不暴露给 QML
    std::shared_ptr<std::atomic_bool> m_plexCancel;
    // 会话代次：切换/断开服务器后，作废仍在后台跑的旧拉库结果。
    quint64 m_serverGeneration = 0;
    QVariantList m_libraries;
    QVariantList m_items;
    QStringList m_roots;
    QString m_viewMode = QStringLiteral("poster");
    bool m_paired = false;
    bool m_scanning = false;
    // 默认开：缺键时由 load() 按「是否已有目录/服务器配置」判定（老用户保持开，全新安装关）。
    bool m_enabled = true;
    // 扫描中止标志：工作线程每个目录/每 kAbortCheckEvery 个文件检查一次，
    // 只读原子量，不触碰 this 的其它成员。
    std::shared_ptr<std::atomic_bool> m_scanAbort = std::make_shared<std::atomic_bool>(false);
    QString m_scanStatus;
    int m_scanFound = 0;
    int m_scanTotal = 0;
    int m_scanDone = 0;
    // UI-08：在线态会陈旧。服务器拔电/换 IP 后，界面仍显示「在线」直到下一次人工操作。
    // 这里做一次安静的周期体检：应用在前台、媒体库开着、且没有刷新在跑时才做。
    QTimer m_serverWatchTimer;
    // 后台体检期间不写「正在拉取媒体库…」这类总状态文案（否则每 5 分钟闪一次）。
    bool m_serverQuietRefresh = false;
    Settings *m_settings = nullptr;
};

} // namespace palune
