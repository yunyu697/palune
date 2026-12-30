// 「松手之后进度条该显示哪里」这条判据的回归测试。
//
// 为什么要有它：T-103 的现象是「拖进度条不跟手，总会卡一下」，但它不是渲染卡顿，
// 也不是 seek 太慢——是**松手瞬间换了数据源**。拖动时显示拖动比例，松手那一刻把
// 拖动比例清零、立刻回到播放器的 `position`，而 mpv 的 `position` 要等它解码到
// 目标帧才变。于是滑块先弹回旧位置、等 seek 完成再跳到新位置，一次拖动读起来
// 就是「卡一下」。这类缺陷截图拍不到（两个状态都在几十毫秒里）、走查脚本也报不出
// （它只抓稳定态），只能把「这一帧该用谁的数」这件事本身钉在单测里。
//
// 判据源是 qml/components/SeekScrub.js（QML 与单测共用同一份逻辑，不抄第二份）。
#include <QtTest>
#include <QFile>
#include <QGuiApplication>
#include <QJSEngine>
#include <QJSValue>

class TestSeekScrub : public QObject
{
    Q_OBJECT

    using real = double;

private:
    static QString source(const QString &relative)
    {
        QFile file(QStringLiteral(PALUNE_SOURCE_DIR "/qml/") + relative);
        if (!file.open(QIODevice::ReadOnly))
            return QString();
        QString text = QString::fromUtf8(file.readAll());
        const int lineEnd = text.indexOf('\n');
        if (text.startsWith(QStringLiteral(".pragma")) && lineEnd > 0)
            text.remove(0, lineEnd + 1);
        return text;
    }

    // frame(dragRatio, pendingRatio, pendingAt, nowMs, position, duration)
    QJSValue frame(real drag, real pending, real pendingAt, real now, real pos, real dur)
    {
        return m_frame.call({ QJSValue(drag), QJSValue(pending), QJSValue(pendingAt),
                              QJSValue(now), QJSValue(pos), QJSValue(dur) });
    }

    bool settled(real pending, real pendingAt, real now, real pos, real dur)
    {
        return m_settled.call({ QJSValue(pending), QJSValue(pendingAt),
                                QJSValue(now), QJSValue(pos), QJSValue(dur) }).toBool();
    }

    QJSEngine m_engine;
    QJSValue m_frame;
    QJSValue m_settled;

private slots:
    void initTestCase()
    {
        const QString text = source(QStringLiteral("components/SeekScrub.js"));
        QVERIFY2(!text.isEmpty(), "SeekScrub.js 必须存在且可读");
        const QJSValue result = m_engine.evaluate(text, QStringLiteral("SeekScrub.js"));
        QVERIFY2(!result.isError(), qPrintable(result.toString()));
        m_frame = m_engine.globalObject().property(QStringLiteral("frame"));
        m_settled = m_engine.globalObject().property(QStringLiteral("settled"));
        QVERIFY(m_frame.isCallable());
        QVERIFY(m_settled.isCallable());
    }

    // 没有时长（空态、直播）时不能除零，也不能显示落点。
    void noDurationShowsZero()
    {
        const QJSValue f = frame(-1, 0.5, 1000, 1000, 0, 0);
        QCOMPARE(f.property(QStringLiteral("ratio")).toNumber(), 0.0);
        QCOMPARE(f.property(QStringLiteral("time")).toNumber(), 0.0);
        QCOMPARE(f.property(QStringLiteral("pending")).toBool(), false);
    }

    // 拖动中：显示拖动比例，与播放器读数无关（这是拖动跟手的前提）。
    void draggingIgnoresPosition()
    {
        const QJSValue f = frame(0.8, -1, 0, 1000, 10, 100);
        QCOMPARE(f.property(QStringLiteral("ratio")).toNumber(), 0.8);
        QCOMPARE(f.property(QStringLiteral("time")).toNumber(), 80.0);
        QCOMPARE(f.property(QStringLiteral("pending")).toBool(), false);
    }

    // 拖动中即使还挂着上一次的落点，也以拖动为准（连拖不会被旧落点拽住）。
    void draggingBeatsStalePending()
    {
        const QJSValue f = frame(0.2, 0.9, 1000, 1100, 10, 100);
        QCOMPARE(f.property(QStringLiteral("ratio")).toNumber(), 0.2);
        QCOMPARE(f.property(QStringLiteral("pending")).toBool(), false);
    }

    // 核心回归：刚松手、播放器还没到位时，必须显示**落点**，而不是旧位置。
    // 改法前这里返回的是 0.1（旧 position），滑块会先弹回去。
    void releasedKeepsTargetUntilPlayerArrives()
    {
        const QJSValue f = frame(-1, 0.7, 1000, 1030, 10, 100);
        QCOMPARE(f.property(QStringLiteral("ratio")).toNumber(), 0.7);
        QCOMPARE(f.property(QStringLiteral("time")).toNumber(), 70.0);
        QCOMPARE(f.property(QStringLiteral("pending")).toBool(), true);
    }

    // position 追上来（容差内）就交还实时值，不能一直挂着落点。
    void settlesWhenPositionArrives()
    {
        QVERIFY(!settled(0.7, 1000, 1200, 10, 100));   // 差 60 秒，还没到
        QVERIFY(settled(0.7, 1000, 1200, 69.8, 100));  // 差 0.2 秒，到位
        const QJSValue f = frame(-1, 0.7, 1000, 1200, 69.8, 100);
        QCOMPARE(f.property(QStringLiteral("pending")).toBool(), false);
        QCOMPARE(f.property(QStringLiteral("ratio")).toNumber(), 0.698);
    }

    // 长 GOP / 卡顿导致迟迟不到位时超时兜底：超过 4 秒一律交还实时位置，
    // 否则进度条会一直停在落点上、看起来像"卡死在那里"。
    void timesOutInsteadOfHanging()
    {
        QVERIFY(!settled(0.7, 1000, 4000, 10, 100));   // 3.0 秒，还在等
        QVERIFY(settled(0.7, 1000, 5100, 10, 100));    // 4.1 秒，超时
        const QJSValue f = frame(-1, 0.7, 1000, 5100, 10, 100);
        QCOMPARE(f.property(QStringLiteral("pending")).toBool(), false);
        QCOMPARE(f.property(QStringLiteral("ratio")).toNumber(), 0.1);
    }

    // 没有落点时是纯实时读数（正常播放路径不能因为这套机制变样）。
    void noPendingShowsLivePosition()
    {
        const QJSValue f = frame(-1, -1, 0, 5000, 42.5, 100);
        QCOMPARE(f.property(QStringLiteral("ratio")).toNumber(), 0.425);
        QCOMPARE(f.property(QStringLiteral("time")).toNumber(), 42.5);
        QCOMPARE(f.property(QStringLiteral("pending")).toBool(), false);
    }

    // 边界：落点 0 / 1 与越界读数都要夹住，滑块不能画到轨道外面。
    void clampsEdges()
    {
        QCOMPARE(frame(-1, 0.0, 1000, 1010, 50, 100)
                     .property(QStringLiteral("ratio")).toNumber(), 0.0);
        QCOMPARE(frame(-1, 1.0, 1000, 1010, 50, 100)
                     .property(QStringLiteral("ratio")).toNumber(), 1.0);
        QCOMPARE(frame(1.4, -1, 0, 0, 0, 100)
                     .property(QStringLiteral("ratio")).toNumber(), 1.0);
        QCOMPARE(frame(-1, -1, 0, 0, 130, 100)
                     .property(QStringLiteral("ratio")).toNumber(), 1.0);
        QCOMPARE(frame(-1, -1, 0, 0, -5, 100)
                     .property(QStringLiteral("ratio")).toNumber(), 0.0);
    }

    // 不变量：任何输入下 ratio 都落在 [0,1]、time 不超过 duration。
    void neverLeavesTrack()
    {
        const real positions[] = { -1.0, 0.0, 3.5, 50.0, 99.9, 120.0 };
        const real drags[] = { -1.0, 0.0, 0.33, 1.0, 2.0 };
        for (real pos : positions) {
            for (real drag : drags) {
                for (int pending = -1; pending <= 1; ++pending) {
                    const QJSValue f = frame(drag, real(pending), 1000, 1200, pos, 100);
                    const real ratio = f.property(QStringLiteral("ratio")).toNumber();
                    const real time = f.property(QStringLiteral("time")).toNumber();
                    QVERIFY2(ratio >= 0.0 && ratio <= 1.0,
                             qPrintable(QStringLiteral("ratio %1 越界（pos=%2 drag=%3 pending=%4）")
                                            .arg(ratio).arg(pos).arg(drag).arg(pending)));
                    QVERIFY2(time >= 0.0 && time <= 100.0,
                             qPrintable(QStringLiteral("time %1 越界（pos=%2 drag=%3 pending=%4）")
                                            .arg(time).arg(pos).arg(drag).arg(pending)));
                }
            }
        }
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
    TestSeekScrub tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}
#include "tst_seekscrub.moc"
