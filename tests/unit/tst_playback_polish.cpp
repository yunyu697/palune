#include <QtTest>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QUrl>

#include "core/AppPaths.h"
#include "mpv/LoopMode.h"
#include "mpv/MpvClient.h"
#include "mpv/SeekThumbService.h"
#include "mpv/SkipWindow.h"
#include "window/WindowController.h"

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

    // ---- 画面裁切（1.10.0）----
    // mpv 的 video-crop 吃 "WxH+X+Y" 像素矩形，界面上给的是四边百分比。
    // 换算写错不会报错，只会「裁了但裁歪」或者「四边一拉画面没了」，钉在这里。

    void zeroCropMeansNoCrop()
    {
        // 全 0 必须给空串：写 "1920x1080+0+0" 也能用，但那会让 mpv 多走一条裁剪路径。
        QCOMPARE(MpvClient::videoCropSpec(1920, 1080, 0, 0, 0, 0), QString());
    }

    void symmetricCropConvertsPercentToPixels()
    {
        // 1920x800 上下各 10%：y=80、h=800-160=640；左右各 10%：x=192、w=1536。
        QCOMPARE(MpvClient::videoCropSpec(1920, 800, 10, 10, 10, 10),
                 QStringLiteral("1536x640+192+80"));
    }

    void asymmetricCropKeepsEachSideSeparate()
    {
        // 只有左边和下面：x=100、w=900；y=0、h=950。左右写反、上下写反都会在这里红。
        QCOMPARE(MpvClient::videoCropSpec(1000, 1000, 10, 0, 0, 5),
                 QStringLiteral("900x950+100+0"));
    }

    void unknownVideoSizeProducesNoSpec()
    {
        // 音频文件或不支持的片源：宽高为 0 时不能下发，否则 mpv 会拿 0×0 去裁。
        QCOMPARE(MpvClient::videoCropSpec(0, 0, 10, 10, 10, 10), QString());
        QCOMPARE(MpvClient::videoCropSpec(1920, 0, 0, 10, 0, 0), QString());
    }

    void percentsAreClampedToZeroToForty()
    {
        // 负值按 0、超过 40 按 40：手改配置文件写进 -5 / 99 也不该裁穿。
        QCOMPARE(MpvClient::videoCropSpec(1000, 1000, -5, 0, 0, 0), QString());
        QCOMPARE(MpvClient::videoCropSpec(1000, 1000, 99, 99, 99, 99),
                 QStringLiteral("200x200+400+400"));
    }

    void overCropIsRejectedInsteadOfZeroSized()
    {
        // 30px 宽再左右各裁 40%：只剩 6px，低于 16px 下限，宁可不裁也不给一个 6px 的画面。
        QCOMPARE(MpvClient::videoCropSpec(30, 30, 40, 0, 40, 0), QString());
    }

    // ---- 调节进度的 OSD 图标方向（T-112）----

    void seekOsdIconFollowsDirection()
    {
        // 往更早的时间走是后退箭头，往右是前进箭头；拖进度条松手两个方向都会出现。
        QCOMPARE(WindowController::seekOsdIcon(30.0, 10.0), QStringLiteral("seek-back.svg"));
        QCOMPARE(WindowController::seekOsdIcon(10.0, 30.0), QStringLiteral("seek-forward.svg"));
        // 0.2s 死区：拖回原处、或手指抖一下的 ±0.2s 不算往回，图标不能在两个之间来回跳。
        QCOMPARE(WindowController::seekOsdIcon(30.0, 29.9), QStringLiteral("seek-forward.svg"));
        QCOMPARE(WindowController::seekOsdIcon(30.0, 30.0), QStringLiteral("seek-forward.svg"));
        QCOMPARE(WindowController::seekOsdIcon(30.0, 29.7), QStringLiteral("seek-back.svg"));
        // 跳到片头（目标被夹到 0）从任何非零位置出发都是后退。
        QCOMPARE(WindowController::seekOsdIcon(0.5, 0.0), QStringLiteral("seek-back.svg"));
    }

    // ---- 进度条缩略图（T-113）----

    void seekThumbBucketFloorsToSecond()
    {
        // 桶号与气泡里的 mm:ss 一致：向下取整；负数/0 都归 0 秒。
        QCOMPARE(SeekThumbService::bucketFor(-3.0), 0);
        QCOMPARE(SeekThumbService::bucketFor(0.0), 0);
        QCOMPARE(SeekThumbService::bucketFor(0.999), 0);
        QCOMPARE(SeekThumbService::bucketFor(29.999), 29);
        QCOMPARE(SeekThumbService::bucketFor(30.0), 30);
    }

    void seekThumbTierPixelWidths()
    {
        // 出图像素宽 = 逻辑档位宽的 2 倍：小 240 / 中 360 / 大 480 / 特大 640；未知档位按中档。
        QCOMPARE(SeekThumbService::pixelWidthForTier(QStringLiteral("small")), 480);
        QCOMPARE(SeekThumbService::pixelWidthForTier(QStringLiteral("medium")), 720);
        QCOMPARE(SeekThumbService::pixelWidthForTier(QStringLiteral("large")), 960);
        QCOMPARE(SeekThumbService::pixelWidthForTier(QStringLiteral("xlarge")), 1280);
        QCOMPARE(SeekThumbService::pixelWidthForTier(QStringLiteral("huge")), 720);
    }

    void seekThumbCacheKeyedByFile()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppPaths::setConfigDirOverride(dir.path());
        const QString a = SeekThumbService::cacheDir(QStringLiteral("/movies/a.mp4"));
        const QString b = SeekThumbService::cacheDir(QStringLiteral("/movies/b.mp4"));
        const QString aAgain = SeekThumbService::cacheDir(QStringLiteral("/movies/a.mp4"));
        AppPaths::setConfigDirOverride(QString());
        // 每部片子一个目录（sha1 40 位）：换片不串图，也不互相顶掉；同一路径永远同一目录。
        QVERIFY(a != b);
        QVERIFY(a.startsWith(QDir(dir.path()).absoluteFilePath(QStringLiteral("seek-thumbs"))));
        QCOMPARE(QFileInfo(a).fileName().size(), 40);
        QCOMPARE(aAgain, a);
    }

    void seekThumbPruneKeepsNewest()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString sub = dir.path() + QStringLiteral("/pic");
        QVERIFY(QDir().mkpath(sub));
        const QDateTime now = QDateTime::currentDateTime();
        const QStringList names = {QStringLiteral("old.jpg"), QStringLiteral("mid.jpg"),
                                   QStringLiteral("new.jpg")};
        for (int i = 0; i < names.size(); ++i) {
            QFile file(sub + QLatin1Char('/') + names[i]);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(QByteArray(100, 'x'));
            file.close();
            file.open(QIODevice::ReadWrite);
            file.setFileTime(now.addSecs(-3600 * (names.size() - i)), QFileDevice::FileModificationTime);
            file.close();
        }
        // 上限 250：三张 100 字节只能留两张，最旧的那张必须被删掉。
        QCOMPARE(SeekThumbService::pruneCache(dir.path(), 250), 1);
        QVERIFY(!QFileInfo::exists(sub + QStringLiteral("/old.jpg")));
        QVERIFY(QFileInfo::exists(sub + QStringLiteral("/mid.jpg")));
        QVERIFY(QFileInfo::exists(sub + QStringLiteral("/new.jpg")));
        // 没超上限时一个不动。
        QCOMPARE(SeekThumbService::pruneCache(dir.path(), 1000), 0);
        QVERIFY(QFileInfo::exists(sub + QStringLiteral("/mid.jpg")));
    }

    void seekThumbGeneratesFromRealSample()
    {
        // 真实截帧集成测：要一个本地样片，CI 没给就跳过（判据靠 --ui-capture 与探针读数兜）。
        const QString sample = qEnvironmentVariable("PALUNE_SEEKTHUMB_SAMPLE");
        if (sample.isEmpty() || !QFileInfo::exists(sample))
            QSKIP("未给 PALUNE_SEEKTHUMB_SAMPLE（真实样片），跳过截帧集成测");
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        AppPaths::setConfigDirOverride(dir.path());
        SeekThumbService service;
        QSignalSpy spy(&service, &SeekThumbService::thumbReady);
        // 30.4 秒落第 30 秒桶；小档出图宽 480（原中档）；没命中缓存时同步回空串。
        QCOMPARE(service.thumbFor(sample, 30.4, QStringLiteral("small")), QString());
        QVERIFY2(spy.wait(8000), "8 秒内没有产出缩略图");
        QCOMPARE(spy.first().at(1).toInt(), 30);
        const QString url = spy.first().at(0).toString();
        const QString file = QUrl(url).toLocalFile();
        QVERIFY(QFileInfo::exists(file));
        const QImage image(file);
        QVERIFY(!image.isNull());
        QCOMPARE(image.width(), 480);
        QVERIFY(qAbs(image.height() - 270) <= 2);
        // 同一桶第二次同步命中缓存，地址一致、不再走后台。
        QCOMPARE(service.thumbFor(sample, 30.1, QStringLiteral("small")), url);
        // 特大档 1280 另出一张，不与小档同文件。
        QCOMPARE(service.thumbFor(sample, 30.4, QStringLiteral("xlarge")), QString());
        QVERIFY2(spy.wait(8000), "特大档没产出缩略图");
        const QString xlargeUrl = spy.last().at(0).toString();
        QVERIFY(xlargeUrl != url);
        const QImage xlarge(QUrl(xlargeUrl).toLocalFile());
        QVERIFY(!xlarge.isNull());
        QCOMPARE(xlarge.width(), 1280);
        AppPaths::setConfigDirOverride(QString());
    }
};

QTEST_GUILESS_MAIN(TestPlaybackPolish)
#include "tst_playback_polish.moc"