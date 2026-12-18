#include "subtitle/SubtitleMemory.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using palune::SubtitleMemory;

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

class TestSubtitleMemory : public QObject
{
    Q_OBJECT

private slots:
    void bindThenLookupBySamePath();
    void lookupFollowsMovedMediaByNameAndSize();
    void forgettingWhenSubtitleIsGone();
    void rebindingReplacesInsteadOfDuplicating();
    void pruneKeepsNewestUnderCap();
    void jsonRoundTrip();
    void loadOnMissingFileIsEmpty();
    void remoteUrlIsKeptVerbatim();
};

void TestSubtitleMemory::bindThenLookupBySamePath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("movie.mkv"));
    const QString sub = dir.filePath(QStringLiteral("movie.zh.srt"));
    QVERIFY(writeFile(media, QByteArray(2048, 'a')));
    QVERIFY(writeFile(sub, QByteArray("1\n")));

    SubtitleMemory memory;
    QVERIFY(memory.bind(media, sub));
    QCOMPARE(memory.lookup(media), QFileInfo(sub).canonicalFilePath());
    // 重复 bind 同一对不算变化，避免每次播放都刷一次磁盘。
    QVERIFY(!memory.bind(media, sub));
}

void TestSubtitleMemory::lookupFollowsMovedMediaByNameAndSize()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString oldDir = dir.filePath(QStringLiteral("a"));
    const QString newDir = dir.filePath(QStringLiteral("b"));
    QVERIFY(QDir().mkpath(oldDir));
    QVERIFY(QDir().mkpath(newDir));
    const QString oldMedia = oldDir + QStringLiteral("/Show.S01E02.1080p.mkv");
    const QString newMedia = newDir + QStringLiteral("/Show.S01E02.1080p.mkv");
    const QString sub = dir.filePath(QStringLiteral("cached.zh.srt"));
    QVERIFY(writeFile(oldMedia, QByteArray(4096, 'b')));
    QVERIFY(writeFile(newMedia, QByteArray(4096, 'b')));
    QVERIFY(writeFile(sub, QByteArray("1\n")));

    SubtitleMemory memory;
    QVERIFY(memory.bind(oldMedia, sub));
    // 片源搬了目录：靠「同名同大小」仍然认出来，并把记录改写到新位置。
    QCOMPARE(memory.lookup(newMedia), QFileInfo(sub).canonicalFilePath());
    QCOMPARE(memory.count(), 1);
    QCOMPARE(memory.entries().first().mediaPath, QFileInfo(newMedia).canonicalFilePath());

    // 同名但大小不同 = 另一份文件（比如不同版本），不能串。
    const QString other = newDir + QStringLiteral("/Show.S01E02.1080p.mkv");
    QVERIFY(writeFile(other, QByteArray(1024, 'c')));
    SubtitleMemory fresh;
    QVERIFY(fresh.bind(oldMedia, sub));
    QVERIFY(fresh.lookup(other).isEmpty());
}

void TestSubtitleMemory::forgettingWhenSubtitleIsGone()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("movie.mkv"));
    const QString sub = dir.filePath(QStringLiteral("movie.srt"));
    QVERIFY(writeFile(media, QByteArray(8, 'a')));
    QVERIFY(writeFile(sub, QByteArray("1\n")));

    SubtitleMemory memory;
    QVERIFY(memory.bind(media, sub));
    QVERIFY(QFile::remove(sub));
    // 字幕被删掉（清了缓存目录）时，别再返回一条指向空气的路径。
    QVERIFY(memory.lookup(media).isEmpty());
    QCOMPARE(memory.count(), 0);
}

void TestSubtitleMemory::rebindingReplacesInsteadOfDuplicating()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("movie.mkv"));
    const QString first = dir.filePath(QStringLiteral("first.srt"));
    const QString second = dir.filePath(QStringLiteral("second.ass"));
    QVERIFY(writeFile(media, QByteArray(8, 'a')));
    QVERIFY(writeFile(first, QByteArray("1\n")));
    QVERIFY(writeFile(second, QByteArray("2\n")));

    SubtitleMemory memory;
    QVERIFY(memory.bind(media, first));
    QVERIFY(memory.bind(media, second, QStringLiteral("zh-CN")));
    QCOMPARE(memory.count(), 1);
    QCOMPARE(memory.lookup(media), QFileInfo(second).canonicalFilePath());
    QCOMPARE(memory.entries().first().language, QStringLiteral("zh-CN"));
}

void TestSubtitleMemory::pruneKeepsNewestUnderCap()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sub = dir.filePath(QStringLiteral("shared.srt"));
    QVERIFY(writeFile(sub, QByteArray("1\n")));

    SubtitleMemory memory;
    for (int i = 0; i < SubtitleMemory::kMaxEntries + 20; ++i) {
        const QString media = dir.filePath(QStringLiteral("ep-%1.mkv").arg(i));
        QVERIFY(writeFile(media, QByteArray(4, 'a')));
        memory.bind(media, sub);
    }
    QCOMPARE(memory.count(), SubtitleMemory::kMaxEntries);
}

void TestSubtitleMemory::jsonRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("剧集 - 02.mkv"));
    const QString sub = dir.filePath(QStringLiteral("剧集 - 02.zh.srt"));
    QVERIFY(writeFile(media, QByteArray(64, 'a')));
    QVERIFY(writeFile(sub, QByteArray("1\n")));

    SubtitleMemory memory;
    QVERIFY(memory.bind(media, sub, QStringLiteral("zh-TW")));
    const QByteArray json = memory.toJson();
    const SubtitleMemory restored = SubtitleMemory::fromJson(json);
    QCOMPARE(restored.count(), 1);
    QCOMPARE(restored.entries().first().language, QStringLiteral("zh-TW"));
    QCOMPARE(restored.entries().first().size, qint64(64));
    QCOMPARE(restored.entries().first().fileName, QStringLiteral("剧集 - 02.mkv"));
}

void TestSubtitleMemory::loadOnMissingFileIsEmpty()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    SubtitleMemory memory(dir.filePath(QStringLiteral("nope.json")));
    QVERIFY(memory.load());
    QCOMPARE(memory.count(), 0);
    // 空记忆也能安全落盘，下次启动读到空表而不是报错。
    QVERIFY(memory.save());
    QVERIFY(QFile::exists(dir.filePath(QStringLiteral("nope.json"))));
}

void TestSubtitleMemory::remoteUrlIsKeptVerbatim()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString sub = dir.filePath(QStringLiteral("remote.zh.srt"));
    QVERIFY(writeFile(sub, QByteArray("1\n")));

    // 远端地址不是本地文件，canonicalFilePath() 会返回空：必须原样保留，否则每条记录都塌成空键。
    const QString url = QStringLiteral("https://nas.example.com/media/movie.mkv?token=abc");
    SubtitleMemory memory;
    QVERIFY(memory.bind(url, sub));
    QCOMPARE(memory.lookup(url), QFileInfo(sub).canonicalFilePath());
    QCOMPARE(memory.entries().first().mediaPath, url);
}

QTEST_GUILESS_MAIN(TestSubtitleMemory)
#include "tst_subtitlememory.moc"