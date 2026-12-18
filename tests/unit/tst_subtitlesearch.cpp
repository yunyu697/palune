#include "subtitle/SubtitleSearch.h"

#include <QTest>

using namespace palune;

// 在线字幕搜索的纯逻辑：片名解析、查询词清洗、候选打分、落盘命名、接口响应解析。
// 这些都不需要网络和 API Key，所以必须在 CI 里跑；网络那半段的问题（401、配额）
// 只能在真机上验，不在这个文件里假装。
class TestSubtitleSearch : public QObject
{
    Q_OBJECT

private slots:
    void parsesSeasonEpisodeFromStandardRelease();
    void parsesCrossEpisodeNotation();
    void parsesCjkEpisodeMarkers();
    void parsesDashEpisodeNumber();
    void parsesMovieWithYear();
    void fallsBackToWholeStemWhenAllNoise();
    void queryStripsUrlHostileChars();
    void scoresSameEpisodeHighest();
    void rejectsUnrelatedCandidates();
    void buildsSafeFileName();
    void recognisesSubtitleExtensions();
    void parsesOpenSubtitlesSearchResponse();
    void parsesOpenSubtitlesDownloadResponse();
};

void TestSubtitleSearch::parsesSeasonEpisodeFromStandardRelease()
{
    const MediaName n = parseMediaName(
        QStringLiteral("D:/剧集/The.Expanse.S02E05.1080p.WEB-DL.DDP5.1.x264-GROUP.mkv"));
    QCOMPARE(n.title, QStringLiteral("The Expanse"));
    QCOMPARE(n.season, 2);
    QCOMPARE(n.episode, 5);
    QVERIFY(n.episodic);
}

void TestSubtitleSearch::parsesCrossEpisodeNotation()
{
    const MediaName n = parseMediaName(QStringLiteral("Show - 1x02 [1080p].mkv"));
    QCOMPARE(n.title, QStringLiteral("Show"));
    QCOMPARE(n.season, 1);
    QCOMPARE(n.episode, 2);
    QVERIFY(n.episodic);
}

void TestSubtitleSearch::parsesCjkEpisodeMarkers()
{
    const MediaName n = parseMediaName(QStringLiteral("【高清】某剧 第2季 第3集 1080p.mkv"));
    QCOMPARE(n.title, QStringLiteral("某剧"));
    QCOMPARE(n.season, 2);
    QCOMPARE(n.episode, 3);
    QVERIFY(n.episodic);
}

void TestSubtitleSearch::parsesDashEpisodeNumber()
{
    // 国产剧最常见的命名：没有 S/E，只有「剧名 - 02」。
    const MediaName n = parseMediaName(QStringLiteral("[GROUP] 漫长的季节 - 02 [1080p].mkv"));
    QCOMPARE(n.title, QStringLiteral("漫长的季节"));
    QCOMPARE(n.episode, 2);
    QCOMPARE(n.season, 0);
    QVERIFY(n.episodic);
}

void TestSubtitleSearch::parsesMovieWithYear()
{
    const MediaName n = parseMediaName(QStringLiteral("Interstellar.2014.2160p.BluRay.x265.mkv"));
    QCOMPARE(n.title, QStringLiteral("Interstellar"));
    QCOMPARE(n.year, 2014);
    QCOMPARE(n.episode, 0);
    QVERIFY(!n.episodic);
}

void TestSubtitleSearch::fallsBackToWholeStemWhenAllNoise()
{
    // 整个文件名都是编码标记时不能返回空串：空查询词会让在线接口直接 400。
    const MediaName n = parseMediaName(QStringLiteral("1080p.mkv"));
    QCOMPARE(n.title, QStringLiteral("1080p"));
}

void TestSubtitleSearch::queryStripsUrlHostileChars()
{
    QCOMPARE(subtitleQuery(QStringLiteral("Tom & Jerry")), QStringLiteral("Tom Jerry"));
    QCOMPARE(subtitleQuery(QStringLiteral("C++ 教程")), QStringLiteral("C 教程"));
    QCOMPARE(subtitleQuery(QStringLiteral("  多余   空格 ")), QStringLiteral("多余 空格"));
}

void TestSubtitleSearch::scoresSameEpisodeHighest()
{
    const int exact = scoreSubtitleCandidate(
        QStringLiteral("The.Expanse.S02E05.zh-CN.srt"), QStringLiteral("The Expanse"), 2, 5);
    const int otherEpisode = scoreSubtitleCandidate(
        QStringLiteral("The.Expanse.S02E07.zh-CN.srt"), QStringLiteral("The Expanse"), 2, 5);
    QVERIFY(exact > otherEpisode);
    QVERIFY(otherEpisode >= 0);
}

void TestSubtitleSearch::rejectsUnrelatedCandidates()
{
    QCOMPARE(scoreSubtitleCandidate(QStringLiteral("Friends.S01E01.en.srt"),
                                    QStringLiteral("星际穿越"), 0, 0),
             -1);
}

void TestSubtitleSearch::buildsSafeFileName()
{
    QCOMPARE(subtitleFileName(QStringLiteral("星际穿越"), 0, 0, QStringLiteral("zh-cn"),
                              QStringLiteral(".srt")),
             QStringLiteral("星际穿越.zh-cn.srt"));
    // Windows 不允许的字符全部去掉，集号补零，扩展名统一小写。
    QCOMPARE(subtitleFileName(QStringLiteral("Show: Part 2?"), 1, 2, QStringLiteral("en"),
                              QStringLiteral("SRT")),
             QStringLiteral("Show.Part.2.S01E02.en.srt"));
    // 片名整段不可用时也不能产出空文件名。
    QCOMPARE(subtitleFileName(QString(), 0, 3, QString(), QString()),
             QStringLiteral("subtitle.E03.srt"));
}

void TestSubtitleSearch::recognisesSubtitleExtensions()
{
    QVERIFY(isSubtitlePath(QStringLiteral("a/b.srt")));
    QVERIFY(isSubtitlePath(QStringLiteral("a/b.ASS")));
    QVERIFY(isSubtitlePath(QStringLiteral("a/b.vtt")));
    QVERIFY(!isSubtitlePath(QStringLiteral("a/b.mkv")));
    QCOMPARE(subtitleExtension(QStringLiteral("x.idx")), QStringLiteral(".idx"));
}

void TestSubtitleSearch::parsesOpenSubtitlesSearchResponse()
{
    const QByteArray json = R"({
      "total_count": 2,
      "data": [
        {"attributes": {
          "language": "zh-cn",
          "release": "Interstellar.2014.2160p.WEB-DL",
          "download_count": 4211,
          "files": [{"file_id": 991, "file_name": "Interstellar.2014.zh-CN.srt"}],
          "feature_details": {"title": "Interstellar", "year": 2014,
                              "season_number": 0, "episode_number": 0}
        }},
        {"attributes": {
          "language": "en",
          "release": "Interstellar.2014.zip",
          "download_count": 12,
          "files": [{"file_id": 992, "file_name": "Interstellar.2014.en.zip"}],
          "feature_details": {"title": "Interstellar", "year": 2014}
        }},
        {"attributes": {"language": "en", "files": []}}
      ]
    })";

    const QVariantList rows = parseOpenSubtitlesSearch(json);
    // 没有 files 的那条要丢掉，否则界面上会出现一个点不动的空行。
    QCOMPARE(rows.size(), 2);
    const QVariantMap first = rows.at(0).toMap();
    QCOMPARE(first.value(QStringLiteral("fileId")).toInt(), 991);
    QCOMPARE(first.value(QStringLiteral("language")).toString(), QStringLiteral("zh-cn"));
    QCOMPARE(first.value(QStringLiteral("downloads")).toInt(), 4211);
    QCOMPARE(first.value(QStringLiteral("zip")).toBool(), false);
    QCOMPARE(rows.at(1).toMap().value(QStringLiteral("zip")).toBool(), true);

    QVERIFY(parseOpenSubtitlesSearch(QByteArray("<html>")).isEmpty());
}

void TestSubtitleSearch::parsesOpenSubtitlesDownloadResponse()
{
    const QVariantMap ticket = parseOpenSubtitlesDownload(
        R"({"link": "https://dl.opensubtitles.com/download/abc", "file_name": "a.srt",
            "requests": 4, "remaining": 96})");
    QCOMPARE(ticket.value(QStringLiteral("link")).toString(),
             QStringLiteral("https://dl.opensubtitles.com/download/abc"));
    QCOMPARE(ticket.value(QStringLiteral("fileName")).toString(), QStringLiteral("a.srt"));

    QVERIFY(parseOpenSubtitlesDownload(R"({"message": "You cannot consume this service"})")
                .isEmpty());
}

QTEST_GUILESS_MAIN(TestSubtitleSearch)
#include "tst_subtitlesearch.moc"