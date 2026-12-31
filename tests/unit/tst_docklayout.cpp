// 「面板宽度」这条判据的回归测试。
//
// 为什么要有它：媒体库列预算与挤压门槛原来只靠走查截图断言（D14–D18）。截图能证明
// 「这一次对了」，证明不了「下次改列宽还对」——本轮的三个缺陷全是在截图之外静默发生的：
// 列预算写死 118（少了间距）、媒体库复用了队列的窗口夹取（窄窗缩到 240）、窄窗里
// 抽屉标题撞上文件名胶囊。它们都不是崩溃，只是数字算错，ctest 当时一条都报不出来。
//
// 这里直接把 QML 侧的两个判据源（components/ListColumns.js、components/Dock.js）
// 交给 QJSEngine 求值，按界面上的真实读数钉住：
//   - ListColumns.plan 的列集合（表头与行共用，算错就是「列头写着、格子对不上」）；
//   - Dock 的队列形态判定（auto/float/squeeze）与 chrome 让位宽度；
//   - TimeText 的时长格式（队列时长列与播放内菜单同一份）。
#include <QtTest>
#include <QFile>
#include <QGuiApplication>
#include <QJSEngine>
#include <QJSValue>

class TestDockLayout : public QObject
{
    Q_OBJECT

private:
    // .pragma library 是 QML 脚本的加载指示，QJSEngine 直接求值会当成语法错误：
    // 求值前去掉这一行（文件本体一个字不改）。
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

    static bool evaluate(QJSEngine &engine, const QString &relative)
    {
        const QString text = source(relative);
        if (text.isEmpty())
            return false;
        const QJSValue result = engine.evaluate(text, relative);
        if (result.isError()) {
            qWarning("%s 求值失败：%s", qPrintable(relative),
                     qPrintable(result.toString()));
            return false;
        }
        return true;
    }

    static QJSValue call(QJSEngine &engine, const char *name, const QJSValueList &args)
    {
        return engine.globalObject().property(QString::fromLatin1(name)).call(args);
    }

private slots:
    void initTestCase()
    {
        QVERIFY2(evaluate(m_engine, QStringLiteral("components/ListColumns.js")),
                 "ListColumns.js 必须可求值");
        QVERIFY2(evaluate(m_engine, QStringLiteral("components/Dock.js")),
                 "Dock.js 必须可求值");
        QVERIFY2(evaluate(m_engine, QStringLiteral("components/TimeText.js")),
                 "TimeText.js 必须可求值");
        QVERIFY2(evaluate(m_engine, QStringLiteral("components/PosterGrid.js")),
                 "PosterGrid.js 必须可求值");
        QVERIFY(m_engine.globalObject().property(QStringLiteral("plan")).isCallable());
        QVERIFY(m_engine.globalObject().property(QStringLiteral("squeezePanel")).isCallable());
        QVERIFY(m_engine.globalObject().property(QStringLiteral("columns")).isCallable());
    }

    // A 的挤压列：面板 352，行宽 328。改前这里只出「预览 + 名称 + 格式」却没给格式留间距，
    // 「大小时长」被面板右缘切掉 26。
    void railColumnKeepsFormatOnly()
    {
        const QJSValue cols = call(m_engine, "plan", { QJSValue(328), QJSValue(true) });
        QCOMPARE(cols.property(QStringLiteral("preview")).toInt(), 96);
        QCOMPARE(cols.property(QStringLiteral("format")).toInt(), 52);
        QCOMPARE(cols.property(QStringLiteral("size")).toInt(), 0);
        QCOMPARE(cols.property(QStringLiteral("date")).toInt(), 0);
        QCOMPARE(cols.property(QStringLiteral("dir")).toInt(), 0);
        QCOMPARE(cols.property(QStringLiteral("name")).toInt(), 164);
    }

    // 滑出栏（352 卡片减内距 = 行宽 320）：仍只放得下格式列，名称 156。
    void floatRailKeepsNameReadable()
    {
        const QJSValue cols = call(m_engine, "plan", { QJSValue(320), QJSValue(true) });
        QCOMPARE(cols.property(QStringLiteral("format")).toInt(), 52);
        QCOMPARE(cols.property(QStringLiteral("size")).toInt(), 0);
        QCOMPARE(cols.property(QStringLiteral("name")).toInt(), 156);
    }

    // C 的 660 抽屉（行宽 453）：名称 205 + 格式 + 大小，日期放不下整列收起。
    void drawerKeepsThreeColumns()
    {
        const QJSValue cols = call(m_engine, "plan", { QJSValue(453), QJSValue(false) });
        QCOMPARE(cols.property(QStringLiteral("format")).toInt(), 52);
        QCOMPARE(cols.property(QStringLiteral("size")).toInt(), 76);
        QCOMPARE(cols.property(QStringLiteral("date")).toInt(), 0);
        QCOMPARE(cols.property(QStringLiteral("name")).toInt(), 205);
    }

    // 不变量：任何行宽下，可见列的宽度之和不得超过行宽，名称列不得为 0。
    // 这一条是「列会不会被切」的总闸——本轮三个缺陷里有两条都会踩红它。
    void planNeverOverflows()
    {
        for (int width = 160; width <= 720; width += 7) {
            for (int rail = 0; rail <= 1; ++rail) {
                const QJSValue cols = call(m_engine, "plan",
                                           { QJSValue(width), QJSValue(rail == 1) });
                const int preview = cols.property(QStringLiteral("preview")).toInt();
                const int name = cols.property(QStringLiteral("name")).toInt();
                const int format = cols.property(QStringLiteral("format")).toInt();
                const int size = cols.property(QStringLiteral("size")).toInt();
                const int date = cols.property(QStringLiteral("date")).toInt();
                const int dir = cols.property(QStringLiteral("dir")).toInt();
                QVERIFY2(name > 0, qPrintable(QStringLiteral("行宽 %1（rail=%2）名称列算成 0")
                                                  .arg(width).arg(rail)));
                const int visible = (format > 0 ? 1 : 0) + (size > 0 ? 1 : 0)
                                    + (date > 0 ? 1 : 0) + (dir > 0 ? 1 : 0);
                const int gaps = 1 + visible; // 预览与名称之间 + 每个可见列前一道
                const int used = preview + name + format + size + date + dir + gaps * 8;
                QVERIFY2(used <= width,
                         qPrintable(QStringLiteral("行宽 %1（rail=%2）算出了 %3：多出 %4")
                                        .arg(width).arg(rail).arg(used).arg(used - width)));
            }
        }
    }

    // 4.3.0：**两档都成列**。档位只决定材料（卡片 / 通高列），不再决定「要不要让位」——
    // 「悬浮 = 面板压在控制条上」正是并列双底与边距透底的根。
    void bothDockModesGiveTheQueueAColumn()
    {
        for (const char *theme : { "A", "C" }) {
            for (const char *mode : { "float", "squeeze", "auto" }) {
                const QJSValue result = call(m_engine, "squeezePanel",
                                             { QJSValue(QString::fromLatin1(theme)),
                                               QJSValue(QString::fromLatin1(mode)),
                                               QJSValue(QString()), QJSValue(true) });
                QVERIFY2(result.toString() == QStringLiteral("queue"),
                         qPrintable(QStringLiteral("主题 %1 档位 %2 下队列没拿到列")
                                        .arg(QString::fromLatin1(theme),
                                             QString::fromLatin1(mode))));
            }
            // 队列没开就没有列。
            const QJSValue closed = call(m_engine, "squeezePanel",
                                         { QJSValue(QString::fromLatin1(theme)),
                                           QJSValue(QStringLiteral("auto")),
                                           QJSValue(QString()), QJSValue(false) });
            QCOMPARE(closed.toString(), QString());
        }
    }

    // auto 按皮肤身份取：经典（浮）= 卡片，沉浸 = 通高列；显式档位直接生效。
    void autoModeFollowsThemeIdentity()
    {
        QCOMPARE(call(m_engine, "queueMode", { QJSValue(QStringLiteral("auto")),
                                               QJSValue(QStringLiteral("A")) }).toString(),
                 QStringLiteral("float"));
        QCOMPARE(call(m_engine, "queueMode", { QJSValue(QStringLiteral("auto")),
                                               QJSValue(QStringLiteral("C")) }).toString(),
                 QStringLiteral("squeeze"));
        // 显式档位压过皮肤身份（用户在设置里点过就不该被皮肤改回去）。
        QCOMPARE(call(m_engine, "queueMode", { QJSValue(QStringLiteral("squeeze")),
                                               QJSValue(QStringLiteral("A")) }).toString(),
                 QStringLiteral("squeeze"));
        QCOMPARE(call(m_engine, "queueMode", { QJSValue(QStringLiteral("float")),
                                               QJSValue(QStringLiteral("C")) }).toString(),
                 QStringLiteral("float"));
        // 脏值按 auto 处理。
        QCOMPARE(call(m_engine, "queueMode", { QJSValue(QStringLiteral("docked")),
                                               QJSValue(QStringLiteral("A")) }).toString(),
                 QStringLiteral("float"));
    }

    // 4.3.0：媒体库在任何主题下都不成列——它是覆盖式大面板（9/10 窗宽）。
    // 设置项 ui.panelDock 只作用于播放队列。
    void libraryNeverSqueezes()
    {
        for (const char *theme : { "A", "C" }) {
            for (const char *mode : { "float", "squeeze", "auto" }) {
                const QJSValue result = call(m_engine, "squeezePanel",
                                             { QJSValue(QString::fromLatin1(theme)),
                                               QJSValue(QString::fromLatin1(mode)),
                                               QJSValue(QStringLiteral("library")), QJSValue(false) });
                QVERIFY2(result.toString().isEmpty(),
                         qPrintable(QStringLiteral("主题 %1 档位 %2 下媒体库仍被判成列")
                                        .arg(QString::fromLatin1(theme),
                                             QString::fromLatin1(mode))));
            }
        }
    }

    // 两把尺子：队列按窗口夹取；媒体库不参与让位（列宽 0），chrome 一点都不收。
    void panelColumnUsesDifferentRulers()
    {
        const QJSValue tokens = m_engine.evaluate(QStringLiteral(
            "({ spaceXS: 4, spaceL: 12, spaceM: 8,"
            "   queueDockWidthAt: function (w, compact) { return compact ? 240 : Math.min(360, Math.max(240, w - 420)); } })"));
        QVERIFY(!tokens.isError());

        const QJSValue queue = call(m_engine, "panelColumn",
                                    { tokens, QJSValue(QString()), QJSValue(1440), QJSValue(false) });
        QCOMPARE(queue.toInt(), 360);

        const QJSValue queueNarrow = call(m_engine, "panelColumn",
                                          { tokens, QJSValue(QString()), QJSValue(660), QJSValue(true) });
        QCOMPARE(queueNarrow.toInt(), 240);

        // 媒体库在任何窗宽下都不让位；chromeReserve 也不许再给它加上那道 spaceM。
        for (int width : { 340, 660, 1440 }) {
            const QJSValue library = call(m_engine, "panelColumn",
                                          { tokens, QJSValue(QStringLiteral("library")),
                                            QJSValue(width), QJSValue(false) });
            QCOMPARE(library.toInt(), 0);
            const QJSValue reserve = call(m_engine, "chromeReserve",
                                          { tokens, QJSValue(width), QJSValue(false),
                                            QJSValue(QStringLiteral("library")),
                                            QJSValue(QStringLiteral("squeeze")) });
            QCOMPARE(reserve.toInt(), 0);
        }
        // 队列的 chromeReserve 按档位算，值 = 面板左缘到窗口右缘：
        // 通高列贴窗缘 → 列宽；卡片距窗缘 spaceM → 列宽 + spaceM。
        // 4.3.4 起两档都不再多让一道 spaceM（会在 chrome 与面板之间留 8px 竖缝）。
        // 4.9.0-beta4 曾把卡片的缝收到 spaceXS（当时圆角按同心关系取「窗口圆角 − 缝」）。
        // T-95 起弧只取窗口圆角、不再与缝配对，T-108 于是把缝给回 spaceM：
        // 缝 4 让卡片贴死窗缘，读起来就是「间距被去掉了」。
        const QJSValue queueReserve = call(m_engine, "chromeReserve",
                                           { tokens, QJSValue(1440), QJSValue(false),
                                             QJSValue(QStringLiteral("queue")),
                                             QJSValue(QStringLiteral("squeeze")) });
        QCOMPARE(queueReserve.toInt(), 360);
        const QJSValue cardReserve = call(m_engine, "chromeReserve",
                                          { tokens, QJSValue(1440), QJSValue(false),
                                            QJSValue(QStringLiteral("queue")),
                                            QJSValue(QStringLiteral("float")) });
        QCOMPARE(cardReserve.toInt(), 368);
        // 卡片档与通高列的 reserve 必须严格等于各自的面板左缘：chrome 右缘 = 面板左缘，缝 0。
        QCOMPARE(1440 - cardReserve.toInt(), 1440 - 360 - 8);
        QCOMPARE(1440 - queueReserve.toInt(), 1440 - 360);
    }

    // T-123：队列开合动画期间让位必须连续收回，且面板滑入距离与让位共用同一把尺子。
    // 旧实现 panelName 一清空就让位立刻归零，面板还在淡出、控制条已经弹回全宽，
    // 过渡帧里两者叠在一起；这里逐档逐进度钉住「面板左缘始终在条右缘之外」。
    void queueYieldAnimatesWithPanelWithoutOverlap()
    {
        const QJSValue tokens = m_engine.evaluate(QStringLiteral(
            "({ spaceXS: 4, spaceL: 12, spaceXL: 16, spaceM: 8,"
            "   queueDockWidthAt: function (w, compact) { return compact ? 240 : Math.min(360, Math.max(240, w - 420)); } })"));
        QVERIFY(!tokens.isError());
        const QJSValue slideFn = m_engine.globalObject().property(QStringLiteral("queueSlideOffset"));
        QVERIFY2(slideFn.isCallable(), "Dock.queueSlideOffset 必须存在：面板滑入与让位要同源");

        for (const char *mode : { "float", "squeeze" }) {
            const QJSValue modeArg(QString::fromLatin1(mode));
            const QJSValue full = call(m_engine, "chromeReserve",
                                       { tokens, QJSValue(1440), QJSValue(false),
                                         QJSValue(QStringLiteral("queue")), modeArg,
                                         QJSValue(1.0) });
            const QJSValue fullSlide = slideFn.call({ tokens, QJSValue(1440), QJSValue(false),
                                                      modeArg, QJSValue(0.0) });
            QCOMPARE(fullSlide.toNumber(), full.toNumber());
            const double panelBaseLeft = 1440.0 - (QString::fromLatin1(mode) == QStringLiteral("float")
                                                     ? 8.0 : 0.0) - 360.0;
            for (int step = 0; step <= 20; ++step) {
                const double p = step / 20.0;
                // 关闭动画中 overlayName 已经变成空串，进度还在 1→0；让位必须仍按队列算。
                const QJSValue reserve = call(m_engine, "chromeReserve",
                                              { tokens, QJSValue(1440), QJSValue(false),
                                                QJSValue(QString()), modeArg, QJSValue(p) });
                QVERIFY2(qAbs(reserve.toNumber() - full.toNumber() * p) < 1e-6,
                         qPrintable(QStringLiteral("%1 进度 %2 让位 %3 未按满开值 %4 连续缩放")
                                        .arg(QString::fromLatin1(mode)).arg(p)
                                        .arg(reserve.toNumber()).arg(full.toNumber())));
                const QJSValue offset = slideFn.call({ tokens, QJSValue(1440), QJSValue(false),
                                                       modeArg, QJSValue(p) });
                const double panelLeft = panelBaseLeft + offset.toNumber();
                const double barRight = 1440.0 - 8.0 - reserve.toNumber();
                QVERIFY2(panelLeft >= barRight - 1e-6,
                         qPrintable(QStringLiteral("%1 进度 %2 面板左缘 %3 压进控制条右缘 %4")
                                        .arg(QString::fromLatin1(mode)).arg(p)
                                        .arg(panelLeft).arg(barRight)));
            }
        }
    }

    // 时长文本：三处（媒体库、播放内菜单、队列）共用一份，格式不许分叉。
    void timeTextFormatsConsistently()
    {
        QCOMPARE(call(m_engine, "clock", { QJSValue(63) }).toString(), QStringLiteral("1:03"));
        QCOMPARE(call(m_engine, "clock", { QJSValue(3723) }).toString(),
                 QStringLiteral("1:02:03"));
        QCOMPARE(call(m_engine, "clock", { QJSValue(3600) }).toString(),
                 QStringLiteral("1:00:00"));
        QCOMPARE(call(m_engine, "clockOrEmpty", { QJSValue(0) }).toString(), QString());
        QCOMPARE(call(m_engine, "clockOrEmpty", { QJSValue(95) }).toString(),
                 QStringLiteral("1:35"));
    }

// 海报墙列预算：窄抽屉要补列，宽窗读数一格都不许动。
    // 660 窄窗（C 抽屉内容宽 453）改前是 2 列、每格 226×339 的巨块，40 条滚十几屏。
    void posterColumnsDensifyNarrowDrawer()
    {
        QCOMPARE(call(m_engine, "columns", { QJSValue(453), QJSValue(false) }).toInt(), 3);
        QCOMPARE(call(m_engine, "columns", { QJSValue(500), QJSValue(false) }).toInt(), 3);
        // 宽窗不动：1440 抽屉内容宽 1000 仍是 5 列 200 宽。
        QCOMPARE(call(m_engine, "columns", { QJSValue(1000), QJSValue(false) }).toInt(), 5);
        QCOMPARE(call(m_engine, "columns", { QJSValue(1200), QJSValue(false) }).toInt(), 7);
        // A 的挤压列（内容宽 328）仍 2 列。
        QCOMPARE(call(m_engine, "columns", { QJSValue(328), QJSValue(true) }).toInt(), 2);
        // 首帧还没布局（宽 0）时不除零、不抖成 1 列。
        QCOMPARE(call(m_engine, "columns", { QJSValue(0), QJSValue(false) }).toInt(), 2);
    }

    // 不变量：任何容器宽度下，卡片宽都不超过目标宽的 4/3，列数不少于 2。
    // 这是「窄窗不许再出巨块」的总闸——只钉几个点的话，换个窗宽又会长回去。
    void posterColumnsKeepCardWidthBounded()
    {
        for (int width = 160; width <= 1800; width += 11) {
            for (int rail = 0; rail <= 1; ++rail) {
                const int target = rail == 1 ? 156 : 168;
                const int maxW = target * 4 / 3;
                const int cols = call(m_engine, "columns",
                                      { QJSValue(width), QJSValue(rail == 1) }).toInt();
                QVERIFY2(cols >= 2,
                         qPrintable(QStringLiteral("宽 %1（rail=%2）列数算成 %3")
                                        .arg(width).arg(rail).arg(cols)));
                const double cardW = double(width) / cols;
                QVERIFY2(cardW <= maxW + 1e-9,
                         qPrintable(QStringLiteral("宽 %1（rail=%2）卡片宽 %3 超过 %4")
                                        .arg(width).arg(rail).arg(cardW).arg(maxW)));
            }
        }
    }

private:
    QJSEngine m_engine;
};

// 不用 QTEST_MAIN：它建的是 QGuiApplication，无头 Linux（CI runner / 纯文本机）下
// 会去连 X，报「could not connect to display」直接判用例失败——把「机器没有屏幕」
// 算成「判据算错」，红了五个作业，看起来像产品缺陷。这个用例只跑纯计算，把平台
// 插件换成 offscreen 就够；有真实显示时保持原样，不改变本机行为。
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
    TestDockLayout tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}
#include "tst_docklayout.moc"