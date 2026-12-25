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
    // 只读队列不接受用户追加：来源是媒体库的一条序列，插一条进来就破坏了集序。
    if (readOnly())
        return -1;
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
    if (readOnly())
        return;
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

void PlayQueue::moveUp(int index)
{
    if (readOnly())
        return;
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
    if (readOnly())
        return;
    if (index < 0 || index + 1 >= m_items.size())
        return;
    m_items.swapItemsAt(index, index + 1);
    if (m_current == index)
        ++m_current;
    else if (m_current == index + 1)
        --m_current;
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
    // 剧集序列按季/集排好了，按文件名重排只会打乱它（E10 排到 E2 前面那种）。
    if (readOnly())
        return;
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
    if (readOnly())
        return;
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
    if (!save(path, &error)) {
        Log::warn(QStringLiteral("队列保存失败：%1").arg(error));
        return false;
    }
    return true;
}

bool PlayQueue::loadFrom(const QString &path)
{
    QString error;
    if (!load(path, &error)) {
        Log::warn(QStringLiteral("队列载入失败：%1").arg(error));
        return false;
    }
    return true;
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
