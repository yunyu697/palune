#include <QtTest>

#include "mpv/LoopMode.h"
#include "mpv/SkipWindow.h"

using namespace palune;

// 1.6.0 三项里有两项的判定逻辑可以脱离窗口/播放器验证：
// 1) 循环档位的「下一档」与「哪些档位才写 loop-file」；
// 2) 跳片头 / 片尾在什么情况下不该跳。
// 这两处一旦写反，界面照样点得动，只是「按了没反应」或「循环停不下来」，
// 所以边界必须钉在这里，而不是等实机时凭手感发现。
class TestPlaybackPolish : public QObject
{
    Q_OBJECT

private slots:
    // ---- 循环档位 ----

    void unknownLoopModeFallsBackToOff()
    {
        QCOMPARE(normalizeLoopMode(QString()), QStringLiteral("off"));
        QCOMPARE(normalizeLoopMode(QStringLiteral("loop")), QStringLiteral("off"));
        QCOMPARE(normalizeLoopMode(QStringLiteral("all")), QStringLiteral("all"));
        QCOMPARE(normalizeLoopMode(QStringLiteral("one")), QStringLiteral("one"));
    }

    void loopModeCyclesOffToOneToAllToOff()
    {
        QCOMPARE(nextLoopMode(QStringLiteral("off")), QStringLiteral("one"));
        QCOMPARE(nextLoopMode(QStringLiteral("one")), QStringLiteral("all"));
        QCOMPARE(nextLoopMode(QStringLiteral("all")), QStringLiteral("off"));
        // 从脏值进来也要给出确定性的一档，而不是空串。
        QCOMPARE(nextLoopMode(QStringLiteral("broken")), QStringLiteral("one"));
    }

    void onlySingleFileModeWritesLoopFile()
    {
        // 队列循环由 WindowController 自己在 end-file 时回到首项；
        // 若这里也为 true，mpv 会先把同一个文件无限循环，队列永远走不到下一项。
        QVERIFY(loopFileEnabled(QStringLiteral("one")));
        QVERIFY(!loopFileEnabled(QStringLiteral("all")));
        QVERIFY(!loopFileEnabled(QStringLiteral("off")));
        QVERIFY(!loopFileEnabled(QString()));
    }

    // ---- 跳片头 / 片尾 ----

    void skipNeedsDuration()
    {
        // 直播或还没加载完：不知道总长就没有「片尾」，跳了只会乱跳。
        const auto intro = computeSkip(SkipKind::Intro, 10.0, 0.0, 90);
        QVERIFY(!intro.ok);
        QCOMPARE(intro.reason, QStringLiteral("unknown-duration"));
        const auto outro = computeSkip(SkipKind::Outro, 10.0, -1.0, 90);
        QVERIFY(!outro.ok);
        QCOMPARE(outro.reason, QStringLiteral("unknown-duration"));
    }

    void zeroSecondsMeansNotConfigured()
    {
        const auto intro = computeSkip(SkipKind::Intro, 0.0, 3600.0, 0);
        QVERIFY(!intro.ok);
        QCOMPARE(intro.reason, QStringLiteral("unset"));
    }

    void introJumpsToConfiguredSecond()
    {
        const auto decision = computeSkip(SkipKind::Intro, 3.0, 3600.0, 90);
        QVERIFY(decision.ok);
        QCOMPARE(decision.target, 90.0);
    }

    void outroJumpsToDurationMinusConfigured()
    {
        const auto decision = computeSkip(SkipKind::Outro, 60.0, 3600.0, 120);
        QVERIFY(decision.ok);
        QCOMPARE(decision.target, 3480.0);
    }

    void passedTargetIsNotRewound()
    {
        // 片头已过：再按一次不该把人拉回片头。
        const auto intro = computeSkip(SkipKind::Intro, 300.0, 3600.0, 90);
        QVERIFY(!intro.ok);
        QCOMPARE(intro.reason, QStringLiteral("passed"));
        // 片尾点已过（差 0.5 秒到结尾）：同样不往回拖。
        const auto outro = computeSkip(SkipKind::Outro, 3599.0, 3600.0, 120);
        QVERIFY(!outro.ok);
        QCOMPARE(outro.reason, QStringLiteral("passed"));
    }

    void oneSecondToleranceStillCountsAsPassed()
    {
        // 差 1 秒以内算「已经到了」：反复按会变成轻微抖动，观感比不响应更差。
        QVERIFY(!computeSkip(SkipKind::Intro, 89.0, 3600.0, 90).ok);
        QVERIFY(computeSkip(SkipKind::Intro, 88.0, 3600.0, 90).ok);
    }

    void tooShortConfigIsRejected()
    {
        // 片头设为 0.x 秒级没有意义（target <= 0.5），片尾设得比总长还长同理。
        const auto tiny = computeSkip(SkipKind::Intro, 0.0, 3600.0, 1);
        QVERIFY(tiny.ok); // 1 秒仍然是合法片头
        // 片尾 3600 秒等于整片 → 目标点落在 0，判定为配置无效。
        const auto whole = computeSkip(SkipKind::Outro, 0.0, 3600.0, 3600);
        QVERIFY(!whole.ok);
        QCOMPARE(whole.reason, QStringLiteral("too-short"));
    }
};

QTEST_APPLESS_MAIN(TestPlaybackPolish)
#include "tst_playback_polish.moc"