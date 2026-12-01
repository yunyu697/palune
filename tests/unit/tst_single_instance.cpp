#include <QtTest>

#include <QCoreApplication>
#include <QDir>
#include <QProcess>
#include <QSignalSpy>
#include <QUuid>

#include "app/SingleInstance.h"

using namespace palune;

class TestSingleInstance : public QObject
{
    Q_OBJECT

private:
    static QString uniqueKey()
    {
        return SingleInstanceGuard::keyForConfigDir(
            QDir::tempPath() + QStringLiteral("/palune-tst-")
            + QUuid::createUuid().toString(QUuid::WithoutBraces));
    }

    // 第二个实例由子进程扮演：同一进程内客户端阻塞等回执会卡住主实例的事件循环。
    static QProcess *startForwarder(const QString &key, const QString &payload)
    {
        auto *child = new QProcess;
        child->start(QCoreApplication::applicationFilePath(),
                     {QStringLiteral("--forward"), key, payload});
        return child;
    }

private slots:
    void keyIsStableAndIsolated();
    void secondGuardCannotTakeTheKey();
    void forwardedPayloadReachesPrimary();
    void emptyPayloadOnlyActivates();
};

void TestSingleInstance::keyIsStableAndIsolated()
{
    const QString one = SingleInstanceGuard::keyForConfigDir(QStringLiteral("C:/cfg/one"));
    QCOMPARE(one, SingleInstanceGuard::keyForConfigDir(QStringLiteral("C:/cfg/one")));
    QVERIFY(one != SingleInstanceGuard::keyForConfigDir(QStringLiteral("C:/cfg/two")));
    QVERIFY(one.startsWith(QStringLiteral("palune-instance-")));
}

void TestSingleInstance::secondGuardCannotTakeTheKey()
{
    const QString key = uniqueKey();
    SingleInstanceGuard primary;
    QVERIFY(primary.tryListen(key));

    SingleInstanceGuard secondary;
    QVERIFY(!secondary.tryListen(key));
}

void TestSingleInstance::forwardedPayloadReachesPrimary()
{
    const QString key = uniqueKey();
    SingleInstanceGuard primary;
    QVERIFY(primary.tryListen(key));
    QSignalSpy spy(&primary, &SingleInstanceGuard::openRequested);

    QScopedPointer<QProcess> child(startForwarder(key, QStringLiteral("D:/media/second.mp4")));
    QVERIFY(child->waitForStarted(5000));
    // QTRY 会泵事件循环，主实例才能 accept 并读走子进程写入的载荷。
    QTRY_VERIFY_WITH_TIMEOUT(child->state() == QProcess::NotRunning, 8000);
    QCOMPARE(child->exitCode(), 0);

    QTRY_COMPARE_WITH_TIMEOUT(spy.count(), 1, 3000);
    QCOMPARE(spy.at(0).at(0).toString(), QStringLiteral("D:/media/second.mp4"));
}

void TestSingleInstance::emptyPayloadOnlyActivates()
{
    const QString key = uniqueKey();
    SingleInstanceGuard primary;
    QVERIFY(primary.tryListen(key));
    QSignalSpy spy(&primary, &SingleInstanceGuard::openRequested);

    QScopedPointer<QProcess> child(startForwarder(key, QString()));
    QVERIFY(child->waitForStarted(5000));
    QTRY_VERIFY_WITH_TIMEOUT(child->state() == QProcess::NotRunning, 8000);
    QCOMPARE(child->exitCode(), 0);

    // 空载荷只表示「把已有窗口带到前面」，不应触发打开文件。
    QTest::qWait(400);
    QCOMPARE(spy.count(), 0);
}

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    // 子进程模式：只把载荷转发给主实例，用退出码报告是否送达。
    if (argc >= 4 && QString::fromLocal8Bit(argv[1]) == QLatin1String("--forward")) {
        const bool delivered = SingleInstanceGuard::forward(
            QString::fromLocal8Bit(argv[2]), QString::fromLocal8Bit(argv[3]), 4000);
        return delivered ? 0 : 1;
    }
    TestSingleInstance test;
    return QTest::qExec(&test, argc, argv);
}

#include "tst_single_instance.moc"
