#pragma once

#include <QRect>
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVariantMap>

namespace palune {

// settings.toml 读写（M1）。文件位置由 AppPaths 决定，平台目录已冻结。
// 读取失败不阻塞启动：调用方记录日志后按默认值继续。
class Settings
{
public:
    explicit Settings(QString path = QString());

    QString path() const { return m_path; }
    bool load(QString *error = nullptr);
    bool save(QString *error = nullptr);
    bool isFirstRun() const { return m_firstRun; }
    bool parseFailed() const { return m_parseFailed; }

    QVariant value(const QString &key, const QVariant &fallback = {}) const;
    void setValue(const QString &key, const QVariant &value);
    void removeValue(const QString &key);

    // 主题原始值：空字符串表示缺键（由 ThemeRegistry 判定是否回退）。
    QString rawTheme() const;
    bool setTheme(const QString &themeId);
    QString rawLogLevel() const;

    bool hasWindowGeometry() const;
    QRect windowGeometry() const;
    void setWindowGeometry(const QRect &rect);
    void setWindowMaximized(bool maximized);
    bool windowMaximized() const;

    QStringList recentFiles() const;
    void addRecentFile(const QString &path, int limit = 10);
    void removeRecentFile(const QString &path);
    void clearRecentFiles();

    // 播放历史（3.7）：一个总开关 + 一组排除目录。
    // 判定只写在这一处——「最近文件」与「观看历史（WatchHistory）」是两份落盘数据，
    // 各判各的必然出现「关掉了还被记」或「排除了 recent 里还在」。
    bool historyEnabled() const;
    void setHistoryEnabled(bool enabled);
    QStringList historyExcludes() const;
    void setHistoryExcludes(const QStringList &dirs);
    // 目录递归：路径等于排除项或以「排除项/」开头都算命中（Windows 不区分大小写）。
    bool historyAllowed(const QString &path) const;
    // 清历史时连 resume.<sha1> 一起清：留下位置记忆会让「已清空」的下次打开又跳回原位。
    void clearResumePositions();

    // 播放封面缓存（configDir/thumbs，播放中抓帧生成）。
    // 3.7 之前它既不进占用统计也不淘汰，和媒体库的 library/thumbs 是两处，
    // 于是「缓存与索引占用」只算了后者，封面一路涨也看不出来。
    static qint64 coverCacheMaxBytes();
    // 纯目录版本，给单测用：超上限时按最旧优先删 *.jpg，返回删除数。
    static int pruneCoverCacheIn(const QString &dir, qint64 maxBytes);
    int pruneCoverCache() const;
    int clearCoverCache() const;

    // 每主题独立的检查器/抽屉宽度（UiStateStore 持久化用）。
    int panelWidth(const QString &themeId) const;
    void setPanelWidth(const QString &themeId, int width);

    // 播放位置记忆（按文件路径哈希存，强杀后续播用）。
    double resumePosition(const QString &path) const;
    void setResumePosition(const QString &path, double seconds);

private:
    QString m_path;
    QVariantMap m_values;
    bool m_firstRun = true;
    bool m_parseFailed = false;
};

} // namespace palune
