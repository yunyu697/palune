#include "window/DropPaths.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

using palune::DropExpansion;
using palune::dropAppendOnly;
using palune::expandDropUrls;
using palune::isRemoteUrl;
using palune::splitPastedPaths;

// 拖入目录 / 粘贴路径：这两条入口的规则必须一次定死，否则「拖进来一半文件」
// 「E10 排在 E02 前面」「资源管理器复制为路径少个引号」这类问题会反复冒出来。
class TstDropPaths : public QObject
{
    Q_OBJECT

private slots:
    void expandsDirectoryRecursively();
    void ordersFilesNaturallyThenSubdirectories();
    void deduplicatesRepeatedEntries();
    void skipsHiddenAndRecycleBin();
    void honoursDepthLimit();
    void splitsPastedTextLinesAndQuotes();
    void splitsFileUrls();
    void classifiesRemoteUrls();
    // 4.6.1 / T-27：拖 m3u8 进来要展开成 N 条，而不是一条「打不开的 .m3u8」。
    void expandsPlaylistIntoEntries();
    void keepsPlaylistFileWhenItHasNoEntries();
    // 4.6.1 / T-27：设置项与 Shift 的四种组合，先定死语义再让界面去调它。
    void resolvesDropSemantics();

private:
    static bool touch(const QString &path)
    {
        QDir().mkpath(QFileInfo(path).absolutePath());
        QFile file(path);
        if (!file.open(QIODevice::WriteOnly))
            return false;
        file.write("x");
        return true;
    }
};

void TstDropPaths::expandsDirectoryRecursively()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVERIFY(touch(root.filePath(QStringLiteral("Season 01/E01.mkv"))));
    QVERIFY(touch(root.filePath(QStringLiteral("Season 01/E01.srt"))));
    QVERIFY(touch(root.filePath(QStringLiteral("Season 02/E01.mkv"))));
    QVERIFY(touch(root.filePath(QStringLiteral("cover.jpg"))));
    QVERIFY(touch(root.filePath(QStringLiteral("readme.txt"))));

    const DropExpansion result = expandDropUrls({root.path()});
    QCOMPARE(result.media.size(), 2);
    QCOMPARE(result.subtitles.size(), 1);
    // 目录数含根目录本身，用于「来自 N 个文件夹」的提示。
    QCOMPARE(result.directories, 3);
    QVERIFY(result.media.at(0).endsWith(QStringLiteral("Season 01/E01.mkv")));
    QVERIFY(result.media.at(1).endsWith(QStringLiteral("Season 02/E01.mkv")));
}

void TstDropPaths::ordersFilesNaturallyThenSubdirectories()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVERIFY(touch(root.filePath(QStringLiteral("E10.mkv"))));
    QVERIFY(touch(root.filePath(QStringLiteral("E02.mkv"))));
    QVERIFY(touch(root.filePath(QStringLiteral("Extras/E01.mkv"))));

    const DropExpansion result = expandDropUrls({root.path()});
    QCOMPARE(result.media.size(), 3);
    // 自然序：E2 在 E10 前面；同层的文件排在子目录之前。
    QVERIFY(result.media.at(0).endsWith(QStringLiteral("E02.mkv")));
    QVERIFY(result.media.at(1).endsWith(QStringLiteral("E10.mkv")));
    QVERIFY(result.media.at(2).endsWith(QStringLiteral("Extras/E01.mkv")));
}

void TstDropPaths::deduplicatesRepeatedEntries()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString file = root.filePath(QStringLiteral("E01.mkv"));
    QVERIFY(touch(file));

    // 同一份素材既是根目录的成员、又被单独拖进来：只能入队一次。
    const DropExpansion result =
        expandDropUrls({root.path(), file, QUrl::fromLocalFile(file).toString()});
    QCOMPARE(result.media.size(), 1);
}

void TstDropPaths::skipsHiddenAndRecycleBin()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVERIFY(touch(root.filePath(QStringLiteral(".cache/E01.mkv"))));
    QVERIFY(touch(root.filePath(QStringLiteral("$RECYCLE.BIN/E01.mkv"))));
    QVERIFY(touch(root.filePath(QStringLiteral("E01.mkv"))));

    const DropExpansion result = expandDropUrls({root.path()});
    QCOMPARE(result.media.size(), 1);
    QVERIFY(result.media.front().endsWith(QStringLiteral("E01.mkv")));
}

void TstDropPaths::honoursDepthLimit()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    // 拖进来的根目录算第 0 层，往下最多再走 6 层子目录（d0…d5）；d6 起不再探。
    QString path = root.path();
    for (int i = 0; i < 8; ++i) {
        path = path + QStringLiteral("/d%1").arg(i);
        QVERIFY(touch(path + QStringLiteral("/E%1.mkv").arg(i)));
    }
    const DropExpansion result = expandDropUrls({root.path()});
    QCOMPARE(result.media.size(), 6);
    QVERIFY(result.media.front().endsWith(QStringLiteral("d0/E0.mkv")));
    QVERIFY(result.media.back().endsWith(QStringLiteral("d5/E5.mkv")));
}

void TstDropPaths::splitsPastedTextLinesAndQuotes()
{
    const QString text = QStringLiteral(
        "\"D:\\剧集\\第 1 季\\E01.mkv\"\r\n"
        "D:\\剧集\\第 1 季\r\n"
        "\r\n"
        "  \"D:\\剧集\\第 2 季\\E01.mkv\"  ");
    const QStringList parts = splitPastedPaths(text);
    QCOMPARE(parts.size(), 3);
    QCOMPARE(parts.at(0), QStringLiteral("D:\\剧集\\第 1 季\\E01.mkv"));
    QCOMPARE(parts.at(1), QStringLiteral("D:\\剧集\\第 1 季"));
    QCOMPARE(parts.at(2), QStringLiteral("D:\\剧集\\第 2 季\\E01.mkv"));

    // 单行里塞了多个引号路径（终端里 cp 出来的那种），要逐个认出，不能当成一条。
    const QStringList quoted =
        splitPastedPaths(QStringLiteral("\"D:\\a\\1.mkv\" \"D:\\a\\2.mkv\""));
    QCOMPARE(quoted.size(), 2);
    QCOMPARE(quoted.at(1), QStringLiteral("D:\\a\\2.mkv"));
}

void TstDropPaths::splitsFileUrls()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString file = root.filePath(QStringLiteral("E01.mkv"));
    QVERIFY(touch(file));
    const QUrl url = QUrl::fromLocalFile(file);

    const DropExpansion result = expandDropUrls({url.toString()});
    QCOMPARE(result.media.size(), 1);
    QCOMPARE(result.media.front(), file);
}

void TstDropPaths::classifiesRemoteUrls()
{
    QVERIFY(isRemoteUrl(QStringLiteral("https://example.com/a.mkv")));
    QVERIFY(isRemoteUrl(QStringLiteral("rtsp://192.168.1.9/live")));
    QVERIFY(!isRemoteUrl(QStringLiteral("D:\\剧集\\E01.mkv")));
    QVERIFY(!isRemoteUrl(QStringLiteral("\\\\nas\\share\\E01.mkv")));
    QVERIFY(!isRemoteUrl(QStringLiteral("file:///D:/x/E01.mkv")));

    // 网络地址不查存在性，直接入队（后端自己连）。
    const DropExpansion result = expandDropUrls(
        {QStringLiteral("https://example.com/a.mkv")});
    QCOMPARE(result.media.size(), 1);
}

void TstDropPaths::expandsPlaylistIntoEntries()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVERIFY(touch(root.filePath(QStringLiteral("E01.mkv"))));
    QVERIFY(touch(root.filePath(QStringLiteral("E02.mkv"))));
    const QString listPath = root.filePath(QStringLiteral("片单.m3u8"));
    QFile list(listPath);
    QVERIFY(list.open(QIODevice::WriteOnly | QIODevice::Text));
    // 相对路径 + 注释 + 网络地址三种行都要按 m3u 语义处理：
    // 相对路径按列表所在目录解析，注释跳过，网络地址原样保留。
    list.write("#EXTM3U\n#EXTINF:42,E01\nE01.mkv\nE02.mkv\nhttps://example.com/live.m3u8\n");
    list.close();

    const DropExpansion result = expandDropUrls({listPath});
    QCOMPARE(result.media.size(), 3);
    QCOMPARE(result.media.at(0), QDir(root.path()).absoluteFilePath(QStringLiteral("E01.mkv")));
    QCOMPARE(result.media.at(1), QDir(root.path()).absoluteFilePath(QStringLiteral("E02.mkv")));
    QCOMPARE(result.media.at(2), QStringLiteral("https://example.com/live.m3u8"));
}

void TstDropPaths::keepsPlaylistFileWhenItHasNoEntries()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    const QString listPath = root.filePath(QStringLiteral("空.m3u"));
    QFile list(listPath);
    QVERIFY(list.open(QIODevice::WriteOnly | QIODevice::Text));
    list.write("#EXTM3U\n\n");
    list.close();

    // 解析不出条目时退回原文件：让 mpv 自己报错，比静默丢掉用户明确拖进来的文件好查。
    const DropExpansion result = expandDropUrls({listPath});
    QCOMPARE(result.media.size(), 1);
    QCOMPARE(result.media.front(), listPath);
}

void TstDropPaths::resolvesDropSemantics()
{
    // 默认档 play：直接拖 = 立刻播（不追加）；按住 Shift = 只入队。
    QVERIFY(!dropAppendOnly(QStringLiteral("play"), false));
    QVERIFY(dropAppendOnly(QStringLiteral("play"), true));
    // 默认档 append：直接拖 = 只入队；按住 Shift = 取反成"立刻播"。
    QVERIFY(dropAppendOnly(QStringLiteral("append"), false));
    QVERIFY(!dropAppendOnly(QStringLiteral("append"), true));
    // 写坏的值按 play 处理，不能因为配置文件脏了就把拖入变成"点了没反应"。
    QVERIFY(!dropAppendOnly(QStringLiteral("whatever"), false));
}

QTEST_GUILESS_MAIN(TstDropPaths)
#include "tst_droppaths.moc"