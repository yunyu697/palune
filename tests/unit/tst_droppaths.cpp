#include "window/DropPaths.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QUrl>
#include <QtTest>

using palune::DropExpansion;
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

QTEST_GUILESS_MAIN(TstDropPaths)
#include "tst_droppaths.moc"