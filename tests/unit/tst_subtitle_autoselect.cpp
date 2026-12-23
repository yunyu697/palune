// 内嵌字幕自动选中 + 截图标志的回归测试。
// 纯逻辑部分任何环境都跑；真机部分需要 libmpv 与样本 13，缺失时跳过而不是失败。
#include <QtTest>

#include "diag/Log.h"
#include "mpv/MpvClient.h"

#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSignalSpy>
#include <QThread>

#include <functional>

using namespace palune;

namespace {

QVariantMap subtitleTrack(int id, bool selected, const QString &lang = QString(),
                          const QString &title = QString(), bool defaulted = false,
                          bool forced = false)
{
    QVariantMap track;
    track.insert(QStringLiteral("type"), QStringLiteral("sub"));
    track.insert(QStringLiteral("id"), id);
    track.insert(QStringLiteral("selected"), selected);
    if (!lang.isEmpty())
        track.insert(QStringLiteral("lang"), lang);
    if (!title.isEmpty())
        track.insert(QStringLiteral("title"), title);
    if (defaulted)
        track.insert(QStringLiteral("default"), true);
    if (forced)
        track.insert(QStringLiteral("forced"), true);
    return track;
}

bool waitUntil(const std::function<bool()> &predicate, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (predicate())
            return true;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(10);
    }
    return predicate();
}

bool anySubtitleSelected(const MpvClient &player)
{
    for (const QVariant &value : player.subtitleTracks()) {
        if (value.toMap().value(QStringLiteral("selected")).toBool())
            return true;
    }
    return false;
}

QString describeTracks(const MpvClient &player)
{
    QStringList parts;
    for (const QVariant &value : player.subtitleTracks()) {
        const QVariantMap track = value.toMap();
        parts << QStringLiteral("#%1 selected=%2 lang=%3 title=%4")
                     .arg(track.value(QStringLiteral("id")).toInt())
                     .arg(track.value(QStringLiteral("selected")).toBool() ? 1 : 0)
                     .arg(track.value(QStringLiteral("lang")).toString(),
                          track.value(QStringLiteral("title")).toString());
    }
    return parts.isEmpty() ? QStringLiteral("(无字幕轨)") : parts.join(QStringLiteral(" | "));
}

} // namespace

class TestSubtitleAutoSelect : public QObject
{
    Q_OBJECT

private slots:
    void selectsFirstWhenNothingSelected();
    void keepsExistingSelection();
    void skipsInvalidIds();
    void languagePriorityOrdersChineseThenJapaneseThenEnglish();
    void defaultAndForcedBreakLanguageTies();
    void bilingualTrackRanksAfterPureTrack();
    void commentaryNeverBeatsNormalTrack();
    void screenshotFlagsAreStable();
    void audioFilterChainIsStable();
    void realFileAutoSelectsAndStaysOff();
};

void TestSubtitleAutoSelect::selectsFirstWhenNothingSelected()
{
    const QVariantList tracks{subtitleTrack(3, false)};
    QCOMPARE(MpvClient::autoSelectSubtitleId(tracks), 3);
}

void TestSubtitleAutoSelect::keepsExistingSelection()
{
    const QVariantList tracks{subtitleTrack(2, true), subtitleTrack(3, false)};
    QCOMPARE(MpvClient::autoSelectSubtitleId(tracks), 0);
}

void TestSubtitleAutoSelect::skipsInvalidIds()
{
    const QVariantList tracks{subtitleTrack(0, false), subtitleTrack(4, false)};
    QCOMPARE(MpvClient::autoSelectSubtitleId(tracks), 4);
    QCOMPARE(MpvClient::autoSelectSubtitleId({}), 0);
}

// 规则 2：简中/繁中 > 日 > 英 > 其它。轨道顺序故意与优先级相反。
void TestSubtitleAutoSelect::languagePriorityOrdersChineseThenJapaneseThenEnglish()
{
    const QVariantList all{subtitleTrack(1, false, QStringLiteral("en")),
                           subtitleTrack(2, false, QStringLiteral("ja")),
                           subtitleTrack(3, false, QStringLiteral("zh-Hans"))};
    QCOMPARE(MpvClient::autoSelectSubtitleId(all), 3);

    const QVariantList noChinese{subtitleTrack(1, false, QStringLiteral("en")),
                                 subtitleTrack(2, false, QStringLiteral("jpn"))};
    QCOMPARE(MpvClient::autoSelectSubtitleId(noChinese), 2);

    // 繁体同样属于中文，排在日语之前（由 id 决定同语种内的先后）。
    const QVariantList traditional{subtitleTrack(5, false, QStringLiteral("zh-Hant")),
                                   subtitleTrack(6, false, QStringLiteral("ja"))};
    QCOMPARE(MpvClient::autoSelectSubtitleId(traditional), 5);

    // 没有语言字段时靠标题关键词识别。
    const QVariantList titleOnly{subtitleTrack(7, false, QString(), QStringLiteral("日本語字幕")),
                                 subtitleTrack(8, false, QString(), QStringLiteral("简体中文"))};
    QCOMPARE(MpvClient::autoSelectSubtitleId(titleOnly), 8);
}

// 规则 4：同语种内 default 优先，其次 forced，最后 id 小的优先。
void TestSubtitleAutoSelect::defaultAndForcedBreakLanguageTies()
{
    const QVariantList byDefault{subtitleTrack(1, false, QStringLiteral("zh")),
                                 subtitleTrack(2, false, QStringLiteral("zh"), QString(),
                                               /*defaulted=*/true)};
    QCOMPARE(MpvClient::autoSelectSubtitleId(byDefault), 2);

    const QVariantList byForced{subtitleTrack(1, false, QStringLiteral("zh")),
                                subtitleTrack(2, false, QStringLiteral("zh"), QString(),
                                              /*defaulted=*/false, /*forced=*/true)};
    QCOMPARE(MpvClient::autoSelectSubtitleId(byForced), 2);

    // 全部并列时取 id 最小，结果稳定（与列表顺序无关）。
    const QVariantList same{subtitleTrack(9, false, QStringLiteral("zh")),
                            subtitleTrack(3, false, QStringLiteral("zh"))};
    QCOMPARE(MpvClient::autoSelectSubtitleId(same), 3);
}

// 规则 3：双语轨（中英）排在纯中文之后；没有纯中文时双语仍优先于纯英文。
void TestSubtitleAutoSelect::bilingualTrackRanksAfterPureTrack()
{
    const QVariantList both{subtitleTrack(1, false, QStringLiteral("zh-en")),
                            subtitleTrack(2, false, QStringLiteral("zh"))};
    QCOMPARE(MpvClient::autoSelectSubtitleId(both), 2);

    const QVariantList bilingualOnly{subtitleTrack(1, false, QStringLiteral("zh-en")),
                                     subtitleTrack(2, false, QStringLiteral("en"))};
    QCOMPARE(MpvClient::autoSelectSubtitleId(bilingualOnly), 1);

    // 标题写「中英双语」但 lang 缺失，按双语轨处理。
    const QVariantList titleBilingual{subtitleTrack(1, false, QString(),
                                                   QStringLiteral("中英双语")),
                                      subtitleTrack(2, false, QString(), QStringLiteral("中文"))};
    QCOMPARE(MpvClient::autoSelectSubtitleId(titleBilingual), 2);
}

// 规则 1：评论轨永远排最后——即使它是中文，也不能盖过英文正片轨。
void TestSubtitleAutoSelect::commentaryNeverBeatsNormalTrack()
{
    const QVariantList tracks{subtitleTrack(1, false, QStringLiteral("zh"),
                                            QStringLiteral("导演评论")),
                              subtitleTrack(2, false, QStringLiteral("en"),
                                            QStringLiteral("English"))};
    QCOMPARE(MpvClient::autoSelectSubtitleId(tracks), 2);

    // 只有评论轨可选时，仍要选出一条而不是空。
    const QVariantList onlyCommentary{subtitleTrack(1, false, QStringLiteral("zh"),
                                                     QStringLiteral("评论音轨"))};
    QCOMPARE(MpvClient::autoSelectSubtitleId(onlyCommentary), 1);
}

void TestSubtitleAutoSelect::screenshotFlagsAreStable()
{
    QCOMPARE(MpvClient::screenshotFlag(true), QStringLiteral("subtitles"));
    QCOMPARE(MpvClient::screenshotFlag(false), QStringLiteral("video"));
}

void TestSubtitleAutoSelect::audioFilterChainIsStable()
{
    // 都关：空链（调用方写 "" 清空 af，不留 lavfi=[] 这种空壳）。
    QCOMPARE(MpvClient::audioFilterChain(false, false), QString());
    // 单开：各自只出现自己那一条，不互相带。
    const QString normalizeOnly = MpvClient::audioFilterChain(true, false);
    QVERIFY(normalizeOnly.contains(QStringLiteral("dynaudnorm")));
    QVERIFY(!normalizeOnly.contains(QStringLiteral("acompressor")));
    const QString nightOnly = MpvClient::audioFilterChain(false, true);
    QVERIFY(nightOnly.contains(QStringLiteral("acompressor")));
    QVERIFY(!nightOnly.contains(QStringLiteral("dynaudnorm")));
    // 同开：顺序固定为「先归一化、再压缩」，夜间模式必须在后面削峰。
    const QString both = MpvClient::audioFilterChain(true, true);
    QVERIFY(both.indexOf(QStringLiteral("dynaudnorm")) < both.indexOf(QStringLiteral("acompressor")));
    QCOMPARE(both.count(QLatin1Char(',')), 1);

    // 均衡器：关着不出条目；开了只出自己那几条 equalizer，且必须排在响度处理之前。
    QCOMPARE(MpvClient::equalizerChain(QStringLiteral("off")), QString());
    QCOMPARE(MpvClient::equalizerChain(QStringLiteral("nope")), QString());
    const QString eqOnly = MpvClient::audioFilterChain(false, false, QStringLiteral("bass"));
    QVERIFY(eqOnly.contains(QStringLiteral("equalizer=f=60")));
    QCOMPARE(eqOnly.count(QStringLiteral("equalizer=")), 3);
    QVERIFY(!eqOnly.contains(QStringLiteral("dynaudnorm")));
    // 均衡在前：先塑音色，后面的响度处理才作用在「用户要的声音」上。
    const QString stacked = MpvClient::audioFilterChain(true, true, QStringLiteral("vocal"));
    QVERIFY(stacked.indexOf(QStringLiteral("equalizer=")) < stacked.indexOf(QStringLiteral("dynaudnorm")));
    QVERIFY(stacked.indexOf(QStringLiteral("dynaudnorm")) < stacked.indexOf(QStringLiteral("acompressor")));
    QCOMPARE(stacked.count(QStringLiteral("equalizer=")), 4);
    // 未知预设按关处理，链里不能留半条 equalizer。
    QVERIFY(!MpvClient::audioFilterChain(false, false, QStringLiteral("nope"))
                 .contains(QStringLiteral("equalizer")));

    // 自定义十段（2.3.0）：只有非零段进链，频率取自固定表，顺序按低频到高频。
    const QString custom = MpvClient::equalizerChain(
        QStringLiteral("custom"),
        QStringLiteral("6,-6,0,0,0,0,0,0,3,0"));
    QVERIFY(custom.contains(QStringLiteral("equalizer=f=31:t=q:w=1:g=6.0")));
    QVERIFY(custom.contains(QStringLiteral("equalizer=f=62:t=q:w=1:g=-6.0")));
    QVERIFY(custom.contains(QStringLiteral("equalizer=f=8000:t=q:w=1:g=3.0")));
    QCOMPARE(custom.count(QStringLiteral("equalizer=")), 3);
    QVERIFY(custom.indexOf(QStringLiteral("f=31")) < custom.indexOf(QStringLiteral("f=62")));
    // 十段全 0 等价于关：不留空转的 equalizer。
    QCOMPARE(MpvClient::equalizerChain(QStringLiteral("custom"),
                                       QStringLiteral("0,0,0,0,0,0,0,0,0,0")),
             QString());
    // 段数不足 / 写坏都按 0 处理，不抛、不拼半条（"abc" 落在 31 Hz、5 落在 62 Hz）。
    QCOMPARE(MpvClient::equalizerChain(QStringLiteral("custom"), QStringLiteral("abc,,5")),
             QStringLiteral("equalizer=f=62:t=q:w=1:g=5.0"));
    // 超出 ±12 的段夹回边界（配置被手改也不会把功放推爆）。
    QVERIFY(MpvClient::equalizerChain(QStringLiteral("custom"),
                                      QStringLiteral("99,0,0,0,0,0,0,0,0,-99"))
                .contains(QStringLiteral("g=12.0")));
    QVERIFY(MpvClient::equalizerChain(QStringLiteral("custom"),
                                      QStringLiteral("99,0,0,0,0,0,0,0,0,-99"))
                .contains(QStringLiteral("g=-12.0")));
}

// 真机：样本 13 的内嵌 subrip 轨 disposition default=0，mpv 本来不选；
// 修复后应自动选中，且用户关闭后不能被重新打开。
void TestSubtitleAutoSelect::realFileAutoSelectsAndStaysOff()
{
    qputenv("PALUNE_MPV_NO_WID", "1");
    qputenv("PALUNE_MPV_VO", "null");
    // 诊断开关：设置 PALUNE_TEST_LOG 才写日志，平时跑用例不产生文件。
    if (qEnvironmentVariableIsSet("PALUNE_TEST_LOG")) {
        Log::init(QDir(QCoreApplication::applicationDirPath())
                      .filePath(QStringLiteral("tst_subtitle_autoselect.log")));
    }
    Log::info(QStringLiteral("---- subtitle_autoselect 真机用例开始 ----"));

    QString sample = qEnvironmentVariable("PALUNE_QA_SAMPLE");
    if (sample.isEmpty()) {
        sample = QStringLiteral(PALUNE_SOURCE_DIR
                                "/qa/runtime/samples/13-h264-1080p-subtitle.mkv");
    }
    if (!QFileInfo::exists(sample))
        QSKIP("缺少样本 13，跳过真机用例");

    MpvClient player;
    if (!player.initialize())
        QSKIP("libmpv 不可用，跳过真机用例");
    if (!player.setVideoWindow(0))
        QSKIP("离屏 mpv 初始化失败（vo=null）");

    QSignalSpy loaded(&player, &MpvClient::fileLoaded);
    if (!player.openFile(sample))
        QSKIP("样本无法打开");

    QElapsedTimer clock;
    clock.start();

    // 分三段有界等待，失败时能指出卡在哪一段，而不是只报 15s 超时。
    const bool fileLoaded = waitUntil([&]() { return loaded.count() > 0; }, 20000);
    QVERIFY2(fileLoaded,
             qPrintable(QStringLiteral("20s 内未收到 fileLoaded（mpv 加载失败/事件环被阻塞）；"
                                       "已用时 %1ms，字幕轨：%2")
                            .arg(clock.elapsed())
                            .arg(describeTracks(player))));

    // 等待预算按「负载下的最坏耗时」给：原本 5s，机器同时在跑门禁扫描（`check_version.py`
    // 会 rglob 整个构建树）时，mpv 枚举内嵌字幕轨实测会跨过 5s，全量 `ctest` 里稳定红、
    // 单独跑稳定绿——那是判据太紧，不是自动选中坏了。15s 仍是有界的：真失灵时照样红。
    const bool tracksReady =
        waitUntil([&]() { return !player.subtitleTracks().isEmpty(); }, 15000);
    QVERIFY2(tracksReady,
             qPrintable(QStringLiteral("fileLoaded 后 15s 内未读到字幕轨；累计 %1ms，"
                                       "fileLoaded 次数=%2，字幕轨：%3")
                            .arg(clock.elapsed())
                            .arg(loaded.count())
                            .arg(describeTracks(player))));

    const bool selected = waitUntil([&]() { return anySubtitleSelected(player); }, 15000);
    QVERIFY2(selected,
             qPrintable(QStringLiteral("字幕轨存在但 15s 内未被自动选中；累计 %1ms，轨：%2")
                            .arg(clock.elapsed())
                            .arg(describeTracks(player))));

    player.setSubtitleTrack(-1);
    QVERIFY2(waitUntil([&]() { return !anySubtitleSelected(player); }, 10000),
             qPrintable(QStringLiteral("关闭字幕后 selected 标记没有刷新；轨：%1")
                            .arg(describeTracks(player))));

    // 再过 1 秒确认没有被「每文件一次」的自动选择逻辑重新打开。
    QElapsedTimer settle;
    settle.start();
    while (settle.elapsed() < 1000) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(10);
    }
    QVERIFY2(!anySubtitleSelected(player), "用户关闭字幕后又被自动打开");
}

QTEST_GUILESS_MAIN(TestSubtitleAutoSelect)
#include "tst_subtitle_autoselect.moc"
