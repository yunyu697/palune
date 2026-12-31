#include <QtTest>

#include "core/AppPaths.h"
#include "media/MediaLibraryService.h"
#include "settings/Settings.h"

#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

using namespace palune;

namespace {

class FakeAdapter : public MediaServerAdapter
{
public:
    explicit FakeAdapter(const QString &id) : m_id(id) {}

    Kind kind() const override { return Kind::Jellyfin; }
    QString id() const override { return m_id; }
    QString displayName() const override { return QStringLiteral("测试内容源"); }

    AuthResult authenticate(const QUrl &, const QString &, const QString &) override
    {
        AuthResult result;
        result.ok = true;
        result.token = QStringLiteral("token");
        return result;
    }
    CatalogPage fetchItems(const QString &libraryId, int offset, int limit) override
    {
        CatalogPage page;
        if (offset == 0 && limit > 0) {
            MediaItem item;
            item.id = QStringLiteral("item-1");
            item.libraryId = libraryId;
            item.name = QStringLiteral("测试影片");
            page.items << item;
        }
        return page;
    }
    QUrl playbackUrl(const MediaItem &item, PlaybackMode *mode) const override
    {
        if (mode) *mode = PlaybackMode::DirectPlay;
        return QUrl(QStringLiteral("https://example.com/") + item.id);
    }
    ProgressResult reportProgress(const QString &, const MediaItem &, const UserState &) override
    {
        return ProgressResult{true, {}};
    }
    MediaCapability capabilities() const override
    {
        MediaCapability c;
        c.auth = c.catalog = c.playback = c.progress = true;
        return c;
    }

private:
    QString m_id;
};

} // namespace

class TestMedia : public QObject
{
    Q_OBJECT

private slots:
    void emptyLibraryIsUnavailableButUsable()
    {
        MediaLibraryService service;
        QVERIFY(!service.available());
        QVERIFY(!service.paired());
        QVERIFY(service.libraries().isEmpty());
        QVERIFY(service.emptyTitle().contains(QStringLiteral("媒体库")));
        QVERIFY(service.emptyHint().contains(QStringLiteral("目录")));
        QCOMPARE(service.viewMode(), QStringLiteral("poster"));
        QVERIFY(!service.scanning());
        service.refresh(); // 不应崩溃、不联网
    }

    void adapterRegistryRejectsDuplicates()
    {
        MediaLibraryService service;
        auto first = std::make_shared<FakeAdapter>(QStringLiteral("jellyfin"));
        service.registerAdapter(first);
        service.registerAdapter(std::make_shared<FakeAdapter>(QStringLiteral("jellyfin")));
        QCOMPARE(service.adapterCount(), 1);
        service.registerAdapter(std::make_shared<FakeAdapter>(QStringLiteral("emby")));
        QCOMPARE(service.adapterCount(), 2);

        service.unregisterAdapter(QStringLiteral("emby"));
        QCOMPARE(service.adapterCount(), 1);
        service.unregisterAdapter(QStringLiteral("missing"));
        QCOMPARE(service.adapterCount(), 1);
    }

    // M4：真实目录扫描 + JSON 索引 + 失效条目清理。
    void localScanIndexesAndPrunes()
    {
        QTemporaryDir config;
        QTemporaryDir media;
        QVERIFY(config.isValid() && media.isValid());
        AppPaths::setConfigDirOverride(config.path());

        auto touch = [](const QString &path) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("x");
        };
        touch(media.path() + "/a.mp4");
        touch(media.path() + "/b.mkv");
        touch(media.path() + "/ignore.txt");

        Settings settings(config.path() + "/settings.toml");
        settings.setValue(QStringLiteral("library.roots"), QStringList{media.path()});
        QVERIFY(settings.save());
        MediaLibraryService service;
        service.setSettings(&settings);
        service.load();

        QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 2 && !service.scanning(), 30000);
        QCOMPARE(service.roots().size(), 1);
        QVERIFY(QFile::exists(service.indexFile()));

        QFile index(service.indexFile());
        QVERIFY(index.open(QIODevice::ReadOnly));
        const QJsonDocument doc = QJsonDocument::fromJson(index.readAll());
        QCOMPARE(doc.object().value(QStringLiteral("items")).toArray().size(), 2);

        // 源文件消失后重新扫描，索引里不再保留该条目。
        QVERIFY(QFile::remove(media.path() + "/a.mp4"));
        service.rescan();
        QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 1 && !service.scanning(), 30000);

        // 失效根目录在 load() 时被剔除，不参与扫描。
        settings.setValue(QStringLiteral("library.roots"),
                          QStringList{media.path(), media.path() + "/missing"});
        QVERIFY(settings.save());
        MediaLibraryService reloaded;
        reloaded.setSettings(&settings);
        reloaded.load();
        QCOMPARE(reloaded.roots().size(), 1);

        AppPaths::setConfigDirOverride(QString());
    }

    // T-118：从库移除只隐藏条目不删文件；items/localItems 同步消失，重开与重扫仍保持隐藏。
    void hiddenItemStaysHiddenAcrossReloadAndRescan()
    {
        QTemporaryDir config;
        QTemporaryDir media;
        QVERIFY(config.isValid() && media.isValid());
        AppPaths::setConfigDirOverride(config.path());

        auto touch = [](const QString &path) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("x");
        };
        const QString pathA = QDir(media.path()).filePath(QStringLiteral("hide-a.mp4"));
        const QString pathB = QDir(media.path()).filePath(QStringLiteral("keep-b.mkv"));
        touch(pathA);
        touch(pathB);

        Settings settings(config.path() + "/settings.toml");
        settings.setValue(QStringLiteral("library.roots"), QStringList{media.path()});
        QVERIFY(settings.save());
        MediaLibraryService service;
        service.setSettings(&settings);
        service.load();
        QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 2 && !service.scanning(), 30000);

        QString storedA;
        for (const QVariant &entry : service.localItems()) {
            const QVariantMap item = entry.toMap();
            if (item.value(QStringLiteral("path")).toString().endsWith(QStringLiteral("hide-a.mp4"))) {
                storedA = item.value(QStringLiteral("path")).toString();
                break;
            }
        }
        QVERIFY(!storedA.isEmpty());
        QCOMPARE(service.items().size(), 2);
        QCOMPARE(service.localItems().size(), 2);

        service.hideItems(QVariantList{storedA});
        QCOMPARE(service.itemCount(), 1);
        QCOMPARE(service.items().size(), 1);
        QCOMPARE(service.localItems().size(), 1);
        QVERIFY(QFile::exists(pathA));
        QCOMPARE(settings.value(QStringLiteral("library.hiddenPaths")).toStringList().size(), 1);

        MediaLibraryService reloaded;
        reloaded.setSettings(&settings);
        reloaded.load();
        QTRY_VERIFY_WITH_TIMEOUT(!reloaded.scanning(), 30000);
        QCOMPARE(reloaded.itemCount(), 1);
        QCOMPARE(reloaded.localItems().size(), 1);
        QVERIFY(reloaded.items().first().toMap().value(QStringLiteral("path"))
                    .toString().endsWith(QStringLiteral("keep-b.mkv")));

        reloaded.rescan();
        QTRY_VERIFY_WITH_TIMEOUT(!reloaded.scanning() && reloaded.itemCount() == 1, 30000);
        QCOMPARE(reloaded.localItems().size(), 1);

        AppPaths::setConfigDirOverride(QString());
    }

    // 拖放/粘贴目录入口（addRootPath）：只接目录，重复目录不重复加，无效路径不落盘。
    void addRootPathAcceptsOnlyDirectories()
    {
        QTemporaryDir config;
        QTemporaryDir media;
        QVERIFY(config.isValid() && media.isValid());
        AppPaths::setConfigDirOverride(config.path());

        QFile file(media.path() + "/clip.mp4");
        QVERIFY(file.open(QIODevice::WriteOnly));
        file.write("x");
        file.close();

        Settings settings(config.path() + "/settings.toml");
        MediaLibraryService service;
        service.setSettings(&settings);
        service.load();

        // 文件、空串、不存在的路径都不是目录：返回 2，且不写进 roots。
        QCOMPARE(service.addRootPath(media.path() + "/clip.mp4"), 2);
        QCOMPARE(service.addRootPath(QString()), 2);
        QCOMPARE(service.addRootPath(media.path() + "/nope"), 2);
        QCOMPARE(service.roots().size(), 0);

        // 真实目录：0，落进 roots 并持久化；第二次同一条返回 1（已存在）。
        QCOMPARE(service.addRootPath(media.path()), 0);
        const QString normalized = QDir::fromNativeSeparators(QFileInfo(media.path()).absoluteFilePath());
        QCOMPARE(service.roots(), QStringList{normalized});
        QCOMPARE(service.addRootPath(media.path()), 1);
        QCOMPARE(service.roots().size(), 1);
        QCOMPARE(settings.value(QStringLiteral("library.roots")).toStringList(),
                 QStringList{normalized});

        QTRY_VERIFY_WITH_TIMEOUT(!service.scanning(), 30000);
        AppPaths::setConfigDirOverride(QString());
    }

    // 粘贴路径入口的边界：空白串、不可达 UNC 一律 2；带尾分隔符/正斜杠的同一目录按"已存在"处理。
    void addRootPathNormalizesPasteInput()
    {
        QTemporaryDir config;
        QTemporaryDir media;
        QVERIFY(config.isValid() && media.isValid());
        AppPaths::setConfigDirOverride(config.path());

        Settings settings(config.path() + "/settings.toml");
        MediaLibraryService service;
        service.setSettings(&settings);
        service.load();

        // 只有空白：trim 后为空，不算有效路径，也不落库。
        QCOMPARE(service.addRootPath(QStringLiteral("   ")), 2);
        QCOMPARE(service.addRootPath(QStringLiteral("\t\n")), 2);
        // 不可达的 UNC：不存在就返回 2，别把网络路径当成本地目录塞进库。
        QCOMPARE(service.addRootPath(QStringLiteral("\\\\127.0.0.1\\palune-no-such-share")), 2);
        QCOMPARE(service.roots().size(), 0);

        // 首次用带尾分隔符的原生写法加入，落库的是去掉尾分隔符的基准形式。
        const QString base = QDir::fromNativeSeparators(QDir(media.path()).absolutePath());
        QCOMPARE(service.addRootPath(media.path() + QDir::separator()), 0);
        QCOMPARE(service.roots(), QStringList{base});

        // 同一目录换成正斜杠、带尾斜杠、前后带空格，都应命中"已存在"（1），而不是再加一条。
        QCOMPARE(service.addRootPath(QStringLiteral("  ") + QDir::fromNativeSeparators(media.path())
                                     + QStringLiteral("/  ")),
                 1);
        QCOMPARE(service.roots().size(), 1);

        QTRY_VERIFY_WITH_TIMEOUT(!service.scanning(), 30000);
        AppPaths::setConfigDirOverride(QString());
    }

    // 损坏索引：不清空用户库，靠一次重扫重建索引文件。
    void corruptedIndexRebuilds()
    {
        QTemporaryDir config;
        QTemporaryDir media;
        QVERIFY(config.isValid() && media.isValid());
        AppPaths::setConfigDirOverride(config.path());
        QFile seed(media.path() + "/clip.mp4");
        QVERIFY(seed.open(QIODevice::WriteOnly));
        seed.write("x");
        seed.close();

        Settings settings(config.path() + "/settings.toml");
        settings.setValue(QStringLiteral("library.roots"), QStringList{media.path()});
        QVERIFY(settings.save());

        QDir().mkpath(config.path() + "/library");
        QFile broken(config.path() + "/library/index.json");
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("{ this is not json ");
        broken.close();

        MediaLibraryService service;
        service.setSettings(&settings);
        service.load();
        QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 1 && !service.scanning(), 30000);

        QFile rebuilt(service.indexFile());
        QVERIFY(rebuilt.open(QIODevice::ReadOnly));
        QVERIFY(QJsonDocument::fromJson(rebuilt.readAll()).isObject());

        AppPaths::setConfigDirOverride(QString());
    }

    // 大目录：200 个文件必须在上限内完成索引（不阻塞主线程，扫描线程可测）。
    void largeDirectoryScanStaysBounded()
    {
        QTemporaryDir config;
        QTemporaryDir media;
        QVERIFY(config.isValid() && media.isValid());
        AppPaths::setConfigDirOverride(config.path());
        for (int i = 0; i < 200; ++i) {
            QFile file(media.path() + QStringLiteral("/clip-%1.mp4").arg(i, 3, 10, QLatin1Char('0')));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("x");
        }

        Settings settings(config.path() + "/settings.toml");
        settings.setValue(QStringLiteral("library.roots"), QStringList{media.path()});
        QVERIFY(settings.save());

        QElapsedTimer timer;
        timer.start();
        MediaLibraryService service;
        service.setSettings(&settings);
        service.load();
        QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == 200 && !service.scanning(), 30000);
        qInfo() << "200 文件扫描耗时(含缩略图尝试):" << timer.elapsed() << "ms";
        QVERIFY2(timer.elapsed() < 30000, "目录扫描超时");

        AppPaths::setConfigDirOverride(QString());
    }

    // 索引必须先于缩略图发布：libraryChanged 首次带出完整条数时，扫描仍在进行，
    // 说明界面不用等缩略图就能用（先发索引、后补图）。
    void indexPublishedBeforeThumbnails()
    {
        QTemporaryDir config;
        QTemporaryDir media;
        QVERIFY(config.isValid() && media.isValid());
        AppPaths::setConfigDirOverride(config.path());
        constexpr int kFiles = 50;
        for (int i = 0; i < kFiles; ++i) {
            QFile file(media.path() + QStringLiteral("/clip-%1.mp4").arg(i, 3, 10, QLatin1Char('0')));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("x");
        }

        Settings settings(config.path() + "/settings.toml");
        settings.setValue(QStringLiteral("library.roots"), QStringList{media.path()});
        QVERIFY(settings.save());

        MediaLibraryService service;
        service.setSettings(&settings);
        bool publishedWhileScanning = false;
        QObject::connect(&service, &MediaLibraryService::libraryChanged, &service, [&]() {
            if (!publishedWhileScanning && service.itemCount() == kFiles)
                publishedWhileScanning = service.scanning();
        });
        service.load();
        QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == kFiles, 30000);
        QVERIFY2(publishedWhileScanning,
                 "索引没有在缩略图阶段之前发布，媒体库要等缩略图才能用");
        QTRY_VERIFY_WITH_TIMEOUT(!service.scanning(), 30000);

        AppPaths::setConfigDirOverride(QString());
    }

    // 取消扫描 + 进度计数：
    // 1) 取消必须立刻把 scanning 落回 false，并留下「已取消」的出处；
    // 2) 取消留下的 abort 标志不能让下一次扫描直接空转——rescan 之后必须真的能扫完；
    // 3) 扫描结束后进度计数要落在真实条目数上（界面用它显示「缩略图 x / y」）。
    void scanCancelStopsAndRescanStillWorks()
    {
        QTemporaryDir config;
        QTemporaryDir media;
        QVERIFY(config.isValid() && media.isValid());
        AppPaths::setConfigDirOverride(config.path());
        constexpr int kFiles = 800;
        for (int i = 0; i < kFiles; ++i) {
            QFile file(media.path() + QStringLiteral("/clip-%1.mp4").arg(i, 4, 10, QLatin1Char('0')));
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write("x");
        }

        Settings settings(config.path() + "/settings.toml");
        settings.setValue(QStringLiteral("library.roots"), QStringList{media.path()});
        QVERIFY(settings.save());

        MediaLibraryService service;
        service.setSettings(&settings);
        // 启动首扫是延后 600 ms 起跑的（不抢窗口首帧 I/O），先等它完整跑完，
        // 再手动 rescan 制造「正在扫描」这一刻——rescan() 是同步把 scanning 置位的，
        // 不依赖事件循环，因此判据不会在快机器上错过瞬态（Linux CI 曾因此误红）。
        service.load();
        QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == kFiles && !service.scanning(), 60000);

        service.rescan();
        QVERIFY2(service.scanning(), "rescan() 之后没有进入扫描态");

        service.cancelScan();
        QVERIFY2(!service.scanning(), "取消扫描后 scanning 仍为 true");
        QVERIFY2(service.scanStatus().contains(QStringLiteral("取消")),
                 qPrintable(QStringLiteral("取消后的状态文案没交代发生了什么：%1").arg(service.scanStatus())));

        // 取消 → 再扫：这条路走不通就说明 abort 标志没复位，用户点一次取消会永久失去扫描能力。
        service.rescan();
        QTRY_VERIFY_WITH_TIMEOUT(service.itemCount() == kFiles && !service.scanning(), 60000);
        QCOMPARE(service.scanFound(), kFiles);
        QCOMPARE(service.scanTotal(), kFiles);

        AppPaths::setConfigDirOverride(QString());
    }

    void adapterContractIsComplete()
    {
        FakeAdapter adapter(QStringLiteral("fake"));
        const auto auth = adapter.authenticate(QUrl(QStringLiteral("https://srv.example")),
                                               QStringLiteral("u"), QStringLiteral("p"));
        QVERIFY(auth.ok);
        const auto page = adapter.fetchItems(QStringLiteral("lib"), 0, 20);
        QCOMPARE(page.items.size(), 1);
        QCOMPARE(page.items.first().name, QStringLiteral("测试影片"));
        PlaybackMode mode = PlaybackMode::Transcode;
        const QUrl url = adapter.playbackUrl(page.items.first(), &mode);
        QCOMPARE(mode, PlaybackMode::DirectPlay);
        QVERIFY(url.toString().endsWith(QStringLiteral("item-1")));
        QCOMPARE(adapter.capabilities().progress, true);
    }
};

QTEST_GUILESS_MAIN(TestMedia)
#include "tst_media.moc"
