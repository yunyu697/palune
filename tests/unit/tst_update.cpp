#include <QtTest>

#include <QVariantMap>

#include "update/UpdateCrypto.h"
#include "update/UpdateService.h"

using namespace palune;

// 更新通道回归：界面上选中的通道，必须就是真正发起下载的那个地址。
// 历史缺陷：selectedArtifactUrl() 只按「清单镜像下标」反推，GitHub 加速前缀
// 那些排在清单镜像之后的通道一律回落到 directUrl，界面上选了加速通道实际仍在直连。
class TstUpdate : public QObject
{
    Q_OBJECT

private slots:
    void selectedChannelIsDownloadChannel()
    {
        UpdateService service;
        service.setDemoState(QStringLiteral("mirrors"));

        const QVariantList mirrors = service.mirrors();
        QVERIFY2(mirrors.size() >= 2, "通道表至少要有直连与一条加速通道");
        QCOMPARE(service.mirrorIndex(), 0);

        for (int i = 0; i < mirrors.size(); ++i) {
            service.selectMirror(i);
            QCOMPARE(service.mirrorIndex(), i);
            const QString expected = mirrors.at(i).toMap().value(QStringLiteral("url")).toString();
            QCOMPARE(service.downloadUrl(), expected);
        }
    }

    void directChannelComesFirst()
    {
        UpdateService service;
        service.setDemoState(QStringLiteral("mirrors"));

        const QVariantList mirrors = service.mirrors();
        QVERIFY(!mirrors.isEmpty());
        QVERIFY2(mirrors.first().toMap().value(QStringLiteral("direct")).toBool(),
                 "首个通道必须是直连（官方源）");
        for (int i = 1; i < mirrors.size(); ++i)
            QVERIFY2(!mirrors.at(i).toMap().value(QStringLiteral("direct")).toBool(),
                     "直连只允许出现一次");
    }

    // 代理通道的地址必须是「前缀 + 原始 GitHub URL」，不能是别的拼法。
    void proxyChannelsKeepOriginalGithubUrl()
    {
        UpdateService service;
        service.setDemoState(QStringLiteral("mirrors"));

        int proxies = 0;
        for (const QVariant &entry : service.mirrors()) {
            const QVariantMap map = entry.toMap();
            const QString url = map.value(QStringLiteral("url")).toString();
            if (map.value(QStringLiteral("direct")).toBool())
                continue;
            if (!url.contains(QStringLiteral("github.com")))
                continue;
            ++proxies;
            const int at = url.indexOf(QStringLiteral("https://github.com/"));
            QVERIFY2(at > 0, qPrintable(QStringLiteral("代理通道缺原始地址：%1").arg(url)));
            QVERIFY2(url.endsWith(QStringLiteral(".exe")), qPrintable(url));
        }
        QVERIFY2(proxies >= 4, "加速通道数量少于预期，镜像表被削减了");
    }

    // 公钥文件：注释、空行、一行多把、重复项、脏条目都要按预期处理。
    void publicKeyFileParsing()
    {
        const QString content = QStringLiteral(
            "# 线上主密钥\n"
            "d04ab232742bb4ab3a1368bd4615e4e6d0224ab71a016baf8520a332c9778737\n"
            "\n"
            "  # 备用密钥（轮换期）\n"
            "a09aa5f47a6759802ff955f8dc2d2a14a5c99d23be97f864127ff9383455a4f0\n"
            "d04ab232742bb4ab3a1368bd4615e4e6d0224ab71a016baf8520a332c9778737\n"
            "zzzz\n");
        QString error;
        const QList<QByteArray> keys = UpdateCrypto::parsePublicKeys(content, &error);
        QCOMPARE(keys.size(), 2); // 重复项去掉、脏行跳过
        QCOMPARE(keys.at(0).toHex(), QByteArray("d04ab232742bb4ab3a1368bd4615e4e6d0224ab71a016baf8520a332c9778737"));
        QCOMPARE(keys.at(1).toHex(), QByteArray("a09aa5f47a6759802ff955f8dc2d2a14a5c99d23be97f864127ff9383455a4f0"));
        QVERIFY2(error.contains(QStringLiteral("已跳过")), qPrintable(error));

        // 一行多把（逗号/空格分隔）也要认。
        const QList<QByteArray> inlineKeys = UpdateCrypto::parsePublicKeys(
            QStringLiteral("d04ab232742bb4ab3a1368bd4615e4e6d0224ab71a016baf8520a332c9778737,"
                           "a09aa5f47a6759802ff955f8dc2d2a14a5c99d23be97f864127ff9383455a4f0"),
            nullptr);
        QCOMPARE(inlineKeys.size(), 2);

        // 全部是脏行：返回空，调用方据此报「公钥不可用」。
        QVERIFY(UpdateCrypto::parsePublicKeys(QStringLiteral("not-a-key\n# 只有注释"), nullptr).isEmpty());
    }

    // 更新通道必须指向真正存在的清单：beta 走固定指针 update-rc，
    // 不能拼一个 releases/latest 下必然 404 的 latest-beta.json。
    void channelSwitchesBetweenStableAndBetaFeeds()
    {
        UpdateService service;
        QCOMPARE(service.channel(), QStringLiteral("stable"));
        QCOMPARE(service.feedUrl().toString(),
                 QStringLiteral("https://github.com/yunyu697/palune/releases/latest/download/latest.json"));

        service.setChannel(QStringLiteral("beta"));
        QCOMPARE(service.channel(), QStringLiteral("beta"));
        QCOMPARE(service.feedUrl().toString(),
                 QStringLiteral("https://github.com/yunyu697/palune/releases/download/update-rc/latest.json"));

        service.setChannel(QStringLiteral("stable"));
        QCOMPARE(service.channel(), QStringLiteral("stable"));
        QCOMPARE(service.feedUrl().toString(),
                 QStringLiteral("https://github.com/yunyu697/palune/releases/latest/download/latest.json"));
    }

    void customFeedIgnoresChannelRewrite()
    {
        UpdateService service;
        const QUrl custom(QStringLiteral("http://127.0.0.1:9/latest.json"));
        service.setFeedUrl(custom);
        service.setChannel(QStringLiteral("beta"));
        QCOMPARE(service.channel(), QStringLiteral("beta"));
        QCOMPARE(service.feedUrl(), custom);
        service.setChannel(QStringLiteral("stable"));
        QCOMPARE(service.channel(), QStringLiteral("stable"));
        QCOMPARE(service.feedUrl(), custom);
    }

    // 多公钥校验：签名由「第二把」签发也必须能过；都不匹配时报出尝试次数。
    void anyKeyVerifiesRotatedSignature()
    {
        const QByteArray message = QByteArray::fromHex("70616c756e652d6d756c74696b65792d746573742d766563746f72");
        const QByteArray sig = QByteArray(
            "x7lBl+BsJIHjDVvz3V23jO9Ns5oezOq9New6hta3IS0X1SxogxvIK3X3hmPDQEq1V7Gx62UVK1XlBfvPJk9DDA==");
        const QByteArray keyA =
            QByteArray::fromHex("d04ab232742bb4ab3a1368bd4615e4e6d0224ab71a016baf8520a332c9778737");
        const QByteArray keyB =
            QByteArray::fromHex("a09aa5f47a6759802ff955f8dc2d2a14a5c99d23be97f864127ff9383455a4f0");

        QString error;
        // 单把旧钥：验不过（这是换钥时必须暴露的失败）。
        QVERIFY(!UpdateCrypto::verifyEd25519Base64Any(message, sig, {keyA}, &error));
        QVERIFY(!error.isEmpty());
        // 两把一起：第二把命中即通过。
        QVERIFY2(UpdateCrypto::verifyEd25519Base64Any(message, sig, {keyA, keyB}, &error),
                 qPrintable(error));
        // 顺序无关。
        QVERIFY(UpdateCrypto::verifyEd25519Base64Any(message, sig, {keyB, keyA}, nullptr));
        // 全都不是：错误里要写明试了几把，方便对着日志排。
        error.clear();
        QVERIFY(!UpdateCrypto::verifyEd25519Base64Any(
            message, sig,
            {QByteArray(32, '\x11'), QByteArray(32, '\x22')}, &error));
        QVERIFY2(error.contains(QStringLiteral("2")), qPrintable(error));
        // 空签名/空密钥表：直接拒绝，不许当成「无需校验」。
        QVERIFY(!UpdateCrypto::verifyEd25519Base64Any(message, QByteArray(), {keyA}, nullptr));
        QVERIFY(!UpdateCrypto::verifyEd25519Base64Any(message, sig, {}, nullptr));
    }
};

QTEST_GUILESS_MAIN(TstUpdate)
#include "tst_update.moc"