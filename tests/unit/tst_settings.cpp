#include <QtTest>

#include <QDir>
#include <QFile>
#include <QTemporaryDir>

#include "settings/Settings.h"
#include "settings/Toml.h"
#include "ui/UiStateStore.h"

using namespace palune;

class TestSettings : public QObject
{
    Q_OBJECT

private slots:
    void tomlRoundTripPreservesUnknownKeys()
    {
        QString error;
        const QString text = QStringLiteral(
            "# 用户注释\n"
            "[ui]\n"
            "theme = \"C\"\n"
            "futureKey = \"保留\"\n"
            "\n"
            "[window]\n"
            "width = 1200\n"
            "height = 720\n"
            "maximized = false\n"
            "\n"
            "[files]\n"
            "recent = [\"C:\\\\media\\\\a.mkv\", \"C:\\\\media\\\\b.mp4\"]\n");
        const QVariantMap values = Toml::parse(text, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(values.value(QStringLiteral("ui.theme")).toString(), QStringLiteral("C"));
        QCOMPARE(values.value(QStringLiteral("ui.futureKey")).toString(), QStringLiteral("保留"));
        QCOMPARE(values.value(QStringLiteral("window.width")).toInt(), 1200);
        QCOMPARE(values.value(QStringLiteral("files.recent")).toStringList().size(), 2);

        const QString serialized = Toml::serialize(values);
        const QVariantMap again = Toml::parse(serialized, &error);
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QCOMPARE(again.value(QStringLiteral("ui.futureKey")).toString(), QStringLiteral("保留"));
        QCOMPARE(again.value(QStringLiteral("files.recent")).toStringList(),
                 values.value(QStringLiteral("files.recent")).toStringList());
    }

    void rejectsBrokenToml()
    {
        QString error;
        const QVariantMap values = Toml::parse(QStringLiteral("[ui]\ntheme B\n"), &error);
        QVERIFY(!error.isEmpty());
        QVERIFY(values.isEmpty());
    }

    void missingFileStartsEmptyAndSaves()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        QString error;
        QVERIFY(settings.load(&error));
        QVERIFY(error.isEmpty());
        QVERIFY(settings.isFirstRun());
        QVERIFY(!settings.hasWindowGeometry());

        settings.setTheme(QStringLiteral("C"));
        settings.setWindowGeometry(QRect(10, 20, 800, 500));
        settings.addRecentFile(QStringLiteral("D:/media/x.mkv"));
        QVERIFY(settings.save(&error));
        QVERIFY2(error.isEmpty(), qPrintable(error));
        QVERIFY(QFile::exists(settings.path()));

        Settings reloaded(settings.path());
        QVERIFY(reloaded.load(&error));
        QCOMPARE(reloaded.rawTheme(), QStringLiteral("C"));
        QCOMPARE(reloaded.windowGeometry(), QRect(10, 20, 800, 500));
        QCOMPARE(reloaded.recentFiles().size(), 1);
        QVERIFY(!reloaded.isFirstRun());
    }

    void recentFilesDedupeAndLimit()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        for (int i = 0; i < 15; ++i)
            settings.addRecentFile(QStringLiteral("D:/m/%1.mkv").arg(i));
        QCOMPARE(settings.recentFiles().size(), 10);
        settings.addRecentFile(QStringLiteral("D:/m/7.mkv"));
        QCOMPARE(settings.recentFiles().first(), QStringLiteral("D:/m/7.mkv"));
        QCOMPARE(settings.recentFiles().size(), 10);
        QCOMPARE(settings.recentFiles().count(QStringLiteral("D:/m/7.mkv")), 1);
    }

    void windowGeometryRoundTrip()
    {
        Settings settings(QStringLiteral("unused.toml"));
        QVERIFY(!settings.hasWindowGeometry());
        settings.setWindowGeometry(QRect(4, 8, 1280, 720));
        QVERIFY(settings.hasWindowGeometry());
        QCOMPARE(settings.windowGeometry(), QRect(4, 8, 1280, 720));
        settings.setWindowMaximized(true);
        QVERIFY(settings.windowMaximized());
    }

    void resumePositionNormalisesPathSeparators()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString native = QDir(dir.path()).filePath(QStringLiteral("clip.mkv"));
        {
            QFile file(native);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("x");
        }
        const QString slashed = QDir::fromNativeSeparators(native);
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        QString error;
        QVERIFY(settings.load(&error));
        QCOMPARE(settings.resumePosition(native), 0.0);

        settings.setResumePosition(native, 42.5);
        QCOMPARE(settings.resumePosition(native), 42.5);
        QCOMPARE(settings.resumePosition(slashed), 42.5);

        // 非正数不写入，避免把"从头播放"当成续播点。
        settings.setResumePosition(native, 0.0);
        QCOMPARE(settings.resumePosition(native), 42.5);
        QCOMPARE(settings.resumePosition(QString()), 0.0);

        QVERIFY(settings.save(&error));
        Settings reloaded(settings.path());
        QVERIFY(reloaded.load(&error));
        QCOMPARE(reloaded.resumePosition(native), 42.5);
        QCOMPARE(reloaded.resumePosition(slashed), 42.5);
    }

    void historyGateFollowsSwitchAndExcludes()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        // 路径必须来自当前平台：写死 C:/ 时 Windows 通过、Linux 把 'C:' 当相对段拼到工作目录后面，
        // 排除项与目标落到两个坐标系里，CI 上直接红（v3.7.0 首发真事件）。
        const QString root = QDir::fromNativeSeparators(QDir(dir.path()).absolutePath());
        const QString inside = root + QStringLiteral("/media/private/clip.mkv");
        const QString nested = root + QStringLiteral("/media/private/sub/deep.mkv");
        const QString sibling = root + QStringLiteral("/media/public/clip.mkv");
        const QString lookalike = root + QStringLiteral("/media/private2/clip.mkv");

        // 缺键即开：老配置升上来时不该突然不再记历史（用户没关过它）。
        QVERIFY(settings.historyEnabled());
        QVERIFY(settings.historyAllowed(inside));

        settings.setHistoryEnabled(false);
        QVERIFY(!settings.historyAllowed(inside));
        // 服务器地址没有目录树，只能靠总开关管。
        QVERIFY(!settings.historyAllowed(QStringLiteral("https://example.com/a.mkv")));
        settings.setHistoryEnabled(true);

        // 目录递归 + 大小写与尾斜杠归一：这几种写法都指同一个目录。
        settings.setHistoryExcludes({(root + QStringLiteral("/Media/Private/")).toUpper()});
        QVERIFY(!settings.historyAllowed(inside));
        QVERIFY(!settings.historyAllowed(nested));
        QVERIFY(settings.historyAllowed(sibling));
        // 前缀必须落在目录边界上：private2 不在 private 里。
        QVERIFY(settings.historyAllowed(lookalike));
    }

    void clearResumePositionsDropsOnlyResumeKeys()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        const QString a = QStringLiteral("C:/media/a.mkv");
        const QString b = QStringLiteral("C:/media/b.mkv");
        settings.setResumePosition(a, 42.0);
        settings.setResumePosition(b, 7.0);
        settings.setTheme(QStringLiteral("C"));

        settings.clearResumePositions();

        // 清历史时位置记忆一起清：留着它，下次打开同一部片会自己跳回原位，跟「已清空」矛盾。
        QCOMPARE(settings.resumePosition(a), 0.0);
        QCOMPARE(settings.resumePosition(b), 0.0);
        // 别的键一条都不能动。
        QCOMPARE(settings.rawTheme(), QStringLiteral("C"));
    }

    void uiStatePersistsPanelWidths()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        UiStateStore state(&settings);
        QCOMPARE(state.panelWidth(QStringLiteral("C")), 320);
        state.setPanelWidth(QStringLiteral("C"), 420);
        QCOMPARE(state.panelWidth(QStringLiteral("C")), 420);
        // 另一套主题不受影响（B 移除后另一套是 A）。
        QCOMPARE(state.panelWidth(QStringLiteral("A")), 320);
        state.setScrollIndex(12);
        state.setSelectedItemId(QStringLiteral("item-42"));
        QCOMPARE(state.scrollIndex(), 12);
        QCOMPARE(state.selectedItemId(), QStringLiteral("item-42"));
        QVERIFY(state.chromeVisible());
        state.setChromeVisible(false);
        QVERIFY(!state.chromeVisible());
    }

    // T-106：控件带拆成顶/底两位，聚合位与聚合进度是派生值。
    void uiStateChromeBandsAreIndependent()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        UiStateStore state(&settings);

        // 初值：两条都亮，聚合亮、进度满。
        QVERIFY(state.chromeTopVisible());
        QVERIFY(state.chromeBottomVisible());
        QVERIFY(state.chromeVisible());
        QCOMPARE(state.chromeTopReveal(), 1.0);
        QCOMPARE(state.chromeBottomReveal(), 1.0);
        QCOMPARE(state.chromeReveal(), 1.0);

        // 只灭顶带：聚合仍亮，但两条带的可见位分开了。
        state.setChromeTopVisible(false);
        QVERIFY(!state.chromeTopVisible());
        QVERIFY(state.chromeBottomVisible());
        QVERIFY(state.chromeVisible());

        // 两条都灭 → 聚合才灭。
        state.setChromeBottomVisible(false);
        QVERIFY(!state.chromeVisible());

        // 单带点亮不影响另一条：这是「各自热区独立唤醒」的最小判据。
        state.setChromeBottomVisible(true);
        QVERIFY(state.chromeBottomVisible());
        QVERIFY(!state.chromeTopVisible());

        // 进度位同样逐带：底带 0.5、顶带 0 → 聚合取 max = 0.5。
        state.setChromeBottomReveal(0.5);
        state.setChromeTopReveal(0.0);
        QCOMPARE(state.chromeBottomReveal(), 0.5);
        QCOMPARE(state.chromeTopReveal(), 0.0);
        QCOMPARE(state.chromeReveal(), 0.5);

        // 越界值夹到 0..1（动画末帧浮点会越一点）。
        state.setChromeTopReveal(1.7);
        QCOMPARE(state.chromeTopReveal(), 1.0);
        QCOMPARE(state.chromeReveal(), 1.0);
        state.setChromeTopReveal(-0.3);
        QCOMPARE(state.chromeTopReveal(), 0.0);
        QCOMPARE(state.chromeReveal(), 0.5);

        // 整窗入口（快捷键 toggleChrome / 全屏进出 / 最小化恢复）仍写两条带。
        state.setChromeVisible(true);
        QVERIFY(state.chromeTopVisible());
        QVERIFY(state.chromeBottomVisible());
    }

    // T-123：队列让位进度是 0..1 的动画时基，初值 0，越界夹回。
    void uiStateDockRevealClamps()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        UiStateStore state(&settings);
        QCOMPARE(state.dockReveal(), 0.0);
        state.setDockReveal(0.5);
        QCOMPARE(state.dockReveal(), 0.5);
        state.setDockReveal(1.7);
        QCOMPARE(state.dockReveal(), 1.0);
        state.setDockReveal(-0.3);
        QCOMPARE(state.dockReveal(), 0.0);
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
