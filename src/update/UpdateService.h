#pragma once

#include <QElapsedTimer>
#include <QNetworkAccessManager>
#include <QObject>
#include <QUrl>
#include <QVariantList>

#include "update/UpdateManifest.h"

class QFile;
class QNetworkReply;
class QTimer;

namespace palune {

// 更新模块状态机：
// unchecked -> checking -> (uptodate | available)
// available -> downloading -> (downloaded | installing | error)
// error -> retry / 换镜像 -> downloading | checking
class UpdateService : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString state READ state NOTIFY stateChanged)
    Q_PROPERTY(QString currentVersion READ currentVersion CONSTANT)
    Q_PROPERTY(QString availableVersion READ availableVersion NOTIFY manifestChanged)
    Q_PROPERTY(QString publishedAt READ publishedAt NOTIFY manifestChanged)
    Q_PROPERTY(QString notes READ notes NOTIFY manifestChanged)
    Q_PROPERTY(qint64 sizeBytes READ sizeBytes NOTIFY manifestChanged)
    Q_PROPERTY(QString sizeText READ sizeText NOTIFY manifestChanged)
    Q_PROPERTY(int progress READ progress NOTIFY progressChanged)
    Q_PROPERTY(QString speedText READ speedText NOTIFY progressChanged)
    Q_PROPERTY(QString etaText READ etaText NOTIFY progressChanged)
    Q_PROPERTY(QString errorCode READ errorCode NOTIFY errorChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorChanged)
    Q_PROPERTY(QString lastCheckedText READ lastCheckedText NOTIFY lastCheckedTextChanged)
    Q_PROPERTY(QVariantList mirrors READ mirrors NOTIFY mirrorsChanged)
    Q_PROPERTY(int mirrorIndex READ mirrorIndex NOTIFY mirrorChanged)
    Q_PROPERTY(QString mirrorName READ mirrorName NOTIFY mirrorChanged)
    Q_PROPERTY(QString downloadedPath READ downloadedPath NOTIFY downloadedPathChanged)
    Q_PROPERTY(QString manifestSource READ manifestSource NOTIFY manifestSourceChanged)
    Q_PROPERTY(QVariantList manifestAttempts READ manifestAttempts NOTIFY manifestAttemptsChanged)
    Q_PROPERTY(bool updateAvailable READ updateAvailable NOTIFY manifestChanged)
    Q_PROPERTY(bool busy READ busy NOTIFY stateChanged)
    Q_PROPERTY(QString statusText READ statusText NOTIFY stateChanged)
    Q_PROPERTY(QString installActionText READ installActionText NOTIFY stateChanged)

public:
    explicit UpdateService(QObject *parent = nullptr);
    UpdateService(const QUrl &feedUrl, const QString &downloadDirOverride, QObject *parent);

    QString state() const;
    QString currentVersion() const;
    QString availableVersion() const { return m_manifest.version; }
    QString publishedAt() const { return m_manifest.publishedAt; }
    QString notes() const { return m_manifest.notes; }
    qint64 sizeBytes() const { return m_manifest.size; }
    QString sizeText() const;
    int progress() const { return m_progress; }
    QString speedText() const;
    QString etaText() const;
    QString errorCode() const { return m_errorCode; }
    QString errorMessage() const { return m_errorMessage; }
    QString lastCheckedText() const;
    QVariantList mirrors() const { return m_mirrors; }
    int mirrorIndex() const { return m_mirrorIndex; }
    QString mirrorName() const;
    // 当前通道真正会被下载的产物地址（与 mirrors[index].url 始终一致，单测据此对账）。
    QString downloadUrl() const;
    QString downloadedPath() const { return m_downloadedPath; }
    // 清单多源回退：最终采用来源、该来源 URL、每次尝试的完整记录（用于故障取证）。
    QString manifestSource() const { return m_manifestSource; }
    QString manifestSourceUrl() const { return m_manifestSourceUrl; }
    QVariantList manifestAttempts() const { return m_manifestAttempts; }
    QString expectedSha256() const { return m_manifest.sha256; }
    bool updateAvailable() const { return m_hasUpdate; }
    bool busy() const;
    QString statusText() const;
    QString installActionText() const;

    Q_INVOKABLE void checkForUpdates();
    Q_INVOKABLE void selectMirror(int index);
    Q_INVOKABLE void startUpdate();
    Q_INVOKABLE void startDownloadOnly();
    Q_INVOKABLE void installDownloaded();
    Q_INVOKABLE void retry();
    // 下载中取消：中止请求、删除 .part，并回到可重新开始的状态。
    Q_INVOKABLE void cancelDownload();
    Q_INVOKABLE void openHomePage();

    // 截图/演示用：在 --ui-shot 模式下直接设定状态，不触发网络。
    Q_INVOKABLE void setDemoState(const QString &stateName);

    void setFeedUrl(const QUrl &url) { m_feedUrl = url; }
    void setDownloadDirOverride(const QString &dir) { m_downloadDirOverride = dir; }
    // 更新通道：stable → releases/latest/download/latest.json，
    // beta → 固定指针 release update-rc 的 latest.json（预发布不接管 releases/latest）。
    // 只改写默认 GitHub 地址；测试/自定义 feed URL 不受影响。
    void setChannel(const QString &channel);
    QString channel() const { return m_channel; }
    QUrl feedUrl() const { return m_feedUrl; }
    bool isDownloading() const;

signals:
    void stateChanged();
    void progressChanged();
    void errorChanged();
    void manifestChanged();
    void mirrorsChanged();
    void mirrorChanged();
    void downloadedPathChanged();
    void lastCheckedTextChanged();
    void manifestSourceChanged();
    void manifestAttemptsChanged();
    void finished(const QString &stateName);

private:
    enum class State { Unchecked, Checking, UpToDate, NoManifest, Available, Downloading, Downloaded, Installing, Error };
    enum class Action { None, UpdateAndInstall, DownloadOnly };

    void setState(State s);
    static QString stateName(State s);
    void fail(const QString &code, const QString &detail);
    // 清单来源候选：直连优先，其后按实测可用性排序的镜像。
    struct ManifestSource {
        QString name;
        QUrl url;
    };
    QList<ManifestSource> buildManifestSources() const;
    void fetchManifest(int index);
    void handleManifestReply(QNetworkReply *reply, const ManifestSource &source, qint64 elapsedMs);
    void recordManifestAttempt(const ManifestSource &source, const QString &outcome,
                               const QString &detail, qint64 elapsedMs,
                               int httpStatus, const QByteArray &bytes);
    void tryNextManifestSource(const ManifestSource &source, const QString &outcome,
                               const QString &detail, qint64 elapsedMs,
                               int httpStatus, const QByteArray &bytes);
    void startDownload(Action action);
    void handleDownloadProgress();
    void finishDownload();
    bool verifyPackage(const QString &path, QString *error);
    bool verifyManifestSignature(QString *error);
    bool verifySignature(const QByteArray &message, const QByteArray &signatureBase64,
                         QString *error) const;
    void launchInstaller(const QString &path);
    void rebuildMirrors();
    bool tryNextChannel(const QString &reason);
    QUrl selectedArtifactUrl() const;
    QString targetDirectory() const;
    QString packageFileName() const;
    QList<QByteArray> publicKeys() const;
    void recordLastCheck();
    void loadLastCheck();
    static QString readableError(const QString &code);

    QNetworkAccessManager m_nam;
    QNetworkReply *m_reply = nullptr;
    QTimer *m_timeoutTimer = nullptr;
    QTimer *m_manifestAttemptTimer = nullptr;
    QTimer *m_progressTimer = nullptr;
    QElapsedTimer m_attemptClock;
    bool m_attemptTimedOut = false;

    QList<ManifestSource> m_manifestSources;
    int m_manifestSourceIndex = -1;
    QString m_manifestSource;
    QString m_manifestSourceUrl;
    QVariantList m_manifestAttempts;

    QUrl m_feedUrl;
    QString m_downloadDirOverride;
    QString m_channel = QStringLiteral("stable");
    UpdateManifest m_manifest;
    QByteArray m_manifestBytes;

    State m_state = State::Unchecked;
    Action m_action = Action::None;
    bool m_hasUpdate = false;
    bool m_restartingDownload = false;

    QVariantList m_mirrors;
    int m_mirrorIndex = 0;

    QFile *m_file = nullptr;
    QString m_currentPath;
    qint64 m_received = 0;
    qint64 m_lastProgressBytes = 0;
    QElapsedTimer m_downloadClock;
    QElapsedTimer m_speedClock;
    double m_speedBytesPerSecond = 0;
    int m_progress = 0;

    QString m_errorCode;
    QString m_errorMessage;
    QString m_downloadedPath;
    QString m_lastCheckedIso;
    qint64 m_installerPid = 0;
};

} // namespace palune
