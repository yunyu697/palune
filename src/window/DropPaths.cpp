#include "window/DropPaths.h"

#include "media/MediaSuffixes.h"

#include <QCollator>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>
#include <QTextStream>
#include <QStringConverter>
#include <QUrl>

namespace palune {
namespace {

// 拖一个挂在 NAS 上的剧集大盘进来时，这两条上限决定了是「等两秒」还是「界面卡死」。
// 6 层够覆盖 剧集/季/子目录 这类结构；2000 个文件已经超过任何人手动拖动挑片的规模。
constexpr int kMaxDepth = 6;
constexpr int kMaxFiles = 2000;

// 系统目录：进得去但没意义，还会把整个 $RECYCLE.BIN 的碎片算进来。
bool isIgnoredDirectoryName(const QString &name)
{
    const QString lower = name.toLower();
    return lower == QStringLiteral("$recycle.bin")
        || lower == QStringLiteral("system volume information");
}

const QStringList &subtitleSuffixes()
{
    static const QStringList list = {
        QStringLiteral("srt"), QStringLiteral("ass"), QStringLiteral("ssa"),
        QStringLiteral("vtt"), QStringLiteral("sub"), QStringLiteral("idx"),
        QStringLiteral("sup")
    };
    return list;
}

bool isMediaFile(const QFileInfo &info)
{
    return info.isFile() && mediaSuffixes().contains(info.suffix().toLower());
}

bool isSubtitleFile(const QFileInfo &info)
{
    return info.isFile() && subtitleSuffixes().contains(info.suffix().toLower());
}

const QStringList &playlistSuffixes()
{
    static const QStringList list = {QStringLiteral("m3u"), QStringLiteral("m3u8")};
    return list;
}

// 展开播放列表（4.6.1）：一行一个地址，`#` 开头的是注释与扩展标签（#EXTINF / #EXT-X-…）。
// 相对路径按列表文件所在目录解析——这是 m3u 的既有语义，也是「自己导出的片单拖回来」能直接成立的
// 前提。网络地址原样保留，不拼目录。
QStringList readPlaylist(const QString &filePath)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    QTextStream stream(&file);
    stream.setEncoding(QStringConverter::Utf8);
    const QString baseDir = QFileInfo(filePath).absolutePath();
    QStringList out;
    while (!stream.atEnd()) {
        QString entry = stream.readLine().trimmed();
        if (entry.isEmpty() || entry.startsWith(QLatin1Char('#')))
            continue;
        const QUrl url(entry);
        if (url.isLocalFile()) {
            entry = url.toLocalFile();
        } else if (!isRemoteUrl(entry) && !QDir::isAbsolutePath(entry)) {
            entry = QDir(baseDir).absoluteFilePath(entry);
        }
        out << entry;
    }
    return out;
}

// 自然序（E02 < E10）。QCollator 的 numericMode 正好是这个语义，不必自己写逐字符比较。
const QCollator &nameCollator()
{
    static const QCollator collator = [] {
        QCollator c;
        c.setNumericMode(true);
        c.setCaseSensitivity(Qt::CaseInsensitive);
        return c;
    }();
    return collator;
}

void walkDirectory(const QString &dirPath, int depth, DropExpansion *out,
                   QSet<QString> *seen, QSet<QString> *visitedDirs)
{
    if (depth > kMaxDepth)
        return;
    // 目录软链接/联接点会成环，按规范化路径去重（Windows 的 junction 同理）。
    const QString canonical = QFileInfo(dirPath).canonicalFilePath();
    if (!canonical.isEmpty()) {
        if (visitedDirs->contains(canonical))
            return;
        visitedDirs->insert(canonical);
    }
    ++out->directories;

    const QFileInfoList entries = QDir(dirPath).entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Readable);

    QFileInfoList files;
    QFileInfoList dirs;
    for (const QFileInfo &entry : entries) {
        if (entry.isDir()) {
            // 点开头的是应用自己的缓存/版本库目录，不是剧集目录。
            if (entry.fileName().startsWith(QLatin1Char('.')) || isIgnoredDirectoryName(entry.fileName()))
                continue;
            dirs << entry;
        } else if (entry.isFile()) {
            files << entry;
        }
    }
    const auto byName = [](const QFileInfo &a, const QFileInfo &b) {
        return nameCollator().compare(a.fileName(), b.fileName()) < 0;
    };
    std::sort(files.begin(), files.end(), byName);
    std::sort(dirs.begin(), dirs.end(), byName);

    for (const QFileInfo &file : files) {
        const bool media = isMediaFile(file);
        const bool subtitle = isSubtitleFile(file);
        if (!media && !subtitle)
            continue;
        const QString path = file.absoluteFilePath();
        if (seen->contains(path))
            continue;
        if (media) {
            if (out->media.size() >= kMaxFiles) {
                ++out->skipped;
                continue;
            }
            seen->insert(path);
            out->media << path;
        } else {
            seen->insert(path);
            out->subtitles << path;
        }
    }

    for (const QFileInfo &dir : dirs)
        walkDirectory(dir.absoluteFilePath(), depth + 1, out, seen, visitedDirs);
}

// 资源管理器「复制为路径」会给带空格的路径加引号；粘贴过来必须剥掉，否则按字面找不到文件。
QString stripQuotes(const QString &raw)
{
    QString text = raw.trimmed();
    if (text.size() >= 2) {
        const QChar first = text.front();
        const QChar last = text.back();
        if ((first == QLatin1Char('"') && last == QLatin1Char('"'))
            || (first == QLatin1Char('\'') && last == QLatin1Char('\''))) {
            text = text.mid(1, text.size() - 2).trimmed();
        }
    }
    return text;
}

QString localPathOf(const QVariant &value)
{
    // 拖放给的是 QUrl，粘贴给的是字符串；两者都可能是 file:// 形式。
    if (value.canConvert<QUrl>()) {
        const QUrl url = value.toUrl();
        if (url.isValid() && url.isLocalFile())
            return url.toLocalFile();
    }
    QString text = stripQuotes(value.toString());
    if (text.startsWith(QStringLiteral("file:"), Qt::CaseInsensitive)) {
        const QUrl url(text);
        if (url.isLocalFile())
            return url.toLocalFile();
    }
    return text;
}

} // namespace

bool isRemoteUrl(const QString &path)
{
    const int separator = path.indexOf(QStringLiteral("://"));
    if (separator <= 0)
        return false;
    const QString scheme = path.left(separator).toLower();
    // 盘符写法不会命中这里（要求 scheme 后紧跟 ://），file: 则要当本地路径处理。
    return scheme != QStringLiteral("file");
}

bool dropAppendOnly(const QString &preference, bool shiftHeld)
{
    const bool append = preference == QStringLiteral("append");
    // Shift 是「这次换另一档」，不是「总是追加」：默认 append 的人按 Shift 应该变成立刻播放，
    // 否则这个修饰键在两个默认档下行为不一致，用户记不住。
    return shiftHeld ? !append : append;
}

DropExpansion expandDropUrls(const QVariantList &urls)
{
    DropExpansion out;
    QSet<QString> seen;
    QSet<QString> visitedDirs;
    for (const QVariant &value : urls) {
        const QString path = localPathOf(value);
        if (path.isEmpty())
            continue;
        if (isRemoteUrl(path)) {
            if (!seen.contains(path)) {
                seen.insert(path);
                out.media << path;
            }
            continue;
        }
        const QFileInfo info(path);
        if (info.isDir()) {
            walkDirectory(info.absoluteFilePath(), 0, &out, &seen, &visitedDirs);
            continue;
        }
        // 明确点名的文件不再按后缀过滤：mpv 能播的东西比扩展名列表多（.rmvb…）。
        if (isSubtitleFile(info)) {
            const QString absolute = info.absoluteFilePath();
            if (!seen.contains(absolute)) {
                seen.insert(absolute);
                out.subtitles << absolute;
            }
            continue;
        }
        if (info.isFile()) {
            const QString absolute = info.absoluteFilePath();
            // 播放列表先按条目展开：拖一个 m3u8 进来要看到 N 条，而不是一条「打不开的 .m3u8」。
            // 解析不出任何条目（空列表 / 全是注释）时退回原文件交给 mpv，让内核自己报错——
            // 静默丢掉一个用户明确拖进来的文件比报错更难查。
            if (playlistSuffixes().contains(info.suffix().toLower())) {
                const QStringList entries = readPlaylist(absolute);
                int taken = 0;
                for (const QString &entry : entries) {
                    if (seen.contains(entry))
                        continue;
                    if (out.media.size() >= kMaxFiles) {
                        ++out.skipped;
                        continue;
                    }
                    seen.insert(entry);
                    out.media << entry;
                    ++taken;
                }
                if (taken > 0)
                    continue;
            }
            if (!seen.contains(absolute)) {
                seen.insert(absolute);
                out.media << absolute;
            }
        }
    }
    return out;
}

QStringList splitPastedPaths(const QString &text)
{
    static const QRegularExpression lineBreaks(QStringLiteral("[\r\n]+"));
    static const QRegularExpression quoted(QStringLiteral("\"([^\"]+)\""));

    QStringList parts;
    const QStringList lines = text.split(lineBreaks, Qt::SkipEmptyParts);
    for (const QString &line : lines) {
        // 一行里塞了多个引号路径（终端里拼出来的那种）时先按引号拆，
        // 否则整行被当成一条、外层引号一剥就把里面的分隔也吃掉了。
        QStringList inner;
        auto match = quoted.globalMatch(line);
        while (match.hasNext())
            inner << match.next().captured(1);
        if (inner.size() > 1) {
            parts << inner;
            continue;
        }
        const QString path = stripQuotes(line);
        if (!path.isEmpty())
            parts << path;
    }
    return parts;
}

} // namespace palune