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
    // 队列来源（4.3.0 引入，4.6.1 降级为纯标记）："manual" = 用户自己攒的片单；
    // "library" = 由媒体库一部剧的整条集数序列灌进来的。
    // 4.3.0 时后者锁编辑，理由是「详情页集数网格已承担挑集，队列再让人拖一遍会有两份顺序」。
    // 4.6.1 改掉：锁编辑换来的是「想临时挪一集、删一条花絮都做不到」，这比两份顺序更碍事。
    // 现在 source 只标「这份顺序从哪来」，所有编辑 API 都放行；同剧再点另一集不会重建队列，
    // 只把当前项挪过去（见 WindowController::openSeries），手改的条目因此不会被冲掉。
    Q_PROPERTY(QString source READ source NOTIFY changed)
    Q_PROPERTY(QString sourceTitle READ sourceTitle NOTIFY changed)
    // 只读标记保留给界面做「来源提示」，**不再**代表不能编辑。任何新代码都不该拿它当编辑门。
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
    // 批量删除：indexes 是条目下标（越界与重复自动忽略），一次 changed、一次写盘。
    Q_INVOKABLE void removeMany(const QVariantList &indexes);
    Q_INVOKABLE void moveUp(int index);
    Q_INVOKABLE void moveDown(int index);
    // 拖拽落点：把 from 挪到 to（to 是挪完之后的目标下标，越界夹到 [0, count-1]）。
    // 与 moveUp/moveDown 同一套语义，只是跨任意距离；当前项按路径重定位，不会被拖丢。
    Q_INVOKABLE void moveTo(int from, int to);
    Q_INVOKABLE void sortByName();
    Q_INVOKABLE void clear();
    Q_INVOKABLE void setCurrentIndex(int index);
    // 标记来源。kind 只有两个合法值："manual" / "library"；其它值按 manual 处理。
    Q_INVOKABLE void setSource(const QString &kind, const QString &title = QString());
    // 「转为可编辑队列」：4.6.1 起编辑本就不锁，这个入口只负责把来源标记摘掉，
    // 让队列不再自称「来自媒体库」。（按钮还在，语义从「解锁」变成「摘标记」。）
    Q_INVOKABLE void adoptManual() { setSource(QStringLiteral("manual")); }

    bool save(const QString &path, QString *error = nullptr) const;
    bool load(const QString &path, QString *error = nullptr);
    // 4.6.1：队列可以存成 m3u8，别的播放器（VLC/mpv/foobar）能直接打开。
    // saveAny/loadAny 按扩展名与文件头分派，JSON 旧格式继续能读。
    bool saveM3u(const QString &path, QString *error = nullptr) const;
    bool loadM3u(const QString &path, QString *error = nullptr);
    bool saveAny(const QString &path, QString *error = nullptr) const;
    bool loadAny(const QString &path, QString *error = nullptr);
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
