// 「表面该不该在」的回归测试（T-120）：判据源 qml/components/ShowModel.js。
// 穷举 panel × hasFile × paused × pinned 的组合，锁住空态卡、两条带、窗控三键、
// 自动隐藏前提与队列按钮意图/点亮位，防止某条规则又在布局里被抄成另一份。
#include <QtTest>
#include <QFile>
#include <QGuiApplication>
#include <QJSEngine>
#include <QJSValue>
#include <QVariantMap>

class TestShowModel : public QObject
{
    Q_OBJECT

private:
    static QString source()
    {
        QFile file(QStringLiteral(PALUNE_SOURCE_DIR "/qml/components/ShowModel.js"));
        if (!file.open(QIODevice::ReadOnly))
            return QString();
        QString text = QString::fromUtf8(file.readAll());
        const int lineEnd = text.indexOf('\n');
        if (text.startsWith(QStringLiteral(".pragma")) && lineEnd > 0)
            text.remove(0, lineEnd + 1);
        return text;
    }

    QJSValue fn(const char *name) const
    {
        return m_engine.globalObject().property(QString::fromLatin1(name));
    }

    bool callBool(const char *name, const QJSValueList &args) const
    {
        return fn(name).call(args).toBool();
    }

    QJSEngine m_engine;

private slots:
    void initTestCase()
    {
        const QString text = source();
        QVERIFY2(!text.isEmpty(), "ShowModel.js 必须存在且可读");
        const QJSValue result = m_engine.evaluate(text, QStringLiteral("ShowModel.js"));
        QVERIFY2(!result.isError(), qPrintable(result.toString()));
    }

    void normalizeUnknownNamesToEmpty()
    {
        QCOMPARE(callBool("isOverlayPanel", { m_engine.toScriptValue(QStringLiteral("bogus")) }), false);
        QCOMPARE(callBool("isOverlayPanel", { m_engine.toScriptValue(QString()) }), false);
        QCOMPARE(callBool("isOverlayPanel", { m_engine.toScriptValue(QStringLiteral("queue")) }), false);
        QCOMPARE(callBool("isOverlayPanel", { m_engine.toScriptValue(QStringLiteral("library")) }), true);
        QCOMPARE(callBool("isOverlayPanel", { m_engine.toScriptValue(QStringLiteral("settings")) }), true);
    }

    // 队列是侧栏不是覆盖面板：不得隐藏空态卡、不得退出 chrome、不得挡自动隐藏。
    void queueDoesNotSuppressSurfaces()
    {
        const QJSValue queue = m_engine.toScriptValue(QStringLiteral("queue"));
        QCOMPARE(callBool("emptyCardPresent", { QJSValue(false), queue }), true);
        QCOMPARE(callBool("emptyCardPresent", { QJSValue(true), queue }), false);
        QCOMPARE(callBool("chromeTopPresent", { QJSValue(true), queue }), true);
        QCOMPARE(callBool("chromeBottomPresent", { QJSValue(true), queue }), true);
        QCOMPARE(callBool("windowButtonsPresent", { QJSValue(false), queue }), true);
        QCOMPARE(callBool("chromeAutoHide", { QJSValue(true), QJSValue(false), queue, QJSValue(2500) }), true);
    }

    // 覆盖面板（媒体库 / 设置）打开时：空态卡隐藏、chrome 退出、自动隐藏前提不成立。
    void overlaySuppressesEverything()
    {
        for (const char *name : { "library", "settings" }) {
            const QJSValue panel = m_engine.toScriptValue(QString::fromLatin1(name));
            QCOMPARE(callBool("emptyCardPresent", { QJSValue(false), panel }), false);
            QCOMPARE(callBool("chromeTopPresent", { QJSValue(true), panel }), false);
            QCOMPARE(callBool("chromeBottomPresent", { QJSValue(true), panel }), false);
            QCOMPARE(callBool("windowButtonsPresent", { QJSValue(false), panel }), false);
            QCOMPARE(callBool("chromeAutoHide", { QJSValue(true), QJSValue(false), panel, QJSValue(2500) }), false);
        }
    }

    // 穷举普通/队列面板下空态卡：无片才在，且只在非覆盖面板。
    void emptyCardMatrix()
    {
        const QStringList names = { QString(), QStringLiteral("queue"),
                                    QStringLiteral("library"),
                                    QStringLiteral("settings") };
        for (const QString &name : names) {
            const QJSValue panel = m_engine.toScriptValue(name);
            for (int hasFile = 0; hasFile <= 1; ++hasFile) {
                const bool expect = (hasFile == 0) && !(name == QLatin1String("library")
                                                         || name == QLatin1String("settings"));
                QCOMPARE(callBool("emptyCardPresent", { QJSValue(hasFile == 1), panel }), expect);
            }
        }
    }

    // 自动隐藏前提：用户选常显(delay<=0)、无片、暂停、覆盖面板 都不跑计时器。
    void autoHidePreconditions()
    {
        const QJSValue none = m_engine.toScriptValue(QString());
        QCOMPARE(callBool("chromeAutoHide", { QJSValue(true), QJSValue(false), none, QJSValue(0) }), false);
        QCOMPARE(callBool("chromeAutoHide", { QJSValue(false), QJSValue(false), none, QJSValue(2500) }), false);
        QCOMPARE(callBool("chromeAutoHide", { QJSValue(true), QJSValue(true), none, QJSValue(2500) }), false);
        QCOMPARE(callBool("chromeAutoHide", { QJSValue(true), QJSValue(false), none, QJSValue(2500) }), true);
    }

    // 队列按钮点亮位：面板在屏幕上 或 自动显示开关开着。
    void queueButtonActiveMatrix()
    {
        for (int panelIsQueue = 0; panelIsQueue <= 1; ++panelIsQueue) {
            for (int pinned = 0; pinned <= 1; ++pinned) {
                const QJSValue panel = m_engine.toScriptValue(panelIsQueue ? QStringLiteral("queue") : QString());
                QCOMPARE(callBool("queueButtonActive", { panel, QJSValue(pinned == 1) }),
                         panelIsQueue == 1 || pinned == 1);
            }
        }
    }

    // 点击意图：面板在屏幕上 → 收起并关开关；否则（开关开或关）→ 打开并显示。
    void queueButtonIntentMatrix()
    {
        const QJSValue intent = fn("queueButtonIntent");
        QVERIFY(intent.isCallable());
        for (int panelIsQueue = 0; panelIsQueue <= 1; ++panelIsQueue) {
            for (int pinned = 0; pinned <= 1; ++pinned) {
                const QJSValue panel = m_engine.toScriptValue(panelIsQueue ? QStringLiteral("queue") : QString());
                const QJSValue r = intent.call({ panel, QJSValue(pinned == 1) });
                QVERIFY(r.isObject());
                if (panelIsQueue) {
                    QCOMPARE(r.property(QStringLiteral("pinned")).toBool(), false);
                    QCOMPARE(r.property(QStringLiteral("open")).toBool(), false);
                } else {
                    QCOMPARE(r.property(QStringLiteral("pinned")).toBool(), true);
                    QCOMPARE(r.property(QStringLiteral("open")).toBool(), true);
                }
            }
        }
    }
};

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
    TestShowModel tc;
    QTEST_SET_MAIN_SOURCE_PATH
    return QTest::qExec(&tc, argc, argv);
}
#include "tst_showmodel.moc"
