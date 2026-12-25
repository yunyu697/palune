#pragma once

#include <QObject>
#include <QVariantList>
#include <QString>

#include <functional>
#include <utility>

namespace palune {

// 播放队列：与「最近打开」分离的可编辑片单。
// - 条目为 {path, name}，path 可以是本地绝对路径或网络地址；
// - 任何变更都会自动写回 queue.json（persistPath），供下次启动恢复；
// - 播放请求通过 playRequested(index) 交给 WindowController，队列本身不直接碰播放器。
class PlayQueue : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QVariantList items READ items NOTIFY changed)
    Q_PROPERTY(int currentIndex READ currentIndex NOTIFY changed)
    Q_PROPERTY(bool empty READ empty NOTIFY changed)
    Q_PROPERTY(int count READ count NOTIFY changed)
    // 队列来源（4.3.0）："manual" = 用户自己攒的片单；"library" = 由媒体库一部剧的
    // 整条集数序列灌进来的。后者顺序由剧集决定，**队列只读**——详情页里的集数网格
    // 已经承担了「挑哪一集、下一集是什么」，队列再让人拖一遍就会出现两份互相打架的顺序。
    // 只读只锁「编辑权」，不锁可见性与播放：仍能看下一集、仍能点着换集。
    Q_PROPERTY(QString source READ source NOTIFY changed)
    Q_PROPERTY(QString sourceTitle READ sourceTitle NOTIFY changed)
    Q_PROPERTY(bool readOnly READ readOnly NOTIFY changed)

public:
    explicit PlayQueue(QObject *parent = nullptr);

    QVariantList items() const { return m_items; }
    int currentIndex() const { return m_current; }
    bool empty() const { return m_items.isEmpty(); }
    int count() const { return m_items.size(); }
    QString source() const { return m_source; }
    QString sourceTitle() const { return m_sourceTitle; }
    bool readOnly() const { return m_source != QStringLiteral("manual"); }

    void setPersistPath(const QString &path);
    QString persistPath() const { return m_persistPath; }
    // 持久化前的路径规范化（例如把服务器 URL 的 api_key 换成占位符）。
    // 在 setUrls/append/load 时统一应用，保证 queue.json 不落明文令牌。
    void setPathNormalizer(std::function<QString(const QString &)> normalizer)
    {
        m_pathNormalizer = std::move(normalizer);
    }

    // 用一组地址重建队列并请求播放 startIndex。
    Q_INVOKABLE void setUrls(const QVariantList &urls, int startIndex = 0);
    // 追加一组地址，返回追加后的首个索引；空列表返回 -1。
    Q_INVOKABLE int append(const QVariantList &urls);
    Q_INVOKABLE int appendPath(const QString &path);
    Q_INVOKABLE void removeAt(int index);
    Q_INVOKABLE void moveUp(int index);
    Q_INVOKABLE void moveDown(int index);
    Q_INVOKABLE void sortByName();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void setCurrentIndex(int index);
    // 标记来源。kind 只有两个合法值："manual" / "library"；其它值按 manual 处理。
    Q_INVOKABLE void setSource(const QString &kind, const QString &title = QString());
    // 「转为可编辑队列」：条目与当前集原样保留，只把顺序的所有权交还给用户。
    Q_INVOKABLE void adoptManual() { setSource(QStringLiteral("manual")); }

    bool save(const QString &path, QString *error = nullptr) const;
    bool load(const QString &path, QString *error = nullptr);
    Q_INVOKABLE bool saveTo(const QString &path);
    Q_INVOKABLE bool loadFrom(const QString &path);

signals:
    void changed();
    void playRequested(int index);

private:
    void autoSave();
    void notifyChanged();
    QString normalizedPath(const QString &path) const;

    QVariantList m_items;
    int m_current = -1;
    QString m_source = QStringLiteral("manual");
    QString m_sourceTitle;
    QString m_persistPath;
    std::function<QString(const QString &)> m_pathNormalizer;
};

} // namespace palune
