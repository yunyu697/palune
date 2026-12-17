#include "ui/QueueFolderWatcher.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using palune::QueueFolderWatcher;

// 播放队列的「监控播放文件夹」：扫描口径必须稳，否则会自动往队列里塞垃圾
// （群晖 @eaDir 缩略图、隐藏目录、非媒体后缀），或者漏掉嵌套目录里的正片。
class TestQueueWatch : public QObject
{
    Q_OBJECT

private slots:
    void scanFolderPicksMediaRecursively();
    void scanFolderSkipsHiddenAndRecycle();
    void scanFolderOrdersNaturally();
    void scanFolderHonoursMaxFiles();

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

void TestQueueWatch::scanFolderPicksMediaRecursively()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVERIFY(touch(root.filePath(QStringLiteral("a.mp4"))));
    QVERIFY(touch(root.filePath(QStringLiteral("Season 1/e01.mkv"))));
    QVERIFY(touch(root.filePath(QStringLiteral("notes.txt"))));
    QVERIFY(touch(root.filePath(QStringLiteral("cover.jpg"))));

    const QStringList files = QueueFolderWatcher::scanFolder(root.path());
    QCOMPARE(files.size(), 2);
    // 结果一律是绝对路径（queue.json 里存的也是绝对路径）。
    for (const QString &path : files)
        QVERIFY(QFileInfo(path).isAbsolute());
    QVERIFY(files.join(QLatin1Char('|')).contains(QStringLiteral("e01.mkv")));
    QVERIFY(!files.join(QLatin1Char('|')).contains(QStringLiteral("notes.txt")));
}

void TestQueueWatch::scanFolderSkipsHiddenAndRecycle()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    QVERIFY(touch(root.filePath(QStringLiteral("good.mp4"))));
    // 隐藏目录、群晖缩略图、Windows 回收站：这三类都在实机上见过塞满队列。
    QVERIFY(touch(root.filePath(QStringLiteral(".thumb/evil.mp4"))));
    QVERIFY(touch(root.filePath(QStringLiteral("@eaDir/evil2.mp4"))));
    QVERIFY(touch(root.filePath(QStringLiteral("$RECYCLE.BIN/evil3.mp4"))));

    const QStringList files = QueueFolderWatcher::scanFolder(root.path());
    QCOMPARE(files.size(), 1);
    QVERIFY(files.first().endsWith(QStringLiteral("good.mp4")));
}

void TestQueueWatch::scanFolderOrdersNaturally()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    // E10 排在 E2 之后（与 PlayQueue::sortByName 同一口径），否则自动入队的顺序是乱的。
    QVERIFY(touch(root.filePath(QStringLiteral("E10.mkv"))));
    QVERIFY(touch(root.filePath(QStringLiteral("E2.mkv"))));
    QVERIFY(touch(root.filePath(QStringLiteral("E1.mkv"))));

    const QStringList files = QueueFolderWatcher::scanFolder(root.path());
    QCOMPARE(files.size(), 3);
    QVERIFY(files.at(0).endsWith(QStringLiteral("E1.mkv")));
    QVERIFY(files.at(1).endsWith(QStringLiteral("E2.mkv")));
    QVERIFY(files.at(2).endsWith(QStringLiteral("E10.mkv")));
}

void TestQueueWatch::scanFolderHonoursMaxFiles()
{
    QTemporaryDir root;
    QVERIFY(root.isValid());
    for (int i = 0; i < 6; ++i)
        QVERIFY(touch(root.filePath(QStringLiteral("clip%1.mp4").arg(i))));

    QCOMPARE(QueueFolderWatcher::scanFolder(root.path(), 3).size(), 3);
}

// 纯文件系统用例：不建窗口、不碰 QPA，headless CI 与桌面行为一致。
QTEST_GUILESS_MAIN(TestQueueWatch)
#include "tst_queuewatch.moc"