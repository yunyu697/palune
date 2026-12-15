#include <QtTest>

#include "update/Version.h"

using namespace palune;

class TestVersion : public QObject
{
    Q_OBJECT

private slots:
    void parsesDevVersion()
    {
        QString error;
        const Version v = Version::parse(QStringLiteral("1.0.0-alpha1"), &error);
        QVERIFY2(v.valid, qPrintable(error));
        QCOMPARE(v.stage, VersionStage::Alpha);
        QCOMPARE(v.stageNumber, 1);
        QCOMPARE(v.toString(), QStringLiteral("1.0.0-alpha1"));
    }

    void acceptsAlpha10()
    {
        QString error;
        const Version v = Version::parse(QStringLiteral("1.0.0-alpha10"), &error);
        QVERIFY2(v.valid, qPrintable(error));
        QVERIFY2(validateVersionRule(v, &error), qPrintable(error));
    }

    void rejectsAlpha11()
    {
        QString error;
        Version::parse(QStringLiteral("1.0.0-alpha11"), &error);
        QVERIFY(!error.isEmpty());
    }

    void rejectsSegment11()
    {
        QString error;
        Version::parse(QStringLiteral("1.11.0-alpha1"), &error);
        QVERIFY(!error.isEmpty());
        Version::parse(QStringLiteral("1.0.11-alpha1"), &error);
        QVERIFY(!error.isEmpty());
    }

    void acceptsRelease()
    {
        QString error;
        const Version v = Version::parse(QStringLiteral("1.0.0"), &error);
        QVERIFY2(v.valid, qPrintable(error));
        QVERIFY2(validateVersionRule(v, &error), qPrintable(error));
        QVERIFY(!v.isPrerelease());
    }

    // 正式版不限于 1.0.0：补丁版、次版本、主版本都必须是合法清单版本。
    void acceptsFormalPatchesAndMinors()
    {
        for (const char *text : {"1.0.1", "1.0.10", "1.1.0", "2.0.0", "0.9.9"}) {
            QString error;
            const Version v = Version::parse(QString::fromLatin1(text), &error);
            QVERIFY2(v.valid, qPrintable(QStringLiteral("%1 解析失败：%2")
                                             .arg(QString::fromLatin1(text), error)));
            QVERIFY2(validateVersionRule(v, &error),
                     qPrintable(QStringLiteral("%1 规则校验失败：%2")
                                    .arg(QString::fromLatin1(text), error)));
        }
    }

    void parsesRcAndBeta()
    {
        QString error;
        const Version rc = Version::parse(QStringLiteral("1.0.0-RC5"), &error);
        QVERIFY2(rc.valid, qPrintable(error));
        QCOMPARE(rc.stage, VersionStage::Rc);
        QCOMPARE(rc.stageNumber, 5);
        QCOMPARE(rc.toString(), QStringLiteral("1.0.0-RC5"));

        const Version rcLower = Version::parse(QStringLiteral("1.0.0-rc12"), &error);
        QVERIFY2(rcLower.valid, qPrintable(error));
        QCOMPARE(rcLower.stage, VersionStage::Rc);
        QCOMPARE(rcLower.stageNumber, 12);
        QCOMPARE(rcLower.toString(), QStringLiteral("1.0.0-RC12"));

        const Version beta = Version::parse(QStringLiteral("1.0.1-beta3"), &error);
        QVERIFY2(beta.valid, qPrintable(error));
        QCOMPARE(beta.stage, VersionStage::Beta);
        QCOMPARE(beta.stageNumber, 3);
    }

    void ordersStageProgression()
    {
        const Version a1 = Version::parse(QStringLiteral("1.0.0-alpha1"));
        const Version a10 = Version::parse(QStringLiteral("1.0.0-alpha10"));
        const Version b1 = Version::parse(QStringLiteral("1.0.0-beta1"));
        const Version rc1 = Version::parse(QStringLiteral("1.0.0-RC1"));
        const Version rc11 = Version::parse(QStringLiteral("1.0.0-RC11"));
        const Version release = Version::parse(QStringLiteral("1.0.0"));
        const Version patch = Version::parse(QStringLiteral("1.0.1"));
        QVERIFY(a1 < a10);
        QVERIFY(a10 < b1);
        QVERIFY(b1 < rc1);
        QVERIFY(rc1 < rc11);
        QVERIFY(rc11 < release);
        QVERIFY(release < patch);
    }

    void rejectsGarbage()
    {
        QString error;
        Version::parse(QStringLiteral("1.0.0-alpha0"), &error);
        QVERIFY(!error.isEmpty());
        Version::parse(QStringLiteral("v1.0.0"), &error);
        QVERIFY(!error.isEmpty());
        Version::parse(QStringLiteral("1.0.0-RC"), &error);
        QVERIFY(!error.isEmpty());
        Version::parse(QStringLiteral("1.0"), &error);
        QVERIFY(!error.isEmpty());
    }
};

QTEST_APPLESS_MAIN(TestVersion)
#include "tst_version.moc"