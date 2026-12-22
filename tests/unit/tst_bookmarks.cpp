#include "media/Bookmarks.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTemporaryDir>
#include <QtTest>

using palune::Bookmarks;

namespace {

bool writeFile(const QString &path, const QByteArray &bytes)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(bytes);
    return true;
}

} // namespace

class TestBookmarks : public QObject
{
    Q_OBJECT

private slots:
    void addAndReadBackSorted();
    void duplicateWithinWindowIsIgnored();
    void removeBySortedIndex();
    void itemsFollowMovedMediaByNameAndSize();
    void perFileCapKeepsNewest();
    void jsonRoundTrip();
    void loadOnMissingFileIsEmpty();
    void remoteUrlIsKeptVerbatim();
};

void TestBookmarks::addAndReadBackSorted()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("movie.mkv"));
    QVERIFY(writeFile(media, QByteArray(1024, 'a')));

    Bookmarks store;
    QVERIFY(store.add(media, 120.0));
    QVERIFY(store.add(media, 30.0));
    QVERIFY(store.add(media, 600.0, QStringLiteral("精彩段落")));

    const QList<Bookmarks::Item> items = store.items(media);
    QCOMPARE(items.size(), 3);
    // 菜单按时间升序展示，"上一处/下一处"才有意义。
    QCOMPARE(items.at(0).seconds, 30.0);
    QCOMPARE(items.at(1).seconds, 120.0);
    QCOMPARE(items.at(2).seconds, 600.0);
    QCOMPARE(items.at(2).label, QStringLiteral("精彩段落"));
    QCOMPARE(store.count(media), 3);
    // 别的片不该看到这些书签。
    QCOMPARE(store.count(dir.filePath(QStringLiteral("other.mkv"))), 0);
}

void TestBookmarks::duplicateWithinWindowIsIgnored()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("movie.mkv"));
    QVERIFY(writeFile(media, QByteArray(8, 'a')));

    Bookmarks store;
    QVERIFY(store.add(media, 100.0));
    // 连按 B：相差不到 1.5 秒视为同一处。
    QVERIFY(!store.add(media, 100.8));
    QVERIFY(!store.add(media, 99.2));
    QVERIFY(store.add(media, 102.0));
    QCOMPARE(store.count(media), 2);
}

void TestBookmarks::removeBySortedIndex()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("movie.mkv"));
    QVERIFY(writeFile(media, QByteArray(8, 'a')));

    Bookmarks store;
    QVERIFY(store.add(media, 500.0));
    QVERIFY(store.add(media, 10.0));
    QVERIFY(store.add(media, 90.0));

    // 序号按 items() 的顺序（10/90/500），删第 1 条应删掉 90 秒那条。
    QVERIFY(store.remove(media, 1));
    const QList<Bookmarks::Item> left = store.items(media);
    QCOMPARE(left.size(), 2);
    QCOMPARE(left.at(0).seconds, 10.0);
    QCOMPARE(left.at(1).seconds, 500.0);
    QVERIFY(!store.remove(media, 9));
}

void TestBookmarks::itemsFollowMovedMediaByNameAndSize()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString oldDir = dir.filePath(QStringLiteral("a"));
    const QString newDir = dir.filePath(QStringLiteral("b"));
    QVERIFY(QDir().mkpath(oldDir));
    QVERIFY(QDir().mkpath(newDir));
    const QString oldPath = oldDir + QStringLiteral("/剧集 - 01.mkv");
    const QString newPath = newDir + QStringLiteral("/剧集 - 01.mkv");
    QVERIFY(writeFile(oldPath, QByteArray(4096, 'a')));

    Bookmarks store;
    QVERIFY(store.add(oldPath, 42.0));
    // 搬盘后路径变了：同名同大小要能认回来，否则用户换目录就丢书签。
    QVERIFY(writeFile(newPath, QByteArray(4096, 'a')));
    QCOMPARE(store.count(newPath), 1);
    QCOMPARE(store.items(newPath).first().seconds, 42.0);
}

void TestBookmarks::perFileCapKeepsNewest()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("long.mkv"));
    QVERIFY(writeFile(media, QByteArray(8, 'a')));

    Bookmarks store;
    // 上限之内必须写进，超出后 add() 直接拒绝（返回 false），不是静默丢掉旧的。
    for (int i = 0; i < Bookmarks::kMaxPerFile + 5; ++i) {
        const bool added = store.add(media, i * 10.0);
        QCOMPARE(added, i < Bookmarks::kMaxPerFile);
    }
    QCOMPARE(store.count(media), Bookmarks::kMaxPerFile);
    // 留的是靠后的那批：最靠前的一处已被拒，最后加的那处还在。
    QCOMPARE(store.items(media).first().seconds, 0.0);
    QCOMPARE(store.items(media).last().seconds, (Bookmarks::kMaxPerFile - 1) * 10.0);
}

void TestBookmarks::jsonRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("电影.mkv"));
    QVERIFY(writeFile(media, QByteArray(64, 'a')));

    Bookmarks store;
    QVERIFY(store.add(media, 12.5));
    QVERIFY(store.add(media, 300.0, QStringLiteral("片尾曲")));

    const QByteArray json = store.toJson();
    const Bookmarks restored = Bookmarks::fromJson(json);
    QCOMPARE(restored.count(media), 2);
    QCOMPARE(restored.items(media).at(1).label, QStringLiteral("片尾曲"));
}

void TestBookmarks::loadOnMissingFileIsEmpty()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("bookmarks.json"));
    Bookmarks store(path);
    QVERIFY(store.load());
    QCOMPARE(store.count(QStringLiteral("whatever.mkv")), 0);
    QVERIFY(store.save());
    QVERIFY(QFile::exists(path));
}

void TestBookmarks::remoteUrlIsKeptVerbatim()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    // 远端地址不是本地文件：canonicalFilePath() 给空串，键必须原样保留。
    const QString url = QStringLiteral("https://nas.example.com/media/movie.mkv?token=abc");
    Bookmarks store;
    QVERIFY(store.add(url, 66.0));
    QCOMPARE(store.items(url).size(), 1);
    const QByteArray json = store.toJson();
    const Bookmarks restored = Bookmarks::fromJson(json);
    QCOMPARE(restored.items(url).first().seconds, 66.0);
}

// 不用 QTEST_MAIN：它建 QGuiApplication，无头 Linux（CI runner）下没有平台插件，
// 直接 "no Qt platform plugin could be initialized" 整条用例 abort。这里只用 QFile/QDir。
QTEST_GUILESS_MAIN(TestBookmarks)
#include "tst_bookmarks.moc"