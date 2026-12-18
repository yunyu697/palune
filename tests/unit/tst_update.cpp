#include <QtTest>

#include <QVariantMap>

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
};

QTEST_GUILESS_MAIN(TstUpdate)
#include "tst_update.moc"