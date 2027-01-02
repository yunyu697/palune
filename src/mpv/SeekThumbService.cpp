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
#include <QThread>
#include <QUrl>

#if defined(Q_OS_WIN)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#endif
#include <mpv/render.h>
#include <mpv/render_d3d11.h>
#if defined(Q_OS_WIN)
#include <d3d11.h>
#include <dxgi1_2.h>
#endif

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <functional>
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
    int (*getProperty)(void *, const char *, int, void *) = nullptr;
    void (*freeNodeContents)(void *) = nullptr;
    int (*renderCreate)(void **, void *, void *) = nullptr;
    void (*renderFree)(void *) = nullptr;
    int (*renderRender)(void *, void *) = nullptr;
    unsigned long long (*renderUpdate)(void *) = nullptr;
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
    ok &= resolve(api.getProperty, lib, "mpv_get_property");
    // 渲染 API 是可选硬件路径：缺失时仍可退回 vo=null + screenshot-raw 的软件取帧。
    api.renderCreate = reinterpret_cast<decltype(api.renderCreate)>(lib.resolve("mpv_render_context_create"));
    api.renderFree = reinterpret_cast<decltype(api.renderFree)>(lib.resolve("mpv_render_context_free"));
    api.renderRender = reinterpret_cast<decltype(api.renderRender)>(lib.resolve("mpv_render_context_render"));
    api.renderUpdate = reinterpret_cast<decltype(api.renderUpdate)>(lib.resolve("mpv_render_context_update"));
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

#if defined(Q_OS_WIN)
// 缩略图的硬件直取链路：独立 D3D11 设备 + libmpv 的 D3D11 渲染 API。
// 解码留在显卡上，帧在显卡里缩到档位宽，只回读 720×405 这样的目标小图；
// 不再像 screenshot-raw 那样把 4K 帧整张拷进内存再交给 Qt 缩放。
struct D3D11Thumb {
    ID3D11Device *device = nullptr;
    ID3D11DeviceContext *dc = nullptr;
    ID3D11Texture2D *target = nullptr;
    ID3D11Texture2D *staging = nullptr;
    void *renderCtx = nullptr;
    int texW = 0;
    int texH = 0;

    bool createDevice()
    {
        // 优先挑独立显卡（显存最大的一块），别让默认适配器落到核显或虚拟显示上。
        IDXGIFactory1 *factory = nullptr;
        IDXGIAdapter1 *picked = nullptr;
        SIZE_T bestMemory = 0;
        if (SUCCEEDED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), reinterpret_cast<void **>(&factory)))) {
            for (UINT i = 0;; ++i) {
                IDXGIAdapter1 *adapter = nullptr;
                if (FAILED(factory->EnumAdapters1(i, &adapter)) || !adapter)
                    break;
                DXGI_ADAPTER_DESC1 desc{};
                if (SUCCEEDED(adapter->GetDesc1(&desc))
                    && !(desc.Flags & DXGI_ADAPTER_FLAG_SOFTWARE)
                    && desc.DedicatedVideoMemory > bestMemory) {
                    bestMemory = desc.DedicatedVideoMemory;
                    if (picked)
                        picked->Release();
                    picked = adapter;
                } else {
                    adapter->Release();
                }
            }
            factory->Release();
        }
        D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
        D3D_FEATURE_LEVEL got{};
        HRESULT hr = D3D11CreateDevice(picked, picked ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE,
                                       nullptr, D3D11_CREATE_DEVICE_BGRA_SUPPORT, levels,
                                       ARRAYSIZE(levels), D3D11_SDK_VERSION,
                                       &device, &got, &dc);
        if (picked)
            picked->Release();
        if (FAILED(hr) || !device || !dc || got < D3D_FEATURE_LEVEL_11_0) {
            releaseDevice();
            return false;
        }
        return true;
    }

    bool createRender(void *mpv, const Api &api)
    {
        if (!device || !api.renderCreate)
            return false;
        mpv_d3d11_init_params init{};
        init.device = device;
        int advanced = 0;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_D3D11)},
            {MPV_RENDER_PARAM_D3D11_INIT_PARAMS, &init},
            {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advanced},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        mpv_render_context *rc = nullptr;
        const int err = api.renderCreate(reinterpret_cast<void **>(&rc), mpv, params);
        if (err < 0 || !rc) {
            renderCtx = nullptr;
            return false;
        }
        renderCtx = rc;
        return true;
    }

    QImage grab(const Api &api, int wantWidth, int srcW, int srcH,
                const std::function<bool()> &canceled = {})
    {
        if (!renderCtx || !device || !dc || srcW <= 0 || srcH <= 0)
            return QImage();
        const int w = qMax(2, qMin(wantWidth > 0 ? wantWidth : srcW, srcW));
        const int h = qMax(2, int(qRound(double(w) * double(srcH) / double(srcW))));
        if (!ensureTextures(w, h))
            return QImage();
        // 丢掉旧帧标记，等新帧就绪再渲染（限时 2 秒，拿不到就按当前帧试一次）。
        QElapsedTimer waitClock;
        waitClock.start();
        bool canceledNow = false;
        while (api.renderUpdate && !(api.renderUpdate(renderCtx) & 1) && waitClock.elapsed() < 2000) {
            if (canceled && canceled()) {
                canceledNow = true;
                break;
            }
            QThread::msleep(1);
        }
        if (canceledNow)
            return QImage();
        mpv_d3d11_fbo fbo{};
        fbo.tex = target;
        mpv_render_param params[] = {
            {MPV_RENDER_PARAM_D3D11_FBO, &fbo},
            {MPV_RENDER_PARAM_INVALID, nullptr},
        };
        if (api.renderRender(renderCtx, params) < 0)
            return QImage();
        dc->CopyResource(staging, target);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        if (FAILED(dc->Map(staging, 0, D3D11_MAP_READ, 0, &mapped)))
            return QImage();
        QImage image(w, h, QImage::Format_RGB32);
        if (!image.isNull()) {
            for (int y = 0; y < h; ++y) {
                std::memcpy(image.scanLine(y),
                            static_cast<const uchar *>(mapped.pData) + qsizetype(y) * mapped.RowPitch,
                            size_t(w) * 4);
            }
        }
        dc->Unmap(staging, 0);
        return image;
    }

    bool ensureTextures(int w, int h)
    {
        if (target && staging && texW == w && texH == h)
            return true;
        if (target) {
            target->Release();
            target = nullptr;
        }
        if (staging) {
            staging->Release();
            staging = nullptr;
        }
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = UINT(w);
        desc.Height = UINT(h);
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &target))) {
            target = nullptr;
            return false;
        }
        desc.Usage = D3D11_USAGE_STAGING;
        desc.BindFlags = 0;
        desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        if (FAILED(device->CreateTexture2D(&desc, nullptr, &staging))) {
            staging = nullptr;
            return false;
        }
        texW = w;
        texH = h;
        return true;
    }

    void releaseTextures()
    {
        if (target) { target->Release(); target = nullptr; }
        if (staging) { staging->Release(); staging = nullptr; }
        texW = texH = 0;
    }

    void releaseDevice()
    {
        releaseTextures();
        if (dc) { dc->Release(); dc = nullptr; }
        if (device) { device->Release(); device = nullptr; }
    }
};
#endif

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

QString SeekThumbService::thumbFor(const QString &filePath, double seconds, const QString &tier,
                                   double durationSec)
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

    std::lock_guard<std::mutex> lock(m_mutex);
    // 缓存命中也算一次「鼠标到了哪」：方向要跟着缓存格更新，不能停在上一张冷取的桶上。
    if (m_lastPath != normalized) {
        m_lastPath = normalized;
        m_lastBucket = -1;
        m_prefetchDir = 1;
    }
    if (m_lastBucket >= 0 && bucket != m_lastBucket)
        m_prefetchDir = bucket > m_lastBucket ? 1 : -1;
    m_lastBucket = bucket;
    if (QFileInfo::exists(outFile))
        return url;
    if (!(m_activeKey == outFile || (m_hasRequest && m_pending.outFile == outFile))) {
        Request request;
        request.filePath = normalized;
        request.outFile = outFile;
        request.url = url;
        request.bucket = bucket;
        request.width = width;
        request.durationSec = durationSec;
        m_pending = request;
        m_hasRequest = true;
        m_cv.notify_all();
    }
    // 精确帧还在后台做时，先把已经生成的关键帧预览图交给界面，避免整块空白等待。
    const QString previewFile = outFile.endsWith(QLatin1String(".jpg"))
        ? outFile.left(outFile.size() - 4) + QStringLiteral("_p.jpg")
        : outFile + QStringLiteral("_p");
    if (QFileInfo::exists(previewFile))
        return QUrl::fromLocalFile(previewFile).toString();
    return QString();
}

void SeekThumbService::prepare(const QString &filePath)
{
    if (filePath.isEmpty() || filePath.contains(QStringLiteral("://")))
        return;
    const QString normalized = QDir::fromNativeSeparators(QFileInfo(filePath).absoluteFilePath());
    std::lock_guard<std::mutex> lock(m_mutex);
    if (m_quit || m_hasRequest)
        return;
    Request request;
    request.filePath = normalized;
    request.bucket = -1;
    request.prefetch = true;
    m_pending = request;
    m_hasRequest = true;
    m_cv.notify_all();
}

void SeekThumbService::run()
{
    QLibrary lib;
    Api api;
    if (!loadApi(lib, api)) {
        Log::warn(QStringLiteral("进度条缩略图：找不到 libmpv 动态库，只保留时间气泡"));
        return;
    }
    bool useHw = false;
#if defined(Q_OS_WIN)
    D3D11Thumb d3d;
    if (api.renderCreate && api.renderFree && api.renderRender && api.renderUpdate
        && d3d.createDevice())
        useHw = true;
#endif
    const auto configure = [&api](void *handle, bool hw) {
        const auto set = [&api, handle](const char *key, const char *value) {
            api.setOptionString(handle, key, value);
        };
        // 只解码、不出窗、不出声、不读配置、不跑脚本、不缓存。
        if (hw) {
            set("vo", "libmpv");
            set("hwdec", "d3d11va");
            set("gpu-api", "d3d11");
        } else {
            set("vo", "null");
            set("hwdec", "no");
        }
        set("ao", "null");
        set("audio", "no");
        set("pause", "yes");
        set("idle", "yes");
        set("keep-open", "yes");
        set("cache", "no");
        set("terminal", "no");
        set("config", "no");
        set("load-scripts", "no");
        set("ytdl", "no");
        set("osc", "no");
        set("input-default-bindings", "no");
        set("input-vo-keyboard", "no");
        set("video-sync", "desync");
        set("untimed", "yes");
        set("video-latency-hacks", "yes");
        set("msg-level", "all=error");
    };
    void *ctx = api.create();
    if (!ctx) {
        Log::warn(QStringLiteral("进度条缩略图：内核创建失败"));
        return;
    }
    configure(ctx, useHw);
    int initRc = api.initialize(ctx);
    bool renderReady = false;
#if defined(Q_OS_WIN)
    if (useHw) {
        if (initRc >= 0)
            renderReady = d3d.createRender(ctx, api);
        if (!renderReady) {
            // 显卡/D3D11 渲染上下文起不来就整条退回软件取帧，不让缩略图功能消失。
            Log::warn(QStringLiteral("进度条缩略图：D3D11 渲染上下文不可用，回落软件解码"));
            api.terminateDestroy(ctx);
            d3d.releaseDevice();
            useHw = false;
            ctx = api.create();
            if (!ctx)
                return;
            configure(ctx, false);
            initRc = api.initialize(ctx);
        }
    }
#endif
    if (initRc < 0) {
        Log::warn(QStringLiteral("进度条缩略图：内核初始化失败"));
        api.terminateDestroy(ctx);
#if defined(Q_OS_WIN)
        d3d.releaseDevice();
#endif
        return;
    }

    const auto waitFor = [&api](void *handle, int wanted, int timeoutMs,
                                const std::function<bool()> &canceled = {}) {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < timeoutMs) {
            if (canceled && canceled())
                return false;
            // 20ms 轮询让新请求能在 20ms 内打断旧定位，而不是等旧格彻底取完。
            auto *event = static_cast<int *>(api.waitEvent(handle, 0.02));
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
    int videoW = 0;
    int videoH = 0;
    const auto readDims = [&]() {
        if (!api.getProperty)
            return;
        int64_t w = 0;
        int64_t h = 0;
        if (api.getProperty(ctx, "dwidth", kFormatInt64, &w) == 0
            && api.getProperty(ctx, "dheight", kFormatInt64, &h) == 0
            && w > 0 && h > 0) {
            videoW = int(w);
            videoH = int(h);
            return;
        }
        w = h = 0;
        if (api.getProperty(ctx, "video-params/w", kFormatInt64, &w) == 0
            && api.getProperty(ctx, "video-params/h", kFormatInt64, &h) == 0
            && w > 0 && h > 0) {
            videoW = int(w);
            videoH = int(h);
        }
    };
    const auto superseded = [this]() {
        std::lock_guard<std::mutex> lock(m_mutex);
        return m_quit || m_hasRequest;
    };
    const auto process = [&](const Request &request, const char *seekMode) -> bool {
        bool generated = false;
        if (request.filePath != loadedPath) {
            const QByteArray src = QDir::toNativeSeparators(request.filePath).toUtf8();
            const char *args[] = {"loadfile", src.constData(), "replace", nullptr};
            if (api.command(ctx, args) >= 0 && waitFor(ctx, kEventFileLoaded, 5000, superseded)) {
                loadedPath = request.filePath;
                drain(ctx);
                videoW = videoH = 0;
                readDims();
                if (request.prefetch && renderReady && videoW > 0 && videoH > 0) {
#if defined(Q_OS_WIN)
                    // 提前把首帧走一遍渲染管线，把着色器/纹理解建的首次开销挪到后台。
                    // 用户已经发出真实请求就立刻让路，不能为预热挡住悬停缩略图。
                    d3d.grab(api, 720, videoW, videoH, superseded);
#endif
                }
            } else if (!superseded()) {
                loadedPath.clear();
                Log::warn(QStringLiteral("进度条缩略图：载片失败 %1").arg(request.filePath));
            }
        }
        if (loadedPath == request.filePath && request.bucket >= 0) {
            if (superseded())
                return false;
            drain(ctx);
            const QByteArray target = QByteArray::number(request.bucket, 'f', 3);
            const char *args[] = {"seek", target.constData(), seekMode, nullptr};
            if (api.command(ctx, args) >= 0) {
                // 同一位置再 seek 可能不发 PLAYBACK_RESTART：等不到也照样试取帧。
                // 硬件取帧也必须过这道栅栏，否则 renderUpdate 会立刻拿到上一格旧帧。
                waitFor(ctx, kEventPlaybackRestart, 2500, superseded);
                if (superseded())
                    return false;
                if (videoW <= 0 || videoH <= 0)
                    readDims();
                QImage frame;
#if defined(Q_OS_WIN)
                if (renderReady && videoW > 0 && videoH > 0)
                    frame = d3d.grab(api, request.width, videoW, videoH, superseded);
#endif
                if (superseded())
                    return false;
                if (frame.isNull())
                    frame = grabFrame(ctx, api);
                if (superseded())
                    return false;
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
        return generated;
    };
    const auto clearActive = [this](const QString &key) {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_activeKey == key)
            m_activeKey.clear();
    };
    const auto emitReady = [this](const Request &request) {
        const QString url = request.url;
        const int bucket = request.bucket;
        if (!request.prefetch && !request.preview) {
            Log::info(QStringLiteral("进度条缩略图已生成：%1（%2 秒，宽 %3）")
                          .arg(request.outFile).arg(bucket).arg(request.width));
        }
        QMetaObject::invokeMethod(
            this, [this, url, bucket]() { emit thumbReady(url, bucket); },
            Qt::QueuedConnection);
    };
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
        if (!request.prefetch) {
            // 两段出图：先取目标所在关键帧（硬件路径约 50ms）立刻交给界面，
            // 再在后台解到目标精确帧替换；期间来了新悬停请求就立刻让路，精确帧不挡下一格预览。
            const QString previewFile = request.outFile.endsWith(QLatin1String(".jpg"))
                ? request.outFile.left(request.outFile.size() - 4) + QStringLiteral("_p.jpg")
                : request.outFile + QStringLiteral("_p");
            if (!QFileInfo::exists(previewFile)) {
                Request preview = request;
                preview.outFile = previewFile;
                preview.url = QUrl::fromLocalFile(previewFile).toString();
                preview.preview = true;
                if (process(preview, "absolute+keyframes")) {
                    pruneCache(cacheRoot, kCacheLimitBytes);
                    if (!superseded())
                        emitReady(preview);
                }
            }
            if (!superseded()) {
                generated = process(request, "absolute+exact");
                if (generated) {
                    pruneCache(cacheRoot, kCacheLimitBytes);
                    if (!superseded())
                        emitReady(request);
                }
            }
        } else {
            generated = process(request, "absolute+exact");
            if (generated) {
                pruneCache(cacheRoot, kCacheLimitBytes);
                emitReady(request);
            }
        }
        clearActive(request.outFile);

        // 空闲时沿最近一次移动方向预热后续 3 秒：连续拖动经过的相邻格直接命中缓存。
        // 任何真实请求到达都会立刻打断预热，先把最新一格做出来。
        if (request.filePath.isEmpty() || request.durationSec <= 0.0 || !QFileInfo::exists(request.outFile))
            continue;
        const QString dirPath = QFileInfo(request.outFile).absolutePath();
        for (int step = 1; step <= 3; ++step) {
            int bucket = -1;
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                if (m_quit || m_hasRequest)
                    break;
                bucket = request.bucket + m_prefetchDir * step;
            }
            if (bucket < 0 || double(bucket) >= request.durationSec - 0.25)
                break;
            const QString outFile = dirPath + QLatin1Char('/') + QStringLiteral("%1_w%2.jpg").arg(bucket).arg(request.width);
            if (QFileInfo::exists(outFile))
                continue;
            Request pre{request.filePath, outFile, QUrl::fromLocalFile(outFile).toString(),
                        bucket, request.width, request.durationSec, true};
            {
                std::lock_guard<std::mutex> lock(m_mutex);
                if (m_quit || m_hasRequest || m_activeKey == outFile)
                    break;
                m_activeKey = outFile;
            }
            const bool ok = process(pre, "absolute+exact");
            clearActive(outFile);
            if (ok) {
                pruneCache(cacheRoot, kCacheLimitBytes);
                emitReady(pre);
            }
        }
    }
#if defined(Q_OS_WIN)
    if (renderReady && api.renderFree && d3d.renderCtx)
        api.renderFree(d3d.renderCtx);
#endif
    api.terminateDestroy(ctx);
#if defined(Q_OS_WIN)
    d3d.releaseDevice();
#endif
}

} // namespace palune
