#pragma once

#include <QCoreApplication>
#include <QDateTime>
#include <QObject>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantList>

#include "mpv/MpvClient.h"

namespace palune {

// M2 截图基线用的轻量上下文：布局只读播放器属性，截图不需要真的解码。
class ShotPlayer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double position READ position WRITE setPosition NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration WRITE setDuration NOTIFY durationChanged)
    Q_PROPERTY(bool paused READ paused WRITE setPaused NOTIFY pausedChanged)
    Q_PROPERTY(double volume READ volume WRITE setVolume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted WRITE setMuted NOTIFY mutedChanged)
    // 直播态：截图/走查要拍「直播中 + 定位收起」，真实 mpv 在 CI 里没有直播源。
    Q_PROPERTY(bool live READ live WRITE setLive NOTIFY liveChanged)
    Q_PROPERTY(QString title READ title WRITE setTitle NOTIFY titleChanged)
    Q_PROPERTY(QString filePath READ filePath WRITE setFilePath NOTIFY filePathChanged)
    Q_PROPERTY(double speed READ speed WRITE setSpeed NOTIFY speedChanged)
    Q_PROPERTY(QVariantList audioTracks READ audioTracks WRITE setAudioTracks NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList subtitleTracks READ subtitleTracks WRITE setSubtitleTracks NOTIFY tracksChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage WRITE setErrorMessage NOTIFY errorMessageChanged)
    // M3 技术信息条：与 MpvClient 同名属性，截图用固定样本值。
    Q_PROPERTY(QString videoCodec READ videoCodec WRITE setVideoCodec NOTIFY videoInfoChanged)
    Q_PROPERTY(double videoFps READ videoFps WRITE setVideoFps NOTIFY videoInfoChanged)
    Q_PROPERTY(double videoBitrate READ videoBitrate WRITE setVideoBitrate NOTIFY videoInfoChanged)
    Q_PROPERTY(QString hwdec READ hwdec WRITE setHwdec NOTIFY videoInfoChanged)
    Q_PROPERTY(QString hdrMode READ hdrMode WRITE setHdrMode NOTIFY videoInfoChanged)
    // 1.1.0 P0：章节列表与画面比例，供布局 B 检查器与设置面板绑定。
    Q_PROPERTY(QVariantList chapters READ chapters WRITE setChapters NOTIFY chaptersChanged)
    Q_PROPERTY(int currentChapter READ currentChapter NOTIFY positionChanged)
    Q_PROPERTY(QString backendVersion READ backendVersion CONSTANT)
    Q_PROPERTY(QString aspectRatio READ aspectRatio WRITE setAspectRatio NOTIFY aspectRatioChanged)

public:
    explicit ShotPlayer(QObject *parent = nullptr) : QObject(parent) {}

    double position() const { return m_position; }
    void setPosition(double v) { if (m_position != v) { m_position = v; emit positionChanged(); } }
    double duration() const { return m_duration; }
    void setDuration(double v) { if (m_duration != v) { m_duration = v; emit durationChanged(); } }
    bool paused() const { return m_paused; }
    void setPaused(bool v) { if (m_paused != v) { m_paused = v; emit pausedChanged(); } }
    double volume() const { return m_volume; }
    void setVolume(double v) { if (m_volume != v) { m_volume = v; emit volumeChanged(); } }
    bool muted() const { return m_muted; }
    void setMuted(bool v) { if (m_muted != v) { m_muted = v; emit mutedChanged(); } }
    bool live() const { return m_live; }
    void setLive(bool v) { if (m_live != v) { m_live = v; emit liveChanged(); } }
    QString title() const { return m_title; }
    void setTitle(const QString &v) { if (m_title != v) { m_title = v; emit titleChanged(); } }
    QString filePath() const { return m_filePath; }
    void setFilePath(const QString &v) { if (m_filePath != v) { m_filePath = v; emit filePathChanged(); } }
    double speed() const { return m_speed; }
    void setSpeed(double v) { if (m_speed != v) { m_speed = v; emit speedChanged(); } }
    QVariantList audioTracks() const { return m_audioTracks; }
    void setAudioTracks(const QVariantList &v) { m_audioTracks = v; emit tracksChanged(); }
    QVariantList subtitleTracks() const { return m_subtitleTracks; }
    void setSubtitleTracks(const QVariantList &v) { m_subtitleTracks = v; emit tracksChanged(); }
    QString errorMessage() const { return m_errorMessage; }
    void setErrorMessage(const QString &v) { if (m_errorMessage != v) { m_errorMessage = v; emit errorMessageChanged(); } }
    QString videoCodec() const { return m_videoCodec; }
    void setVideoCodec(const QString &v) { if (m_videoCodec != v) { m_videoCodec = v; emit videoInfoChanged(); } }
    double videoFps() const { return m_videoFps; }
    void setVideoFps(double v) { if (m_videoFps != v) { m_videoFps = v; emit videoInfoChanged(); } }
    double videoBitrate() const { return m_videoBitrate; }
    void setVideoBitrate(double v) { if (m_videoBitrate != v) { m_videoBitrate = v; emit videoInfoChanged(); } }
    QString hwdec() const { return m_hwdec; }
    void setHwdec(const QString &v) { if (m_hwdec != v) { m_hwdec = v; emit videoInfoChanged(); } }
    QString hdrMode() const { return m_hdrMode; }
    void setHdrMode(const QString &v) { if (m_hdrMode != v) { m_hdrMode = v; emit videoInfoChanged(); } }
    QVariantList chapters() const { return m_chapters; }
    void setChapters(const QVariantList &v) { if (m_chapters != v) { m_chapters = v; emit chaptersChanged(); } }
    int currentChapter() const { return MpvClient::chapterIndexAt(m_chapters, m_position); }
    QString backendVersion() const { return QStringLiteral("mpv"); }
    QString aspectRatio() const { return m_aspectRatio; }
    Q_INVOKABLE void setAspectRatio(const QString &v) { if (m_aspectRatio != v) { m_aspectRatio = v; emit aspectRatioChanged(); } }
    Q_INVOKABLE void setChapter(int) {}
    // 与真实播放器共用章节归属口径，截图模式也能正确定位当前章。
    Q_INVOKABLE int chapterIndexAt(double position) const
    {
        return MpvClient::chapterIndexAt(m_chapters, position);
    }

signals:
    void positionChanged();
    void durationChanged();
    void pausedChanged();
    void volumeChanged();
    void mutedChanged();
    void liveChanged();
    void titleChanged();
    void filePathChanged();
    void speedChanged();
    void tracksChanged();
    void errorMessageChanged();
    void videoInfoChanged();
    void chaptersChanged();
    void aspectRatioChanged();

private:
    double m_position = 0;
    double m_duration = 0;
    bool m_paused = false;
    double m_volume = 100;
    bool m_muted = false;
    bool m_live = false;
    QString m_title;
    QString m_filePath;
    double m_speed = 1.0;
    QVariantList m_audioTracks;
    QVariantList m_subtitleTracks;
    QString m_errorMessage;
    QString m_videoCodec;
    QString m_hwdec;
    QString m_hdrMode;
    double m_videoFps = 0.0;
    double m_videoBitrate = 0.0;
    QVariantList m_chapters;
    QString m_aspectRatio = QStringLiteral("auto");
};

// 窗口上下文桩：动作只记账，截图不触发真实窗口操作。
class ShotWindow : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool fullscreen READ fullscreen WRITE setFullscreen NOTIFY fullscreenChanged)
    Q_PROPERTY(QVariantList recentFiles READ recentFiles WRITE setRecentFiles NOTIFY recentFilesChanged)
    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString configDir READ configDir CONSTANT)
    Q_PROPERTY(QString crashDir READ crashDir CONSTANT)
    Q_PROPERTY(QString logFile READ logFile CONSTANT)

public:
    explicit ShotWindow(QObject *parent = nullptr) : QObject(parent) {}

    bool fullscreen() const { return m_fullscreen; }
    void setFullscreen(bool v) { if (m_fullscreen != v) { m_fullscreen = v; emit fullscreenChanged(); } }
    QVariantList recentFiles() const { return m_recentFiles; }
    void setRecentFiles(const QVariantList &v) { m_recentFiles = v; emit recentFilesChanged(); }
    QString version() const { return QStringLiteral(PALUNE_VERSION); }
    QString configDir() const { return QCoreApplication::translate("Palune", "(截图模式)"); }
    QString crashDir() const { return QCoreApplication::translate("Palune", "(截图模式)"); }
    QString logFile() const { return QCoreApplication::translate("Palune", "(截图模式)"); }
    QStringList actionNames() const { return m_actions; }

    Q_INVOKABLE void action(const QString &name) { m_actions << name; }
    Q_INVOKABLE void action(const QString &name, const QVariant &) { m_actions << name; }
    Q_INVOKABLE void moveBy(double, double) {}
    Q_INVOKABLE void openFile(const QString &) {}
    Q_INVOKABLE void openFileDialog() {}
    Q_INVOKABLE void openRecentFile(const QString &) {}
    // 布局 B 会给检查器让位，截图模式只记账不下发原生几何。
    Q_INVOKABLE void setVideoInsets(double, double, double, double) {}

signals:
    void fullscreenChanged();
    void recentFilesChanged();

private:
    bool m_fullscreen = false;
    QVariantList m_recentFiles;
    QStringList m_actions;
};

// 截图用媒体库桩：设置页/媒体库只读绑定需要的数据都给出稳定样本，
// 不触网、不读写凭据；两个情景分别覆盖「多服务器配置」与「Plex 登录结果」。
class ShotLibrary : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool available READ available NOTIFY changed)
    Q_PROPERTY(bool paired READ paired NOTIFY changed)
    Q_PROPERTY(QString emptyTitle READ emptyTitle CONSTANT)
    Q_PROPERTY(QString emptyHint READ emptyHint CONSTANT)
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(QVariantList localItems READ localItems NOTIFY changed)
    Q_PROPERTY(QVariantList serverItems READ serverItems NOTIFY changed)
    Q_PROPERTY(int itemCount READ itemCount NOTIFY changed)
    Q_PROPERTY(bool scanning READ scanning NOTIFY changed)
    Q_PROPERTY(QStringList roots READ roots NOTIFY changed)
    Q_PROPERTY(QString viewMode READ viewMode NOTIFY changed)
    Q_PROPERTY(QString indexFile READ indexFile NOTIFY changed)
    Q_PROPERTY(QString scanStatus READ scanStatus NOTIFY changed)
    Q_PROPERTY(QString serverStatus READ serverStatus NOTIFY changed)
    Q_PROPERTY(QString serverKind READ serverKind NOTIFY changed)
    Q_PROPERTY(QString serverUrl READ serverUrl NOTIFY changed)
    Q_PROPERTY(QString serverUser READ serverUser NOTIFY changed)
    Q_PROPERTY(QString serverAccount READ serverAccount NOTIFY changed)
    Q_PROPERTY(QString serverAuthMode READ serverAuthMode NOTIFY changed)
    Q_PROPERTY(bool serverConnected READ serverConnected NOTIFY changed)
    Q_PROPERTY(bool serverFailed READ serverFailed NOTIFY changed)
    Q_PROPERTY(QString serverName READ serverName NOTIFY changed)
    Q_PROPERTY(QVariantList serverLibraries READ serverLibraries NOTIFY changed)
    Q_PROPERTY(QString serverLibraryId READ serverLibraryId NOTIFY changed)
    Q_PROPERTY(QString serverPlaybackMode READ serverPlaybackMode NOTIFY changed)
    Q_PROPERTY(QVariantList serverProfiles READ serverProfiles NOTIFY changed)
    Q_PROPERTY(QString serverProfileId READ serverProfileId NOTIFY changed)
    Q_PROPERTY(bool serverBusy READ serverBusy NOTIFY changed)
    Q_PROPERTY(QString plexAuthStatus READ plexAuthStatus NOTIFY changed)
    Q_PROPERTY(bool plexAuthBusy READ plexAuthBusy NOTIFY changed)
    Q_PROPERTY(QVariantList plexServers READ plexServers NOTIFY changed)

public:
    explicit ShotLibrary(QObject *parent = nullptr) : QObject(parent) {}

    bool available() const { return m_available; }
    bool paired() const { return false; }
    QString emptyTitle() const { return QCoreApplication::translate("Palune", "媒体库还是空的"); }
    QString emptyHint() const
    {
        return QCoreApplication::translate(
            "Palune", "添加本地视频目录后会自动扫描并生成缩略图；支持 MP4 / MKV / AVI / MOV / WEBM / TS 等格式。");
    }
    QVariantList items() const { return m_items; }
    QVariantList localItems() const { return m_items; }
    QVariantList serverItems() const { return {}; }
    int itemCount() const { return m_itemCount; }
    bool scanning() const { return false; }
    QStringList roots() const { return m_roots; }
    QString viewMode() const { return m_viewMode; }
    QString indexFile() const { return m_indexFile; }
    QString scanStatus() const { return m_scanStatus; }
    QString serverStatus() const { return m_serverStatus; }
    QString serverKind() const { return m_serverKind; }
    QString serverUrl() const { return m_serverUrl; }
    QString serverUser() const { return m_serverUser; }
    QString serverAccount() const { return m_serverAccount; }
    QString serverAuthMode() const { return m_serverAuthMode; }
    bool serverConnected() const { return m_serverConnected; }
    bool serverFailed() const { return m_serverFailed; }
    QString serverName() const { return m_serverName; }
    QVariantList serverLibraries() const { return m_serverLibraries; }
    QString serverLibraryId() const { return m_serverLibraryId; }
    QString serverPlaybackMode() const { return m_serverPlaybackMode; }
    QVariantList serverProfiles() const { return m_serverProfiles; }
    QString serverProfileId() const { return m_serverProfileId; }
    bool serverBusy() const { return false; }
    QString plexAuthStatus() const { return m_plexAuthStatus; }
    bool plexAuthBusy() const { return m_plexAuthBusy; }
    QVariantList plexServers() const { return m_plexServers; }

    // 情景一：三台已保存服务器，含在线、仅连接未刷新、失败三种状态。
    void useServers()
    {
        reset();
        m_available = true;
        m_itemCount = 128;
        m_roots = {QStringLiteral("D:/Media/Movies"), QStringLiteral("D:/Media/TV")};
        m_indexFile = QStringLiteral("C:/Users/QA/AppData/Local/Palune/library-index.json");
        m_scanStatus = QStringLiteral("已扫描 128 个条目");
        m_serverKind = QStringLiteral("jellyfin");
        m_serverUrl = QStringLiteral("http://192.168.1.20:8096");
        m_serverUser = QStringLiteral("tyler");
        m_serverAccount = QStringLiteral("tyler");
        m_serverAuthMode = QStringLiteral("password");
        m_serverName = QStringLiteral("客厅 Jellyfin");
        m_serverConnected = true;
        m_serverStatus = QStringLiteral("已连接 3 台服务器，共 128 个条目");
        m_serverLibraryId = QStringLiteral("movies");
        m_serverLibraries = QVariantList{
            QVariantMap{{QStringLiteral("id"), QStringLiteral("movies")},
                        {QStringLiteral("name"), QStringLiteral("电影")}},
            QVariantMap{{QStringLiteral("id"), QStringLiteral("tv")},
                        {QStringLiteral("name"), QStringLiteral("剧集")}},
        };
        m_serverProfiles = QVariantList{
            QVariantMap{{QStringLiteral("id"), QStringLiteral("s1")},
                        {QStringLiteral("kind"), QStringLiteral("jellyfin")},
                        {QStringLiteral("url"), QStringLiteral("http://192.168.1.20:8096")},
                        {QStringLiteral("alias"), QStringLiteral("客厅 Jellyfin")},
                        {QStringLiteral("name"), QStringLiteral("客厅 Jellyfin")},
                        {QStringLiteral("active"), true},
                        {QStringLiteral("connected"), true},
                        {QStringLiteral("online"), true},
                        {QStringLiteral("busy"), false},
                        {QStringLiteral("failure"), QString()},
                        {QStringLiteral("itemCount"), 86},
                        // B4/UI-08：卡片要写「最后检查 HH:mm」。走查给一个相对当下的时间，
                        // 免得用写死的时间戳让截图里的时钟和系统时钟对不上。
                        {QStringLiteral("lastCheckedMs"),
                         qint64(QDateTime::currentMSecsSinceEpoch() - 4 * 60 * 1000)}},
            QVariantMap{{QStringLiteral("id"), QStringLiteral("s2")},
                        {QStringLiteral("kind"), QStringLiteral("emby")},
                        {QStringLiteral("url"), QStringLiteral("http://192.168.1.21:8096")},
                        {QStringLiteral("alias"), QStringLiteral("书房 Emby")},
                        {QStringLiteral("name"), QStringLiteral("书房 Emby")},
                        {QStringLiteral("active"), false},
                        {QStringLiteral("connected"), true},
                        {QStringLiteral("online"), true},
                        {QStringLiteral("busy"), false},
                        {QStringLiteral("failure"), QString()},
                        {QStringLiteral("itemCount"), 42},
                        {QStringLiteral("lastCheckedMs"),
                         qint64(QDateTime::currentMSecsSinceEpoch() - 12 * 60 * 1000)}},
            QVariantMap{{QStringLiteral("id"), QStringLiteral("s3")},
                        {QStringLiteral("kind"), QStringLiteral("plex")},
                        {QStringLiteral("url"), QStringLiteral("http://192.168.1.30:32400")},
                        {QStringLiteral("alias"), QStringLiteral("楼下 Plex")},
                        {QStringLiteral("name"), QStringLiteral("楼下 Plex")},
                        {QStringLiteral("active"), false},
                        {QStringLiteral("connected"), true},
                        {QStringLiteral("online"), false},
                        {QStringLiteral("busy"), false},
                        {QStringLiteral("failure"),
                         QStringLiteral("无法连接（不可达）：HTTP 503")},
                        {QStringLiteral("itemCount"), 0},
                        // 失败卡也要有时间：用户问的下一句就是「什么时候试的」。
                        {QStringLiteral("lastCheckedMs"),
                         qint64(QDateTime::currentMSecsSinceEpoch() - 20 * 60 * 1000)}},
        };
        emit changed();
    }

    // 情景二：Plex 作为主服务器，PIN 已拿到 token 并发现两台服务器。
    void usePlex()
    {
        reset();
        m_available = true;
        m_itemCount = 64;
        m_serverKind = QStringLiteral("plex");
        m_serverAuthMode = QStringLiteral("apikey");
        m_serverUrl = QStringLiteral("http://192.168.1.30:32400");
        m_serverAccount = QStringLiteral("tyler@example.com");
        m_serverName = QStringLiteral("客厅 Plex");
        m_serverConnected = true;
        m_serverStatus = QStringLiteral("已连接 Plex 服务，共 64 个条目");
        m_serverLibraryId = QStringLiteral("1");
        m_serverLibraries = QVariantList{
            QVariantMap{{QStringLiteral("id"), QStringLiteral("1")},
                        {QStringLiteral("name"), QStringLiteral("电影")}},
        };
        m_serverProfiles = QVariantList{
            QVariantMap{{QStringLiteral("id"), QStringLiteral("p1")},
                        {QStringLiteral("kind"), QStringLiteral("plex")},
                        {QStringLiteral("url"), QStringLiteral("http://192.168.1.30:32400")},
                        {QStringLiteral("alias"), QStringLiteral("客厅 Plex")},
                        {QStringLiteral("name"), QStringLiteral("客厅 Plex")},
                        {QStringLiteral("active"), true},
                        {QStringLiteral("connected"), true},
                        {QStringLiteral("online"), true},
                        {QStringLiteral("busy"), false},
                        {QStringLiteral("failure"), QString()},
                        {QStringLiteral("itemCount"), 64},
                        {QStringLiteral("lastCheckedMs"),
                         qint64(QDateTime::currentMSecsSinceEpoch() - 3 * 60 * 1000)}},
        };
        m_plexAuthStatus = QStringLiteral("已发现 2 台服务器，选择一台保存并连接");
        m_plexServers = QVariantList{
            QVariantMap{{QStringLiteral("name"), QStringLiteral("客厅 Plex（局域网）")},
                        {QStringLiteral("url"), QStringLiteral("http://192.168.1.30:32400")},
                        {QStringLiteral("remoteOnly"), false}},
            QVariantMap{{QStringLiteral("name"), QStringLiteral("异地 Plex（中继）")},
                        {QStringLiteral("url"), QStringLiteral("https://relay.plex.tv/example")},
                        {QStringLiteral("remoteOnly"), true}},
        };
        emit changed();
        emit serverStatusChanged();
    }

    void reset()
    {
        m_available = false;
        m_items.clear();
        m_itemCount = 0;
        m_roots.clear();
        m_indexFile.clear();
        m_scanStatus.clear();
        m_serverStatus.clear();
        m_serverKind.clear();
        m_serverUrl.clear();
        m_serverUser.clear();
        m_serverAccount.clear();
        m_serverAuthMode = QStringLiteral("password");
        m_serverName.clear();
        m_serverConnected = false;
        m_serverFailed = false;
        m_serverLibraries.clear();
        m_serverLibraryId.clear();
        m_serverPlaybackMode = QStringLiteral("auto");
        m_serverProfiles.clear();
        m_serverProfileId.clear();
        m_plexAuthStatus.clear();
        m_plexAuthBusy = false;
        m_plexServers.clear();
        emit changed();
    }

    // 截图不点击这些入口，保留同名空实现避免 QML 运行时缺方法。
    Q_INVOKABLE void selectServerProfile(const QString &) {}
    Q_INVOKABLE void removeServerProfile(const QString &) {}
    Q_INVOKABLE bool setServerAlias(const QString &, const QString &) { return true; }
    Q_INVOKABLE void startPlexPinLogin() {}
    Q_INVOKABLE void reopenPlexAuthPage() {}
    Q_INVOKABLE void cancelPlexPinLogin() {}
    Q_INVOKABLE void savePlexServer(int) {}
    Q_INVOKABLE void testServerConnectionAsync(const QString &, const QString &, const QString &,
                                               const QString &, const QString &) {}
    Q_INVOKABLE void saveServerConnectionAsync(const QString &, const QString &, const QString &,
                                               const QString &, const QString &) {}
    Q_INVOKABLE void removeServerConnection() {}
    Q_INVOKABLE void selectServerLibrary(const QString &) {}
    Q_INVOKABLE void setServerPlaybackMode(const QString &) {}
    Q_INVOKABLE void refreshServerLibrary() {}
    Q_INVOKABLE void addRoot() {}
    Q_INVOKABLE void removeRoot(const QString &) {}
    Q_INVOKABLE void rescan() {}
    Q_INVOKABLE void setViewMode(const QString &) {}
    Q_INVOKABLE void openLibraryDir() {}
    Q_INVOKABLE void clearThumbCache() {}
    Q_INVOKABLE void trimThumbCache() {}
    Q_INVOKABLE void rebuildLibraryIndex() {}

signals:
    void changed();
    void serverStatusChanged();
    void serverBusyChanged();

private:
    bool m_available = false;
    QVariantList m_items;
    int m_itemCount = 0;
    QStringList m_roots;
    QString m_indexFile;
    QString m_scanStatus;
    QString m_serverStatus;
    QString m_serverKind;
    QString m_serverUrl;
    QString m_serverUser;
    QString m_serverAccount;
    QString m_serverAuthMode = QStringLiteral("password");
    QString m_serverName;
    bool m_serverConnected = false;
    bool m_serverFailed = false;
    QVariantList m_serverLibraries;
    QString m_serverLibraryId;
    QString m_serverPlaybackMode = QStringLiteral("auto");
    QVariantList m_serverProfiles;
    QString m_serverProfileId;
    QString m_plexAuthStatus;
    bool m_plexAuthBusy = false;
    QVariantList m_plexServers;
    QString m_viewMode = QStringLiteral("poster");
};

} // namespace palune
