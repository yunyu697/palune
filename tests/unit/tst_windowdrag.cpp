// 非控件区拖窗阈值判据（T-102）。
//
// 为什么要有它：拖窗必须等移动超过系统阈值才切进 startSystemMove，
// 否则视频区单击播放/暂停、双击全屏、右键菜单都会被系统移动循环吞掉；
// 但一旦位移够了，又必须立刻进系统移动且不能重复进入、全屏下不能误拖。
// 判定源与 QML 共用 qml/components/WindowDrag.js，不抄第二份。
#include <QtTest>
#include <QFile>
#include <QGuiApplication>
#include <QJSEngine>
#include <QJSValue>

class TestWindowDrag : public QObject
{
    Q_OBJECT

private:
    bool shouldBegin(bool armed, bool pressed, bool started, bool fullscreen,
                     double x, double y, double pressX, double pressY, double threshold)
    {
        return m_should.call({ QJSValue(armed), QJSValue(pressed), QJSValue(started),
                               QJSValue(fullscreen), QJSValue(x), QJSValue(y),
                               QJSValue(pressX), QJSValue(pressY), QJSValue(threshold) }).toBool();
    }

    QJSEngine m_engine;
    QJSValue m_should;

private slots:
    void initTestCase()
    {
        QFile file(QStringLiteral(PALUNE_SOURCE_DIR "/qml/components/WindowDrag.js"));
        QVERIFY2(file.open(QIODevice::ReadOnly), "WindowDrag.js 必须存在且可读");
        QString text = QString::fromUtf8(file.readAll());
        const int lineEnd = text.indexOf('\n');
        if (text.startsWith(QStringLiteral(".pragma")) && lineEnd > 0)
            text.remove(0, lineEnd + 1);
        const QJSValue result = m_engine.evaluate(text, QStringLiteral("WindowDrag.js"));
        QVERIFY2(!result.isError(), qPrintable(result.toString()));
        m_should = m_engine.globalObject().property(QStringLiteral("shouldBegin"));
        QVERIFY(m_should.isCallable());
    }

    // 只有左键按下才武装：右键/侧键移动绝不能拖窗。
    void wrongButtonDoesNotDrag()
    {
        QCOMPARE(shouldBegin(false, true, false, false, 50, 0, 0, 0, 6), false);
    }

    // 未松手前，位移没到系统阈值仍保持原点击语义。
    void underThresholdKeepsClick()
    {
        QCOMPARE(shouldBegin(true, true, false, false, 5, 5, 0, 0, 6), false);
    }

    // 达到阈值立即进入系统移动（横/纵任一轴，含负方向）。
    void thresholdStartsDrag()
    {
        QCOMPARE(shouldBegin(true, true, false, false, 6, 0, 0, 0, 6), true);
        QCOMPARE(shouldBegin(true, true, false, false, 0, -6, 0, 0, 6), true);
    }

    // 按最大轴距离判定（与 Windows 拖动矩形一致）：对角 5,5 未到 6。
    void diagonalUsesAxisDistance()
    {
        QCOMPARE(shouldBegin(true, true, false, false, 5, 5, 0, 0, 6), false);
        QCOMPARE(shouldBegin(true, true, false, false, 6, 6, 0, 0, 6), true);
    }

    // 已经在移动中不能重复发 startSystemMove，松手/全屏也不能再触发。
    void onceStartedOrReleasedOrFullscreenStaysOff()
    {
        QCOMPARE(shouldBegin(true, true, true, false, 100, 0, 0, 0, 6), false);
        QCOMPARE(shouldBegin(true, false, false, false, 100, 0, 0, 0, 6), false);
        QCOMPARE(shouldBegin(true, true, false, true, 100, 0, 0, 0, 6), false);
    }

    // 阈值异常时回落 6，而不是变成「动 1px 就拖」。
    void invalidThresholdFallsBack()
    {
        QCOMPARE(shouldBegin(true, true, false, false, 5, 0, 0, 0, 0), false);
        QCOMPARE(shouldBegin(true, true, false, false, 6, 0, 0, 0, 0), true);
    }
};

// 理由同 tst_docklayout：纯计算用例，无头 Linux 上换成 offscreen，
// 免得「机器没有屏幕」被算成「判据失败」。
int main(int argc, char *argv[])
{
#if defined(Q_OS_LINUX)
    if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")
        && qEnvironmentVariableIsEmpty("DISPLAY")
        && qEnvironmentVariableIsEmpty("WAYLAND_DISPLAY")) {
        qputenv("QT_QPA_PLATFORM", QByteArrayLiteral("offscreen"));
    }
#endif
    QGuiApplication app(argc, argv);
    TestWindowDrag tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}
#include "tst_windowdrag.moc"
