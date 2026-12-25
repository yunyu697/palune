#include <QtTest>

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkProxy>
#include <QTemporaryDir>

#include "core/AppPaths.h"
#include "settings/Preferences.h"
#include "settings/Settings.h"
#include "ui/ActionRegistry.h"
#include "ui/CompactController.h"
#include "window/WindowFit.h"

using namespace palune;

// Preferences 是配置持久化的唯一入口：QML 改设置 → 立即原子落盘 → 重启后读回。
// 这里不构造 MpvClient / UpdateService（它们依赖真实 mpv 与网络），播放器分支由
// M1 冒烟覆盖；本用例聚焦「读默认值 / 读写持久化 / 取值范围 / 导出导入 / 键位覆盖」。
class TestPreferences : public QObject
{
    Q_OBJECT

private:
    QTemporaryDir m_dir;

    QVariant settingsValue(const Settings &settings, const QString &key)
    {
        return settings.value(key);
    }

private slots:
    // 「贴合视频比例」纯计算：宽度不变、按 DAR 出高度、夹在可用区域内、连续打开不累加。
    void fitWindowHeightCases()
    {
        const QRect avail(0, 0, 2560, 1400);
        // 16:9 / 4:3 / 2.37:1：宽度不变，按比例算高度。
        QCOMPARE(fitWindowHeight(1180, 1920, 1080, avail, 87), 664); // 1180*9/16 = 663.75
        QCOMPARE(fitWindowHeight(1180, 640, 480, avail, 87), 885);   // 1180*3/4
        QCOMPARE(fitWindowHeight(1200, 2560, 1080, avail, 0), 506);  // 1200*1080/2560

        // 连续打开不同比例：结果只依赖当前宽度，不会逐次累加变大。
        const QRect screen(0, 0, 1920, 1080);
        QCOMPARE(fitWindowHeight(1000, 4, 3, screen, 0), 750);
        QCOMPARE(fitWindowHeight(1000, 16, 9, screen, 0), 563); // 562.5 -> 563
        QCOMPARE(fitWindowHeight(1000, 21, 9, screen, 0), 429); // 428.57 -> 429

        // 超高比例被夹到可用高度，不越出屏幕。
        QCOMPARE(fitWindowHeight(2000, 1, 1, screen, 0), 1080);

        // 参数无效返回 0（调用方跳过调整）。
        QCOMPARE(fitWindowHeight(0, 1920, 1080, avail, 0), 0);
        QCOMPARE(fitWindowHeight(1180, 0, 0, avail, 0), 0);
    }

    // 播放封面缓存：超上限时按最旧优先淘汰。3.7 之前这份缓存既不统计也不淘汰。
    void coverCachePrunesOldestFirst()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        // 目录不存在时不该炸，也不该报删了什么。
        QCOMPARE(Settings::pruneCoverCacheIn(dir.path() + QStringLiteral("/nope"), 1024), 0);

        const QString thumbs = dir.path() + QStringLiteral("/thumbs");
        QVERIFY(QDir().mkpath(thumbs));
        const auto write = [&](const QString &name, const QByteArray &payload, int minutesAgo) -> QString {
            const QString path = thumbs + QLatin1Char('/') + name;
            {
                QFile f(path);
                if (!f.open(QIODevice::WriteOnly))
                    return QString();
                f.write(payload);
            }
            // mtime 决定淘汰顺序，且要单独一轮写：与 write 同一次 open 里设时间，落盘时的写入时间
            // 会把设定值盖掉（Windows 看起来正常，Linux 上三个文件就都成了「刚刚」）。
            // 另：static 的 QFile::setFileTime(name, dt) 在 Qt 里不存在，只有 QFileDevice 实例方法。
            QFile t(path);
            if (!t.open(QIODevice::ReadWrite))
                return QString();
            const bool ok = t.setFileTime(QDateTime::currentDateTime().addSecs(-60 * minutesAgo),
                                          QFileDevice::FileModificationTime);
            t.close();
            return ok ? path : QString();
        };
        const QString a = write(QStringLiteral("a.jpg"), QByteArray(40, 'x'), 30);
        const QString b = write(QStringLiteral("b.jpg"), QByteArray(40, 'x'), 20);
        const QString c = write(QStringLiteral("c.jpg"), QByteArray(40, 'x'), 10);
        QVERIFY(!a.isEmpty() && !b.isEmpty() && !c.isEmpty());
        // 淘汰顺序全靠 mtime：若文件系统没保留设定时间（三个都成了「刚刚」），
        // 排序退化成名字序，这里就构造不出「最旧在前」——跳过，而不是让断言随平台翻。
        const auto tooFresh = [](const QString &path) {
            return QFileInfo(path).lastModified().secsTo(QDateTime::currentDateTime()) < 60;
        };
        if (tooFresh(a) || tooFresh(b) || tooFresh(c))
            QSKIP("文件系统未保留写入时间，构造不出最旧优先的淘汰顺序");
        // 非 jpg 不在本缓存口径内，不能被顺手删掉。
        const QString keep = thumbs + QStringLiteral("/notes.txt");
        QFile k(keep);
        QVERIFY(k.open(QIODevice::WriteOnly));
        k.write(QByteArray(500, 'y'));
        k.close();

        // 120 B 里只留 90：最旧的 a 被淘汰，b/c 留下。
        QCOMPARE(Settings::pruneCoverCacheIn(thumbs, 90), 1);
        QVERIFY(!QFileInfo::exists(a));
        QVERIFY(QFileInfo::exists(b));
        QVERIFY(QFileInfo::exists(c));
        QVERIFY(QFileInfo::exists(keep));

        // 再压到 40：继续淘汰次旧的 b。
        QCOMPARE(Settings::pruneCoverCacheIn(thumbs, 40), 1);
        QVERIFY(!QFileInfo::exists(b));
        QVERIFY(QFileInfo::exists(c));

        // 已经在上限内：不动。
        QCOMPARE(Settings::pruneCoverCacheIn(thumbs, 40), 0);
        QCOMPARE(Settings::pruneCoverCacheIn(thumbs, 4096), 0);
    }

    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        AppPaths::setConfigDirOverride(m_dir.path());
    }

    void cleanupTestCase()
    {
        AppPaths::setConfigDirOverride(QString());
    }

    void defaultsFromEmptySettings()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);

        QCOMPARE(prefs.compactBreakpoint(), 560);
        QVERIFY(!prefs.restoreLastSession());
        QVERIFY(prefs.autoPlay());
        QVERIFY(prefs.fitWindowToVideo());
        QVERIFY(!prefs.startMaximized());
        QVERIFY(!prefs.closeToTray());
        QVERIFY(!prefs.minimizeToTray());
        QVERIFY(!prefs.confirmExit());
        QCOMPARE(prefs.logLevel(), QStringLiteral("info"));

        QCOMPARE(prefs.hwdecMode(), QStringLiteral("auto"));
        QCOMPARE(prefs.cacheSeconds(), 0);
        QVERIFY(prefs.toneMapping());
        QCOMPARE(prefs.targetPeakNits(), 1000);
        QCOMPARE(prefs.deinterlace(), QStringLiteral("auto"));
        QVERIFY(prefs.resumePlayback());
        QVERIFY(!prefs.autoNext());

        QCOMPARE(prefs.subtitleFontSize(), 15);
        QCOMPARE(prefs.subtitleColor(), QStringLiteral("#ffffff"));
        QCOMPARE(prefs.subtitleOutline(), 1.0);
        QCOMPARE(prefs.subtitleDelay(), 0.0);
        QCOMPARE(prefs.subtitlePosition(), 8);
        QVERIFY(prefs.autoLoadSubtitles());
        QCOMPARE(prefs.subtitleEncoding(), QStringLiteral("auto"));

        QCOMPARE(prefs.audioDevice(), QStringLiteral("auto"));
        QCOMPARE(prefs.audioChannels(), QStringLiteral("auto"));
        QCOMPARE(prefs.audioDelay(), 0.0);

        QCOMPARE(prefs.updateChannel(), QStringLiteral("stable"));
        QVERIFY(prefs.autoCheckUpdates());
        QCOMPARE(prefs.updateProxy(), QStringLiteral("system"));
        QVERIFY(prefs.downloadDir().isEmpty());

        QCOMPARE(prefs.thumbCacheLimitMb(), 2000);
        QCOMPARE(prefs.logRetentionDays(), 14);
        QVERIFY(prefs.storageNotice().isEmpty());
        QCOMPARE(prefs.language(), QStringLiteral("system"));

        // 无 MpvClient / ActionRegistry 时辅助接口必须安全返回空值。
        QVERIFY(prefs.audioDevices().isEmpty());
        QVERIFY(prefs.keyRows().isEmpty());
        QVERIFY(prefs.keySpec(QStringLiteral("play_pause")).isEmpty());
        QVERIFY(prefs.specForKey(Qt::Key_Space, Qt::NoModifier).isEmpty());
        QVERIFY(prefs.keyConflicts().isEmpty());
        prefs.applyAll();
        prefs.saveSessionState();
    }

    void reloadHonoursStoredValues()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        settings.setValue(QStringLiteral("ui.restoreLastSession"), true);
        settings.setValue(QStringLiteral("ui.autoPlay"), false);
        settings.setValue(QStringLiteral("ui.startMaximized"), true);
        settings.setValue(QStringLiteral("ui.closeToTray"), true);
        settings.setValue(QStringLiteral("ui.minimizeToTray"), true);
        settings.setValue(QStringLiteral("ui.confirmExit"), true);
        settings.setValue(QStringLiteral("diag.logLevel"), QStringLiteral("debug"));
        settings.setValue(QStringLiteral("playback.hwdec"), QStringLiteral("d3d11va"));
        settings.setValue(QStringLiteral("playback.cacheSeconds"), 30);
        settings.setValue(QStringLiteral("playback.toneMapping"), false);
        settings.setValue(QStringLiteral("playback.targetPeakNits"), 1600);
        settings.setValue(QStringLiteral("playback.deinterlace"), QStringLiteral("on"));
        settings.setValue(QStringLiteral("playback.resume"), false);
        settings.setValue(QStringLiteral("playback.autoNext"), true);
        settings.setValue(QStringLiteral("sub.fontSize"), 24);
        settings.setValue(QStringLiteral("sub.color"), QStringLiteral("#ffcc00"));
        settings.setValue(QStringLiteral("sub.outline"), 2.5);
        settings.setValue(QStringLiteral("sub.delay"), -1.5);
        settings.setValue(QStringLiteral("sub.position"), 20);
        settings.setValue(QStringLiteral("sub.autoLoad"), false);
        settings.setValue(QStringLiteral("sub.encoding"), QStringLiteral("gbk"));
        settings.setValue(QStringLiteral("audio.device"), QStringLiteral("wasapi"));
        settings.setValue(QStringLiteral("audio.channels"), QStringLiteral("stereo"));
        settings.setValue(QStringLiteral("audio.delay"), 0.4);
        settings.setValue(QStringLiteral("update.channel"), QStringLiteral("alpha"));
        settings.setValue(QStringLiteral("update.autoCheck"), false);
        settings.setValue(QStringLiteral("update.proxy"), QStringLiteral("none"));
        settings.setValue(QStringLiteral("update.downloadDir"), QStringLiteral("D:/dl"));
        settings.setValue(QStringLiteral("storage.thumbCacheLimitMb"), 500);
        settings.setValue(QStringLiteral("storage.logRetentionDays"), 30);
        settings.setValue(QStringLiteral("ui.language"), QStringLiteral("en_US"));

        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);
        QVERIFY(prefs.restoreLastSession());
        QVERIFY(!prefs.autoPlay());
        QVERIFY(prefs.startMaximized());
        QVERIFY(prefs.closeToTray());
        QVERIFY(prefs.minimizeToTray());
        QVERIFY(prefs.confirmExit());
        QCOMPARE(prefs.logLevel(), QStringLiteral("debug"));

        QCOMPARE(prefs.hwdecMode(), QStringLiteral("d3d11va"));
        QCOMPARE(prefs.cacheSeconds(), 30);
        QVERIFY(!prefs.toneMapping());
        QCOMPARE(prefs.targetPeakNits(), 1600);
        QCOMPARE(prefs.deinterlace(), QStringLiteral("on"));
        QVERIFY(!prefs.resumePlayback());
        QVERIFY(prefs.autoNext());

        QCOMPARE(prefs.subtitleFontSize(), 24);
        QCOMPARE(prefs.subtitleColor(), QStringLiteral("#ffcc00"));
        QCOMPARE(prefs.subtitleOutline(), 2.5);
        QCOMPARE(prefs.subtitleDelay(), -1.5);
        QCOMPARE(prefs.subtitlePosition(), 20);
        QVERIFY(!prefs.autoLoadSubtitles());
        QCOMPARE(prefs.subtitleEncoding(), QStringLiteral("gbk"));

        QCOMPARE(prefs.audioDevice(), QStringLiteral("wasapi"));
        QCOMPARE(prefs.audioChannels(), QStringLiteral("stereo"));
        QCOMPARE(prefs.audioDelay(), 0.4);

        QCOMPARE(prefs.updateChannel(), QStringLiteral("alpha"));
        QVERIFY(!prefs.autoCheckUpdates());
        QCOMPARE(prefs.updateProxy(), QStringLiteral("none"));
        QCOMPARE(prefs.downloadDir(), QStringLiteral("D:/dl"));

        QCOMPARE(prefs.thumbCacheLimitMb(), 500);
        QCOMPARE(prefs.logRetentionDays(), 30);
        QCOMPARE(prefs.language(), QStringLiteral("en_US"));
    }

    void invalidValuesFallBackToDefaults()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        // 类型不符（字符串写进整型键）与未知语言都必须回退，不能让脏配置把界面搞坏。
        settings.setValue(QStringLiteral("playback.targetPeakNits"), QStringLiteral("not-a-number"));
        settings.setValue(QStringLiteral("sub.delay"), QStringLiteral("abc"));
        settings.setValue(QStringLiteral("ui.language"), QStringLiteral("fr_FR"));
        settings.setValue(QStringLiteral("diag.logLevel"), QString());

        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);
        QCOMPARE(prefs.targetPeakNits(), 1000);
        QCOMPARE(prefs.subtitleDelay(), 0.0);
        QCOMPARE(prefs.language(), QStringLiteral("system"));
        QCOMPARE(prefs.logLevel(), QStringLiteral("info"));
    }

    void panelDockRoundTripsAndRejectsUnknown()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("settings.toml"));
        Settings settings(path);
        Settings probe(path);
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);

        // 默认 auto：未配置时按皮肤身份取（经典=卡片、工作台/沉浸=通高列），两档都让位。
        QCOMPARE(prefs.panelDock(), QStringLiteral("auto"));

        prefs.setPanelDock(QStringLiteral("squeeze"));
        QCOMPARE(prefs.panelDock(), QStringLiteral("squeeze"));
        QVERIFY(probe.load());
        QCOMPARE(probe.value(QStringLiteral("ui.panelDock")).toString(), QStringLiteral("squeeze"));

        prefs.setPanelDock(QStringLiteral("float"));
        QCOMPARE(prefs.panelDock(), QStringLiteral("float"));
        prefs.setPanelDock(QStringLiteral("auto"));
        QCOMPARE(prefs.panelDock(), QStringLiteral("auto"));

        // 只认 auto / float / squeeze：写坏回落 auto，不能让脏配置把面板几何搞成第四种形态。
        prefs.setPanelDock(QStringLiteral("docked"));
        QCOMPARE(prefs.panelDock(), QStringLiteral("auto"));
    }

    void settersClampAndPersist()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("settings.toml"));
        Settings settings(path);
        Settings probe(path);
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);

        prefs.setCacheSeconds(999);
        prefs.setTargetPeakNits(100);
        prefs.setSubtitleFontSize(200);
        prefs.setSubtitleOutline(-3.0);
        prefs.setSubtitleDelay(99.0);
        prefs.setSubtitlePosition(99);
        prefs.setAudioDelay(-20.0);
        prefs.setAudioGain(99.0);
        prefs.setThumbCacheLimitMb(1);
        prefs.setLogRetentionDays(9999);
        prefs.setLanguage(QStringLiteral("fr_FR"));

        QCOMPARE(prefs.cacheSeconds(), 120);
        QCOMPARE(prefs.targetPeakNits(), 200);
        QCOMPARE(prefs.subtitleFontSize(), 64);
        QCOMPARE(prefs.subtitleOutline(), 0.0);
        QCOMPARE(prefs.subtitleDelay(), 10.0);
        QCOMPARE(prefs.subtitlePosition(), 40);
        QCOMPARE(prefs.audioDelay(), -10.0);
        QCOMPARE(prefs.audioGain(), 20.0);
        QCOMPARE(prefs.thumbCacheLimitMb(), 100);
        QCOMPARE(prefs.logRetentionDays(), 365);
        QCOMPARE(prefs.language(), QStringLiteral("system"));

        // 每次写入都立即保存：换一个 Settings 实例直接读文件即可复核。
        QVERIFY(probe.load());
        QCOMPARE(probe.value(QStringLiteral("playback.cacheSeconds")).toInt(), 120);
        QCOMPARE(probe.value(QStringLiteral("sub.fontSize")).toInt(), 64);
        QCOMPARE(probe.value(QStringLiteral("storage.thumbCacheLimitMb")).toInt(), 100);
        // 非法语言归一为 system；它与默认值相同，按「无变化不落盘」处理。
        QCOMPARE(prefs.language(), QStringLiteral("system"));
    }

    // 命名曲线：存 → 应用 → 删，同名覆盖，空名不落盘。
    void eqCurvesRoundTripThroughDisk()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("settings.toml"));
        Settings settings(path);
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);

        prefs.setAudioEqBands(QStringLiteral("6.0,3.0,0,0,0,0,0,0,0,-3.0"));
        QVERIFY(prefs.saveAudioEqCurve(QStringLiteral("  低频轻推  ")));
        QCOMPARE(prefs.audioEqCurves().size(), 1);
        // 名字首尾空白去掉；同名再存只覆盖、不新增。
        QCOMPARE(prefs.audioEqCurves().at(0).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("低频轻推"));
        QVERIFY(prefs.saveAudioEqCurve(QStringLiteral("低频轻推")));
        QCOMPARE(prefs.audioEqCurves().size(), 1);
        // 空名不落盘：没有名字就没法在下次启动找回。
        QVERIFY(!prefs.saveAudioEqCurve(QStringLiteral("   ")));
        QCOMPARE(prefs.audioEqCurves().size(), 1);

        // 换一组十段再应用曲线：值回到存的那组，并且预设档被切到 custom（否则听不到）。
        prefs.setAudioEq(QStringLiteral("vocal"));
        prefs.setAudioEqBands(QString());
        QVERIFY(prefs.applyAudioEqCurve(QStringLiteral("低频轻推")));
        QCOMPARE(prefs.audioEq(), QStringLiteral("custom"));
        QCOMPARE(prefs.audioEqBands(), QStringLiteral("6.0,3.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,-3.0"));
        QVERIFY(!prefs.applyAudioEqCurve(QStringLiteral("没有这条")));

        // 重启复核：曲线存在配置里（一个键装 JSON 数组），不是内存态。
        // Settings 构造不读盘，必须显式 load()，否则这里读到的是空配置（踩过一次）。
        Settings probe(path);
        QVERIFY(probe.load());
        Preferences reloaded(&probe, nullptr, nullptr, nullptr, nullptr);
        QCOMPARE(reloaded.audioEqCurves().size(), 1);
        QCOMPARE(reloaded.audioEqCurves().at(0).toMap().value(QStringLiteral("bands")).toString(),
                 QStringLiteral("6.0,3.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,-3.0"));

        QVERIFY(prefs.removeAudioEqCurve(QStringLiteral("低频轻推")));
        QCOMPARE(prefs.audioEqCurves().size(), 0);
        QVERIFY(!prefs.removeAudioEqCurve(QStringLiteral("低频轻推")));
    }

    void eqCurvesReorderAndExport()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("settings.toml"));
        Settings settings(path);
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);

        for (const QString &name : {QStringLiteral("一"), QStringLiteral("二"), QStringLiteral("三")}) {
            prefs.saveAudioEqCurve(name);
        }
        QCOMPARE(prefs.audioEqCurves().size(), 3);

        // 只换一位；两端再往外交换必须被拒，不能静默夹到另一端。
        QVERIFY(prefs.moveAudioEqCurve(QStringLiteral("三"), -1));
        QCOMPARE(prefs.audioEqCurves().at(1).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("三"));
        QVERIFY(!prefs.moveAudioEqCurve(QStringLiteral("一"), -1));   // 已在首位
        QVERIFY(!prefs.moveAudioEqCurve(QStringLiteral("二"), 1));    // 已在末位
        QVERIFY(!prefs.moveAudioEqCurve(QStringLiteral("没有这条"), 1));
        QVERIFY(!prefs.moveAudioEqCurve(QStringLiteral("一"), 0));

        // 顺序要落到盘上，不只是内存里换了一下。
        Settings probe(path);
        QVERIFY(probe.load());
        Preferences reloaded(&probe, nullptr, nullptr, nullptr, nullptr);
        QCOMPARE(reloaded.audioEqCurves().size(), 3);
        QCOMPARE(reloaded.audioEqCurves().at(0).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("一"));
        QCOMPARE(reloaded.audioEqCurves().at(1).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("三"));
        QCOMPARE(reloaded.audioEqCurves().at(2).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("二"));

        // 导出/导入的实做也走显式路径（2.8.0）：曲线文件与整份配置分开，
// 测试不再需要碰真实用户配置，见下面 eqCurvesExportImport。
    }

    // 曲线导出/导入（2.8.0）：导出的 JSON 能原样导回来；同名覆盖但保持原位；
    // 到上限、坏 JSON、名字或段值无效都各有一句话交代，且一条都不落库。
    void eqCurvesExportImport()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);

        prefs.setAudioEqBands(QStringLiteral("6.0,3.0,0,0,0,0,0,0,0,-3.0"));
        QVERIFY(prefs.saveAudioEqCurve(QStringLiteral("对白增强")));
        prefs.setAudioEqBands(QStringLiteral("-4.0,0,0,0,0,0,0,0,0,4.0"));
        QVERIFY(prefs.saveAudioEqCurve(QStringLiteral("夜间")));

        // 导出形状：schema + curves，bands 是数值数组（发给别人时比逗号串好读）。
        const QString json = prefs.audioEqCurvesJson();
        const QJsonObject root = QJsonDocument::fromJson(json.toUtf8()).object();
        QCOMPARE(root.value(QStringLiteral("schema")).toString(),
                 QStringLiteral("palune.eqCurves"));
        const QJsonArray exported = root.value(QStringLiteral("curves")).toArray();
        QCOMPARE(exported.size(), 2);
        QVERIFY(exported.at(0).toObject().value(QStringLiteral("bands")).isArray());
        QCOMPARE(exported.at(0).toObject().value(QStringLiteral("bands")).toArray().size(), 10);

        // 文件往返：导出到临时路径，另起一份配置导进来，两条都在。
        const QString file = dir.filePath(QStringLiteral("curves.json"));
        QString error;
        QVERIFY(prefs.exportAudioEqCurvesTo(file, &error));
        QVERIFY(error.isEmpty());
        QVERIFY(prefs.audioEqNotice().contains(QStringLiteral("已导出 2 条")));

        Settings otherSettings(dir.filePath(QStringLiteral("other.toml")));
        Preferences fresh(&otherSettings, nullptr, nullptr, nullptr, nullptr);
        QVERIFY(fresh.importAudioEqCurvesFrom(file, &error));
        QCOMPARE(fresh.audioEqCurves().size(), 2);
        QCOMPARE(fresh.audioEqCurves().at(0).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("对白增强"));

        // 同名覆盖保持原位：只换值，顺序不动（导入不该把列表洗一遍）。
        const QString patch =
            QStringLiteral("{\"curves\":[{\"name\":\"对白增强\",\"bands\":[-1,0,0,0,0,0,0,0,0,1]}]}");
        QVERIFY(fresh.importAudioEqCurves(patch).contains(QStringLiteral("覆盖 1")));
        QCOMPARE(fresh.audioEqCurves().size(), 2);
        QCOMPARE(fresh.audioEqCurves().at(0).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("对白增强"));
        QCOMPARE(fresh.audioEqCurves().at(0).toMap().value(QStringLiteral("bands")).toString(),
                 QStringLiteral("-1.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,1.0"));
        QCOMPARE(fresh.audioEqCurves().at(1).toMap().value(QStringLiteral("name")).toString(),
                 QStringLiteral("夜间"));

        // 上限 16 条：存满之后新名字存不进去（覆盖仍可），导入的新名字也一律跳过。
        for (int i = 0; i < Preferences::kMaxEqCurves - 2; ++i)
            QVERIFY(fresh.saveAudioEqCurve(QStringLiteral("补%1").arg(i)));
        QCOMPARE(fresh.audioEqCurves().size(), Preferences::kMaxEqCurves);
        QVERIFY(!fresh.saveAudioEqCurve(QStringLiteral("第十七条")));
        QCOMPARE(fresh.audioEqCurves().size(), Preferences::kMaxEqCurves);
        QVERIFY(fresh.saveAudioEqCurve(QStringLiteral("夜间")));  // 同名覆盖不受上限挡

        const QString overflow =
            QStringLiteral("{\"curves\":[{\"name\":\"外来\",\"bands\":[1,2,3,4,5,6,7,8,9,10]}]}");
        QVERIFY(fresh.importAudioEqCurves(overflow).contains(QStringLiteral("没有导入任何曲线")));
        QCOMPARE(fresh.audioEqCurves().size(), Preferences::kMaxEqCurves);

        // 坏 JSON：不落库，且说清是哪一步没读通。
        QVERIFY(fresh.importAudioEqCurves(QStringLiteral("{ 不是 json"))
                    .contains(QStringLiteral("不是合法 JSON")));
        QVERIFY(fresh.importAudioEqCurves(QStringLiteral("{}"))
                    .contains(QStringLiteral("没有曲线")));
        // 空名字与缺段值：两条都计入跳过，库里仍是 16 条。
        const QString half =
            QStringLiteral("{\"curves\":[{\"name\":\"  \",\"bands\":[0,0,0,0,0,0,0,0,0,0]},"
                           "{\"name\":\"没有段值\"}]}");
        QVERIFY(fresh.importAudioEqCurves(half).contains(QStringLiteral("跳过 2")));
        QCOMPARE(fresh.audioEqCurves().size(), Preferences::kMaxEqCurves);
    }

    // 旁通：只改听到的链，不改十段值与档位，而且不落盘（重启必须回到用户存下的音色）。
    void eqBypassKeepsValuesAndIsNotPersisted()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("settings.toml"));
        Settings settings(path);
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);
        QSignalSpy spy(&prefs, &Preferences::preferencesChanged);

        prefs.setAudioEq(QStringLiteral("custom"));
        prefs.setAudioEqBands(QStringLiteral("6.0,3.0,0,0,0,0,0,0,0,-3.0"));
        QVERIFY(!prefs.audioEqBypass());

        prefs.setAudioEqBypass(true);
        QVERIFY(prefs.audioEqBypass());
        // 关键：旁通期间十段与档位一个都不许动，否则关掉旁通就找不回来了。
        QCOMPARE(prefs.audioEq(), QStringLiteral("custom"));
        QCOMPARE(prefs.audioEqBands(), QStringLiteral("6.0,3.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,-3.0"));

        const int after = spy.count();
        prefs.setAudioEqBypass(true);   // 同值不重复广播
        QCOMPARE(spy.count(), after);

        Settings probe(path);
        QVERIFY(probe.load());
        Preferences reloaded(&probe, nullptr, nullptr, nullptr, nullptr);
        QVERIFY(!reloaded.audioEqBypass());
        QCOMPARE(reloaded.audioEqBands(), QStringLiteral("6.0,3.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,-3.0"));
    }

    void settersNoOpWhenUnchanged()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);
        QSignalSpy spy(&prefs, &Preferences::preferencesChanged);
        const int before = spy.count();

        prefs.setAutoPlay(prefs.autoPlay());
        prefs.setStartMaximized(prefs.startMaximized());
        prefs.setCloseToTray(prefs.closeToTray());
        prefs.setMinimizeToTray(prefs.minimizeToTray());
        prefs.setConfirmExit(prefs.confirmExit());
        prefs.setRestoreLastSession(prefs.restoreLastSession());
        prefs.setHwdecMode(prefs.hwdecMode());
        prefs.setCacheSeconds(prefs.cacheSeconds());
        prefs.setToneMapping(prefs.toneMapping());
        prefs.setTargetPeakNits(prefs.targetPeakNits());
        prefs.setDeinterlace(prefs.deinterlace());
        prefs.setResumePlayback(prefs.resumePlayback());
        prefs.setAutoNext(prefs.autoNext());
        prefs.setSubtitleFontSize(prefs.subtitleFontSize());
        prefs.setSubtitleColor(prefs.subtitleColor());
        prefs.setSubtitleOutline(prefs.subtitleOutline());
        prefs.setSubtitleDelay(prefs.subtitleDelay());
        prefs.setSubtitlePosition(prefs.subtitlePosition());
        prefs.setAutoLoadSubtitles(prefs.autoLoadSubtitles());
        prefs.setSubtitleEncoding(prefs.subtitleEncoding());
        prefs.setAudioDevice(prefs.audioDevice());
        prefs.setAudioChannels(prefs.audioChannels());
        prefs.setAudioDelay(prefs.audioDelay());
        prefs.setUpdateChannel(prefs.updateChannel());
        prefs.setAutoCheckUpdates(prefs.autoCheckUpdates());
        prefs.setUpdateProxy(prefs.updateProxy());
        prefs.setDownloadDir(prefs.downloadDir());
        prefs.setThumbCacheLimitMb(prefs.thumbCacheLimitMb());
        prefs.setLogRetentionDays(prefs.logRetentionDays());
        prefs.setLanguage(prefs.language());

        QCOMPARE(spy.count(), before);
    }

    void everySetterEmitsAndRoundTrips()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("settings.toml"));
        Settings settings(path);
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);
        QSignalSpy spy(&prefs, &Preferences::preferencesChanged);
        prefs.setAutoPlay(false);
        prefs.setStartMaximized(true);
        prefs.setCloseToTray(true);
        prefs.setMinimizeToTray(true);
        prefs.setConfirmExit(true);
        prefs.setRestoreLastSession(true);
        prefs.setHwdecMode(QStringLiteral("vaapi"));
        prefs.setCacheSeconds(45);
        prefs.setToneMapping(false);
        prefs.setTargetPeakNits(1500);
        prefs.setDeinterlace(QStringLiteral("off"));
        prefs.setScaleAlgorithm(QStringLiteral("lanczos"));
        prefs.setResumePlayback(false);
        prefs.setAutoNext(true);
        prefs.setSubtitleFontSize(18);
        prefs.setSubtitleColor(QStringLiteral("#00ff00"));
        prefs.setSubtitleOutline(1.5);
        prefs.setSubtitleDelay(1.25);
        prefs.setSubtitlePosition(12);
        prefs.setAutoLoadSubtitles(false);
        prefs.setSubtitleEncoding(QStringLiteral("utf-8"));
        prefs.setAudioDevice(QStringLiteral("coreaudio"));
        prefs.setAudioChannels(QStringLiteral("mono"));
        prefs.setAudioDelay(-0.5);
        prefs.setAudioGain(3.5);
        prefs.setUpdateChannel(QStringLiteral("rc"));
        prefs.setAutoCheckUpdates(false);
        prefs.setDownloadDir(QStringLiteral("E:/media"));
        prefs.setThumbCacheLimitMb(800);
        prefs.setLogRetentionDays(7);
        prefs.setLanguage(QStringLiteral("zh_CN"));
        QCOMPARE(spy.count(), 31);

        Settings reloaded(path);
        QVERIFY(reloaded.load());
        Preferences again(&reloaded, nullptr, nullptr, nullptr, nullptr);
        QVERIFY(!again.autoPlay());
        QCOMPARE(again.hwdecMode(), QStringLiteral("vaapi"));
        QCOMPARE(again.cacheSeconds(), 45);
        QCOMPARE(again.subtitleFontSize(), 18);
        QCOMPARE(again.subtitleOutline(), 1.5);
        QCOMPARE(again.subtitleDelay(), 1.25);
        QCOMPARE(again.audioDelay(), -0.5);
        QCOMPARE(again.audioGain(), 3.5);
        QCOMPARE(again.scaleAlgorithm(), QStringLiteral("lanczos"));
        QCOMPARE(again.updateChannel(), QStringLiteral("rc"));
        QCOMPARE(again.downloadDir(), QStringLiteral("E:/media"));
        QCOMPARE(again.thumbCacheLimitMb(), 800);
        QCOMPARE(again.logRetentionDays(), 7);
        QCOMPARE(again.language(), QStringLiteral("zh_CN"));
    }

    void logLevelRejectsUnknownName()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);
        prefs.setLogLevel(QStringLiteral("warn"));
        QCOMPARE(prefs.logLevel(), QStringLiteral("warn"));
        // 非法级别不写入，保持上一个有效值。
        prefs.setLogLevel(QStringLiteral("verbose"));
        QCOMPARE(prefs.logLevel(), QStringLiteral("warn"));
        prefs.setLogLevel(QStringLiteral("info"));
        QCOMPARE(prefs.logLevel(), QStringLiteral("info"));
    }

    void updateProxyModes()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);

        // 非法片段（不是 host:port）不生效：只校验分支被执行且配置值原样保留。
        prefs.setUpdateProxy(QStringLiteral("manual:broken"));
        QCOMPARE(prefs.updateProxy(), QStringLiteral("manual:broken"));

        prefs.setUpdateProxy(QStringLiteral("none"));
        QCOMPARE(QNetworkProxy::applicationProxy().type(), QNetworkProxy::NoProxy);

        prefs.setUpdateProxy(QStringLiteral("manual:127.0.0.1:7890"));
        const QNetworkProxy proxy = QNetworkProxy::applicationProxy();
        QCOMPARE(proxy.type(), QNetworkProxy::HttpProxy);
        QCOMPARE(proxy.hostName(), QStringLiteral("127.0.0.1"));
        QCOMPARE(proxy.port(), static_cast<quint16>(7890));

        // system：交给 Qt 读取系统配置，不在这里断言具体类型。
        prefs.setUpdateProxy(QStringLiteral("system"));
        QCOMPARE(prefs.updateProxy(), QStringLiteral("system"));
    }

    void downloadDirEffective()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);
        QVERIFY(prefs.downloadDirEffective().contains(QStringLiteral("Palune")));
        prefs.setDownloadDir(QStringLiteral("D:/downloads/palune"));
        QCOMPARE(prefs.downloadDirEffective(), QStringLiteral("D:/downloads/palune"));
    }

    void keyBindingsFlowThroughActionRegistry()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        ActionRegistry actions;
        Preferences prefs(&settings, nullptr, nullptr, nullptr, &actions);

        const QVector<ActionRegistry::Action> table = ActionRegistry::actionTable();
        QVERIFY(!table.isEmpty());
        const QString id = table.first().id;

        const QVariantList rows = prefs.keyRows();
        QCOMPARE(rows.size(), table.size());
        QCOMPARE(rows.first().toMap().value(QStringLiteral("id")).toString(), id);

        prefs.setKeyBinding(id, QStringLiteral("F7"));
        QCOMPARE(prefs.keySpec(id), QStringLiteral("F7"));
        settings.load();
        QVERIFY(settings.value(QStringLiteral("keys.") + id).isValid());

        QVariantList switched = prefs.keyRows();
        QVERIFY(switched.first().toMap().value(QStringLiteral("custom")).toBool());

        prefs.clearKeyBinding(id);
        QCOMPARE(prefs.keySpec(id), QString());

        prefs.resetKeyBinding(id);
        QVERIFY(!settings.value(QStringLiteral("keys.") + id).isValid());

        // 空 id 与空指针防护分支。
        prefs.setKeyBinding(QString(), QStringLiteral("F8"));
        prefs.clearKeyBinding(QString());
        prefs.resetKeyBinding(QString());

        QSignalSpy spy(&prefs, &Preferences::preferencesChanged);
        prefs.setKeyBinding(id, QStringLiteral("F9"));
        QCOMPARE(spy.count(), 1);
    }

    // 2.10 新增两组偏好：调整提示（开关 / 位置 / 尺寸）与鼠标（单击 / 双击 / 滚轮 / 侧键 / 右键菜单）。
    // 位置与尺寸是白名单三档，脏值必须回默认——它们直接换算成像素与锚点，写坏会画到画外。
    void osdAndMousePreferences()
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("settings.toml"));
        Settings settings(path);
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);

        // 出厂：提示开、顶部居中、标准宽度；鼠标沿用 2.9 及以前的实际行为。
        QVERIFY(prefs.osdEnabled());
        QCOMPARE(prefs.osdPosition(), QStringLiteral("top"));
        QCOMPARE(prefs.osdSize(), QStringLiteral("standard"));
        QCOMPARE(prefs.clickAction(), QStringLiteral("playPause"));
        QCOMPARE(prefs.doubleClickAction(), QStringLiteral("fullscreen"));
        QCOMPARE(prefs.wheelAction(), QStringLiteral("volume"));
        QCOMPARE(prefs.wheelVolumeStep(), 5);
        QCOMPARE(prefs.sideButtonAction(), QStringLiteral("prevEpisode"));
        QVERIFY(prefs.contextMenuOnRightClick());
        // 3.1 新增：滚轮方向 / 滚轮跳转步长 / 控制条唤出延迟 / OSD 边距，出厂都是旧行为。
        QVERIFY(!prefs.wheelInverted());
        QCOMPARE(prefs.wheelSeekStepSec(), 10);
        QCOMPARE(prefs.chromeRevealDelayMs(), 0);
        QCOMPARE(prefs.osdMargin(), QStringLiteral("standard"));
        // 双击间隔取系统值：单测只有 QCoreApplication，必须走 400ms 兜底而不是崩在空 styleHints 上。
        QVERIFY(prefs.doubleClickIntervalMs() > 0);

        // 脏值：未知档位一律回默认，不保留写坏的值。
        settings.setValue(QStringLiteral("ui.osdPosition"), QStringLiteral("left"));
        settings.setValue(QStringLiteral("ui.osdSize"), QStringLiteral("huge"));
        settings.setValue(QStringLiteral("mouse.clickAction"), QStringLiteral("seek"));
        settings.setValue(QStringLiteral("mouse.doubleClickAction"), QStringLiteral("stop"));
        settings.setValue(QStringLiteral("mouse.wheelAction"), QStringLiteral("zoom"));
        settings.setValue(QStringLiteral("mouse.wheelVolumeStep"), 9);
        settings.setValue(QStringLiteral("mouse.sideButtonAction"), QStringLiteral("pause"));
        settings.setValue(QStringLiteral("mouse.wheelSeekStepSec"), 7);
        settings.setValue(QStringLiteral("ui.chromeRevealDelayMs"), 500);
        settings.setValue(QStringLiteral("ui.osdMargin"), QStringLiteral("huge"));
        Preferences dirty(&settings, nullptr, nullptr, nullptr, nullptr);
        QCOMPARE(dirty.osdPosition(), QStringLiteral("top"));
        QCOMPARE(dirty.osdSize(), QStringLiteral("standard"));
        QCOMPARE(dirty.clickAction(), QStringLiteral("playPause"));
        QCOMPARE(dirty.doubleClickAction(), QStringLiteral("fullscreen"));
        QCOMPARE(dirty.wheelAction(), QStringLiteral("volume"));
        QCOMPARE(dirty.wheelVolumeStep(), 5);
        QCOMPARE(dirty.sideButtonAction(), QStringLiteral("prevEpisode"));
        QCOMPARE(dirty.wheelSeekStepSec(), 10);
        QCOMPARE(dirty.chromeRevealDelayMs(), 0);
        QCOMPARE(dirty.osdMargin(), QStringLiteral("standard"));

        // 白名单里的值要原样读回（三档位置、三档宽度、三档步长都得能选到）。
        QTemporaryDir storedDir;
        Settings stored(storedDir.filePath(QStringLiteral("settings.toml")));
        stored.setValue(QStringLiteral("ui.osdEnabled"), false);
        stored.setValue(QStringLiteral("ui.osdPosition"), QStringLiteral("bottom"));
        stored.setValue(QStringLiteral("ui.osdSize"), QStringLiteral("wide"));
        stored.setValue(QStringLiteral("mouse.clickAction"), QStringLiteral("none"));
        stored.setValue(QStringLiteral("mouse.doubleClickAction"), QStringLiteral("playPause"));
        stored.setValue(QStringLiteral("mouse.wheelAction"), QStringLiteral("seek"));
        stored.setValue(QStringLiteral("mouse.wheelVolumeStep"), 1);
        stored.setValue(QStringLiteral("mouse.sideButtonAction"), QStringLiteral("nextEpisode"));
        stored.setValue(QStringLiteral("mouse.contextMenuOnRightClick"), false);
        Preferences readBack(&stored, nullptr, nullptr, nullptr, nullptr);
        QVERIFY(!readBack.osdEnabled());
        QCOMPARE(readBack.osdPosition(), QStringLiteral("bottom"));
        QCOMPARE(readBack.osdSize(), QStringLiteral("wide"));
        QCOMPARE(readBack.clickAction(), QStringLiteral("none"));
        QCOMPARE(readBack.doubleClickAction(), QStringLiteral("playPause"));
        QCOMPARE(readBack.wheelAction(), QStringLiteral("seek"));
        QCOMPARE(readBack.wheelVolumeStep(), 1);
        QCOMPARE(readBack.sideButtonAction(), QStringLiteral("nextEpisode"));
        QVERIFY(!readBack.contextMenuOnRightClick());

        // 写入即落盘：换一个 Settings 实例读文件即可复核。
        prefs.setOsdPosition(QStringLiteral("center"));
        prefs.setOsdSize(QStringLiteral("narrow"));
        prefs.setOsdEnabled(false);
        prefs.setClickAction(QStringLiteral("none"));
        prefs.setDoubleClickAction(QStringLiteral("playPause"));
        prefs.setWheelAction(QStringLiteral("seek"));
        prefs.setWheelVolumeStep(2);
        prefs.setSideButtonAction(QStringLiteral("nextEpisode"));
        prefs.setContextMenuOnRightClick(false);
        prefs.setWheelInverted(true);
        prefs.setWheelSeekStepSec(5);
        prefs.setChromeRevealDelayMs(300);
        prefs.setOsdMargin(QStringLiteral("loose"));
        QCOMPARE(prefs.osdPosition(), QStringLiteral("center"));
        QCOMPARE(prefs.osdSize(), QStringLiteral("narrow"));
        QCOMPARE(prefs.wheelVolumeStep(), 2);

        Settings probe(path);
        QVERIFY(probe.load());
        QCOMPARE(probe.value(QStringLiteral("ui.osdEnabled")).toBool(), false);
        QCOMPARE(probe.value(QStringLiteral("ui.osdPosition")).toString(), QStringLiteral("center"));
        QCOMPARE(probe.value(QStringLiteral("ui.osdSize")).toString(), QStringLiteral("narrow"));
        QCOMPARE(probe.value(QStringLiteral("mouse.clickAction")).toString(), QStringLiteral("none"));
        QCOMPARE(probe.value(QStringLiteral("mouse.doubleClickAction")).toString(),
                 QStringLiteral("playPause"));
        QCOMPARE(probe.value(QStringLiteral("mouse.wheelAction")).toString(), QStringLiteral("seek"));
        QCOMPARE(probe.value(QStringLiteral("mouse.wheelVolumeStep")).toInt(), 2);
        QCOMPARE(probe.value(QStringLiteral("mouse.sideButtonAction")).toString(),
                 QStringLiteral("nextEpisode"));
        QCOMPARE(probe.value(QStringLiteral("mouse.contextMenuOnRightClick")).toBool(), false);
        QCOMPARE(probe.value(QStringLiteral("mouse.wheelInverted")).toBool(), true);
        QCOMPARE(probe.value(QStringLiteral("mouse.wheelSeekStepSec")).toInt(), 5);
        QCOMPARE(probe.value(QStringLiteral("ui.chromeRevealDelayMs")).toInt(), 300);
        QCOMPARE(probe.value(QStringLiteral("ui.osdMargin")).toString(), QStringLiteral("loose"));

        // setter 也要夹：越界值与非法字符串落到默认档，不留第四种形态。
        prefs.setOsdPosition(QStringLiteral("left"));
        prefs.setOsdSize(QStringLiteral("huge"));
        prefs.setClickAction(QStringLiteral("seek"));
        prefs.setDoubleClickAction(QStringLiteral("stop"));
        prefs.setWheelAction(QStringLiteral("zoom"));
        prefs.setWheelVolumeStep(9);
        prefs.setSideButtonAction(QStringLiteral("pause"));
        prefs.setWheelSeekStepSec(7);
        prefs.setChromeRevealDelayMs(500);
        prefs.setOsdMargin(QStringLiteral("huge"));
        QCOMPARE(prefs.osdPosition(), QStringLiteral("top"));
        QCOMPARE(prefs.osdSize(), QStringLiteral("standard"));
        QCOMPARE(prefs.clickAction(), QStringLiteral("playPause"));
        QCOMPARE(prefs.doubleClickAction(), QStringLiteral("fullscreen"));
        QCOMPARE(prefs.wheelAction(), QStringLiteral("volume"));
        QCOMPARE(prefs.wheelVolumeStep(), 5);
        QCOMPARE(prefs.sideButtonAction(), QStringLiteral("prevEpisode"));
        QCOMPARE(prefs.wheelSeekStepSec(), 10);
        QCOMPARE(prefs.chromeRevealDelayMs(), 0);
        QCOMPARE(prefs.osdMargin(), QStringLiteral("standard"));

        // 同值再设不发信号（设置页每点一次都会回写一遍）。
        QSignalSpy spy(&prefs, &Preferences::preferencesChanged);
        prefs.setOsdPosition(prefs.osdPosition());
        prefs.setOsdSize(prefs.osdSize());
        prefs.setWheelVolumeStep(prefs.wheelVolumeStep());
        prefs.setContextMenuOnRightClick(prefs.contextMenuOnRightClick());
        prefs.setOsdEnabled(prefs.osdEnabled());
        QCOMPARE(spy.count(), 0);

        // 没有 ActionRegistry 时（纯设置页、无键位表）：不自造档位，也不往配置里写 keys.*。
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("custom"));
        prefs.applyKeyPreset(QStringLiteral("mpv"));
        QVERIFY(!settings.value(QStringLiteral("keys.seekForward60")).isValid());
    }

    // 键位预设：四档登记成表，应用即覆盖整套 keys.*，并且能从当前覆盖反推「现在用的是哪一档」。
    void keyPresetsApplyAndDetect()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        ActionRegistry actions;
        Preferences prefs(&settings, nullptr, nullptr, nullptr, &actions);

        const QVariantList presets = prefs.keyPresets();
        QCOMPARE(presets.size(), 6);
        QCOMPARE(presets.at(0).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("palune"));
        QCOMPARE(presets.at(1).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("mpv"));
        QCOMPARE(presets.at(2).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("vlc"));
        QCOMPARE(presets.at(3).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("classic"));
        // 3.6 新增两档键位习惯：多媒体键与 JKL 键。
        QCOMPARE(presets.at(4).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("media"));
        QCOMPARE(presets.at(5).toMap().value(QStringLiteral("id")).toString(), QStringLiteral("jkl"));
        // 出厂档不登记任何覆盖，count = 0；其余档都得登记过键，否则等于「点了没反应」。
        QCOMPARE(presets.at(0).toMap().value(QStringLiteral("count")).toInt(), 0);
        QVERIFY(presets.at(1).toMap().value(QStringLiteral("count")).toInt() > 0);
        QVERIFY(!presets.at(2).toMap().value(QStringLiteral("label")).toString().isEmpty());

        // 没有任何 keys.* 覆盖时就是出厂档。
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("palune"));

        // 预设表统一用 Ctrl 书写，落进覆盖前按平台换算：macOS 上必须是 Command，
        // 否则整套预设会绑到 Control 上，按下去什么都不发生（macOS CI 抓到过这一条）。
        QCOMPARE(ActionRegistry::platformKeySpec(QStringLiteral("Ctrl+["), QStringLiteral("macos")),
                 QStringLiteral("Meta+["));
        QCOMPARE(ActionRegistry::platformKeySpec(QStringLiteral("Ctrl+["), QStringLiteral("windows")),
                 QStringLiteral("Ctrl+["));

        // 应用 mpv：方向键改成跳 60 秒，停止键被显式解绑（与截图键同键，留着会吃掉一个）。
        prefs.applyKeyPreset(QStringLiteral("mpv"));
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("mpv"));
        QCOMPARE(prefs.keySpec(QStringLiteral("seekForward60")), QStringLiteral("Up"));
        QCOMPARE(prefs.keySpec(QStringLiteral("volumeUp")), QStringLiteral("0"));
        QCOMPARE(prefs.keySpec(QStringLiteral("stop")), QString());
        QVERIFY(settings.value(QStringLiteral("keys.stop")).isValid());

        // 换到 VLC：上一个预设留下的「停止键解绑」不能跟着过来。
        // 预设表写的是 Ctrl，落进覆盖时按平台换算（macOS 是 Command），所以期望值也走同一条换算。
        prefs.applyKeyPreset(QStringLiteral("vlc"));
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("vlc"));
        QCOMPARE(prefs.keySpec(QStringLiteral("seekForward60")),
                 ActionRegistry::platformKeySpec(QStringLiteral("Ctrl+Right")));
        QVERIFY(!settings.value(QStringLiteral("keys.stop")).isValid());
        QVERIFY(!settings.value(QStringLiteral("keys.volumeUp")).isValid());

        prefs.applyKeyPreset(QStringLiteral("classic"));
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("classic"));
        QCOMPARE(prefs.keySpec(QStringLiteral("toggleFullscreen")), QStringLiteral("Return"));

        // 手改一项就退出预设判定：设置页据此显示「键位已被手工改动」。
        prefs.setKeyBinding(QStringLiteral("seekForward10"), QStringLiteral("F5"));
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("custom"));

        // 未知 id 不动任何键位。
        prefs.applyKeyPreset(QStringLiteral("nope"));
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("custom"));
        QCOMPARE(prefs.keySpec(QStringLiteral("seekForward10")), QStringLiteral("F5"));

        // 回到出厂：所有覆盖清空，包括刚才手改的那一项。
        prefs.resetAllKeyBindings();
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("palune"));
        QVERIFY(!settings.value(QStringLiteral("keys.seekForward10")).isValid());
        QVERIFY(!settings.value(QStringLiteral("keys.toggleFullscreen")).isValid());
    }

    // 撤销上次应用：应用预设会整份重写 keys.*，误点一次不该只能逐条改回来。
    // 快照要连「显式解绑」（空串覆盖）一起记住，否则撤销后那一项会回到出厂键位。
    void keyPresetUndoRestoresOverrides()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        ActionRegistry actions;
        Preferences prefs(&settings, nullptr, nullptr, nullptr, &actions);

        // 还没应用过：按钮不该出现，硬调是 no-op。
        QVERIFY(!prefs.canUndoKeyPreset());
        QVERIFY(prefs.keyPresetUndoLabel().isEmpty());
        prefs.undoKeyPreset();
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("palune"));

        // 先造一套手工键位：一项改成 F5，一项显式解绑（空串也是覆盖）。
        prefs.setKeyBinding(QStringLiteral("seekForward10"), QStringLiteral("F5"));
        prefs.setKeyBinding(QStringLiteral("volumeUp"), QString());
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("custom"));

        // 应用 VLC：整套被改写，快照记的是「应用之前那套手工键位」，所以文案没有预设名。
        prefs.applyKeyPreset(QStringLiteral("vlc"));
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("vlc"));
        QVERIFY(prefs.canUndoKeyPreset());
        QVERIFY(prefs.keyPresetUndoLabel().isEmpty());
        QCOMPARE(prefs.keySpec(QStringLiteral("seekForward10")), QStringLiteral("Right"));

        // 撤销：两份覆盖都回到应用之前，连空串那一项也在。
        QSignalSpy spy(&prefs, &Preferences::preferencesChanged);
        prefs.undoKeyPreset();
        QCOMPARE(spy.count(), 1);
        QCOMPARE(prefs.keySpec(QStringLiteral("seekForward10")), QStringLiteral("F5"));
        QVERIFY(settings.value(QStringLiteral("keys.volumeUp")).isValid());
        QCOMPARE(settings.value(QStringLiteral("keys.volumeUp")).toString(), QString());
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("custom"));
        // 快照用掉即作废，再撤一次不动任何键位。
        QVERIFY(!prefs.canUndoKeyPreset());
        prefs.undoKeyPreset();
        QCOMPARE(prefs.keySpec(QStringLiteral("seekForward10")), QStringLiteral("F5"));

        // 落盘也要是撤销后的那一套（换个 Settings 实例读文件复核）。
        Settings probe(dir.filePath(QStringLiteral("settings.toml")));
        QVERIFY(probe.load());
        QCOMPARE(probe.value(QStringLiteral("keys.seekForward10")).toString(), QStringLiteral("F5"));
        QCOMPARE(probe.value(QStringLiteral("keys.volumeUp")).toString(), QString());

        // 从预设换到预设：快照记的是上一档，撤销等于回上一档，按钮文案带上档名。
        prefs.applyKeyPreset(QStringLiteral("mpv"));
        prefs.applyKeyPreset(QStringLiteral("classic"));
        QVERIFY(prefs.canUndoKeyPreset());
        QCOMPARE(prefs.keyPresetUndoLabel(), QStringLiteral("mpv"));
        prefs.undoKeyPreset();
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("mpv"));

        // 没有 ActionRegistry 时不自造快照（设置页在无键位表的环境里也能画）。
        Preferences bare(&settings, nullptr, nullptr, nullptr, nullptr);
        bare.applyKeyPreset(QStringLiteral("vlc"));
        QVERIFY(!bare.canUndoKeyPreset());
    }

    // 应用预设是整份重写：界面要当场说清「覆盖了你手工改过的哪几项」。
    // 难点在判据——预设自己带来的那份覆盖不是手工改动，否则从 mpv 切 VLC 会报「覆盖 15 项」。
    void keyPresetOverwrittenReportsOnlyHandEdits()
    {
        QTemporaryDir dir;
        Settings settings(dir.filePath(QStringLiteral("settings.toml")));
        ActionRegistry actions;
        Preferences prefs(&settings, nullptr, nullptr, nullptr, &actions);

        // 出厂直接应用：没有手工覆盖，回执必须为空（否则每次切换都挂一条红字）。
        QVERIFY(prefs.keyPresetOverwritten().isEmpty());
        prefs.applyKeyPreset(QStringLiteral("mpv"));
        QVERIFY(prefs.keyPresetOverwritten().isEmpty());

        // 预设换预设：上一个预设的覆盖全部属于它自己，仍不算手工。
        prefs.applyKeyPreset(QStringLiteral("vlc"));
        QVERIFY(prefs.keyPresetOverwritten().isEmpty());

        // 在 VLC 上手工改一项，再切到经典：只报这一项。
        prefs.setKeyBinding(QStringLiteral("seekForward10"), QStringLiteral("F5"));
        QCOMPARE(prefs.activeKeyPreset(), QStringLiteral("custom"));
        prefs.applyKeyPreset(QStringLiteral("classic"));
        QVariantList rows = prefs.keyPresetOverwritten();
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows.first().toMap().value(QStringLiteral("id")).toString(),
                 QStringLiteral("seekForward10"));
        QVERIFY(!rows.first().toMap().value(QStringLiteral("label")).toString().isEmpty());

        // 撤销即还原：回执跟着消失，不能一直挂着说「覆盖了 1 项」。
        prefs.undoKeyPreset();
        QVERIFY(prefs.keyPresetOverwritten().isEmpty());
        QCOMPARE(prefs.keySpec(QStringLiteral("seekForward10")), QStringLiteral("F5"));

        // 手改两项 + 一项显式解绑，切回出厂：三项都算被覆盖。
        prefs.setKeyBinding(QStringLiteral("volumeUp"), QString());
        prefs.applyKeyPreset(QStringLiteral("palune"));
        rows = prefs.keyPresetOverwritten();
        QCOMPARE(rows.size(), 2);
        QSet<QString> ids;
        for (const QVariant &row : rows)
            ids.insert(row.toMap().value(QStringLiteral("id")).toString());
        QVERIFY(ids.contains(QStringLiteral("seekForward10")));
        QVERIFY(ids.contains(QStringLiteral("volumeUp")));
    }

    void exportAndImportConfig()
    {
        QTemporaryDir dir;
        Settings settings(AppPaths::settingsFile());
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);
        settings.setTheme(QStringLiteral("C"));
        QVERIFY(settings.save());

        const QString exportPath = dir.filePath(QStringLiteral("export/nested/palune-settings.toml"));
        QString error;
        QVERIFY2(prefs.exportConfigTo(exportPath, &error), qPrintable(error));
        QVERIFY(QFileInfo::exists(exportPath));
        QVERIFY(prefs.storageNotice().contains(QStringLiteral("已导出配置")));

        // 覆盖同一路径（QFile::copy 不覆盖，代码里先删后拷）。
        QVERIFY2(prefs.exportConfigTo(exportPath, &error), qPrintable(error));
        QVERIFY2(!prefs.exportConfigTo(QString(), &error), "空路径必须拒绝");
        QVERIFY(!error.isEmpty());

        Settings probe(exportPath);
        QVERIFY(probe.load());
        QCOMPARE(probe.rawTheme(), QStringLiteral("C"));

        QVERIFY2(prefs.importConfigFrom(exportPath, &error), qPrintable(error));
        QVERIFY(prefs.storageNotice().contains(QStringLiteral("已导入配置")));

        const QString broken = dir.filePath(QStringLiteral("broken.toml"));
        QFile f(broken);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write("[ui]\ntheme B\n");
        f.close();
        error.clear();
        QVERIFY2(!prefs.importConfigFrom(broken, &error), "TOML 解析失败必须拒绝导入");
        QVERIFY(error.contains(QStringLiteral("配置格式无效")));
        QVERIFY(!prefs.importConfigFrom(dir.filePath(QStringLiteral("missing.toml")), &error));
    }

    void storageUsageAndLogRetention()
    {
        QTemporaryDir dir;
        const QString configDir = dir.path();
        AppPaths::setConfigDirOverride(configDir);
        QDir().mkpath(configDir + QStringLiteral("/library/thumbs"));
        QDir().mkpath(configDir + QStringLiteral("/logs"));

        QFile thumb(configDir + QStringLiteral("/library/thumbs/a.jpg"));
        QVERIFY(thumb.open(QIODevice::WriteOnly));
        thumb.write(QByteArray(2048, 'x'));
        thumb.close();
        QFile index(configDir + QStringLiteral("/library/index.json"));
        QVERIFY(index.open(QIODevice::WriteOnly));
        index.write(QByteArray(1024 * 1024, 'x'));
        index.close();
        QFile log(configDir + QStringLiteral("/logs/old.log"));
        QVERIFY(log.open(QIODevice::WriteOnly));
        log.write(QByteArray(3 * 1024 * 1024, 'x'));
        log.close();

        Settings settings(AppPaths::settingsFile());
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);

        const QVariantMap usage = prefs.storageUsage();
        QCOMPARE(usage.value(QStringLiteral("thumbsBytes")).toLongLong(), qint64(2048));
        QCOMPARE(usage.value(QStringLiteral("indexBytes")).toLongLong(), qint64(1024 * 1024));
        QCOMPARE(usage.value(QStringLiteral("logsBytes")).toLongLong(), qint64(3 * 1024 * 1024));
        QVERIFY(usage.value(QStringLiteral("thumbsText")).toString().endsWith(QStringLiteral("KB")));
        QVERIFY(usage.value(QStringLiteral("logsText")).toString().endsWith(QStringLiteral("MB")));
        QVERIFY(usage.value(QStringLiteral("totalText")).toString().size() > 0);
        QCOMPARE(usage.value(QStringLiteral("configDir")).toString(), configDir);

        // 把旧日志改成 60 天前，然后把保留期降到 7 天：清理逻辑必须删掉它。
        QFile oldLog(configDir + QStringLiteral("/logs/old.log"));
        const QDateTime past = QDateTime::currentDateTime().addDays(-60);
        // setFileTime 要求文件处于打开状态。
        QVERIFY(oldLog.open(QIODevice::ReadWrite));
        QVERIFY(oldLog.setFileTime(past, QFileDevice::FileModificationTime));
        oldLog.close();
        prefs.setLogRetentionDays(7);
        QVERIFY(!QFileInfo::exists(configDir + QStringLiteral("/logs/old.log")));

        AppPaths::setConfigDirOverride(m_dir.path());
    }

    void purgeRunsAtStartup()
    {
        QTemporaryDir dir;
        AppPaths::setConfigDirOverride(dir.path());
        QDir().mkpath(dir.path() + QStringLiteral("/logs"));
        QFile stale(dir.path() + QStringLiteral("/logs/stale.log"));
        QVERIFY(stale.open(QIODevice::ReadWrite));
        QVERIFY(stale.setFileTime(QDateTime::currentDateTime().addDays(-90),
                                  QFileDevice::FileModificationTime));
        stale.close();

        Settings settings(AppPaths::settingsFile());
        settings.setValue(QStringLiteral("storage.logRetentionDays"), 3);
        Preferences prefs(&settings, nullptr, nullptr, nullptr, nullptr);
        prefs.applyAll();
        QVERIFY(!QFileInfo::exists(dir.path() + QStringLiteral("/logs/stale.log")));

        AppPaths::setConfigDirOverride(m_dir.path());
    }
};

QTEST_GUILESS_MAIN(TestPreferences)
#include "tst_preferences.moc"
