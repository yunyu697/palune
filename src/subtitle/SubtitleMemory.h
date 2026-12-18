#pragma once

#include <QByteArray>
#include <QString>
#include <QVector>

namespace palune {

// 「这部片上次用过的字幕」的本地记忆。
//
// 为什么要有它：在线搜来的字幕落在缓存目录里，换片再换回来时既不在片源同目录、
// 也不会被 mpv 的 sidetrack 自动捡到，用户得重搜一遍。记住「片源 → 字幕」这一层
// 映射，既能自动挂回来，也不用往用户的片库目录里写文件。
//
// 键为什么不止路径：同一部片搬个文件夹、换个盘符就再也对不上了。所以先按绝对路径找，
// 找不到再按「文件名 + 字节数」兜一层——重命名不行（那就是另一条记录了），移动可以。
class SubtitleMemory
{
public:
    struct Entry {
        QString mediaPath;
        QString fileName;
        qint64 size = 0;
        QString subtitlePath;
        QString language;
        qint64 at = 0; // 最近使用时间（秒），用于裁剪
    };

    SubtitleMemory() = default;
    explicit SubtitleMemory(const QString &filePath);

    void setFilePath(const QString &path) { m_file = path; }
    QString filePath() const { return m_file; }

    bool load(QString *error = nullptr);
    bool save(QString *error = nullptr) const;

    // 命中返回字幕文件的绝对路径；字幕文件已被删掉时返回空串（顺手把死记录清掉）。
    QString lookup(const QString &mediaPath);

    // 记录/更新一条绑定；同一个片源或同一个 (文件名, 大小) 只保留最新一条。
    // 返回 true 表示记录确实变了（调用方据此决定要不要落盘）。
    bool bind(const QString &mediaPath, const QString &subtitlePath, const QString &language = QString());

    // 丢掉指向不存在文件的记录，并把总量收敛到 kMaxEntries。
    void prune();

    int count() const { return m_entries.size(); }
    QVector<Entry> entries() const { return m_entries; }

    QByteArray toJson() const;
    static SubtitleMemory fromJson(const QByteArray &json, const QString &filePath = QString());

    // 记录上限：一部剧几百集也就几百条，超过说明用户把整个影库翻过一遍了。
    static constexpr int kMaxEntries = 500;

private:
    QString m_file;
    QVector<Entry> m_entries;
};

} // namespace palune