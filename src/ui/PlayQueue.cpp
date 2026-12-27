#include "ui/PlayQueue.h"

#include "diag/Log.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <QUrl>

#include <algorithm>

namespace palune {

namespace {

QString localPath(const QString &text)
{
    // 不用 QDir::fromNativeSeparators：它在非 Windows 宿主上是空操作，
    // 于是 `D:\...` 会带着反斜杠进队列（CI 的 Linux 单测就是这么红的）。
    QString path = text;
    path.replace(QLatin1Char('\\'), QLatin1Char('/'));
    return path;
}

QString normalizePath(const QVariant &value)
{
    if (value.canConvert<QUrl>()) {
        const QUrl url = value.toUrl();
        if (url.isValid() && url.isLocalFile())
            return QDir::cleanPath(localPath(url.toLocalFile()));
        // 单字母 scheme 不是 URL，是 Windows 盘符（`D:\...` / `D:/...`）；放行给下面的本地路径分支。
        if (url.isValid() && !url.scheme().isEmpty() && url.scheme().size() > 1)
            return url.toString();
    }
    const QString text = value.toString().trimmed();
    // 旧版把盘符路径当 URL 存成了 `c:%5CUsers%5C...`；读回时还原，否则这条永远是打不开的死条目。
    static const QRegularExpression escapedDrivePath(QStringLiteral("^[A-Za-z]:%5C"));
    if (escapedDrivePath.match(text).hasMatch())
        return QDir::cleanPath(localPath(QUrl::fromPercentEncoding(text.toUtf8())));
    // Windows 本地路径（盘符或 UNC 共享）一律不当 URL 解析。否则 QUrl 会把反斜杠转义成
    // `%5C`，队列里就出现打不开的 `d:%5CUsers%5C...`——资源管理器拖入和目录监控都会撞上。
    if (text.startsWith(QStringLiteral("\\\\")))
        return localPath(text); // UNC：保留开头两条斜杠，不做 cleanPath 折叠
    static const QRegularExpression drivePath(QStringLiteral("^[A-Za-z]:[\\\\/]"));
    if (drivePath.match(text).hasMatch())
        return QDir::cleanPath(localPath(text));
    return text;
}

QString displayName(const QString &path)
{
    if (path.contains(QStringLiteral("://"))) {
        const QUrl url(path);
        const QString name = QFileInfo(url.path()).fileName();
        return name.isEmpty() ? path : name;
    }
    const QString name = QFileInfo(path).fileName();
    return name.isEmpty() ? path : name;
}

QVariantMap makeItem(const QString &path)
{
    return QVariantMap{{QStringLiteral("path"), path},
                       {QStringLiteral("name"), displayName(path)}};
}

} // namespace

PlayQueue::PlayQueue(QObject *parent)
    : QObject(parent)
{
}

void PlayQueue::setPersistPath(const QString &path)
{
    m_persistPath = path;
}

void PlayQueue::notifyChanged()
{
    autoSave();
    emit changed();
}

QString PlayQueue::normalizedPath(const QString &path) const
{
    return m_pathNormalizer ? m_pathNormalizer(path) : path;
}

int PlayQueue::appendPath(const QString &path)
{
    return append(QVariantList{path});
}

int PlayQueue::append(const QVariantList &urls)
{
    // 4.6.1：媒体库来源不再锁编辑——插一条花絮进剧集队列是常见需求，
    // 顺序被改乱的代价小于「想加一条但它不给加」。
    int first = -1;
    for (const QVariant &value : urls) {
        const QString path = normalizedPath(normalizePath(value).trimmed());
        if (path.isEmpty())
            continue;
        const bool exists = std::any_of(m_items.cbegin(), m_items.cend(),
                                        [&path](const QVariant &item) {
                                            return item.toMap().value(QStringLiteral("path")).toString()
                                                == path;
                                        });
        if (exists)
            continue;
        if (first < 0)
            first = m_items.size();
        m_items.append(makeItem(path));
    }
    if (first >= 0)
        notifyChanged();
    return first;
}

void PlayQueue::setUrls(const QVariantList &urls, int startIndex)
{
    m_items.clear();
    for (const QVariant &value : urls) {
        const QString path = normalizedPath(normalizePath(value).trimmed());
        if (!path.isEmpty())
            m_items.append(makeItem(path));
    }
    m_current = m_items.isEmpty() ? -1 : qBound(0, startIndex, int(m_items.size()) - 1);
    notifyChanged();
}

void PlayQueue::removeAt(int index)
{
    if (index < 0 || index >= m_items.size())
        return;
    m_items.removeAt(index);
    if (m_items.isEmpty()) {
        m_current = -1;
    } else if (index < m_current) {
        --m_current;
    } else if (index == m_current) {
        m_current = qMin(m_current, int(m_items.size()) - 1);
    }
    notifyChanged();
}

void PlayQueue::removeMany(const QVariantList &indexes)
{
    if (m_items.isEmpty())
        return;
    // 去重 + 只留合法下标 + 降序删：正序删会把后面的下标整体前移，第二条就删错行。
    QList<int> targets;
    targets.reserve(indexes.size());
    for (const QVariant &value : indexes) {
        bool ok = false;
        const int index = value.toInt(&ok);
        if (!ok || index < 0 || index >= m_items.size() || targets.contains(index))
            continue;
        targets.append(index);
    }
    if (targets.isEmpty())
        return;
    std::sort(targets.begin(), targets.end(), std::greater<int>());
    // 当前项按路径认：批量删里包含当前项时，原来「跳到下一项」的语义没法逐条维护，
    // 这里退回「当前项没了就清空当前」（界面显示未选中，播放不受影响）。
    const int currentBefore = m_current;
    QString currentPath;
    if (m_current >= 0 && m_current < m_items.size())
        currentPath = m_items.at(m_current).toMap().value(QStringLiteral("path")).toString();
    for (const int index : targets)
        m_items.removeAt(index);
    if (m_items.isEmpty()) {
        m_current = -1;
    } else if (!currentPath.isEmpty()) {
        int found = -1;
        for (int i = 0; i < m_items.size(); ++i) {
            if (m_items.at(i).toMap().value(QStringLiteral("path")).toString() == currentPath) {
                found = i;
                break;
            }
        }
        // 当前项被删掉时，把「删之前的当前位置」夹到剩下的范围里，与 removeAt 的落点一致，
        // 免得界面跳回第一行看不出刚删了哪。
        m_current = found >= 0 ? found : qBound(0, currentBefore, int(m_items.size()) - 1);
    }
    notifyChanged();
}

void PlayQueue::moveUp(int index)
{
    if (index <= 0 || index >= m_items.size())
        return;
    m_items.swapItemsAt(index, index - 1);
    if (m_current == index)
        --m_current;
    else if (m_current == index - 1)
        ++m_current;
    notifyChanged();
}

void PlayQueue::moveDown(int index)
{
    if (index < 0 || index + 1 >= m_items.size())
        return;
    m_items.swapItemsAt(index, index + 1);
    if (m_current == index)
        ++m_current;
    else if (m_current == index + 1)
        --m_current;
    notifyChanged();
}

void PlayQueue::moveTo(int from, int to)
{
    const int n = m_items.size();
    if (from < 0 || from >= n)
        return;
    const int target = qBound(0, to, n - 1);
    if (target == from)
        return;
    // 当前项按路径重定位：拖一行跨十几行时，靠加减 1 维护下标很容易错一格，
    // 而路径在队列里唯一（append/setUrls 都会去重）。
    QString currentPath;
    if (m_current >= 0 && m_current < n)
        currentPath = m_items.at(m_current).toMap().value(QStringLiteral("path")).toString();
    m_items.move(from, target);
    if (!currentPath.isEmpty()) {
        for (int i = 0; i < m_items.size(); ++i) {
            if (m_items.at(i).toMap().value(QStringLiteral("path")).toString() == currentPath) {
                m_current = i;
                break;
            }
        }
    }
    notifyChanged();
}

namespace {

// 自然排序：连续数字段按数值比较（E2 < E10），其余字符忽略大小写逐字比较。
// 不用 QCollator：它依赖运行环境的 locale/ICU，CI 的 C locale 下 numericMode 不生效，
// 同一队列在桌面与 CI 上会排出不同顺序。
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

} // namespace

void PlayQueue::sortByName()
{
    // 4.6.1：剧集队列也允许重排——用户主动点「按名称排序」就是接管顺序，
    // 与「锁着不给点」相比，点了之后能看到结果才叫可控。
    if (m_items.size() < 2)
        return;
    const QString currentPath = (m_current >= 0 && m_current < m_items.size())
        ? m_items.at(m_current).toMap().value(QStringLiteral("path")).toString()
        : QString();
    std::stable_sort(m_items.begin(), m_items.end(),
                     [](const QVariant &a, const QVariant &b) {
                         return naturalLess(a.toMap().value(QStringLiteral("name")).toString(),
                                            b.toMap().value(QStringLiteral("name")).toString());
                     });
    m_current = -1;
    if (!currentPath.isEmpty()) {
        for (int i = 0; i < m_items.size(); ++i) {
            if (m_items.at(i).toMap().value(QStringLiteral("path")).toString() == currentPath) {
                m_current = i;
                break;
            }
        }
    }
    notifyChanged();
}

void PlayQueue::clear()
{
    if (m_items.isEmpty() && m_current < 0)
        return;
    m_items.clear();
    m_current = -1;
    notifyChanged();
}

void PlayQueue::setSource(const QString &kind, const QString &title)
{
    const QString next = kind == QStringLiteral("library") ? QStringLiteral("library")
                                                           : QStringLiteral("manual");
    const QString nextTitle = next == QStringLiteral("library") ? title : QString();
    if (next == m_source && nextTitle == m_sourceTitle)
        return;
    m_source = next;
    m_sourceTitle = nextTitle;
    // 只读是「队列的属性」，不是「队列的内容」：改来源不变条目，所以不走 autoSave
    // 之外的写盘——写一次是为了让重启后队列状态与界面对得上。
    notifyChanged();
}

void PlayQueue::setCurrentIndex(int index)
{
    if (index < 0 || index >= m_items.size() || index == m_current)
        return;
    m_current = index;
    notifyChanged();
    emit playRequested(index);
}

bool PlayQueue::save(const QString &path, QString *error) const
{
    QJsonArray items;
    for (const QVariant &value : m_items) {
        const QVariantMap item = value.toMap();
        items.append(QJsonObject{{QStringLiteral("path"),
                                  item.value(QStringLiteral("path")).toString()}});
    }
    const QJsonObject root{{QStringLiteral("version"), 1},
                           {QStringLiteral("current"), m_current},
                           {QStringLiteral("items"), items}};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

bool PlayQueue::load(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.exists())
        return false;
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QByteArray bytes = file.readAll();
    file.close();
    const QJsonDocument doc = QJsonDocument::fromJson(bytes);
    if (!doc.isObject()) {
        if (error)
            *error = QStringLiteral("队列文件格式无效");
        return false;
    }
    const QJsonObject root = doc.object();
    QVariantList items;
    for (const QJsonValue &value : root.value(QStringLiteral("items")).toArray()) {
        // 载入也过一遍 normalizePath：旧版存下的 `c:%5C...` 死路径、反斜杠盘符路径都要在这里还原，
        // 只走注入的 normalizer（只处理 api_key）会原样留下打不开的条目。
        const QString itemPath = normalizedPath(normalizePath(
            value.toObject().value(QStringLiteral("path")).toString()));
        if (!itemPath.isEmpty())
            items.append(makeItem(itemPath));
    }
    m_items = items;
    m_source = QStringLiteral("manual");
    m_sourceTitle.clear();
    const int current = root.value(QStringLiteral("current")).toInt(-1);
    m_current = m_items.isEmpty() ? -1 : qBound(-1, current, int(m_items.size()) - 1);
    // 启动时读取 app 自己的 queue.json：顺手把历史版本留下的明文令牌重写掉。
    if (m_pathNormalizer && !m_persistPath.isEmpty()
        && QFileInfo(path).absoluteFilePath() == QFileInfo(m_persistPath).absoluteFilePath()) {
        autoSave();
    }
    emit changed();
    return true;
}

bool PlayQueue::saveTo(const QString &path)
{
    QString error;
    if (!saveAny(path, &error)) {
        Log::warn(QStringLiteral("队列保存失败：%1").arg(error));
        return false;
    }
    return true;
}

bool PlayQueue::loadFrom(const QString &path)
{
    QString error;
    if (!loadAny(path, &error)) {
        Log::warn(QStringLiteral("队列载入失败：%1").arg(error));
        return false;
    }
    return true;
}

bool PlayQueue::saveM3u(const QString &path, QString *error) const
{
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    QString text = QStringLiteral("#EXTM3U\n");
    for (const QVariant &value : m_items) {
        const QVariantMap item = value.toMap();
        text += QStringLiteral("#EXTINF:-1,%1\n").arg(item.value(QStringLiteral("name")).toString());
        // 网络地址原样写；本地路径写绝对路径（m3u 里相对路径必须相对于列表所在目录，
        // 而队列可以存到任意位置，写相对路径等于换个地方打开就全断）。
        text += item.value(QStringLiteral("path")).toString();
        text += QLatin1Char('\n');
    }
    // m3u 传统上是本地 8 位编码，但现代播放器（VLC 3+/mpv/foobar2000）都按 UTF-8 读，
    // 而中文文件名用 GBK 写出后跨机必乱码，这里统一 UTF-8。
    file.write(text.toUtf8());
    if (!file.commit()) {
        if (error)
            *error = file.errorString();
        return false;
    }
    return true;
}

bool PlayQueue::loadM3u(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.exists()) {
        if (error)
            *error = QStringLiteral("文件不存在");
        return false;
    }
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = file.errorString();
        return false;
    }
    const QString text = QString::fromUtf8(file.readAll());
    file.close();
    // 相对路径按列表所在目录解析：m3u 的通行约定就是「相对于列表文件」。
    const QDir base = QFileInfo(path).absoluteDir();
    QVariantList items;
    const QStringList lines = text.split(QLatin1Char('\n'));
    for (const QString &raw : lines) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1Char('#')))
            continue;
        QString itemPath = normalizePath(line);
        if (itemPath.contains(QStringLiteral("://")))
            itemPath = normalizedPath(itemPath);
        else if (!QFileInfo(itemPath).isAbsolute())
            itemPath = normalizedPath(QDir::cleanPath(base.absoluteFilePath(itemPath)));
        else
            itemPath = normalizedPath(itemPath);
        if (!itemPath.isEmpty())
            items.append(makeItem(itemPath));
    }
    if (items.isEmpty()) {
        if (error)
            *error = QStringLiteral("列表里没有可播放的条目");
        return false;
    }
    m_items = items;
    m_source = QStringLiteral("manual");
    m_sourceTitle.clear();
    m_current = 0;
    emit changed();
    return true;
}

bool PlayQueue::saveAny(const QString &path, QString *error) const
{
    const QString suffix = QFileInfo(path).suffix().toLower();
    if (suffix == QLatin1String("m3u") || suffix == QLatin1String("m3u8"))
        return saveM3u(path, error);
    return save(path, error);
}

bool PlayQueue::loadAny(const QString &path, QString *error)
{
    // 先看文件头再退回扩展名：`.m3u8` 但内容是旧版 JSON、`.json` 但内容是 m3u，
    // 两种都在用户手里真实出现过，按扩展名一刀切会读失败。
    QFile probe(path);
    QString head;
    if (probe.open(QIODevice::ReadOnly)) {
        head = QString::fromUtf8(probe.read(64));
        probe.close();
    }
    const QString suffix = QFileInfo(path).suffix().toLower();
    const bool looksM3u = head.trimmed().startsWith(QStringLiteral("#EXTM3U"))
        || suffix == QLatin1String("m3u") || suffix == QLatin1String("m3u8");
    return looksM3u ? loadM3u(path, error) : load(path, error);
}

void PlayQueue::autoSave()
{
    if (m_persistPath.isEmpty())
        return;
    const QFileInfo info(m_persistPath);
    if (!info.dir().exists())
        QDir().mkpath(info.absolutePath());
    QString error;
    if (!save(m_persistPath, &error))
        Log::warn(QStringLiteral("队列自动保存失败：%1").arg(error));
}

} // namespace palune
