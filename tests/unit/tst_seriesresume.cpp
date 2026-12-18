#include "media/MediaLibraryService.h"

#include <QtTest>

using palune::MediaLibraryService;

namespace {

// 造一条剧集条目：只放续播挑选会用到的字段，其余为服务器原始形态的近似。
QVariantMap makeEpisode(int season, int episode, bool played, double resumeSeconds,
                        const QString &path = QString())
{
    QVariantMap map;
    map.insert(QStringLiteral("season"), season);
    map.insert(QStringLiteral("episode"), episode);
    map.insert(QStringLiteral("played"), played);
    map.insert(QStringLiteral("resumeSeconds"), resumeSeconds);
    map.insert(QStringLiteral("path"),
               path.isEmpty() ? QStringLiteral("http://server/ep/%1x%2").arg(season).arg(episode)
                              : path);
    map.insert(QStringLiteral("title"), QStringLiteral("S%1E%2").arg(season).arg(episode));
    return map;
}

} // namespace

// 剧集续播挑选（B3）：给「继续第 N 集」按钮挑一集。
// 规则顺序：看了一半的接着看 → 已看完的给下一集 → 全没看从第一集 → 全看完不给按钮。
class TestSeriesResume : public QObject
{
    Q_OBJECT

private slots:
    void emptyInputGivesNone();
    void droppedEntriesWithoutPathAreIgnored();
    void resumeWinsOverNext();
    void resumePicksFurthestProgress();
    void nextFollowsLastPlayedAcrossSeasons();
    void nextSkipsToFirstUnplayedWhenTailIsDone();
    void nothingWatchedStartsAtFirstEpisode();
    void allWatchedGivesNone();
    void outOfOrderInputIsSortedBySeasonThenEpisode();
};

void TestSeriesResume::emptyInputGivesNone()
{
    MediaLibraryService service;
    const QVariantMap picked = service.pickSeriesResume({});
    QVERIFY(picked.isEmpty());
}

void TestSeriesResume::droppedEntriesWithoutPathAreIgnored()
{
    MediaLibraryService service;
    QVariantList eps;
    QVariantMap broken = makeEpisode(1, 1, false, 120.0);
    broken.remove(QStringLiteral("path"));
    eps << broken;
    // 只剩一条没有 path 的：没有可播的东西，调用方不该画出按钮。
    QVERIFY(service.pickSeriesResume(eps).isEmpty());
}

void TestSeriesResume::resumeWinsOverNext()
{
    MediaLibraryService service;
    QVariantList eps;
    eps << makeEpisode(1, 1, true, 0.0);
    eps << makeEpisode(1, 2, false, 900.0);
    eps << makeEpisode(1, 3, false, 0.0);

    const QVariantMap picked = service.pickSeriesResume(eps);
    QCOMPARE(picked.value(QStringLiteral("kind")).toString(), QStringLiteral("resume"));
    QCOMPARE(picked.value(QStringLiteral("episode")).toInt(), 2);
    QCOMPARE(picked.value(QStringLiteral("seconds")).toDouble(), 900.0);
}

void TestSeriesResume::resumePicksFurthestProgress()
{
    MediaLibraryService service;
    QVariantList eps;
    eps << makeEpisode(1, 1, false, 300.0);
    eps << makeEpisode(2, 5, false, 1200.0);
    eps << makeEpisode(1, 2, false, 60.0);

    const QVariantMap picked = service.pickSeriesResume(eps);
    QCOMPARE(picked.value(QStringLiteral("kind")).toString(), QStringLiteral("resume"));
    QCOMPARE(picked.value(QStringLiteral("season")).toInt(), 2);
    QCOMPARE(picked.value(QStringLiteral("episode")).toInt(), 5);
}

void TestSeriesResume::nextFollowsLastPlayedAcrossSeasons()
{
    MediaLibraryService service;
    QVariantList eps;
    eps << makeEpisode(1, 1, true, 0.0);
    eps << makeEpisode(1, 2, true, 0.0); // 最后一集看完 → 跨季给 S2E1
    eps << makeEpisode(2, 1, false, 0.0);

    const QVariantMap picked = service.pickSeriesResume(eps);
    QCOMPARE(picked.value(QStringLiteral("kind")).toString(), QStringLiteral("next"));
    QCOMPARE(picked.value(QStringLiteral("season")).toInt(), 2);
    QCOMPARE(picked.value(QStringLiteral("episode")).toInt(), 1);
}

void TestSeriesResume::nextSkipsToFirstUnplayedWhenTailIsDone()
{
    MediaLibraryService service;
    QVariantList eps;
    eps << makeEpisode(1, 1, false, 0.0); // 前面跳过没看
    eps << makeEpisode(1, 2, true, 0.0);
    eps << makeEpisode(1, 3, true, 0.0);

    const QVariantMap picked = service.pickSeriesResume(eps);
    QCOMPARE(picked.value(QStringLiteral("kind")).toString(), QStringLiteral("next"));
    QCOMPARE(picked.value(QStringLiteral("episode")).toInt(), 1);
}

void TestSeriesResume::nothingWatchedStartsAtFirstEpisode()
{
    MediaLibraryService service;
    QVariantList eps;
    eps << makeEpisode(2, 1, false, 0.0);
    eps << makeEpisode(1, 4, false, 0.0);

    const QVariantMap picked = service.pickSeriesResume(eps);
    QCOMPARE(picked.value(QStringLiteral("kind")).toString(), QStringLiteral("first"));
    QCOMPARE(picked.value(QStringLiteral("season")).toInt(), 1);
    QCOMPARE(picked.value(QStringLiteral("episode")).toInt(), 4);
}

void TestSeriesResume::allWatchedGivesNone()
{
    MediaLibraryService service;
    QVariantList eps;
    eps << makeEpisode(1, 1, true, 0.0);
    eps << makeEpisode(1, 2, true, 0.0);

    const QVariantMap picked = service.pickSeriesResume(eps);
    QCOMPARE(picked.value(QStringLiteral("kind")).toString(), QStringLiteral("none"));
    QVERIFY(picked.value(QStringLiteral("path")).toString().isEmpty());
}

void TestSeriesResume::outOfOrderInputIsSortedBySeasonThenEpisode()
{
    MediaLibraryService service;
    QVariantList eps;
    eps << makeEpisode(2, 2, true, 0.0);
    eps << makeEpisode(1, 10, true, 0.0);
    eps << makeEpisode(1, 11, false, 0.0);

    // 顺序打乱不影响结论：按季集排序后最后看完的是 S2E2，它后面没有集了，
    // 于是回落到「前面跳过没看的那一集」S1E11。
    const QVariantMap picked = service.pickSeriesResume(eps);
    QCOMPARE(picked.value(QStringLiteral("kind")).toString(), QStringLiteral("next"));
    QCOMPARE(picked.value(QStringLiteral("season")).toInt(), 1);
    QCOMPARE(picked.value(QStringLiteral("episode")).toInt(), 11);
}

QTEST_GUILESS_MAIN(TestSeriesResume)
#include "tst_seriesresume.moc"