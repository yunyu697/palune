#include <QtTest>

#include "mpv/LiveDetection.h"
#include "mpv/LiveRetry.h"

using namespace palune;

// 直播判定是「界面把点播当直播 / 把直播当点播」的唯一开关，边界必须写死在这里：
// 1) 本地文件永远不是直播（duration=0 是坏文件，交给错误提示）；
// 2) seekable=no 是 mpv 的直接结论，无条件信；
// 3) seekable 还没到时才退回 duration 判断，而且只在网络源上生效。
class TestLiveDetection : public QObject
{
    Q_OBJECT

private slots:
    void localFileIsNeverLive()
    {
        QVERIFY(!isLiveSource(false, -1, 0.0));
        QVERIFY(!isLiveSource(false, 0, 0.0));
        QVERIFY(!isLiveSource(false, 1, 120.0));
    }

    void remoteWithoutDurationIsLive()
    {
        QVERIFY(isLiveSource(true, -1, 0.0));
        QVERIFY(isLiveSource(true, 0, 0.0));
    }

    void remoteVodWithDurationIsNotLive()
    {
        QVERIFY(!isLiveSource(true, -1, 3600.0));
        QVERIFY(!isLiveSource(true, 1, 3600.0));
    }

    void seekableWinsOverDuration()
    {
        // HLS 直播在播放一段时间后可能出现「已缓存的duration」，但 seekable 仍是 no。
        QVERIFY(isLiveSource(true, 0, 42.0));
        // 远程点播 seekable=yes 时即便 duration 一时读不出，也不该跳到直播态。
        QVERIFY(!isLiveSource(true, 1, 0.0));
    }

    void partiallySeekableMeansLive()
    {
        // HLS 直播的常态：seekable=yes（能在滑动窗口里拖），partially-seekable=yes。
        // 只用 seekable 判会把整条直播当点播（2026-12-20 实测 scte35 直播报 duration≈10 分钟）。
        QVERIFY(isLiveSource(true, 1, 612.0, 1));
        // 普通点播：两档都可拖 → 不是直播。
        QVERIFY(!isLiveSource(true, 1, 612.0, 0));
        // 部分可拖比 seekable 更可信：seekable 还没到时先按它判。
        QVERIFY(isLiveSource(true, -1, 0.0, 1));
        // 拿到时长、且明确不是部分可拖 → 点播。
        QVERIFY(!isLiveSource(true, -1, 612.0, 0));
    }

    void growingDurationMeansLive()
    {
        // HLS 直播（DVR 时移窗口）实测：seekable=1、partially-seekable=0，
        // 唯一稳定的信号是播放中 duration 还在长（实测 Red Bull TV 从 49.9s 长到 52s）。
        QVERIFY(isLiveSource(true, 1, 51.0, 0, true));
        QVERIFY(!isLiveSource(true, 1, 51.0, 0, false));
        // 本地文件永远不因为 growth 变直播。
        QVERIFY(!isLiveSource(false, 1, 51.0, 0, true));
    }

    void detectsRemoteScheme()
    {
        QVERIFY(isRemoteSource(QStringLiteral("https://example.com/live.m3u8")));
        QVERIFY(isRemoteSource(QStringLiteral("rtsp://10.0.0.5/stream")));
        QVERIFY(isRemoteSource(QStringLiteral("file:///C:/movie.mkv")) == true);
        QVERIFY(!isRemoteSource(QStringLiteral("D:/movies/movie.mkv")));
    }

    void fileSchemeCountsAsRemoteButNeverLive()
    {
        // file:// 也是带 scheme 的地址，但本地文件靠 duration 判定会误判，
        // 所以调用方要给 remote=false；这里固定「mpv 报 seekable=yes + 有 duration」的结果。
        QVERIFY(!isLiveSource(true, 1, 7200.0));
    }

    // ---- 断流处置：什么时候重连、第几次放弃 ----

    void vodErrorNeverRetries()
    {
        // 点播出错（网络点播的 404、坏片）：不重连，交给错误提示。
        QCOMPARE(liveRetryDecision(false, true, false, 0).action, LiveRetryAction::None);
        // 直播态但本地文件（例如直播结束后自动续上本地片）：同样不管。
        QCOMPARE(liveRetryDecision(true, false, false, 0).action, LiveRetryAction::None);
    }

    void eofIsNotADisconnect()
    {
        // 直播源正常播到结尾（DVR 追平、服务端收播）算 eof，不按断流处理。
        QCOMPARE(liveRetryDecision(true, true, true, 0).action, LiveRetryAction::None);
    }

    void retriesTwiceThenGivesUp()
    {
        const auto first = liveRetryDecision(true, true, false, 0);
        QCOMPARE(first.action, LiveRetryAction::Retry);
        QCOMPARE(first.attempt, 1);

        const auto second = liveRetryDecision(true, true, false, 1);
        QCOMPARE(second.action, LiveRetryAction::Retry);
        QCOMPARE(second.attempt, 2);

        const auto third = liveRetryDecision(true, true, false, 2);
        QCOMPARE(third.action, LiveRetryAction::GiveUp);
        // 放弃之后计数不再往上走：再断也还是 GiveUp，不会绕回重连。
        QCOMPARE(liveRetryDecision(true, true, false, 3).action, LiveRetryAction::GiveUp);
    }
};

QTEST_APPLESS_MAIN(TestLiveDetection)
#include "tst_live_detection.moc"