#include "mpv/SeekThumbService.h"

#include "core/AppPaths.h"
#include "diag/Log.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLibrary>
#include <QMetaObject>
#include <QUrl>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <vector>

namespace palune {
namespace {

// 只用到「建实例 → 载片 → 定位 → 截原始帧」需要的符号（与 MpvClient 的取帧同一组语义）。
struct Api {
    void *(*create)() = nullptr;
    int (*initialize)(void *) = nullptr;
    int (*setOptionString)(void *, const char *, const char *) = nullptr;
    int (*command)(void *, const char **) = nullptr;
    int (*commandRet)(void *, const char **, void *) = nullptr;
    void *(*waitEvent)(void *, double) = nullptr;
    void (*terminateDestroy)(void *) = nullptr;
    const char *(*errorString)(int) = nullptr;
    void (*freeNodeContents)(void *) = nullptr;
};

// mpv 事件编号（mpv/event.h）。
constexpr int kEventNone = 0;
constexpr int kEventShutdown = 1;
constexpr int kEventFileLoaded = 8;
constexpr int kEventPlaybackRestart = 21;
// mpv 节点格式（mpv/client.h）。
constexpr int kFormatString = 1;
constexpr int kFormatInt64 = 4;
constexpr int kFormatNodeMap = 8;
constexpr int kFormatByteArray = 9;

struct MpvNodeList;
struct MpvNode {
    union {
        char *string;
        int flag;
        int64_t int64;
        double double_;
        MpvNodeList *list;
        void *ba;
    } u;
    int format;
};
struct MpvNodeList {
    int num;
    MpvNode *values;
    char **keys;
};
struct MpvByteArray {
    void *data;
    size_t size;
};

template <typename Fn>
bool resolve(Fn &slot, QLibrary &lib, const char *name)
{
    slot = reinterpret_cast<Fn>(lib.resolve(name));
    return slot != nullptr;
}

bool loadApi(QLibrary &lib, Api &api)
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList names;
    names << appDir + QStringLiteral("/libmpv-2.dll")
          << QStringLiteral("libmpv-2")
          << QStringLiteral("libmpv.so.2")
          << QStringLiteral("libmpv.2.dylib")
          << QStringLiteral("libmpv.so");
    bool loaded = false;
    for (const QString &name : names) {
        lib.setFileName(name);
        if (lib.load()) {
            loaded = true;
            break;
        }
    }
    if (!loaded)
        return false;
    bool ok = true;
    ok &= resolve(api.create, lib, "mpv_create");
    ok &= resolve(api.initialize, lib, "mpv_initialize");
    ok &= resolve(api.setOptionString, lib, "mpv_set_option_string");
    ok &= resolve(api.command, lib, "mpv_command");
    ok &= resolve(api.commandRet, lib, "mpv_command_ret");
    ok &= resolve(api.waitEvent, lib, "mpv_wait_event");
    ok &= resolve(api.terminateDestroy, lib, "mpv_terminate_destroy");
    ok &= resolve(api.errorString, lib, "mpv_error_string");
    ok &= resolve(api.freeNodeContents, lib, "mpv_free_node_contents");
    return ok;
}

// 取一帧原始画面：screenshot-raw 不走视频输出，vo=null 的实例也能拿到解码后的帧。
// 返回空图 = 这次没拿到（音频、解码失败、格式不认识），调用方不落缓存。
QImage grabFrame(void *ctx, const Api &api)
{
    MpvNode result{};
    const char *args[] = {"screenshot-raw", "video", nullptr};
    if (api.commandRet(ctx, args, &result) < 0) {
        api.freeNodeContents(&result);
        return QImage();
    }
    int w = 0;
    int h = 0;
    int stride = 0;
    QByteArray format;
    const uchar *data = nullptr;
    qsizetype dataSize = 0;
    if (result.format == kFormatNodeMap && result.u.list) {
        const MpvNodeList *list = result.u.list;
        for (int i = 0; i < list->num; ++i) {
            const MpvNode &node = list->values[i];
            const char *key = list->keys ? list->keys[i] : nullptr;
            if (!key)
                continue;
            if (qstrcmp(key, "w") == 0 && node.format == kFormatInt64)
                w = int(node.u.int64);
            else if (qstrcmp(key, "h") == 0 && node.format == kFormatInt64)
                h = int(node.u.int64);
            else if (qstrcmp(key, "stride") == 0 && node.format == kFormatInt64)
                stride = int(node.u.int64);
            else if (qstrcmp(key, "format") == 0 && node.format == kFormatString && node.u.string)
                format = QByteArray(node.u.string);
            else if (qstrcmp(key, "data") == 0 && node.format == kFormatByteArray && node.u.ba) {
                const auto *ba = static_cast<const MpvByteArray *>(node.u.ba);
                data = static_cast<const uchar *>(ba->data);
                dataSize = qsizetype(ba->size);
            }
        }
    }
    QImage image;
    if (w > 0 && h > 0 && data && stride >= w * 4 && dataSize >= qsizetype(stride) * h) {
        // 本机实测 vo=null 出 bgr0；bgra/rgb0/rgba 一并接住，别的格式不猜。
        QImage::Format target = QImage::Format_Invalid;
        if (format == "bgr0")
            target = QImage::Format_RGB32;
        else if (format == "bgra")
            target = QImage::Format_ARGB32;
        else if (format == "rgb0")
            target = QImage::Format_RGBX8888;
        else if (format == "rgba")
            target = QImage::Format_RGBA8888;
        if (target != QImage::Format_Invalid) {
            image = QImage(w, h, target);
            if (!image.isNull()) {
                for (int y = 0; y < h; ++y)
                    std::memcpy(image.scanLine(y), data + qsizetype(y) * stride, size_t(w) * 4);
            }
        }
    }
    api.freeNodeContents(&result);
    return image;
}

} // namespace

int SeekThumbService::pixelWidthForTier(const QString &tier)
{
    // beta24：小档 = 原中档 480（显示 240），中 720（360）、大 960（480）、特大 1280（640）。
    if (tier == QLatin1String("small"))
        return 480;
    if (tier == QLatin1String("large"))
        return 960;
    if (tier == QLatin1String("xlarge"))
        return 1280;
    return 720;
}

int SeekThumbService::bucketFor(double seconds)
{
    if (!(seconds > 0.0))
        return 0;
    const double floored = std::floor(seconds);
    if (floored >= double(std::numeric_limits<int>::max()))
        return std::numeric_limits<int>::max();
    return int(floored);
}

QString SeekThumbService::cacheDir(const QString &filePath)
{
    const QString normalized = QDir::fromNativeSeparators(QFileInfo(filePath).absoluteFilePath());
    const QString id = QString::fromLatin1(
        QCryptographicHash::hash(normalized.toUtf8(), QCryptographicHash::Sha1).toHex());
    return QDir(AppPaths::configDir()).absoluteFilePath(QStringLiteral("seek-thumbs/") + id);
}

int SeekThumbService::pruneCache(const QString &root, qint64 limitBytes)
{
    QDir rootDir(root);
    if (!rootDir.exists())
        return 0;
    QFileInfoList files;
    for (const QFileInfo &sub : rootDir.entryInfoList(QDir::Dirs | QDir::NoDotAndDotDot))
        files.append(QDir(sub.absoluteFilePath()).entryInfoList(QDir::Files));
    qint64 total = 0;
    for (const QFileInfo &f : files)
        total += f.size();
    if (total <= limitBytes)
        return 0;
    std::sort(files.begin(), files.end(), [](const QFileInfo &a, const QFileInfo &b) {
        return a.lastModified() < b.lastModified();
    });
    int removed = 0;
    for (const QFileInfo &f : files) {
        if (total <= limitBytes)
            break;
        const qint64 size = f.size();
        if (QFile::remove(f.absoluteFilePath())) {
            total -= size;
            ++removed;
        }
    }
    return removed;
}

SeekThumbService::SeekThumbService(QObject *parent)
    : QObject(parent)
{
    m_thread = std::thread([this]() { run(); });
}

SeekThumbService::~SeekThumbService()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_quit = true;
    }
    m_cv.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

QString SeekThumbService::thumbFor(const QString &filePath, double seconds, const QString &tier)
{
    // 网络流（http/rtsp…）不在预览范围：独立实例重新拉一遍流既慢又占带宽，宁可只给时间。
    if (filePath.isEmpty() || filePath.contains(QStringLiteral("://")))
        return QString();
    const QString normalized = QDir::fromNativeSeparators(QFileInfo(filePath).absoluteFilePath());
    const int bucket = bucketFor(seconds);
    const int width = pixelWidthForTier(tier);
    const QString dir = cacheDir(normalized);
    const QString outFile = dir + QLatin1Char('/') + QStringLiteral("%1_w%2.jpg").arg(bucket).arg(width);
    const QString url = QUrl::fromLocalFile(outFile).toString();
    if (QFileInfo::exists(outFile))
        return url;

    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_activeKey == outFile || (m_hasRequest && m_pending.outFile == outFile))
        return QString();
    Request request;
    request.filePath = normalized;
    request.outFile = outFile;
    request.url = url;
    request.bucket = bucket;
    request.width = width;
    m_pending = request;
    m_hasRequest = true;
    m_cv.notify_all();
    return QString();
}

void SeekThumbService::run()
{
    QLibrary lib;
    Api api;
    if (!loadApi(lib, api)) {
        Log::warn(QStringLiteral("进度条缩略图：找不到 libmpv 动态库，只保留时间气泡"));
        return;
    }
    void *ctx = api.create();
    if (!ctx) {
        Log::warn(QStringLiteral("进度条缩略图：内核创建失败"));
        return;
    }
    const auto setOpt = [&api, ctx](const char *key, const char *value) {
        api.setOptionString(ctx, key, value);
    };
    // 与探针验证过的一组一致：只解码、不出窗、不出声、不读配置、不跑脚本、不缓存。
    // vo=libmpv 在没有渲染上下文的实例上初始化直接失败（实测 rc=-12），只能用 vo=null。
    setOpt("vo", "null");
    setOpt("ao", "null");
    setOpt("audio", "no");
    setOpt("pause", "yes");
    setOpt("idle", "yes");
    setOpt("keep-open", "yes");
    setOpt("cache", "no");
    setOpt("hwdec", "no");
    setOpt("terminal", "no");
    setOpt("config", "no");
    setOpt("load-scripts", "no");
    setOpt("ytdl", "no");
    setOpt("osc", "no");
    setOpt("input-default-bindings", "no");
    setOpt("input-vo-keyboard", "no");
    setOpt("video-sync", "desync");
    setOpt("msg-level", "all=error");
    if (api.initialize(ctx) < 0) {
        Log::warn(QStringLiteral("进度条缩略图：内核初始化失败"));
        api.terminateDestroy(ctx);
        return;
    }

    const auto waitFor = [&api](void *handle, int wanted, int timeoutMs) {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < timeoutMs) {
            auto *event = static_cast<int *>(api.waitEvent(handle, 0.05));
            if (!event)
                continue;
            if (event[0] == wanted)
                return true;
            if (event[0] == kEventShutdown)
                return false;
        }
        return false;
    };
    const auto drain = [&api](void *handle) {
        for (int i = 0; i < 64; ++i) {
            auto *event = static_cast<int *>(api.waitEvent(handle, 0.0));
            if (!event || event[0] == kEventNone)
                break;
        }
    };

    const QString cacheRoot = QDir(AppPaths::configDir()).absoluteFilePath(QStringLiteral("seek-thumbs"));
    QString loadedPath;
    while (true) {
        Request request;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_cv.wait(lock, [this]() { return m_quit || m_hasRequest; });
            if (m_quit)
                break;
            request = m_pending;
            m_hasRequest = false;
            m_activeKey = request.outFile;
        }

        bool generated = false;
        if (request.filePath != loadedPath) {
            const QByteArray src = QDir::toNativeSeparators(request.filePath).toUtf8();
            const char *args[] = {"loadfile", src.constData(), "replace", nullptr};
            if (api.command(ctx, args) >= 0 && waitFor(ctx, kEventFileLoaded, 5000)) {
                loadedPath = request.filePath;
                drain(ctx);
            } else {
                loadedPath.clear();
                Log::warn(QStringLiteral("进度条缩略图：载片失败 %1").arg(request.filePath));
            }
        }

        if (loadedPath == request.filePath) {
            drain(ctx);
            const QByteArray target = QByteArray::number(request.bucket, 'f', 3);
            const char *args[] = {"seek", target.constData(), "absolute+exact", nullptr};
            if (api.command(ctx, args) >= 0) {
                // 同一位置再 seek 可能不发 PLAYBACK_RESTART：等不到也照样试取帧。
                waitFor(ctx, kEventPlaybackRestart, 2500);
                QImage frame = grabFrame(ctx, api);
                if (!frame.isNull()) {
                    const int targetW = qMin(request.width, frame.width());
                    const QImage scaled = frame.width() > targetW
                        ? frame.scaledToWidth(targetW, Qt::SmoothTransformation)
                        : frame;
                    const QDir dir(QFileInfo(request.outFile).absolutePath());
                    if (dir.exists() || QDir().mkpath(dir.absolutePath())) {
                        const QString part = request.outFile + QStringLiteral(".part");
                        QFile::remove(part);
                        if (scaled.save(part, "JPG", 82)) {
                            QFile::remove(request.outFile);
                            generated = QFile::rename(part, request.outFile);
                        }
                    }
                }
            }
        }

        {
            std::lock_guard<std::mutex> lock(m_mutex);
            if (m_activeKey == request.outFile)
                m_activeKey.clear();
        }

        if (generated) {
            pruneCache(cacheRoot, kCacheLimitBytes);
            const QString url = request.url;
            const int bucket = request.bucket;
            Log::info(QStringLiteral("进度条缩略图已生成：%1（%2 秒，宽 %3）")
                          .arg(request.outFile).arg(bucket).arg(request.width));
            QMetaObject::invokeMethod(
                this, [this, url, bucket]() { emit thumbReady(url, bucket); },
                Qt::QueuedConnection);
        }
    }
    api.terminateDestroy(ctx);
}

} // namespace palune
