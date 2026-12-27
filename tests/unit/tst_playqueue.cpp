// PlayQueue 行为测试：追加去重、切换当前项、排序保位、保存/载入往返、自动落盘。
// 这些是 P0「真正的播放队列」的判定依据，不依赖 libmpv 与窗口。

#include "ui/PlayQueue.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QtTest>

using palune::PlayQueue;

namespace {

QStringList paths(const PlayQueue &queue)
{
    QStringList out;
    for (const QVariant &item : queue.items())
        out << item.toMap().value(QStringLiteral("path")).toString();
    return out;
}

} // namespace

class TstPlayQueue : public QObject
{
    Q_OBJECT

private slots:
    void appendDeduplicates();
    void setUrlsClampsStartIndex();
    void removeAtKeepsCurrentValid();
    void moveSwapsAndTracksCurrent();
    void sortByNameIsNaturalAndKeepsCurrent();
    void saveLoadRoundTrip();
    void autoSaveWritesPersistPath();
    void networkUrlKeptVerbatim();
    void windowsDrivePathNotPercentEncoded();
    void windowsUncPathKeptLocal();
    void pathNormalizerRedactsBeforePersist();
    void sourceStaysEditableUntilMarkCleared();
    void moveToKeepsCurrentAndOrder();
    void removeManyIsAtomic();
    void m3u8RoundTrip();
    void m3uResolvesRelativePaths();
};

// 4.6.1（T-28）：来源从「编辑锁」降级为「纯标记」。
// 媒体库灌进来的队列照样能增删排序——剧集顺序只是初始顺序，不是所有权。
// 这条用例与 4.3.0 的版本正好相反，是有意改的：锁编辑让「挪一集 / 删条花絮」做不到。
void TstPlayQueue::sourceStaysEditableUntilMarkCleared()
{
    PlayQueue queue;
    QCOMPARE(queue.readOnly(), false);
    QCOMPARE(queue.source(), QStringLiteral("manual"));

    queue.setUrls({QStringLiteral("e01.mkv"), QStringLiteral("e02.mkv"), QStringLiteral("e03.mkv")}, 0);
    queue.setSource(QStringLiteral("library"), QStringLiteral("示例剧集"));
    QCOMPARE(queue.source(), QStringLiteral("library"));
    QCOMPARE(queue.sourceTitle(), QStringLiteral("示例剧集"));
    // readOnly 仍在（界面靠它显示「来自媒体库」），但它不再代表「不能改」。
    QCOMPARE(queue.readOnly(), true);

    QSignalSpy spy(&queue, &PlayQueue::changed);
    // 追加、删除、移动、排序、清空在标记态下全部生效。
    QCOMPARE(queue.append({QStringLiteral("extra.mkv")}), 3);
    queue.moveUp(3);
    QCOMPARE(paths(queue).at(2), QStringLiteral("extra.mkv"));
    queue.removeAt(0);
    QCOMPARE(queue.count(), 3);
    QVERIFY(spy.count() >= 3);

    // 换集不受限。
    queue.setCurrentIndex(1);
    QCOMPARE(queue.currentIndex(), 1);

    // 摘标记：只剩「来源」这一项变化，条目一条不少。
    queue.adoptManual();
    QCOMPARE(queue.source(), QStringLiteral("manual"));
    QCOMPARE(queue.readOnly(), false);
    QCOMPARE(queue.count(), 3);

    // 载入队列文件等于换成另一份队列，来源随之复位（不能残留「来自媒体库」）。
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("queue.json"));
    QVERIFY(queue.save(file));
    queue.setSource(QStringLiteral("library"), QStringLiteral("另一部剧"));
    QCOMPARE(queue.readOnly(), true);
    QVERIFY(queue.load(file));
    QCOMPARE(queue.source(), QStringLiteral("manual"));
    QCOMPARE(queue.sourceTitle(), QString());
    QCOMPARE(queue.readOnly(), false);
}

// 拖拽换序：跨任意距离，当前项按路径重定位不丢。
void TstPlayQueue::moveToKeepsCurrentAndOrder()
{
    PlayQueue queue;
    queue.setUrls({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"),
                   QStringLiteral("d")}, 1);
    queue.moveTo(3, 0);
    QCOMPARE(paths(queue), QStringList({QStringLiteral("d"), QStringLiteral("a"),
                                        QStringLiteral("b"), QStringLiteral("c")}));
    QCOMPARE(queue.currentIndex(), 2); // b 被挪到第 3 位（下标 2）

    queue.moveTo(0, 3);
    QCOMPARE(paths(queue), QStringList({QStringLiteral("a"), QStringLiteral("b"),
                                        QStringLiteral("c"), QStringLiteral("d")}));
    QCOMPARE(queue.currentIndex(), 1);

    // 越界与原地移动都是空操作，且不发信号。
    QSignalSpy spy(&queue, &PlayQueue::changed);
    queue.moveTo(1, 1);
    queue.moveTo(-1, 0);
    queue.moveTo(0, 99); // 夹到末位：a 挪到末尾
    QCOMPARE(spy.count(), 1);
    QCOMPARE(paths(queue).last(), QStringLiteral("a"));
}

// 批量删：一次 changed；包含当前项时落点与单条删除一致，不越界。
void TstPlayQueue::removeManyIsAtomic()
{
    PlayQueue queue;
    queue.setUrls({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c"),
                   QStringLiteral("d"), QStringLiteral("e")}, 2);
    QSignalSpy spy(&queue, &PlayQueue::changed);
    queue.removeMany({0, 2, 4, 99, -3, 0}); // 越界与重复要忽略，不能删错行
    QCOMPARE(paths(queue), QStringList({QStringLiteral("b"), QStringLiteral("d")}));
    QCOMPARE(spy.count(), 1);
    // 当前项 c（原下标 2）被删，落点按 removeAt 的口径夹到剩下的末位 → d。
    QCOMPARE(queue.currentIndex(), 1);

    queue.removeMany({});
    QCOMPARE(spy.count(), 1);
    QCOMPARE(queue.count(), 2);
}

// m3u8 往返：别的播放器能读，读回来项序一致。
void TstPlayQueue::m3u8RoundTrip()
{
    PlayQueue queue;
    queue.setUrls({QStringLiteral("/media/a.mkv"), QStringLiteral("/media/b.mkv")}, 0);
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("list.m3u8"));
    QVERIFY(queue.saveAny(file));

    QFile raw(file);
    QVERIFY(raw.open(QIODevice::ReadOnly));
    const QString text = QString::fromUtf8(raw.readAll());
    raw.close();
    QVERIFY(text.startsWith(QStringLiteral("#EXTM3U")));
    QVERIFY(text.contains(QStringLiteral("#EXTINF:-1,a.mkv")));
    QVERIFY(text.contains(QStringLiteral("/media/a.mkv")));

    PlayQueue loaded;
    QVERIFY(loaded.loadAny(file));
    QCOMPARE(loaded.count(), 2);
    QCOMPARE(loaded.items().at(0).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("a.mkv"));
}

// 相对路径按列表所在目录解析；坏列表退回失败而不是塞进一堆打不开的条目。
void TstPlayQueue::m3uResolvesRelativePaths()
{
    QTemporaryDir dir;
    const QString file = dir.filePath(QStringLiteral("list.m3u"));
    QFile out(file);
    QVERIFY(out.open(QIODevice::WriteOnly));
    out.write("#EXTM3U\n#EXTINF:-1,一\none.mkv\n# 注释行\nsub/two.mkv\nhttp://host/three.mkv\n");
    out.close();

    PlayQueue queue;
    QVERIFY(queue.loadAny(file));
    QCOMPARE(queue.count(), 3);
    const QString root = QDir(dir.path()).absolutePath();
    QCOMPARE(queue.items().at(0).toMap().value(QStringLiteral("path")).toString(),
             root + QStringLiteral("/one.mkv"));
    QCOMPARE(queue.items().at(1).toMap().value(QStringLiteral("path")).toString(),
             root + QStringLiteral("/sub/two.mkv"));
    QCOMPARE(queue.items().at(2).toMap().value(QStringLiteral("path")).toString(),
             QStringLiteral("http://host/three.mkv"));

    const QString empty = dir.filePath(QStringLiteral("empty.m3u"));
    QFile emptyFile(empty);
    QVERIFY(emptyFile.open(QIODevice::WriteOnly));
    emptyFile.write("#EXTM3U\n#EXTINF:-1,只有注释\n");
    emptyFile.close();
    QString error;
    QVERIFY(!queue.loadM3u(empty, &error));
    QVERIFY(!error.isEmpty());
}

void TstPlayQueue::appendDeduplicates()
{
    PlayQueue queue;
    QSignalSpy spy(&queue, &PlayQueue::changed);
    const int first = queue.append({QStringLiteral("a.mkv"), QStringLiteral("b.mkv"),
                                    QStringLiteral("a.mkv")});
    QCOMPARE(first, 0);
    QCOMPARE(queue.count(), 2);
    QCOMPARE(paths(queue), QStringList({QStringLiteral("a.mkv"), QStringLiteral("b.mkv")}));
    QCOMPARE(spy.count(), 1);

    // 全重复时不产生变更信号，返回 -1。
    QCOMPARE(queue.append({QStringLiteral("b.mkv")}), -1);
    QCOMPARE(spy.count(), 1);
}

void TstPlayQueue::setUrlsClampsStartIndex()
{
    PlayQueue queue;
    queue.setUrls({QStringLiteral("a.mkv"), QStringLiteral("b.mkv")}, 9);
    QCOMPARE(queue.currentIndex(), 1);
    QCOMPARE(queue.count(), 2);

    queue.setUrls({QStringLiteral("x.mkv")}, -5);
    QCOMPARE(queue.currentIndex(), 0);

    queue.setUrls({}, 0);
    QCOMPARE(queue.empty(), true);
    QCOMPARE(queue.currentIndex(), -1);
}

void TstPlayQueue::removeAtKeepsCurrentValid()
{
    PlayQueue queue;
    queue.setUrls({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}, 2);
    queue.removeAt(0); // 删除当前项之前的条目，当前索引左移
    QCOMPARE(queue.currentIndex(), 1);
    QCOMPARE(paths(queue), QStringList({QStringLiteral("b"), QStringLiteral("c")}));

    queue.removeAt(1); // 删除当前项，索引收敛到末尾
    QCOMPARE(queue.currentIndex(), 0);

    queue.removeAt(0);
    QCOMPARE(queue.empty(), true);
    QCOMPARE(queue.currentIndex(), -1);

    queue.removeAt(5); // 越界不做任何事
    QCOMPARE(queue.count(), 0);
}

void TstPlayQueue::moveSwapsAndTracksCurrent()
{
    PlayQueue queue;
    queue.setUrls({QStringLiteral("a"), QStringLiteral("b"), QStringLiteral("c")}, 1);
    queue.moveUp(1);
    QCOMPARE(paths(queue), QStringList({QStringLiteral("b"), QStringLiteral("a"),
                                        QStringLiteral("c")}));
    QCOMPARE(queue.currentIndex(), 0);

    queue.moveDown(0);
    QCOMPARE(paths(queue), QStringList({QStringLiteral("a"), QStringLiteral("b"),
                                        QStringLiteral("c")}));
    QCOMPARE(queue.currentIndex(), 1);

    queue.moveUp(0); // 越界不动
    QCOMPARE(queue.currentIndex(), 1);
}

void TstPlayQueue::sortByNameIsNaturalAndKeepsCurrent()
{
    PlayQueue queue;
    queue.setUrls({QStringLiteral("E10.mkv"), QStringLiteral("E2.mkv"),
                   QStringLiteral("E1.mkv")}, 1);
    const QString currentPath = paths(queue).value(1);
    queue.sortByName();
    QCOMPARE(paths(queue), QStringList({QStringLiteral("E1.mkv"), QStringLiteral("E2.mkv"),
                                        QStringLiteral("E10.mkv")}));
    // 排序后当前项仍指向同一文件，而不是同一个下标。
    QCOMPARE(paths(queue).value(queue.currentIndex()), currentPath);
}

void TstPlayQueue::saveLoadRoundTrip()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath(QStringLiteral("queue.json"));

    PlayQueue queue;
    queue.setUrls({QStringLiteral("/media/a.mkv"), QStringLiteral("https://example.com/b.mkv")}, 1);
    QVERIFY(queue.save(file));

    QJsonObject root = QJsonDocument::fromJson([&file] {
        QFile f(file);
        f.open(QIODevice::ReadOnly);
        return f.readAll();
    }()).object();
    QCOMPARE(root.value(QStringLiteral("version")).toInt(), 1);
    QCOMPARE(root.value(QStringLiteral("current")).toInt(), 1);
    QCOMPARE(root.value(QStringLiteral("items")).toArray().size(), 2);

    PlayQueue restored;
    QVERIFY(restored.load(file));
    QCOMPARE(paths(restored), paths(queue));
    QCOMPARE(restored.currentIndex(), 1);
    // 名称由路径推导，网络地址取 URL 末段。
    QCOMPARE(restored.items().value(1).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("b.mkv"));

    // 文件不存在与格式非法都返回 false，且不改动现有队列。
    QVERIFY(!restored.load(dir.filePath(QStringLiteral("missing.json"))));
    const QString broken = dir.filePath(QStringLiteral("broken.json"));
    {
        QFile f(broken);
        f.open(QIODevice::WriteOnly);
        f.write("not json");
    }
    QVERIFY(!restored.load(broken));
    QCOMPARE(restored.count(), 2);
}

void TstPlayQueue::autoSaveWritesPersistPath()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString persist = dir.filePath(QStringLiteral("nested/queue.json"));

    PlayQueue queue;
    queue.setPersistPath(persist);
    queue.append({QStringLiteral("a.mkv")});
    QVERIFY(QFile::exists(persist));

    PlayQueue reloaded;
    QVERIFY(reloaded.load(persist));
    QCOMPARE(paths(reloaded), QStringList({QStringLiteral("a.mkv")}));
}

void TstPlayQueue::pathNormalizerRedactsBeforePersist()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString file = dir.filePath(QStringLiteral("queue.json"));

    PlayQueue queue;
    queue.setPathNormalizer([](const QString &path) {
        return path.contains(QStringLiteral("api_key=secret"))
                   ? QString(path).replace(QStringLiteral("api_key=secret"),
                                           QStringLiteral("api_key=PALUNE_TOKEN"))
                   : path;
    });
    queue.setPersistPath(file);
    queue.setUrls({QStringLiteral("https://server/Videos/1/stream?api_key=secret")}, 0);

    QFile saved(file);
    QVERIFY(saved.open(QIODevice::ReadOnly));
    const QString json = QString::fromUtf8(saved.readAll());
    saved.close();
    QVERIFY(!json.contains(QStringLiteral("api_key=secret")));
    QVERIFY(json.contains(QStringLiteral("api_key=PALUNE_TOKEN")));

    PlayQueue loaded;
    loaded.setPathNormalizer([](const QString &path) {
        return QString(path).replace(QStringLiteral("api_key=secret"),
                                     QStringLiteral("api_key=PALUNE_TOKEN"));
    });
    QVERIFY(loaded.load(file));
    QCOMPARE(paths(loaded).value(0),
             QStringLiteral("https://server/Videos/1/stream?api_key=PALUNE_TOKEN"));
}

// 盘符路径曾经被 QVariant→QUrl 当成 URL，反斜杠被转义成 %5C，队列里存下打不开的
// `d:%5CUsers%5C...`；资源管理器拖入、目录监控、右键加入队列都会走这条路。
void TstPlayQueue::windowsDrivePathNotPercentEncoded()
{
    PlayQueue queue;
    queue.append({QStringLiteral("D:\\Users\\Tyler Zhang\\片 名.mkv")});
    QCOMPARE(paths(queue), QStringList({QStringLiteral("D:/Users/Tyler Zhang/片 名.mkv")}));
    QVERIFY(!paths(queue).value(0).contains(QStringLiteral("%5C")));

    // 反斜杠与正斜杠两种写法是同一个文件，不能进队两次。
    queue.append({QStringLiteral("D:/Users/Tyler Zhang/片 名.mkv")});
    QCOMPARE(queue.count(), 1);
    QCOMPARE(queue.items().value(0).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("片 名.mkv"));

    // 旧版存下的 `d:%5C...` 死条目读回时要还原成可用路径（坑在 load 不走 append 那条归一化链）。
    QTemporaryDir legacyDir;
    QVERIFY(legacyDir.isValid());
    const QString legacyFile = legacyDir.filePath(QStringLiteral("queue.json"));
    {
        QFile f(legacyFile);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(R"({"version":1,"current":0,"items":[{"path":"d:%5CUsers%5Cme%5Cfilm.mkv"}]})");
    }
    PlayQueue legacy;
    QVERIFY(legacy.load(legacyFile));
    QCOMPARE(paths(legacy), QStringList({QStringLiteral("d:/Users/me/film.mkv")}));
}

void TstPlayQueue::windowsUncPathKeptLocal()
{
    PlayQueue queue;
    queue.append({QStringLiteral("\\\\nas\\media\\film.mkv")});
    QCOMPARE(paths(queue), QStringList({QStringLiteral("//nas/media/film.mkv")}));
}

void TstPlayQueue::networkUrlKeptVerbatim()
{
    PlayQueue queue;
    queue.setUrls({QStringLiteral("https://example.com/live/index.m3u8")}, 0);
    QCOMPARE(paths(queue), QStringList({QStringLiteral("https://example.com/live/index.m3u8")}));
    QCOMPARE(queue.items().value(0).toMap().value(QStringLiteral("name")).toString(),
             QStringLiteral("index.m3u8"));
}

// 纯模型用例：不建窗口、不碰 QPA，headless CI 与桌面行为一致。
QTEST_GUILESS_MAIN(TstPlayQueue)
#include "tst_playqueue.moc"
