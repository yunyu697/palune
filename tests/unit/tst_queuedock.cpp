// 「播放列表什么时候该在屏幕上」这条判据的回归测试（T-105）。
//
// 为什么要有它：这套逻辑的输入是四个布尔（开关位、面板悬停、右缘热区悬停、键盘焦点）
// 加一个时间窗，状态组合 16 面。故障形态全都长得一样——「某一种组合下不该出现却出现了」，
// 而它只活一次指针移动，截图拍不到、走查脚本也抓不到（脚本只抓稳定态）。
// 所以把「这一拍该不该在」钉在单测里，穷举组合。
//
// 判据源是 qml/components/QueueDock.js（QML、计时器、探针共用同一份，不抄第二份）。
#include <QtTest>
#include <QFile>
#include <QGuiApplication>
#include <QJSEngine>
#include <QJSValue>
#include <QVariantMap>

class TestQueueDock : public QObject
{
    Q_OBJECT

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

    // shouldShow({pinned, panelHovered, edgeHovered, focusInPanel, revealedAt, stickyUntil, nowMs})
    bool shouldShow(bool pinned, bool panelHovered, bool edgeHovered, bool focusIn,
                    double revealedAt, double nowMs, double stickyUntil = 0)
    {
        QVariantMap scene;
        scene.insert(QStringLiteral("pinned"), pinned);
        scene.insert(QStringLiteral("panelHovered"), panelHovered);
        scene.insert(QStringLiteral("edgeHovered"), edgeHovered);
        scene.insert(QStringLiteral("focusInPanel"), focusIn);
        scene.insert(QStringLiteral("revealedAt"), revealedAt);
        scene.insert(QStringLiteral("stickyUntil"), stickyUntil);
        scene.insert(QStringLiteral("nowMs"), nowMs);
        const QJSValue r = m_shouldShow.call({ m_engine.toScriptValue(scene) });
        return r.toBool();
    }

    // edgeBand(winHeight, topInset, bottomInset, minHeight) → {top, height} 或 null
    QJSValue edgeBand(double winHeight, double topInset, double bottomInset, double minHeight)
    {
        return m_edgeBand.call({ QJSValue(winHeight), QJSValue(topInset), QJSValue(bottomInset),
                                 QJSValue(minHeight) });
    }

    bool toggled(bool pinned)
    {
        return m_toggled.call({ QJSValue(pinned) }).toBool();
    }

    QJSEngine m_engine;
    QJSValue m_shouldShow;
    QJSValue m_edgeBand;
    QJSValue m_toggled;

private slots:
    void initTestCase()
    {
        const QString text = source(QStringLiteral("components/QueueDock.js"));
        QVERIFY2(!text.isEmpty(), "QueueDock.js 必须存在且可读");
        const QJSValue result = m_engine.evaluate(text, QStringLiteral("QueueDock.js"));
        QVERIFY2(!result.isError(), qPrintable(result.toString()));
        m_shouldShow = m_engine.globalObject().property(QStringLiteral("shouldShow"));
        m_edgeBand = m_engine.globalObject().property(QStringLiteral("edgeBand"));
        m_toggled = m_engine.globalObject().property(QStringLiteral("toggled"));
        QVERIFY(m_shouldShow.isCallable());
        QVERIFY(m_edgeBand.isCallable());
        QVERIFY(m_toggled.isCallable());
    }

    // 开关在「隐藏」：指针贴右缘、指针停在面板上，都不该让它自己出来。
    // 这是用户这条需求的核心否定项——T-105 之前没有这条约束，面板想开就开。
    void hiddenPinnedNeverAutoShows()
    {
        QVERIFY(!shouldShow(false, false, true, false, 0, 1000));
        QVERIFY(!shouldShow(false, true, false, false, 0, 1000));
        QVERIFY(!shouldShow(false, true, true, true, 0, 1000));
    }

    // 开关在「显示」时三条唤出通路各自成立。
    void shownPinnedOpensOnEachTrigger()
    {
        QVERIFY(shouldShow(true, false, true, false, 0, 1000));   // 右缘热区
        QVERIFY(shouldShow(true, true, false, false, 0, 1000));   // 指针在面板上
        QVERIFY(shouldShow(true, false, false, true, 0, 1000));   // 键盘焦点在面板里
    }

    // 开关开着、但谁都不在它旁边：不该显示（这正是「失焦自动隐藏」的判定）。
    void shownPinnedIdleDoesNotShow()
    {
        QVERIFY(!shouldShow(true, false, false, false, 0, 5000));
    }

    // 保护窗：刚唤出的几百毫秒内，指针还在往面板里走，不能判成「没人管」。
    void graceWindowHoldsJustRevealed()
    {
        const double revealedAt = 10000;
        QVERIFY(shouldShow(true, false, false, false, revealedAt, 10100));    // 100ms：还在窗里
        QVERIFY(shouldShow(true, false, false, false, revealedAt, 10399));    // 贴边仍算在窗里
        QVERIFY(!shouldShow(true, false, false, false, revealedAt, 10400));   // 400ms：窗满
        QVERIFY(!shouldShow(true, false, false, false, revealedAt, 12000));   // 远离之后
    }

    // 从未唤出（revealedAt = 0）不能被当成「刚唤出」永远成立。
    void neverRevealedHasNoGrace()
    {
        QVERIFY(!shouldShow(true, false, false, false, 0, 1));
        QVERIFY(!shouldShow(true, false, false, false, 0, 999999));
    }

    // 穷举：开关关着时，任何组合都必须是 false。这条比逐个用例狠——
    // 以后往 shouldShow 里加输入（比如「面板在动画中」），只要它漏了 pinned 这道门就会红。
    void hiddenPinnedIsAlwaysFalse()
    {
        const double stamps[] = { 0.0, 9000.0, 10000.0 };
        for (int panel = 0; panel <= 1; ++panel) {
            for (int edge = 0; edge <= 1; ++edge) {
                for (int focus = 0; focus <= 1; ++focus) {
                    for (double revealedAt : stamps) {
                        for (double stickyUntil : stamps) {
                            QVERIFY2(!shouldShow(false, panel == 1, edge == 1, focus == 1,
                                                 revealedAt, 10050, stickyUntil),
                                     qPrintable(QStringLiteral("pinned=false 却判成显示"
                                                               "（panel=%1 edge=%2 focus=%3 "
                                                               "sticky=%4）")
                                                    .arg(panel).arg(edge).arg(focus)
                                                    .arg(stickyUntil)));
                        }
                    }
                }
            }
        }
    }

    // 显式打开后的停留窗：点按钮那一刻指针在底部按钮上，既不在面板也不在右缘。
    // 没有这条，面板会在 700ms 后被自己的收起规则收掉——实测就是「点了按钮闪一下没了」。
    void explicitOpenHoldsUntilStickyExpires()
    {
        const double opened = 20000;
        const double until = opened + 2500;
        // 窗内：谁都不在面板旁边也该留着。
        QVERIFY(shouldShow(true, false, false, false, opened, opened + 100, until));
        QVERIFY(shouldShow(true, false, false, false, opened, until - 1, until));
        // 窗外：回到跟指针走。
        QVERIFY(!shouldShow(true, false, false, false, opened, until, until));
        QVERIFY(!shouldShow(true, false, false, false, opened, until + 5000, until));
        // 指针一进面板，调用方会把 sticky 清零，此后立刻按常规判据走（这里模拟清零点）。
        QVERIFY(shouldShow(true, true, false, false, opened, until + 10, 0));
        QVERIFY(!shouldShow(true, false, false, false, opened, until + 10, 0));
    }

    // 右缘热区几何：上下两条 chrome 带各让开，窗口太矮时整条热区不生效。
    void edgeBandExcludesChromeBands()
    {
        const QJSValue full = edgeBand(1440, 92, 128, 120);
        QVERIFY(!full.isNull());
        QCOMPARE(full.property(QStringLiteral("top")).toNumber(), 92.0);
        QCOMPARE(full.property(QStringLiteral("height")).toNumber(), 1440.0 - 92.0 - 128.0);

        // 144 - 92 - 128 < 0：矮窗里没有可用段，返回 null（热区高度 0，不设陷阱）。
        const QJSValue tiny = edgeBand(144, 92, 128, 120);
        QVERIFY(tiny.isNull());
        // 刚好等于下限时算「可用」（>= minHeight），差一点就算不可用。
        QVERIFY(!edgeBand(92 + 128 + 120, 92, 128, 120).isNull());
        QVERIFY(edgeBand(92 + 128 + 119, 92, 128, 120).isNull());
    }

    // 按钮只翻开关位，不再「点一次开、点一次关」两套语义混着走。
    void toggledFlipsPin()
    {
        QVERIFY(toggled(false));
        QVERIFY(!toggled(true));
    }
};

// 理由同 tst_seekbar：纯计算用例，无头 Linux 上换成 offscreen，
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
    TestQueueDock tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}
#include "tst_queuedock.moc"
