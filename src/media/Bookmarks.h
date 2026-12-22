#pragma once

#include <QList>
#include <QString>

namespace palune {

// 每部片自己的时间点书签（mpv 没有书签能力，这里自己存）。
//
// 为什么单独一份 JSON 而不进 settings.toml：书签是「随片走」的数据，条目数随看片量
// 一直长；混进设置文件会变成「改一次音量重写一份长文件」，而且导入/导出配置时
// 会把别人的书签一起带走。
//
// 记录按「媒体路径 + 文件名 + 大小」存：路径变了（搬目录/换盘）还能靠同名同大小认回来，
// 这一点与 subtitle-bindings.json 同口径。
class Bookmarks
{
public:
    struct Item {
        double seconds = 0;
        QString label;
    };

    explicit Bookmarks(const QString &filePath = QString());

    QString filePath() const { return m_file; }
    void setFilePath(const QString &filePath) { m_file = filePath; }

    bool load(QString *error = nullptr);
    bool save(QString *error = nullptr) const;

    // 加一条；与已有书签相距不到 1.5 秒视为重复，不重复写（返回 false）。
    bool add(const QString &mediaPath, double seconds, const QString &label = QString());
    // 删第 index 条（按 items() 返回的顺序）；越界返回 false。
    bool remove(const QString &mediaPath, int index);
    QList<Item> items(const QString &mediaPath) const;
    int count(const QString &mediaPath) const;

    // 路径归一：Windows 下大小写不敏感，网络地址原样保留。
    static QString keyFor(const QString &mediaPath);

    // 序列化：与 SubtitleMemory 同口径，公开给单测直接往返，不必落盘再读。
    QByteArray toJson() const;
    static Bookmarks fromJson(const QByteArray &json, const QString &filePath = QString());

    static constexpr int kMaxPerFile = 40;
    static constexpr int kMaxEntries = 2000;
    static constexpr double kDuplicateWindow = 1.5;

private:
    struct Entry {
        QString media;
        QString name;
        qint64 size = 0;
        double seconds = 0;
        QString label;
        qint64 at = 0;
    };

    void prune();

    QString m_file;
    QList<Entry> m_entries;
};

} // namespace palune