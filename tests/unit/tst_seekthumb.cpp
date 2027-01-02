// 进度条缩略图：后台单线程取帧、落盘缓存与移动方向预热的回归。
// 需要真实样片才跑：设 PALUNE_THUMB_SAMPLE 指向视频文件；未设则跳过。
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include "core/AppPaths.h"
#include "mpv/SeekThumbService.h"

using namespace palune;

class TestSeekThumb : public QObject
{
    Q_OBJECT

private slots:
    void coldThenPrefetchForwardAndReverse()
    {
        const QString sample = qEnvironmentVariable("PALUNE_THUMB_SAMPLE");
        if (sample.isEmpty() || !QFileInfo::exists(sample))
            QSKIP("PALUNE_THUMB_SAMPLE 未指向可读样片，跳过缩略图实测");

        QTemporaryDir cfg;
        QVERIFY(cfg.isValid());
        AppPaths::setConfigDirOverride(cfg.path());
        SeekThumbService service;
        QSignalSpy ready(&service, &SeekThumbService::thumbReady);

        // 0) 文件打开后的提前载片：800ms 后后台把片载好，不产生缩略图信号。
        service.prepare(sample);
        QTest::qWait(900);
        QCOMPARE(ready.count(), 0);

        // 1) 冷请求：没有缓存，必须后台解码并出图。
        QElapsedTimer clock;
        clock.start();
        QVERIFY(service.thumbFor(sample, 3.0, QStringLiteral("medium"), 12.0).isEmpty());
        QVERIFY2(ready.wait(4000), "冷请求 4 秒内没有出缩略图");
        const qint64 coldMs = clock.elapsed();
        QCOMPARE(ready.first().at(1).toInt(), 3);

        // 2) 首张出图后后台沿正向预热 4/5/6；等 4 落盘再问 4，应立即命中缓存。
        auto waitBucket = [&ready](int bucket, int timeoutMs) {
            QElapsedTimer t;
            t.start();
            while (t.elapsed() < timeoutMs) {
                for (int i = 0; i < ready.count(); ++i) {
                    if (ready.at(i).at(1).toInt() == bucket)
                        return true;
                }
                QTest::qWait(10);
            }
            return false;
        };
        QVERIFY2(waitBucket(4, 4000), "正向预热未出第 4 秒");
        clock.restart();
        const QString hit = service.thumbFor(sample, 4.0, QStringLiteral("medium"), 12.0);
        const qint64 hitMs = clock.elapsed();
        QVERIFY2(!hit.isEmpty(), "正向相邻格没有命中预热缓存");
        QVERIFY(QFileInfo::exists(QUrl(hit).toLocalFile()));
        QVERIFY2(hitMs < 20, qPrintable(QStringLiteral("缓存命中耗时 %1ms").arg(hitMs)));

        // 3) 反向跳到 2：冷取一次后应沿 -1 预热 1，等 1 出图后再问 1 立即命中。
        QVERIFY(service.thumbFor(sample, 2.0, QStringLiteral("medium"), 12.0).isEmpty());
        QVERIFY2(waitBucket(2, 4000), "反向冷取未出第 2 秒");
        QVERIFY2(waitBucket(1, 4000), "反向预热未出第 1 秒");
        QVERIFY(!service.thumbFor(sample, 1.0, QStringLiteral("medium"), 12.0).isEmpty());

        qInfo().noquote() << QStringLiteral("thumb cold=%1ms cacheHit=%2ms").arg(coldMs).arg(hitMs);
        QVERIFY2(coldMs < 600, qPrintable(QStringLiteral("冷取缩略图耗时 %1ms").arg(coldMs)));
        AppPaths::setConfigDirOverride(QString());
    }
};

QTEST_GUILESS_MAIN(TestSeekThumb)
#include "tst_seekthumb.moc"
