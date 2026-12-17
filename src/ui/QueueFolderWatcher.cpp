#include "ui/QueueFolderWatcher.h"

#include "diag/Log.h"
#include "media/MediaSuffixes.h"
#include "settings/Preferences.h"
#include "ui/PlayQueue.h"

#include <QDir>
#include <QDirIterator>
#include <QFileInfo>
#include <QSet>
#include <QTimer>

#include <algorithm>

namespace palune {

namespace {

// 与 PlayQueue::sortByName 同一套自然序规则（E2 < E10），但这里是独立实现：
// 那个在匿名命名空间里，跨文件引用要么提权成公共函数、要么复制 40 行。扫描结果的
// 顺序会影响"新文件按什么顺序入队"，所以必须与手动排序看起来一致。
bool naturalLess(const QString &lhs, const QString &rhs)
{
    int i = 0;
    int j = 0;
    while (i < lhs.size() && j < rhs.size()) {
        if (lhs.at(i).isDigit() && rhs.at(j).isDigit()) {
            const int li = i;
            const int lj = j;
            while (i < lhs.size() && lhs.at(i).isDigit())
                ++i;
            while (j < rhs.size() && rhs.at(j).isDigit())
                ++j;
            QString a = lhs.mid(li, i - li);
            QString b = rhs.mid(lj, j - lj);
            while (a.size() > 1 && a.startsWith(QLatin1Char('0')))
                a.remove(0, 1);
            while (b.size() > 1 && b.startsWith(QLatin1Char('0')))
                b.remove(0, 1);
            if (a.size() != b.size())
                return a.size() < b.size();
            const int cmp = a.compare(b);
            if (cmp != 0)
                return cmp < 0;
            continue;
        }
        const QChar ca = lhs.at(i).toLower();
        const QChar cb = rhs.at(j).toLower();
        if (ca != cb)
            return ca < cb;
        ++i;
        ++j;
    }
    return (lhs.size() - i) < (rhs.size() - j);
}

// 这些目录要么是回收站/系统卷影，要么是群晖的缩略图索引，扫进去只会往队列里塞垃圾。
bool skipDirectory(const QString &name)
{
    static const QStringList blocked = {
        QStringLiteral("@eaDir"), QStringLiteral("#recycle"), QStringLiteral("$RECYCLE.BIN"),
        QStringLiteral("System Volume Information"), QStringLiteral(".Trash"),
        QStringLiteral(".Trashes"), QStringLiteral("@Recycle")
    };
    if (name.isEmpty())
        return false;
    if (name.startsWith(QLatin1Char('.')))
        return true;
    return blocked.contains(name, Qt::CaseInsensitive);
}

QString cleanedForCompare(const QString &path)
{
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

bool startsWithPath(const QString &path, const QString &folder)
{
    if (path.size() <= folder.size())
        return false;
    if (!path.startsWith(folder, Qt::CaseInsensitive))
        return false;
    return path.at(folder.size()) == QLatin1Char('/');
}

} // namespace

QueueFolderWatcher::QueueFolderWatcher(PlayQueue *queue, Preferences *prefs, QObject *parent)
    : QObject(parent)
    , m_queue(queue)
    , m_prefs(prefs)
{
    m_timer = new QTimer(this);
    // 60 s：队列只是"点开就能看"的清单，没必要用 QFileSystemWatcher 追每一次写入；
    // 用户从下载目录拿到新集，一分钟内出现在队列里已经够快。
    m_timer->setInterval(60000);
    connect(m_timer, &QTimer::timeout, this, [this]() { syncNow(); });
    if (m_prefs) {
        connect(m_prefs, &Preferences::preferencesChanged, this,
                &QueueFolderWatcher::restartTimer);
    }
    restartTimer();
    // 启动后错峰扫一次：不和首帧、索引加载抢 I/O。
    QTimer::singleShot(2500, this, [this]() {
        if (m_prefs && m_prefs->queueWatchEnabled())
            syncNow();
    });
}

void QueueFolderWatcher::restartTimer()
{
    const bool enabled = m_prefs && m_prefs->queueWatchEnabled()
        && !m_prefs->queueWatchFolders().isEmpty();
    if (enabled && !m_timer->isActive())
        m_timer->start();
    else if (!enabled && m_timer->isActive())
        m_timer->stop();
}

QStringList QueueFolderWatcher::scanFolder(const QString &folder, int maxFiles)
{
    QStringList files;
    const QFileInfo root(folder);
    if (!root.isDir())
        return files;
    QDirIterator it(root.absoluteFilePath(), QDir::Files | QDir::NoDotAndDotDot,
                    QDirIterator::Subdirectories);
    while (it.hasNext() && files.size() < maxFiles) {
        it.next();
        const QFileInfo info = it.fileInfo();
        if (!info.isFile() || info.isSymLink())
            continue;
        if (!mediaSuffixes().contains(info.suffix().toLower()))
            continue;
        // 目录迭代器给不出"逐层跳过"的入口，这里按父目录名兜住回收站/缩略图目录。
        const QString parentName = info.absolutePath().section(QLatin1Char('/'), -1);
        if (skipDirectory(parentName))
            continue;
        files << info.absoluteFilePath();
    }
    std::sort(files.begin(), files.end(), naturalLess);
    return files;
}

QVariantMap QueueFolderWatcher::syncNow()
{
    QVariantMap result{{QStringLiteral("enabled"), false},
                       {QStringLiteral("added"), 0},
                       {QStringLiteral("removed"), 0},
                       {QStringLiteral("folders"), 0}};
    if (!m_queue || !m_prefs)
        return result;

    const QStringList folders = m_prefs->queueWatchFolders();
    result[QStringLiteral("folders")] = folders.size();
    const bool enabled = m_prefs->queueWatchEnabled();
    result[QStringLiteral("enabled")] = enabled;
    if (!enabled || folders.isEmpty())
        return result;

    // 1) 扫描：wanted 是"监控目录里现在真实存在的媒体文件"，ordered 保留自然序。
    QSet<QString> wanted;
    QStringList ordered;
    QStringList prefixes;
    for (const QString &folder : folders) {
        prefixes << cleanedForCompare(folder);
        for (const QString &file : scanFolder(folder)) {
            const QString cleaned = cleanedForCompare(file);
            if (wanted.contains(cleaned))
                continue;
            wanted.insert(cleaned);
            ordered << cleaned;
        }
    }

    auto underWatched = [&prefixes](const QString &path) {
        for (const QString &prefix : prefixes) {
            if (startsWithPath(path, prefix))
                return true;
        }
        return false;
    };

    // 2) 先删失效条目（倒序，避免一边删一边挪下标）。只删"监控目录内 + 本地文件不存在"的。
    int removed = 0;
    const QVariantList before = m_queue->items();
    for (int i = int(before.size()) - 1; i >= 0; --i) {
        const QString path = before.at(i).toMap().value(QStringLiteral("path")).toString();
        if (path.contains(QStringLiteral("://")))
            continue;
        const QString cleaned = cleanedForCompare(path);
        if (!underWatched(cleaned))
            continue;
        if (QFileInfo::exists(path))
            continue;
        m_queue->removeAt(i);
        ++removed;
    }

    // 3) 再补新文件：append 自带去重与自动落盘，这里只负责挑出缺的那些。
    // 去重键必须与"读回来的队列条目"同一口径（cleanPath + 忽略大小写）：
    // 队列里存的可能是 `D:\...`，扫描结果统一成了 `D:/...`，直接比字符串会把已有条目
    // 全判成"缺"，于是每 60 秒都往队列里塞一遍（首次实机就是这里把日志刷成"新增 5 项"）。
    QSet<QString> have;
    for (const QVariant &value : m_queue->items())
        have.insert(cleanedForCompare(value.toMap().value(QStringLiteral("path")).toString()).toLower());
    QVariantList missing;
    for (const QString &file : ordered) {
        const QString key = cleanedForCompare(file).toLower();
        if (have.contains(key))
            continue;
        have.insert(key);
        // 队列里统一存正斜杠绝对路径（PlayQueue::append 会把本地路径按 QDir::cleanPath 归一化），
        // 这里给同一形态，避免 `D:\...` 与 `D:/...` 被当成两个文件。
        missing << file;
    }
    // append() 返回的是"第一个新条目的下标"，不是新增个数；个数只能按前后长度差算。
    const int beforeCount = int(m_queue->items().size());
    if (!missing.isEmpty())
        m_queue->append(missing);
    const int added = int(m_queue->items().size()) - beforeCount;

    result[QStringLiteral("added")] = added;
    result[QStringLiteral("removed")] = removed;
    if (added > 0 || removed > 0) {
        Log::info(QStringLiteral("队列文件夹监控：新增 %1 项、移除失效 %2 项（目录 %3 个）")
                      .arg(added)
                      .arg(removed)
                      .arg(folders.size()));
    }
    emit synced(result);
    return result;
}

} // namespace palune