#pragma once

#include <QByteArray>
#include <QObject>
#include <QString>
#include <QVariantList>
#include <QVariantMap>

class QNetworkAccessManager;
class QNetworkReply;

namespace palune {

class Preferences;

// 字幕查找器：本地目录 + OpenSubtitles（可选）两路。
//
// 为什么本地这一路必须永远可用：在线源要用户自己去注册 API Key，而「我明明有字幕文件，
// 只是想让它挂上去」是最常见的场景；如果这条也要联网，功能就等于没有。
//
// 为什么不用匿名在线接口：OpenSubtitles 的匿名配额只放行英文查询，中文（zh-cn）一律
// 403 "You cannot consume this service"。与其做一个「搜中文永远没结果」的入口，
// 不如把 key 摆到明面上，没配就老实说只搜本地。
class SubtitleFinder : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(QString status READ status NOTIFY statusChanged)
    Q_PROPERTY(QVariantList results READ results NOTIFY resultsChanged)
    Q_PROPERTY(bool onlineEnabled READ onlineEnabled NOTIFY onlineEnabledChanged)

public:
    explicit SubtitleFinder(QObject *parent = nullptr);

    // 只用于读 API Key 与缓存目录；不持有所有权。
    void setPreferences(Preferences *preferences);

    bool busy() const { return m_busy; }
    QString status() const { return m_status; }
    QVariantList results() const { return m_results; }
    bool onlineEnabled() const { return !apiKey().isEmpty(); }

    // 搜索：先出本地结果（同步、即时），有 key 再异步补在线结果。
    Q_INVOKABLE void search(const QString &query, const QString &mediaPath);
    // 弹层打开时用它预填查询框：从片源文件名里取出片名，用户不用手打。
    Q_INVOKABLE QString suggestQuery(const QString &mediaPath) const;
    // 选中第 index 条：本地直接挂载，在线先换临时链接再下载，落盘后发 fileReady。
    Q_INVOKABLE void pick(int index);
    Q_INVOKABLE void clear();

signals:
    void busyChanged();
    void statusChanged();
    void resultsChanged();
    void onlineEnabledChanged();
    void fileReady(const QString &path);
    void failed(const QString &message);

private:
    QString apiKey() const;
    QString subtitleCacheDir() const;
    void collectLocal(const QString &query, int season, int episode, const QString &mediaPath);
    void startOnlineSearch(const QString &query, int season, int episode);
    void handleSearchReply(const QString &query, int season, int episode);
    void requestDownload(int index);
    void handleDownloadTicket(int index, const QByteArray &json);
    void fetchSubtitleFile(int index, const QString &link, const QString &fileName);
    void saveSubtitleFile(int index, const QByteArray &bytes);
    void setBusy(bool busy);
    void setStatus(const QString &status);

    Preferences *m_preferences = nullptr;
    QNetworkAccessManager *m_network = nullptr;
    QNetworkReply *m_reply = nullptr;
    QVariantList m_results;
    QString m_status;
    bool m_busy = false;
    int m_pendingIndex = -1;
    QString m_pendingLink;
    QString m_pendingFileName;
};

} // namespace palune