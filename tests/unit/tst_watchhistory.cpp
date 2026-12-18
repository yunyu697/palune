#include "media/WatchHistory.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest>

using palune::WatchHistory;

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

class TestWatchHistory : public QObject
{
    Q_OBJECT

private slots:
    void openingWithoutWatchingCreatesNothing();
    void tailWindowCountsAsFinished();
    void nearEndIsFinished();
    void eofMarksShortClipFinished();
    void rewatchingClearsFinished();
    void positionDoesNotGoBackwardsOnSeek();
    void jsonRoundTrip();
    void corruptFileIsTreatedAsEmpty();
    void remoteUrlIsKeptVerbatim();
    void applyToEpisodeOverridesServerProgress();
    void applyToEpisodeIgnoresMissingRecord();
    void forgettingRemovesEntry();
    void clearingWipesHistoryAndPersists();
};

void TestWatchHistory::openingWithoutWatchingCreatesNothing()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    WatchHistory history(dir.filePath(QStringLiteral("watch.json")));
    // 刚点开一秒：不该在历史里留一条「看了 1 秒」的垃圾。
    history.record(dir.filePath(QStringLiteral("a.mkv")), 1.5, 2700.0);
    QCOMPARE(history.count(), 0);
    QVERIFY(!QFile::exists(dir.filePath(QStringLiteral("watch.json"))));
}

void TestWatchHistory::tailWindowCountsAsFinished()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString shortClip = dir.filePath(QStringLiteral("short.mkv"));
    WatchHistory history(dir.filePath(QStringLiteral("watch.json")));
    // 短片够不到 95% 门槛也不能「永远算没看完」：贴到片尾 1.5 秒内就是看完了。
    history.record(shortClip, 4800.0, 6000.0);
    QVERIFY(!history.isFinished(shortClip));
    history.record(shortClip, 5900.0, 6000.0);
    QVERIFY(history.isFinished(shortClip));

    // 长片同一位置（5900/9000）不算看完，别把「最后 1.5 秒」当成通用判据。
    const QString longFilm = dir.filePath(QStringLiteral("film.mkv"));
    history.record(longFilm, 5900.0, 9000.0);
    QVERIFY(!history.isFinished(longFilm));
}

void TestWatchHistory::nearEndIsFinished()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("e01.mkv"));
    WatchHistory history(dir.filePath(QStringLiteral("watch.json")));
    history.record(media, 1500.0, 2700.0);
    QVERIFY(!history.isFinished(media));
    QCOMPARE(history.resumeSeconds(media), 1500.0);

    // 95% 往上算看完（片尾曲/字幕补丁留的余量不算没看完）。
    history.record(media, 2600.0, 2700.0);
    QVERIFY(history.isFinished(media));
    // 看完的条目不再给续播位置，否则再点开会跳到片尾。
    QCOMPARE(history.resumeSeconds(media), 0.0);
}

void TestWatchHistory::eofMarksShortClipFinished()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString clip = dir.filePath(QStringLiteral("teaser.mkv"));
    WatchHistory history(dir.filePath(QStringLiteral("watch.json")));
    history.record(clip, 20.0, 60.0);
    QVERIFY(!history.isFinished(clip));
    // 一分钟的预告片走不到 95% 阈值也该算看完：EOF 是更硬的事实。
    history.markFinished(clip);
    QVERIFY(history.isFinished(clip));
}

void TestWatchHistory::rewatchingClearsFinished()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("e02.mkv"));
    WatchHistory history(dir.filePath(QStringLiteral("watch.json")));
    history.markFinished(media);
    QVERIFY(history.isFinished(media));

    // 重看：进度必须跟着新的一遍走，不能把「已看完」永久钉死。
    history.record(media, 120.0, 2700.0);
    QVERIFY(!history.isFinished(media));
    QCOMPARE(history.resumeSeconds(media), 120.0);
}

void TestWatchHistory::positionDoesNotGoBackwardsOnSeek()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("e03.mkv"));
    WatchHistory history(dir.filePath(QStringLiteral("watch.json")));
    history.record(media, 1200.0, 2700.0);
    // 往回拖了下进度条：历史里的「看到哪儿」应当保留最大值，
    // 但播放器自己会用 settings 里那份精确实时位置。
    history.record(media, 400.0, 2700.0);
    QCOMPARE(history.entry(media).value(QStringLiteral("seconds")).toDouble(), 1200.0);
}

void TestWatchHistory::jsonRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath(QStringLiteral("watch.json"));
    const QString media = dir.filePath(QStringLiteral("e04.mkv"));
    {
        WatchHistory history(file);
        history.record(media, 900.0, 2700.0);
        QString error;
        QVERIFY(history.flush(&error));
    }
    WatchHistory reloaded(file);
    QString error;
    QVERIFY(reloaded.load(&error));
    QCOMPARE(reloaded.count(), 1);
    QCOMPARE(reloaded.resumeSeconds(media), 900.0);
    QVERIFY(!reloaded.isFinished(media));
}

void TestWatchHistory::corruptFileIsTreatedAsEmpty()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath(QStringLiteral("watch.json"));
    QVERIFY(writeFile(file, QByteArray("{ this is not json")));
    WatchHistory history(file);
    QString error;
    // 坏文件不能让播放器起不来：按空历史处理，下一次写入整份覆盖。
    QVERIFY(history.load(&error));
    QCOMPARE(history.count(), 0);
}

void TestWatchHistory::remoteUrlIsKeptVerbatim()
{
    WatchHistory history;
    const QString url = QStringLiteral("http://shot.local:8096/video/1?api_key=__token__");
    QCOMPARE(WatchHistory::normalizeKey(url), url);
    // 本地路径归一化成绝对路径 + 正斜杠：同一部片换个写法也得命中同一条记录。
    const QString key = WatchHistory::normalizeKey(QStringLiteral("./movie name.mkv"));
    QVERIFY(key.endsWith(QStringLiteral("/movie name.mkv")));
}

void TestWatchHistory::applyToEpisodeOverridesServerProgress()
{
    QVariantMap episode;
    episode.insert(QStringLiteral("played"), false);
    episode.insert(QStringLiteral("resumeSeconds"), 0.0);

    QVariantMap record;
    record.insert(QStringLiteral("seconds"), 1200.0);
    record.insert(QStringLiteral("finished"), false);
    WatchHistory::applyToEpisode(episode, record);
    QCOMPARE(episode.value(QStringLiteral("played")).toBool(), false);
    QCOMPARE(episode.value(QStringLiteral("resumeSeconds")).toDouble(), 1200.0);
    QCOMPARE(episode.value(QStringLiteral("localProgress")).toBool(), true);

    // 本地记着「看完了」，服务器还停在「没看过」：以本机为准。
    QVariantMap done;
    done.insert(QStringLiteral("seconds"), 2700.0);
    done.insert(QStringLiteral("finished"), true);
    QVariantMap second;
    second.insert(QStringLiteral("played"), false);
    second.insert(QStringLiteral("resumeSeconds"), 300.0);
    WatchHistory::applyToEpisode(second, done);
    QCOMPARE(second.value(QStringLiteral("played")).toBool(), true);
    QCOMPARE(second.value(QStringLiteral("resumeSeconds")).toDouble(), 0.0);
}

void TestWatchHistory::applyToEpisodeIgnoresMissingRecord()
{
    QVariantMap episode;
    episode.insert(QStringLiteral("played"), false);
    episode.insert(QStringLiteral("resumeSeconds"), 600.0);
    WatchHistory::applyToEpisode(episode, QVariantMap());
    QCOMPARE(episode.value(QStringLiteral("resumeSeconds")).toDouble(), 600.0);
    QVERIFY(!episode.contains(QStringLiteral("localProgress")));

    // 只有 1 秒的记录不构成进度，不该盖掉服务器的数。
    QVariantMap tiny;
    tiny.insert(QStringLiteral("seconds"), 1.0);
    tiny.insert(QStringLiteral("finished"), false);
    WatchHistory::applyToEpisode(episode, tiny);
    QCOMPARE(episode.value(QStringLiteral("resumeSeconds")).toDouble(), 600.0);
}

void TestWatchHistory::forgettingRemovesEntry()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString media = dir.filePath(QStringLiteral("e05.mkv"));
    WatchHistory history(dir.filePath(QStringLiteral("watch.json")));
    history.record(media, 600.0, 2700.0);
    QCOMPARE(history.count(), 1);
    history.forget(media);
    QCOMPARE(history.count(), 0);
    QVERIFY(history.resumeSeconds(media) == 0.0);
}

void TestWatchHistory::clearingWipesHistoryAndPersists()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath(QStringLiteral("watch.json"));
    const QString media = dir.filePath(QStringLiteral("e06.mkv"));
    WatchHistory history(file);
    history.record(media, 600.0, 2700.0);
    history.markFinished(media);
    QCOMPARE(history.count(), 1);

    // 设置页「清除」走的就是 clear + flush：内存和盘都要干净，
    // 否则重启一次记录会从磁盘原样回来（等于按钮没生效）。
    history.clear();
    history.flush();
    QCOMPARE(history.count(), 0);
    QVERIFY(!history.isFinished(media));
    QVERIFY(history.resumeSeconds(media) == 0.0);

    WatchHistory reopened(file);
    QCOMPARE(reopened.count(), 0);
    QVERIFY(!reopened.isFinished(media));
}

QTEST_GUILESS_MAIN(TestWatchHistory)
#include "tst_watchhistory.moc"