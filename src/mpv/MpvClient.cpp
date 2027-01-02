#include "mpv/MpvClient.h"

#include "diag/Log.h"
#include "mpv/LiveDetection.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <cstring>
#include <utility>

#if defined(Q_OS_UNIX)
#include <clocale>
#endif

#if defined(Q_OS_WIN)
#include <d3d11.h>
#endif

extern "C" {
#include <mpv/client.h>
#include <mpv/render.h>
#include <mpv/render_gl.h>
#if defined(Q_OS_WIN)
#include <mpv/render_d3d11.h>
#endif
}

namespace palune {

struct MpvClient::Api {
    mpv_handle *(*create)() = nullptr;
    int (*initialize)(mpv_handle *) = nullptr;
    int (*setOptionString)(mpv_handle *, const char *, const char *) = nullptr;
    int (*setOption)(mpv_handle *, const char *, mpv_format, void *) = nullptr;
    int (*setProperty)(mpv_handle *, const char *, mpv_format, void *) = nullptr;
    int (*setPropertyString)(mpv_handle *, const char *, const char *) = nullptr;
    int (*getProperty)(mpv_handle *, const char *, mpv_format, void *) = nullptr;
    char *(*getPropertyString)(mpv_handle *, const char *) = nullptr;
    int (*command)(mpv_handle *, const char **) = nullptr;
    int (*commandRet)(mpv_handle *, const char **, mpv_node *) = nullptr;
    mpv_event *(*waitEvent)(mpv_handle *, double) = nullptr;
    void (*terminateDestroy)(mpv_handle *) = nullptr;
    const char *(*errorString)(int) = nullptr;
    void (*freeString)(void *) = nullptr;
    void (*freeNodeContents)(mpv_node *) = nullptr;
    int (*requestLogMessages)(mpv_handle *, const char *) = nullptr;
    int (*observeProperty)(mpv_handle *, uint64_t, const char *, mpv_format) = nullptr;
    // 异步读：请求入队、结果走 MPV_EVENT_GET_PROPERTY_REPLY，GUI 线程不等核心锁。
    int (*getPropertyAsync)(mpv_handle *, uint64_t, const char *, mpv_format) = nullptr;
    // 异步写：写请求入队就返回，不等 mpv 核心锁（同步 set 在打开文件时能等 1.6s）。
    int (*setPropertyAsync)(mpv_handle *, uint64_t, const char *, mpv_format, void *) = nullptr;
    // 事件驱动：mpv 有新事件时回调唤醒，不再靠 5ms 定时器空转。
    void (*setWakeupCallback)(mpv_handle *, void (*)(void *), void *) = nullptr;
    int (*commandAsync)(mpv_handle *, uint64_t, const char **) = nullptr;
};

// 单窗渲染管线（T-74）的导出符号。与 Api 分开是因为它是可选能力：
// 缺符号时只关掉渲染管线，不能让整个播放器起不来（诊断与设置页还要能用）。
struct MpvClient::RenderApi {
    int (*create)(mpv_render_context **, mpv_handle *, mpv_render_param *) = nullptr;
    void (*free)(mpv_render_context *) = nullptr;
    int (*render)(mpv_render_context *, mpv_render_param *) = nullptr;
    int (*update)(mpv_render_context *) = nullptr;
    void (*setUpdateCallback)(mpv_render_context *, void (*)(void *), void *) = nullptr;
    int (*setParameter)(mpv_render_context *, mpv_render_param *) = nullptr;
};

void MpvClient::wakeupThunk(void *ctx)
{
    // mpv 内核线程：只投递到 GUI 线程，不在回调里碰 Qt 对象。
    auto *self = static_cast<MpvClient *>(ctx);
    if (!self)
        return;
    QMetaObject::invokeMethod(self, [self]() { self->poll(); }, Qt::QueuedConnection);
}

void MpvClient::renderUpdateThunk(void *ctx)
{
    // mpv 的渲染线程：不能在这里碰 Qt 对象，转投 GUI 线程再发信号。
    auto *self = static_cast<MpvClient *>(ctx);
    if (!self)
        return;
    QMetaObject::invokeMethod(self, [self]() { emit self->renderFrameReady(); },
                              Qt::QueuedConnection);
}

void MpvClient::shadowRenderUpdateThunk(void *ctx)
{
    // 影子内核有新帧可取：置位后交给渲染线程在绘制 active 时顺带取走，
    // 同线程串行调用 mpv_render，避免与 Qt RHI 的 D3D11 立即上下文冲突。
    auto *self = static_cast<MpvClient *>(ctx);
    if (!self)
        return;
    self->m_shadowFramePending.store(true);
    QMetaObject::invokeMethod(self, [self]() { emit self->renderFrameReady(); },
                              Qt::QueuedConnection);
}

bool MpvClient::ensureRenderApiLoaded(QString *error)
{
    if (m_renderApi)
        return true;
    m_renderApi = new RenderApi;
    const char *names[] = {"mpv_render_context_create", "mpv_render_context_free",
                           "mpv_render_context_render", "mpv_render_context_update",
                           "mpv_render_context_set_update_callback",
                           "mpv_render_context_set_parameter"};
    // QLibrary::resolve 返回的是 QFunctionPointer（函数指针），不能落到 void* 里：
    // MSVC 允许这条隐式转换，GCC 直接报 invalid conversion（CI 的 Linux 覆盖率构建就死在这）。
    // 中间统一用 QFunctionPointer 收，再 reinterpret_cast 到各自函数指针类型，两端通吃。
    QFunctionPointer fns[6] = {nullptr, nullptr, nullptr, nullptr, nullptr, nullptr};
    for (int i = 0; i < 6; ++i) {
        fns[i] = m_library->resolve(names[i]);
        if (!fns[i]) {
            const QString missing = QString::fromLatin1(names[i]);
            if (error)
                *error = QCoreApplication::translate("Palune", "libmpv 缺少导出符号：%1").arg(missing);
            Log::error(QStringLiteral("libmpv 缺少渲染导出符号：%1").arg(missing));
            delete m_renderApi;
            m_renderApi = nullptr;
            return false;
        }
    }
    m_renderApi->create = reinterpret_cast<decltype(m_renderApi->create)>(fns[0]);
    m_renderApi->free = reinterpret_cast<decltype(m_renderApi->free)>(fns[1]);
    m_renderApi->render = reinterpret_cast<decltype(m_renderApi->render)>(fns[2]);
    m_renderApi->update = reinterpret_cast<decltype(m_renderApi->update)>(fns[3]);
    m_renderApi->setUpdateCallback =
        reinterpret_cast<decltype(m_renderApi->setUpdateCallback)>(fns[4]);
    m_renderApi->setParameter = reinterpret_cast<decltype(m_renderApi->setParameter)>(fns[5]);
    return true;
}

bool MpvClient::ensureRenderContext(void *(*getProcAddress)(void *, const char *), QString *error)
{
    if (m_render)
        return true;
    if (!m_available || !m_mpv || !m_library) {
        if (error)
            *error = QCoreApplication::translate("Palune", "mpv 尚未初始化，无法建渲染上下文");
        return false;
    }
    if (!getProcAddress) {
        if (error)
            *error = QCoreApplication::translate("Palune", "缺少 GL 过程地址回调");
        return false;
    }
    if (!ensureRenderApiLoaded(error))
        return false;

    mpv_opengl_init_params gl{};
    gl.get_proc_address = getProcAddress;
    gl.get_proc_address_ctx = nullptr;
    // advanced control 关掉：它要求调用方自己报 swap、自己管帧序，
    // 播放器这边只需要「有新帧就重画」，开它只会多一条必须维持的契约。
    int advanced = 0;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &gl},
        {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advanced},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    mpv_render_context *ctx = nullptr;
    const int rc = m_renderApi->create(&ctx, m_mpv, params);
    if (rc < 0 || !ctx) {
        const QString detail = QString::fromUtf8(m_api->errorString(rc));
        if (error)
            *error = QCoreApplication::translate("Palune", "mpv_render_context_create 失败：%1").arg(detail);
        Log::error(QStringLiteral("mpv_render_context_create 失败：rc=%1 %2").arg(rc).arg(detail));
        return false;
    }
    m_render = ctx;
    m_renderApi->setUpdateCallback(m_render, &MpvClient::renderUpdateThunk, this);
    Log::info(QStringLiteral("mpv 渲染上下文已创建（OPENGL，单窗管线）"));
    return true;
}

#if defined(Q_OS_WIN)
bool MpvClient::ensureD3D11RenderContext(void *device, QString *error)
{
    if (m_render)
        return true;
    if (!m_available || !m_mpv || !m_library) {
        if (error)
            *error = QCoreApplication::translate("Palune", "mpv 尚未初始化，无法建渲染上下文");
        return false;
    }
    if (!device) {
        if (error)
            *error = QCoreApplication::translate("Palune", "缺少 D3D11 设备");
        return false;
    }
    if (!ensureRenderApiLoaded(error))
        return false;
    mpv_d3d11_init_params d3d{};
    d3d.device = device;
    // advanced control 关掉，理由同 GL 路径：只要「有新帧就重画」。
    int advanced = 0;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_D3D11)},
        {MPV_RENDER_PARAM_D3D11_INIT_PARAMS, &d3d},
        {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advanced},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    mpv_render_context *ctx = nullptr;
    const int rc = m_renderApi->create(&ctx, m_mpv, params);
    if (rc < 0 || !ctx) {
        const QString detail = QString::fromUtf8(m_api->errorString(rc));
        if (error)
            *error = QCoreApplication::translate("Palune", "mpv_render_context_create(D3D11) 失败：%1").arg(detail);
        Log::error(QStringLiteral("mpv_render_context_create(D3D11) 失败：rc=%1 %2").arg(rc).arg(detail));
        return false;
    }
    m_render = ctx;
    m_renderApi->setUpdateCallback(m_render, &MpvClient::renderUpdateThunk, this);
    Log::info(QStringLiteral("mpv 渲染上下文已创建（D3D11，单窗零拷贝管线 / 单主核）"));
    return true;
}

void MpvClient::renderD3D11Frame(void *texture, int width, int height)
{
    if (!m_renderApi || !m_renderApi->render || !texture || width <= 0 || height <= 0)
        return;
    std::lock_guard<std::mutex> lock(m_renderMutex);
    if (!m_render)
        return;
    mpv_d3d11_fbo target{};
    target.tex = texture;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_D3D11_FBO, &target},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    const int updateFlags = m_renderApi->update ? m_renderApi->update(m_render) : 1;
    m_renderApi->render(m_render, params);
    m_renderedFrameCount.fetch_add(1, std::memory_order_relaxed);
    if (updateFlags & 1) {
        m_renderedNewFrameCount.fetch_add(1, std::memory_order_relaxed);
        // 快速档的完成点绑在「新帧真的渲染进输出纹理」：不靠 PLAYBACK_RESTART /
        // 追到目标精确时间，避免已出画、已续播但状态还挂着的假等待。
        if (m_fastFrameWait.load(std::memory_order_relaxed)) {
            QMetaObject::invokeMethod(this, [this]() {
                if (m_fastFrameWait.load(std::memory_order_relaxed) && m_seekActive)
                    finishFinalSeek();
            }, Qt::QueuedConnection);
        }
    }
    // 影子内核的待取帧顺手在这里取走：同一线程、同一设备、同一把锁。
    // 离屏纹理必须与真实输出同尺寸：尺寸不同会让 mpv 在切内核后重建输出/重编着色器，
    // 松手后白等一百多毫秒。
    if (m_shadowFramePending.exchange(false) && m_shadowRender) {
        if (!m_shadowDummyTexture || m_shadowDummyWidth != width || m_shadowDummyHeight != height) {
            if (m_shadowDummyTexture) {
                static_cast<ID3D11Texture2D *>(m_shadowDummyTexture)->Release();
                m_shadowDummyTexture = nullptr;
            }
            if (m_shadowDevice) {
                ID3D11Device *dev = static_cast<ID3D11Device *>(m_shadowDevice);
                D3D11_TEXTURE2D_DESC desc{};
                desc.Width = UINT(width);
                desc.Height = UINT(height);
                desc.MipLevels = 1;
                desc.ArraySize = 1;
                desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
                desc.SampleDesc.Count = 1;
                desc.Usage = D3D11_USAGE_DEFAULT;
                desc.BindFlags = D3D11_BIND_RENDER_TARGET;
                ID3D11Texture2D *dummy = nullptr;
                const HRESULT hr = dev->CreateTexture2D(&desc, nullptr, &dummy);
                if (SUCCEEDED(hr) && dummy) {
                    m_shadowDummyTexture = dummy;
                    m_shadowDummyWidth = width;
                    m_shadowDummyHeight = height;
                }
            }
        }
        if (m_shadowDummyTexture) {
            mpv_d3d11_fbo shadowTarget{};
            shadowTarget.tex = m_shadowDummyTexture;
            mpv_render_param shadowParams[] = {
                {MPV_RENDER_PARAM_D3D11_FBO, &shadowTarget},
                {MPV_RENDER_PARAM_INVALID, nullptr},
            };
            m_renderApi->render(m_shadowRender, shadowParams);
        }
    }
}
#endif

#if defined(Q_OS_WIN)
bool MpvClient::createShadowCoreD3D11(void *device)
{
    if (!m_available || !m_initialized || !device || !m_api || !m_renderApi)
        return false;
    if (m_shadowMpv)
        return true;

    mpv_handle *h = m_api->create();
    if (!h)
        return false;
    applyCoreOptions(h, 0, true);
    const int rc = m_api->initialize(h);
    if (rc < 0) {
        Log::warn(QStringLiteral("影子内核初始化失败：rc=%1 %2").arg(rc).arg(QString::fromUtf8(m_api->errorString(rc))));
        m_api->terminateDestroy(h);
        return false;
    }
    m_api->requestLogMessages(h, qEnvironmentVariableIsSet("PALUNE_MPV_VERBOSE") ? "v" : "warn");
    setupPropertyObserversFor(h);
    if (m_api->setWakeupCallback)
        m_api->setWakeupCallback(h, &MpvClient::wakeupThunk, this);

    mpv_d3d11_init_params d3d{};
    d3d.device = device;
    int advanced = 0;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char *>(MPV_RENDER_API_TYPE_D3D11)},
        {MPV_RENDER_PARAM_D3D11_INIT_PARAMS, &d3d},
        {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advanced},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    mpv_render_context *ctx = nullptr;
    const int rrc = m_renderApi->create(&ctx, h, params);
    if (rrc < 0 || !ctx) {
        Log::warn(QStringLiteral("影子内核渲染上下文创建失败：rc=%1 %2")
                      .arg(rrc).arg(QString::fromUtf8(m_api->errorString(rrc))));
        m_api->terminateDestroy(h);
        return false;
    }
    m_shadowMpv = h;
    m_shadowRender = ctx;
    m_renderApi->setUpdateCallback(ctx, &MpvClient::shadowRenderUpdateThunk, this);
    m_shadowDevice = device;
    cancelShadowState();
    syncShadowSettings();
    if (!m_filePath.isEmpty())
        loadFileOnShadow(m_filePath);
    Log::info(QStringLiteral("影子内核已就绪（D3D11，共享设备）"));
    return true;
}
#else
bool MpvClient::createShadowCoreD3D11(void *)
{
    return false;
}
#endif

void MpvClient::destroyShadowCore()
{
    if (!m_api) {
        m_shadowMpv = nullptr;
        m_shadowRender = nullptr;
        return;
    }
    cancelShadowState();
    m_shadowFramePending.store(false);
    if (m_shadowRender && m_renderApi) {
        if (m_renderApi->setUpdateCallback)
            m_renderApi->setUpdateCallback(m_shadowRender, nullptr, nullptr);
        if (m_renderApi->free)
            m_renderApi->free(m_shadowRender);
    }
    m_shadowRender = nullptr;
    {
        std::lock_guard<std::mutex> lock(m_renderMutex);
#if defined(Q_OS_WIN)
        if (m_shadowDummyTexture) {
            static_cast<ID3D11Texture2D *>(m_shadowDummyTexture)->Release();
        }
#endif
        m_shadowDummyTexture = nullptr;
        m_shadowDummyWidth = 0;
        m_shadowDummyHeight = 0;
        m_shadowDevice = nullptr;
    }
    if (m_shadowMpv) {
        m_api->terminateDestroy(m_shadowMpv);
        m_shadowMpv = nullptr;
    }
    m_shadowLoaded = false;
    m_shadowPos = 0.0;
    m_shadowDuration = 0.0;
    m_shadowEof = false;
    m_shadowInitScheduled.exchange(false);
}

void MpvClient::loadFileOnShadow(const QString &absolute)
{
    if (!m_shadowMpv || !m_api)
        return;
    stopShadowPreroll();
    int muteFlag = 1;
    m_api->setProperty(m_shadowMpv, "mute", MPV_FORMAT_FLAG, &muteFlag);
    int pauseFlag = 0;
    m_api->setProperty(m_shadowMpv, "pause", MPV_FORMAT_FLAG, &pauseFlag);
    const QByteArray fileUtf8 = absolute.toUtf8();
    const char *args[] = {"loadfile", fileUtf8.constData(), "replace", nullptr};
    const int rc = m_api->command(m_shadowMpv, args);
    if (rc < 0)
        Log::warn(QStringLiteral("影子内核 loadfile 失败：%1").arg(QString::fromUtf8(m_api->errorString(rc))));
    m_shadowLoaded = false;
    m_shadowReady = false;
    m_shadowReadyTarget = -1.0;
    m_shadowPrewarmActive = false;
    m_shadowPrewarmAuto = false;
    m_shadowPrewarmTarget = -1.0;
    m_shadowWantedTarget = -1.0;
    m_shadowWantedAutoPlay = false;
    m_shadowEof = false;
    if (m_shadowWatchdog)
        m_shadowWatchdog->stop();
}

void MpvClient::syncShadowSettings()
{
    if (!m_shadowMpv || !m_mpv || !m_api)
        return;
    static const char *const kProps[] = {
        "volume", "mute", "speed", "audio-delay", "volume-gain",
        "audio-channels", "audio-normalize-downmix", "audio-spdif", "audio-device", "af",
        "sub-font-size", "sub-color", "sub-border-size", "sub-pos", "sub-font", "sub-bold",
        "sub-back-color", "sub-border-color", "sub-shadow-offset", "sub-spacing",
        "sub-ass-override", "sub-ass-vsfilter-color-compat", "sub-ass-force-margins",
        "sub-ass-force-style", "sub-codepage", "sub-auto", "sub-delay",
        "secondary-sub-pos", "secondary-sub-delay",
        "video-aspect-override", "panscan", "video-rotate", "video-crop", "vf",
        "deband", "deband-iterations", "deband-threshold", "deband-grain",
        "brightness", "contrast", "saturation", "gamma",
        "target-prim", "target-trc", "icc-profile", "icc-profile-auto", "sharpen",
        "tone-mapping", "target-peak", "target-colorspace-hint", "hdr-compute-peak",
        "deinterlace", "scale", "hwdec", "cache", "cache-secs", "loop-file",
        "background-color",
    };
    for (const char *name : kProps) {
        char *raw = m_api->getPropertyString(m_mpv, name);
        if (!raw)
            continue;
        m_api->setPropertyString(m_shadowMpv, name, raw);
        m_api->freeString(raw);
    }
    int flag = 1;
    m_api->setProperty(m_shadowMpv, "mute", MPV_FORMAT_FLAG, &flag);
    m_api->setProperty(m_shadowMpv, "pause", MPV_FORMAT_FLAG, &flag);
}

void MpvClient::syncShadowTrackState()
{
    if (!m_shadowMpv || !m_api)
        return;
    auto sendSet = [this](const char *name, const QByteArray &value) {
        const char *args[] = {"set", name, value.constData(), nullptr};
        m_api->command(m_shadowMpv, args);
    };
    if (!m_audioTracks.isEmpty()) {
        for (const QVariant &item : m_audioTracks) {
            const QVariantMap track = item.toMap();
            if (track.value(QStringLiteral("selected")).toBool()) {
                const int id = track.value(QStringLiteral("id")).toInt();
                if (id > 0)
                    sendSet("aid", QByteArray::number(id));
                break;
            }
        }
    }
    if (!m_subtitleTracks.isEmpty()) {
        bool found = false;
        for (const QVariant &item : m_subtitleTracks) {
            const QVariantMap track = item.toMap();
            if (track.value(QStringLiteral("selected")).toBool()) {
                const int id = track.value(QStringLiteral("id")).toInt();
                if (id >= 0) {
                    sendSet("sid", QByteArray::number(id));
                    found = true;
                }
                break;
            }
        }
        if (!found && m_subtitleAutoSelectDone)
            sendSet("sid", QByteArrayLiteral("no"));
    }
}

void MpvClient::cancelShadowState()
{
    if (m_shadowPrerolling)
        stopShadowPreroll();
    if (m_shadowWatchdog)
        m_shadowWatchdog->stop();
    m_shadowPrewarmActive = false;
    m_shadowPrewarmAuto = false;
    m_shadowPrewarmTarget = -1.0;
    m_shadowWantedTarget = -1.0;
    m_shadowWantedAutoPlay = false;
    m_shadowReady = false;
    m_shadowReadyTarget = -1.0;
    m_shadowSwitchPending = false;
    m_shadowSwitchTarget = -1.0;
    m_shadowSwitchPlay = false;
}

void MpvClient::requestShadowPrewarm(double target, bool forceRetarget, bool autoPlay)
{
    if (!m_initialized || m_live || m_filePath.isEmpty() || !shadowAvailable())
        return;
    const double t = m_duration > 0.0 ? qBound(0.0, target, m_duration) : qMax(0.0, target);
    // 预滚中目标换了（拖动中最常见）：先把旧目标的预滚停掉，否则旧位置会先跑出去。
    if (m_shadowPrerolling && qAbs(m_shadowPrerollTarget - t) > 0.05) {
        stopShadowPreroll();
        m_shadowPrerollBlocked = false;
    }
    if (!m_shadowLoaded) {
        m_shadowWantedTarget = t;
        m_shadowWantedAutoPlay = autoPlay;
        return;
    }
    if (m_shadowReady && qAbs(m_shadowReadyTarget - t) <= 0.05) {
        if (autoPlay && !m_shadowPrerolling && !m_paused)
            startShadowPreroll(t);
        return;
    }
    if (m_shadowPrewarmActive) {
        if (qAbs(m_shadowPrewarmTarget - t) <= 0.05) {
            if (autoPlay && !m_shadowPrewarmAuto) {
                // 悬停预热还在飞时按下：不再等解完才起播，立刻让影子在解完后静音续上。
                m_shadowPrewarmAuto = true;
                if (m_shadowMpv && m_api) {
                    int mute = 1;
                    m_api->setProperty(m_shadowMpv, "mute", MPV_FORMAT_FLAG, &mute);
                    int pause = 0;
                    m_api->setProperty(m_shadowMpv, "pause", MPV_FORMAT_FLAG, &pause);
                }
            }
            return;
        }
        m_shadowWantedTarget = t;
        m_shadowWantedAutoPlay = autoPlay;
        if (!forceRetarget)
            return;
        m_shadowPrewarmActive = false;
        if (m_shadowWatchdog)
            m_shadowWatchdog->stop();
    }
    m_shadowWantedTarget = t;
    m_shadowWantedAutoPlay = autoPlay;
    issueShadowPrewarm();
}

void MpvClient::issueShadowPrewarm()
{
    if (!m_shadowMpv || !m_api || !m_shadowLoaded || m_shadowWantedTarget < 0.0)
        return;
    // 换目标重发时旧的预滚还在跑：先停住旧位置，否则新目标就绪前影子还在旧位置前进。
    if (m_shadowPrerolling)
        stopShadowPreroll();
    const double target = m_shadowWantedTarget;
    const bool autoPlay = m_shadowWantedAutoPlay;
    m_shadowWantedTarget = -1.0;
    m_shadowWantedAutoPlay = false;
    if (autoPlay) {
        int mute = 1;
        m_api->setProperty(m_shadowMpv, "mute", MPV_FORMAT_FLAG, &mute);
        int pause = 0;
        m_api->setProperty(m_shadowMpv, "pause", MPV_FORMAT_FLAG, &pause);
    } else {
        int flag = 1;
        m_api->setProperty(m_shadowMpv, "pause", MPV_FORMAT_FLAG, &flag);
    }
    const QByteArray value = QByteArray::number(target, 'f', 3);
    const char *args[] = {"seek", value.constData(), "absolute+exact", nullptr};
    const int rc = m_api->commandAsync ? m_api->commandAsync(m_shadowMpv, 0, args)
                                       : m_api->command(m_shadowMpv, args);
    if (rc < 0) {
        Log::warn(QStringLiteral("影子内核 seek 下发失败：%1，目标 %2s")
                      .arg(QString::fromUtf8(m_api->errorString(rc))).arg(target, 0, 'f', 3));
        onShadowPrewarmFailed(QStringLiteral("影子内核 seek 下发失败"));
        return;
    }
    m_shadowPrewarmActive = true;
    m_shadowPrewarmAuto = autoPlay;
    m_shadowPrewarmTarget = target;
    m_shadowReady = false;
    m_shadowReadyTarget = -1.0;
    m_shadowPrewarmTimer.restart();
    if (m_shadowWatchdog)
        m_shadowWatchdog->start(5000);
}

void MpvClient::prewarmSeek(double seconds)
{
    // 单主核模式：悬停不再启动第二内核预热，避免双解码器抢硬件与状态机分叉。
    Q_UNUSED(seconds);
}

bool MpvClient::shadowReadyAt(double target) const
{
    return shadowAvailable() && m_shadowLoaded && m_shadowReady
           && qAbs(m_shadowReadyTarget - target) <= 0.05;
}

void MpvClient::startShadowPreroll(double target)
{
    if (!shadowAvailable() || !m_shadowMpv || !m_api || !m_shadowLoaded)
        return;
    if (m_shadowPrerolling || m_paused || m_shadowPrerollBlocked
            || !shadowReadyAt(target))
        return;
    int mute = 1;
    if (m_api->setProperty(m_shadowMpv, "mute", MPV_FORMAT_FLAG, &mute) < 0)
        return;
    int pause = 0;
    if (m_api->setProperty(m_shadowMpv, "pause", MPV_FORMAT_FLAG, &pause) < 0)
        return;
    m_shadowPrerolling = true;
    m_shadowPrerollTarget = target;
    if (m_shadowPrerollTimer) {
        m_shadowPrerollTimer->setInterval(200);
        m_shadowPrerollTimer->start();
    }
    Log::info(QStringLiteral("影子内核静音预滚：目标 %1s").arg(target, 0, 'f', 3));
}

void MpvClient::stopShadowPreroll()
{
    if (!m_shadowPrerolling)
        return;
    if (m_shadowPrerollTimer)
        m_shadowPrerollTimer->stop();
    m_shadowPrerolling = false;
    m_shadowPrerollTarget = -1.0;
    if (m_shadowMpv && m_api) {
        int pause = 1;
        m_api->setProperty(m_shadowMpv, "pause", MPV_FORMAT_FLAG, &pause);
        int mute = 1;
        m_api->setProperty(m_shadowMpv, "mute", MPV_FORMAT_FLAG, &mute);
    }
    m_shadowReady = false;
    m_shadowReadyTarget = -1.0;
}

void MpvClient::handleShadowEvents()
{
    if (!m_shadowMpv || !m_api)
        return;
    mpv_handle *h = m_shadowMpv;
    for (;;) {
        mpv_event *event = m_api->waitEvent(h, 0.0);
        if (!event || event->event_id == MPV_EVENT_NONE)
            break;
        handleShadowEvent(event);
        if (m_shadowMpv != h)
            break;
    }
}

void MpvClient::handleShadowEvent(mpv_event *event)
{
    if (!event || !m_api)
        return;
    switch (event->event_id) {
    case MPV_EVENT_START_FILE:
        m_shadowLoaded = false;
        m_shadowReady = false;
        m_shadowReadyTarget = -1.0;
        m_shadowPrewarmActive = false;
        break;
    case MPV_EVENT_FILE_LOADED: {
        // 加载期不暂停是为了把音频输出（AO）一并初始化；文件一就绪立刻停住等预热。
        int pauseFlag = 1;
        m_api->setProperty(m_shadowMpv, "pause", MPV_FORMAT_FLAG, &pauseFlag);
        m_shadowLoaded = true;
        m_shadowReady = false;
        m_shadowReadyTarget = -1.0;
        m_shadowPos = 0.0;
        m_shadowEof = false;
        double d = -1.0;
        if (m_api->getProperty(m_shadowMpv, "duration", MPV_FORMAT_DOUBLE, &d) >= 0 && d > 0.0)
            m_shadowDuration = d;
        for (const QString &sub : std::as_const(m_externalSubtitleFiles)) {
            const QByteArray pathUtf8 = sub.toUtf8();
            const char *args[] = {"sub-add", pathUtf8.constData(), "select", nullptr};
            m_api->command(m_shadowMpv, args);
        }
        syncShadowTrackState();
        if (m_shadowWantedTarget >= 0.0)
            issueShadowPrewarm();
        break;
    }
    case MPV_EVENT_PROPERTY_CHANGE:
        handleShadowPropertyChange(event);
        break;
    case MPV_EVENT_PLAYBACK_RESTART: {
        if (m_shadowPrewarmActive && m_shadowLoaded) {
            double pos = -1.0;
            if (m_api->getProperty(m_shadowMpv, "time-pos", MPV_FORMAT_DOUBLE, &pos) >= 0 && pos > -1e8)
                m_shadowPos = pos;
            const double target = m_shadowPrewarmTarget;
            const bool atEnd = m_shadowDuration > 0.0 && qAbs(target - m_shadowDuration) <= 0.05;
            // 自动起播态的事件若被 GUI 卡顿拖后，位置会从目标继续往前走：放大判定窗，
            // 免得错过这次 PLAYBACK_RESTART 后一直等 5s 看门狗。
            const double readyTolerance = m_shadowPrewarmAuto ? 0.35 : 0.15;
            if (qAbs(m_shadowPos - target) <= readyTolerance || atEnd) {
                m_shadowPrewarmActive = false;
                m_shadowReady = true;
                m_shadowReadyTarget = target;
                const bool autoPlayed = m_shadowPrewarmAuto;
                m_shadowPrewarmAuto = false;
                if (m_shadowWatchdog)
                    m_shadowWatchdog->stop();
                Log::info(QStringLiteral("影子内核预热就绪：目标 %1s 位置 %2s 耗时 %3ms")
                              .arg(target, 0, 'f', 3).arg(m_shadowPos, 0, 'f', 3)
                              .arg(m_shadowPrewarmTimer.elapsed()));
                // 按下/拖动期发起的预定位（pause=0 + 静音）在精确 seek 收尾时已经自己从目标
                // 续播起来；这里只登记预滚态与 200ms 落点上限，交接时就不必从暂停态冷启动。
                if (autoPlayed && !m_paused && !m_shadowPrerolling) {
                    m_shadowPrerolling = true;
                    m_shadowPrerollTarget = target;
                    if (m_shadowPrerollTimer) {
                        m_shadowPrerollTimer->setInterval(200);
                        m_shadowPrerollTimer->start();
                    }
                    Log::info(QStringLiteral("影子内核静音预滚：目标 %1s").arg(target, 0, 'f', 3));
                } else if (autoPlayed) {
                    // 预热期间用户按了暂停：影子不能继续静音往前跑，停在当前落点等交接。
                    int pauseFlag = 1;
                    m_api->setProperty(m_shadowMpv, "pause", MPV_FORMAT_FLAG, &pauseFlag);
                }
                onShadowPrewarmReady();
            }
        }
        break;
    }
    case MPV_EVENT_END_FILE: {
        const bool wasWaiting = m_shadowPrewarmActive || m_shadowSwitchPending;
        m_shadowLoaded = false;
        m_shadowReady = false;
        m_shadowReadyTarget = -1.0;
        m_shadowPrewarmActive = false;
        if (wasWaiting)
            onShadowPrewarmFailed(QStringLiteral("影子内核文件结束或出错"));
        break;
    }
    case MPV_EVENT_LOG_MESSAGE: {
        const auto *msg = static_cast<const mpv_event_log_message *>(event->data);
        if (msg && msg->text) {
            const QString line = QString::fromUtf8(msg->text);
            if (line.contains(QStringLiteral("error"), Qt::CaseInsensitive))
                Log::warn(QStringLiteral("影子内核日志：%1").arg(line.trimmed()));
        }
        break;
    }
    default:
        break;
    }
}

void MpvClient::handleShadowPropertyChange(mpv_event *event)
{
    const auto *prop = static_cast<const mpv_event_property *>(event->data);
    if (!prop || !prop->data)
        return;
    const ObservedProperty id = static_cast<ObservedProperty>(event->reply_userdata);
    if (id == ObsTimePos && prop->format == MPV_FORMAT_DOUBLE) {
        m_shadowPos = *static_cast<double *>(prop->data);
    } else if (id == ObsDuration && prop->format == MPV_FORMAT_DOUBLE) {
        m_shadowDuration = *static_cast<double *>(prop->data);
    } else if (id == ObsEofReached && prop->format == MPV_FORMAT_FLAG) {
        m_shadowEof = *static_cast<int *>(prop->data) != 0;
    }
}

void MpvClient::onShadowPrewarmReady()
{
    const double target = m_shadowReadyTarget;
    m_shadowPos = target;
    if (m_shadowSwitchPending) {
        if (qAbs(target - m_shadowSwitchTarget) <= 0.05) {
            switchToShadowAndResume();
            return;
        }
        const double want = m_shadowSwitchTarget;
        m_shadowSwitchPending = false;
        m_shadowSwitchTarget = -1.0;
        m_shadowSwitchPlay = false;
        fallbackSeekOnActive(want);
        return;
    }
    const double scrubTarget = m_scrubPendingTarget >= 0.0 ? m_scrubPendingTarget
                                                           : m_scrubLastExactTarget;
    const bool pressMatch = m_pressSeekActive && !m_scrubActive
        && qAbs(target - m_pressSeekTarget) <= 0.05;
    const bool scrubMatch = m_scrubActive && scrubTarget >= 0.0
        && qAbs(target - scrubTarget) <= 0.05;
    if ((pressMatch || scrubMatch) && !m_paused && !m_shadowPrerollBlocked)
        startShadowPreroll(target);
    if (m_shadowWantedTarget >= 0.0) {
        if (qAbs(m_shadowWantedTarget - target) <= 0.05)
            m_shadowWantedTarget = -1.0;
        else
            issueShadowPrewarm();
    }
}

void MpvClient::onShadowPrewarmFailed(const QString &reason)
{
    Log::warn(QStringLiteral("影子内核预热失败：%1").arg(reason));
    if (m_shadowWatchdog)
        m_shadowWatchdog->stop();
    const bool hadPending = m_shadowSwitchPending;
    const double target = m_shadowSwitchTarget;
    m_shadowPrewarmActive = false;
    m_shadowPrewarmAuto = false;
    m_shadowPrewarmTarget = -1.0;
    m_shadowWantedTarget = -1.0;
    m_shadowWantedAutoPlay = false;
    m_shadowReady = false;
    m_shadowReadyTarget = -1.0;
    m_shadowSwitchPending = false;
    m_shadowSwitchTarget = -1.0;
    m_shadowSwitchPlay = false;
    if (hadPending && target >= 0.0) {
        m_pressSeekActive = false;
        m_pressSeekTarget = -1.0;
        m_pressSeekOnShadow = false;
        fallbackSeekOnActive(target);
    }
}

void MpvClient::switchToShadowAndResume()
{
    if (!shadowAvailable() || !m_shadowReady || !m_mpv || !m_shadowMpv)
        return;
    const double target = m_shadowReadyTarget;
    const bool wasPrerolling = m_shadowPrerolling;
    if (m_shadowPrerollTimer)
        m_shadowPrerollTimer->stop();
    m_shadowPrerolling = false;
    m_shadowPrerollBlocked = false;
    m_shadowPrerollTarget = -1.0;
    // 影子内核一直静音待命，接管时恢复用户的静音态；预滚中还要按实时位置交接。
    {
        int muteFlag = m_muted ? 1 : 0;
        m_api->setProperty(m_shadowMpv, "mute", MPV_FORMAT_FLAG, &muteFlag);
    }
    if (wasPrerolling) {
        double livePos = -1.0;
        if (m_api->getProperty(m_shadowMpv, "time-pos", MPV_FORMAT_DOUBLE, &livePos) >= 0
                && livePos > -1e8)
            m_shadowPos = livePos;
    }
    const double incomingPos = m_shadowPos > 0.0 ? m_shadowPos : target;
    const double incomingDuration = m_shadowDuration > 0.0 ? m_shadowDuration : m_duration;
    const bool play = !m_paused;

    // 先让旧 active 停声停画，再交换句柄与渲染上下文。
    int pauseFlag = 1;
    m_api->setProperty(m_mpv, "pause", MPV_FORMAT_FLAG, &pauseFlag);

    std::swap(m_mpv, m_shadowMpv);
    {
        std::lock_guard<std::mutex> lock(m_renderMutex);
        std::swap(m_render, m_shadowRender);
    }
    // 渲染上下文随内核换了角色：更新回调也要跟着换回来，影子待取帧标记清掉。
    m_shadowFramePending.store(false);
    m_renderApi->setUpdateCallback(m_render, &MpvClient::renderUpdateThunk, this);
    m_renderApi->setUpdateCallback(m_shadowRender, &MpvClient::shadowRenderUpdateThunk, this);
    // 退下来的旧 active 变成影子，保持暂停且静音待命。
    {
        int shadowPause = 1;
        int shadowMute = 1;
        m_api->setProperty(m_shadowMpv, "pause", MPV_FORMAT_FLAG, &shadowPause);
        m_api->setProperty(m_shadowMpv, "mute", MPV_FORMAT_FLAG, &shadowMute);
    }

    // 旧 active 退为影子：记录其状态，清掉一切待切换标记。
    m_shadowLoaded = !m_filePath.isEmpty();
    m_shadowPos = m_position;
    m_shadowDuration = m_duration;
    m_shadowPrewarmActive = false;
    m_shadowPrewarmAuto = false;
    m_shadowPrewarmTarget = -1.0;
    m_shadowWantedTarget = -1.0;
    m_shadowWantedAutoPlay = false;
    m_shadowReady = false;
    m_shadowReadyTarget = -1.0;
    m_shadowEof = false;
    if (m_shadowWatchdog)
        m_shadowWatchdog->stop();

    // 新 active（原影子）接管播放状态。
    m_position = incomingPos;
    if (incomingDuration > 0.0)
        m_duration = incomingDuration;
    m_eofReached = false;
    m_scrubPausedByUs = false;
    m_scrubPauseEcho = 0;
    m_scrubActive = false;
    m_scrubSeeking = false;
    m_scrubPendingTarget = -1.0;
    m_scrubLastExactTarget = -1.0;
    m_pressSeekActive = false;
    m_pressSeekTarget = -1.0;
    m_pressSeekOnShadow = false;
    m_shadowSwitchPending = false;
    m_shadowSwitchTarget = -1.0;
    m_shadowSwitchPlay = false;
    if (m_scrubWatchdog)
        m_scrubWatchdog->stop();
    // 预滚已经静音播过目标一截（可能 >0.15s），只要落在目标之后的一小段内
    // 都算「已越过目标」；否则 m_seekSawTarget 永远不置位，要等 4s 看门狗。
    m_seekSawTarget = qAbs(m_position - m_seekTarget) <= 0.15 || qAbs(m_position - target) <= 0.15
                      || (m_position >= target - 0.10 && m_position <= target + 1.0);

    int newPause = play ? 0 : 1;
    m_api->setProperty(m_mpv, "pause", MPV_FORMAT_FLAG, &newPause);
    if (m_paused != !play) {
        m_paused = !play;
        emit pausedChanged();
    }
    emit positionChanged();

    m_trackCount = -1;
    m_trackRefreshUntilMs = QDateTime::currentMSecsSinceEpoch() + 300;
    refreshTrackList();
    refreshChapterList();
    updateVideoInfo();
    emit renderFrameReady();

    if (m_seekActive && !play) {
        if (m_seekSequenceTimer.isValid())
            m_lastSeekExactMs = m_seekSequenceTimer.elapsed();
        finishFinalSeek();
    } else if (m_seekActive && play && m_seekSawTarget && m_position > target + 0.005) {
        // 切过来时影子已经越过目标在播：定位就在切换这一刻完成。
        if (m_seekSequenceTimer.isValid())
            m_lastSeekExactMs = m_seekSequenceTimer.elapsed();
        finishFinalSeek();
    }
    Log::info(QStringLiteral("影子内核已接管：目标 %1s 位置 %2s 播放=%3，总耗时 %4ms")
                  .arg(target, 0, 'f', 3).arg(m_position, 0, 'f', 3)
                  .arg(play ? 1 : 0)
                  .arg(m_seekSequenceTimer.isValid() ? m_seekSequenceTimer.elapsed() : -1));
}

void MpvClient::setStageBackground(const QString &color)
{
    if (!m_mpv || color.isEmpty())
        return;
    // 渲染管线下「空态舞台色」的落点：mpv 没有帧时用 background-color 填满输出面，
    // 于是空态、换片间隙都不会是一块未定义的帧缓冲。
    setStringProperty("background-color", color.toUtf8().constData());
}

void MpvClient::renderFrame(int fbo, int width, int height)
{
    if (!m_render || !m_renderApi || !m_renderApi->render || width <= 0 || height <= 0)
        return;
    mpv_opengl_fbo target{};
    target.fbo = fbo;
    target.w = width;
    target.h = height;
    target.internal_format = 0;
    // mpv 默认按 GL 的「左下原点」出画，正好对上 QQuickFramebufferObject 的纹理方向；
    // 显式写 0，避免哪天默认值变了画面上下颠倒却没人知道。
    int flipY = 0;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_OPENGL_FBO, &target},
        {MPV_RENDER_PARAM_FLIP_Y, &flipY},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    m_renderApi->render(m_render, params);
    m_renderedFrameCount.fetch_add(1, std::memory_order_relaxed);
}

template <typename T>
bool MpvClient::resolve(T &fn, const char *name)
{
    fn = reinterpret_cast<T>(m_library->resolve(name));
    if (!fn) {
        m_loadError = QCoreApplication::translate("Palune", "libmpv 缺少导出符号：%1").arg(name);
        return false;
    }
    return true;
}

MpvClient::MpvClient(QObject *parent)
    : QObject(parent)
{
    m_timer.setInterval(5);
    connect(&m_timer, &QTimer::timeout, this, &MpvClient::poll);
    // 拖动预览看门狗：正常情况下 PLAYBACK_RESTART 会把在飞标记清掉，
    // 没等到（片尾/出错/内核不再回事件）就靠它收场，别让拖动预览永久停在半路。
    m_scrubWatchdog = new QTimer(this);
    m_scrubWatchdog->setSingleShot(true);
    m_scrubWatchdog->setInterval(400);
    connect(m_scrubWatchdog, &QTimer::timeout, this, [this]() {
        if (m_scrubActive && m_scrubSeeking)
            onScrubSeekSettled();
    });
    // 定位看门狗：单次精确 seek 的兜底，4s 没等到位置真正越过目标就收束，避免永远停在定位态。
    m_seekWatchdog = new QTimer(this);
    m_seekWatchdog->setSingleShot(true);
    connect(m_seekWatchdog, &QTimer::timeout, this, [this]() {
        if (m_shadowSwitchPending)
            onShadowPrewarmFailed(QStringLiteral("等待影子内核就绪超时"));
        else if (m_seekActive)
            finishFinalSeek();
    });
    // 影子内核预热看门狗：解码/出错导致 PLAYBACK_RESTART 一直不回时收场；
    // 若此时已松手在等切换，立即回落到当前内核的精确 seek，不让界面停在半路。
    m_shadowWatchdog = new QTimer(this);
    m_shadowWatchdog->setSingleShot(true);
    connect(m_shadowWatchdog, &QTimer::timeout, this, [this]() {
        if (m_shadowPrewarmActive || m_shadowSwitchPending)
            onShadowPrewarmFailed(QStringLiteral("等待影子内核预热超时"));
    });
    // 静音预滚只在按下的一小段时间里赚启动延迟；按住超过 200ms 就退回目标帧停住，
    // 否则松手时位置会比点击位置提前一截。
    m_shadowPrerollTimer = new QTimer(this);
    m_shadowPrerollTimer->setSingleShot(true);
    connect(m_shadowPrerollTimer, &QTimer::timeout, this, [this]() {
        if (!m_shadowPrerolling)
            return;
        double target = -1.0;
        if (m_pressSeekActive)
            target = m_pressSeekTarget;
        else if (m_scrubActive)
            target = m_scrubPendingTarget >= 0.0 ? m_scrubPendingTarget : m_scrubLastExactTarget;
        else
            return;
        m_shadowPrerollBlocked = true;
        stopShadowPreroll();
        // 重新朝原目标精确预定位，但保持静音自动起播：松手时仍能按已热管线交接。
        if (target >= 0.0)
            requestShadowPrewarm(target, true, !m_paused);
    });
}

MpvClient::~MpvClient()
{
    m_timer.stop();
    // 渲染上下文必须先于 mpv 句柄释放：mpv 会在自己的渲染线程上等它退出。
    // 影子内核与主内核同生命周期，两个渲染上下文都在句柄之前释放。
    if (m_render && m_renderApi && m_renderApi->free) {
        m_renderApi->setUpdateCallback(m_render, nullptr, nullptr);
        m_renderApi->free(m_render);
        m_render = nullptr;
    }
    destroyShadowCore();
    if (m_api && m_mpv) {
        m_api->terminateDestroy(m_mpv);
        m_mpv = nullptr;
    }
    delete m_renderApi;
    m_renderApi = nullptr;
    delete m_api;
    m_api = nullptr;
    delete m_library;
    m_library = nullptr;
}

bool MpvClient::loadLibrary()
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList names;
    names << appDir + QStringLiteral("/libmpv-2.dll")
          << QStringLiteral("libmpv-2")
          << QStringLiteral("libmpv.so.2")
          << QStringLiteral("libmpv.2.dylib")
          << QStringLiteral("libmpv.so");

    for (const QString &name : names) {
        auto *lib = new QLibrary(name);
        if (lib->load()) {
            m_library = lib;
            Log::info(QStringLiteral("libmpv 已动态加载：%1").arg(lib->fileName()));
            return true;
        }
        Log::warn(QStringLiteral("libmpv 加载失败：%1（%2）").arg(name, lib->errorString()));
        delete lib;
    }
    m_loadError = QStringLiteral("未找到 libmpv 动态库（libmpv-2.dll / libmpv.so.2 / libmpv.2.dylib）。"
                                 "禁止静态链接，请把动态库放在程序目录。");
    return false;
}

bool MpvClient::resolveSymbols()
{
    m_api = new Api;
    bool ok = true;
    ok &= resolve(m_api->create, "mpv_create");
    ok &= resolve(m_api->initialize, "mpv_initialize");
    ok &= resolve(m_api->setOptionString, "mpv_set_option_string");
    ok &= resolve(m_api->setOption, "mpv_set_option");
    ok &= resolve(m_api->setProperty, "mpv_set_property");
    ok &= resolve(m_api->setPropertyString, "mpv_set_property_string");
    ok &= resolve(m_api->getProperty, "mpv_get_property");
    ok &= resolve(m_api->getPropertyString, "mpv_get_property_string");
    ok &= resolve(m_api->command, "mpv_command");
    ok &= resolve(m_api->commandRet, "mpv_command_ret");
    ok &= resolve(m_api->waitEvent, "mpv_wait_event");
    ok &= resolve(m_api->terminateDestroy, "mpv_terminate_destroy");
    ok &= resolve(m_api->errorString, "mpv_error_string");
    ok &= resolve(m_api->freeString, "mpv_free");
    ok &= resolve(m_api->freeNodeContents, "mpv_free_node_contents");
    ok &= resolve(m_api->requestLogMessages, "mpv_request_log_messages");
    ok &= resolve(m_api->observeProperty, "mpv_observe_property");
    ok &= resolve(m_api->getPropertyAsync, "mpv_get_property_async");
    ok &= resolve(m_api->setPropertyAsync, "mpv_set_property_async");
    m_api->setWakeupCallback = reinterpret_cast<decltype(m_api->setWakeupCallback)>(
        m_library->resolve("mpv_set_wakeup_callback"));
    m_api->commandAsync = reinterpret_cast<decltype(m_api->commandAsync)>(
        m_library->resolve("mpv_command_async"));
    return ok;
}

bool MpvClient::initialize()
{
    if (!loadLibrary())
        return false;
    if (!resolveSymbols())
        return false;
    m_available = true;
    return true;
}

bool MpvClient::setVideoWindow(qintptr wid)
{
    if (!m_available)
        return false;
    if (!m_mpv) {
#if defined(Q_OS_UNIX)
        // 部分 libmpv 构建要求 LC_NUMERIC 为 C，否则 mpv_create 直接返回空。
        std::setlocale(LC_NUMERIC, "C");
#endif
        Log::info(QStringLiteral("mpv create 开始"));
        m_mpv = m_api->create();
        Log::info(QStringLiteral("mpv create 返回：%1").arg(m_mpv ? QStringLiteral("ok") : QStringLiteral("null")));
        if (!m_mpv) {
            m_loadError = QCoreApplication::translate("Palune", "mpv_create 失败");
            m_available = false;
            return false;
        }
        applyOptions(wid);
        Log::info(QStringLiteral("mpv 选项应用完成，准备 initialize"));
        Log::info(QStringLiteral("mpv 视频窗句柄：wid=%1").arg(wid));
        const int rc = m_api->initialize(m_mpv);
        Log::info(QStringLiteral("mpv initialize 返回：%1").arg(rc));
        if (rc < 0) {
            m_loadError = QCoreApplication::translate("Palune", "mpv_initialize 失败：%1").arg(m_api->errorString(rc));
            m_api->terminateDestroy(m_mpv);
            m_mpv = nullptr;
            m_available = false;
            return false;
        }
        m_api->requestLogMessages(m_mpv, qEnvironmentVariableIsSet("PALUNE_MPV_VERBOSE") ? "v" : "warn");
        m_initialized = true;
        setupPropertyObservers();
        if (m_api->setWakeupCallback)
            m_api->setWakeupCallback(m_mpv, &MpvClient::wakeupThunk, this);
        updatePollInterval();
        m_timer.start();
        // 让 QML 侧的渲染项立刻来建渲染上下文：mpv 打开第一个文件之前必须有输出面可用。
        emit renderFrameReady();
        Log::info(QStringLiteral("mpv 已初始化，wid=%1").arg(wid));
    }
    return true;
}

void MpvClient::applyOptions(qintptr wid)
{
    m_singleWindowPipeline = (wid == 0);
    applyCoreOptions(m_mpv, wid, false);
}

void MpvClient::applyCoreOptions(mpv_handle *mpv, qintptr wid, bool shadow)
{
    auto opt = [this, mpv, shadow](const char *k, const char *v) {
        const int rc = m_api->setOptionString(mpv, k, v);
        if (rc >= 0) {
            if (qEnvironmentVariableIsSet("PALUNE_MPV_TRACE"))
                Log::info(QStringLiteral("mpv 选项 %1=%2").arg(k, v));
            else
                Log::debug(QStringLiteral("mpv 选项 %1=%2").arg(k, v));
        } else {
            Log::warn(QStringLiteral("mpv 选项设置失败：%1=%2（%3）")
                          .arg(k, v, m_api->errorString(rc)));
        }
    };

    // T-74：wid == 0 表示画面由调用方的渲染上下文画（单窗管线），mpv 不再自建输出窗；
    // vo=libmpv 就是「把输出交给 mpv_render_context」的那个 VO。有 wid 时仍是老路。
    const bool renderApi = (wid == 0);
    const QByteArray voEnv = qEnvironmentVariable("PALUNE_MPV_VO").toUtf8();
    opt("vo", voEnv.isEmpty() ? (renderApi ? "libmpv" : "gpu-next") : voEnv.constData());
    const QByteArray aoEnv = qEnvironmentVariable("PALUNE_MPV_AO").toUtf8();
    if (!aoEnv.isEmpty())
        opt("ao", aoEnv.constData());
#if defined(Q_OS_WIN)
    if (!renderApi) {
        const QByteArray ctxEnv = qEnvironmentVariable("PALUNE_MPV_GPU_CONTEXT").toUtf8();
        opt("gpu-context", ctxEnv.isEmpty() ? "d3d11" : ctxEnv.constData());
    }
    // Windows 单窗零拷贝：mpv 用调用方交进来的 D3D11 设备建渲染上下文，
    // gpu-api 必须是 d3d11，hwdec 直接走 d3d11va（与 Qt RHI 同一个设备，不回落拷贝）。
    const QByteArray hwdecEnv = qEnvironmentVariable("PALUNE_MPV_HWDEC").toUtf8();
    if (renderApi) {
        opt("gpu-api", "d3d11");
        opt("hwdec", hwdecEnv.isEmpty() ? "d3d11va" : hwdecEnv.constData());
    } else {
        opt("hwdec", hwdecEnv.isEmpty() ? "d3d11va" : hwdecEnv.constData());
    }
#elif defined(Q_OS_MACOS)
    opt("hwdec", "videotoolbox");
    opt("gpu-api", "opengl");
#else
    opt("hwdec", "auto-safe");
#endif
    opt("keep-open", "yes");
    opt("idle", "yes");
    // 定位后 mpv 默认要等约 0.2s 音频缓冲填满才发 PLAYBACK_RESTART；压到 50ms
    // 把松手到续播的那段固定等待削掉，音频输出仍按设备时基正常排空。
    opt("audio-buffer", "0.05");
    // 精确帧路径显式开 hr-seek：不打开时 libmpv 会在回扫 GOP 途中把中间帧送进渲染链，
    // 拖动预览会先闪一下关键帧甚至半路帧，真正目标帧反而更晚到。
    opt("hr-seek", "yes");
    opt("hr-seek-framedrop", "yes");
    opt("osc", "no");
    // UI-14：mpv 自绘 OSD 默认会接管 seek/音量/倍速的提示，在无边框窗口里闪一层英文数字。
    // 界面自己的 toast/chip 已经有对应反馈，这里整层关掉（osd-level=0 连带禁掉 osd-msg/统计行）。
    opt("osd-level", "0");
    opt("input-default", "no");
    opt("input-vo-keyboard", "no");
    opt("audio-display", "no");
    opt("cursor-autohide", "no");
    opt("terminal", "no");
    if (qEnvironmentVariableIsSet("PALUNE_MPV_VERBOSE"))
        opt("msg-level", "all=v");
    opt("screenshot-high-bit-depth", "yes");
    // 无片时 mpv 用背景色填输出面（单窗渲染管线下这就是舞台底色，见 setStageBackground）。
    opt("background-color", "#0b0c10");
    // 影子内核未接管时永远静音；加载阶段先不暂停，让 mpv 把音频输出一起初始化，
    // FILE_LOADED 后立刻暂停回等待态——否则每次预热 seek 都要临时建 AO，白白多 200ms。
    if (shadow)
        opt("mute", "yes");

    if (wid != 0 && !qEnvironmentVariableIsSet("PALUNE_MPV_NO_WID") && !renderApi) {
        int64_t handle = static_cast<int64_t>(wid);
        if (m_api->setOption(mpv, "wid", MPV_FORMAT_INT64, &handle) < 0)
            Log::error(QStringLiteral("mpv wid 设置失败"));
    }
}

bool MpvClient::openTestPattern()
{
    if (!m_initialized)
        return false;
    const char *args[] = {"loadfile", "av://lavfi:testsrc=size=1280x720:rate=30", "replace", nullptr};
    const int rc = m_api->command(m_mpv, args);
    if (rc < 0) {
        m_errorMessage = QCoreApplication::translate("Palune", "测试图样打开失败：%1").arg(m_api->errorString(rc));
        emit errorMessageChanged();
        emit errorOccurred(m_errorMessage);
        return false;
    }
    m_filePath = QStringLiteral("lavfi:testsrc");
    emit filePathChanged();
    cancelShadowState();
    m_externalSubtitleFiles.clear();
    if (shadowAvailable())
        loadFileOnShadow(QStringLiteral("av://lavfi:testsrc=size=1280x720:rate=30"));
    Log::info(QStringLiteral("已加载 lavfi 测试图样用于 M0 自测"));
    return true;
}

QString MpvClient::mpvVersion()
{
    if (!m_initialized)
        return QCoreApplication::translate("Palune", "未初始化");
    char *version = m_api->getPropertyString(m_mpv, "mpv-version");
    if (!version)
        return QCoreApplication::translate("Palune", "未知");
    const QString text = QString::fromUtf8(version);
    m_api->freeString(version);
    return text;
}

QString MpvClient::backendDescription() const
{
#if defined(Q_OS_WIN)
    return QCoreApplication::translate("Palune", "wid + d3d11 + gpu-next（Windows 主路径）");
#elif defined(Q_OS_MACOS)
    return QCoreApplication::translate("Palune", "render API (GL) — 接口已预留，M0 未在本机验证");
#else
    return QCoreApplication::translate("Palune", "render API (GL) — 接口已预留，M0 未在本机验证");
#endif
}

bool MpvClient::openFile(const QString &path)
{
    if (!m_initialized) {
        m_loadError = QCoreApplication::translate("Palune", "mpv 尚未初始化");
        return false;
    }
    // 网络地址（http/https 等）必须原样交给 mpv；QFileInfo 会把它改写成
    // 工作目录下的本地路径（http:\127.0.0.1\...），导致 loadfile 打不开。
    const bool remote = path.contains(QStringLiteral("://"));
    const QString absolute = remote ? path : QFileInfo(path).absoluteFilePath();
    const QByteArray fileUtf8 = absolute.toUtf8();
    const char *args[] = {"loadfile", fileUtf8.constData(), "replace", nullptr};
    const int rc = m_api->command(m_mpv, args);
    if (rc < 0) {
        m_errorMessage = QCoreApplication::translate("Palune", "打开文件失败：%1").arg(m_api->errorString(rc));
        emit errorMessageChanged();
        emit errorOccurred(m_errorMessage);
        return false;
    }
    m_errorMessage.clear();
    emit errorMessageChanged();
    clearVideoInfo();
    // 加载完成前不自动选字幕：mpv 在 FILE_LOADED 时才最终确定轨道/sid，
    // 之前写入的 sid 可能被判为「未生效」或随后被文件默认值覆盖。
    m_pendingFile = true;
    // 换文件时先清空上一文件的章节，避免加载过程中界面显示旧章节。
    if (!m_chapters.isEmpty() || m_chapterCount >= 0) {
        m_chapters.clear();
        m_chapterCount = -1;
        emit chaptersChanged();
    }
    m_filePath = absolute;
    m_fastSeekMode = qEnvironmentVariable("PALUNE_SEEK_FAST") != QLatin1String("0");
    m_fastFrameWait.store(false);
    emit fastSeekModeChanged();
    cancelShadowState();
    m_externalSubtitleFiles.clear();
    if (shadowAvailable())
        loadFileOnShadow(absolute);
    // 换源时直播标记要先归零：新源的 seekable/duration 还没到，不能拿上一部的结论顶着。
    m_seekableHint = -1;
    m_partiallySeekableHint = -1;
    m_liveDurationBaseline = -1.0;
    m_durationGrowing = false;
    updateLiveState();
    emit filePathChanged();
    return true;
}

void MpvClient::togglePause()
{
    setPaused(!m_paused);
}

void MpvClient::setPaused(bool paused)
{
    if (!m_initialized)
        return;
    int flag = paused ? 1 : 0;
    if (m_api->setProperty(m_mpv, "pause", MPV_FORMAT_FLAG, &flag) >= 0) {
        m_paused = paused;
        emit pausedChanged();
    }
}

void MpvClient::cancelFinalSeekForScrub()
{
    if (m_shadowPrerolling)
        stopShadowPreroll();
    m_shadowPrerollBlocked = false;
    if (m_seekWatchdog)
        m_seekWatchdog->stop();
    m_shadowSwitchPending = false;
    m_shadowSwitchTarget = -1.0;
    m_shadowSwitchPlay = false;
    if (!m_seekActive)
        return;
    // 上一轮定位还在等进度，用户又按下了进度条：直接让拖动预览接管状态。
    m_seekActive = false;
    m_seekSawTarget = false;
    m_seekTarget = -1.0;
    m_refiningExact = false;
    m_refinePinActive = false;
    m_refinePinTarget = -1.0;
    m_fastFrameWait.store(false);
}

void MpvClient::fallbackSeekOnActive(double target)
{
    if (!m_initialized)
        return;
    if (m_scrubWatchdog)
        m_scrubWatchdog->stop();
    const bool ownedPause = m_scrubPausedByUs;
    const bool ownedMute = m_scrubMutedByUs;
    // 快速档：松手落点若正是拖动预览正在解的那个关键帧，直接把这次在飞的
    // 预览 seek 升格为最终定位，别在它后面再排一条 seek 让松手多等一轮。
    const bool promoteScrubSeek = m_fastSeekMode && m_scrubSeeking
                                  && m_scrubLastExactTarget >= 0.0
                                  && qAbs(target - m_scrubLastExactTarget) <= 0.05;
    m_fastHasPendingPos = false;
    m_fastPendingPos = -1.0;
    m_fastFrameWait.store(m_fastSeekMode);
    m_pressSeekActive = false;
    m_pressSeekTarget = -1.0;
    m_pressSeekOnShadow = false;
    m_scrubActive = false;
    m_scrubSeeking = false;
    m_scrubPendingTarget = -1.0;
    m_scrubPausedByUs = false;
    m_scrubMutedByUs = false;
    m_scrubLastExactTarget = -1.0;
    m_refiningExact = false;
    m_refinePinActive = false;
    m_refinePinTarget = -1.0;
    m_seekActive = true;
    m_seekSawTarget = qAbs(m_position - target) <= 0.10;
    m_seekTarget = target;
    m_seekSequenceTimer.restart();
    m_lastSeekKeyframeMs = -1;
    m_lastSeekExactMs = -1;
    if (m_seekWatchdog) {
        m_seekWatchdog->setInterval(4000);
        m_seekWatchdog->start();
    }
    if (!promoteScrubSeek) {
        const QByteArray value = QByteArray::number(target, 'f', 3);
        const char *mode = m_fastSeekMode ? "absolute+keyframes" : "absolute+exact";
        m_seekUsedExact = !m_fastSeekMode;
        const char *args[] = {"seek", value.constData(), mode, nullptr};
        if (m_api->command(m_mpv, args) < 0)
            Log::warn(QStringLiteral("精确定位 seek 失败：%1").arg(target));
    } else {
        m_seekUsedExact = false;
    }
    if (ownedPause && !m_paused) {
        int flag = 0;
        m_api->setProperty(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
    }
    if (ownedMute) {
        int flag = m_muted ? 1 : 0;
        m_api->setProperty(m_mpv, "mute", MPV_FORMAT_FLAG, &flag);
    }
    m_lastSeekTimer.restart();
}

void MpvClient::finishFinalSeek()
{
    if (m_seekWatchdog)
        m_seekWatchdog->stop();
    if (m_seekSequenceTimer.isValid() && m_lastSeekExactMs < 0)
        m_lastSeekExactMs = m_seekSequenceTimer.elapsed();
    // IINA Auto 思路：首次精确 seek 超过 100ms 的片源，后续直接走关键帧即时续播。
    if (m_seekUsedExact && !m_fastSeekMode && m_lastSeekExactMs > 100
        && qEnvironmentVariable("PALUNE_SEEK_FAST") != QLatin1String("0")) {
        m_fastSeekMode = true;
        emit fastSeekModeChanged();
        Log::info(QStringLiteral("精确定位耗时 %1ms，本片源后续切换为关键帧即时续播")
                      .arg(m_lastSeekExactMs));
    }
    m_seekUsedExact = false;
    m_fastFrameWait.store(false);
    if (m_fastHasPendingPos) {
        m_fastHasPendingPos = false;
        m_position = m_fastPendingPos;
        m_fastPendingPos = -1.0;
    }
    m_refiningExact = false;
    m_refinePinActive = false;
    m_refinePinTarget = -1.0;
    m_seekActive = false;
    m_seekSawTarget = false;
    m_lastSeekTimer.restart();
    ++m_seekCompletedCount;
    emit positionChanged();
}

void MpvClient::armKeyframeFallback(double target)
{
    QTimer::singleShot(120, this, [this, target]() {
        if (!m_initialized || !m_seekActive || m_paused || m_fastSeekMode)
            return;
        if (m_seekTarget < 0.0 || qAbs(m_seekTarget - target) > 0.05)
            return;
        // 精确回扫超过一帧多还没出画：先用关键帧定位把画面和声音接上，避免长 GOP 最坏位置卡半秒。
        const QByteArray value = QByteArray::number(target, 'f', 3);
        const char *args[] = {"seek", value.constData(), "absolute+keyframes", nullptr};
        if (m_api->command(m_mpv, args) < 0)
            return;
        m_fastFrameWait.store(true);
        m_seekUsedExact = false;
        Log::info(QStringLiteral("精确回扫超过 120ms，先落关键帧接续 %1s").arg(target, 0, 'f', 2));
    });
}

void MpvClient::beginExactRefine()
{
    if (!m_seekActive || m_seekTarget < 0.0 || m_refiningExact || !m_api)
        return;
    m_refiningExact = true;
    m_fastFrameWait.store(false);
    m_refinePinActive = true;
    m_refinePinTarget = m_seekTarget;
    m_seekSawTarget = qAbs(m_position - m_seekTarget) <= 0.10;
    emit positionChanged();
    const QByteArray value = QByteArray::number(m_seekTarget, 'f', 3);
    const char *args[] = {"seek", value.constData(), "absolute+exact", nullptr};
    if (m_api->command(m_mpv, args) < 0) {
        Log::warn(QStringLiteral("精确补齐 seek 失败：%1").arg(m_seekTarget));
        finishFinalSeek();
        return;
    }
    if (m_seekWatchdog) {
        m_seekWatchdog->setInterval(3000);
        m_seekWatchdog->start();
    }
    Log::info(QStringLiteral("关键帧已出画，后台补齐精确落点 %1s").arg(m_seekTarget, 0, 'f', 2));
}

void MpvClient::onFinalSeekRestart()
{
    if (!m_seekActive)
        return;
    if (m_refiningExact)
        return;
    if (m_fastSeekMode) {
        if (m_seekSequenceTimer.isValid())
            m_lastSeekExactMs = m_seekSequenceTimer.elapsed();
        finishFinalSeek();
        return;
    }
    // 播放中不在 PLAYBACK_RESTART 上收工：松手瞬间若拖动预览的关键帧 seek 刚好收尾，
    // 它也会回这条事件（落点还是关键帧）；真正的「松手后直接续播」以位置真的越过目标为准，
    // 见 handlePropertyChange(ObsTimePos) 里的前进判定。暂停态没有「续播前进」，按落点位置收束。
    if (!m_paused)
        return;
    if (m_seekTarget >= 0.0 && qAbs(m_position - m_seekTarget) <= 0.10) {
        m_lastSeekExactMs = m_seekSequenceTimer.isValid()
            ? m_seekSequenceTimer.elapsed() : -1;
        finishFinalSeek();
    }
}

void MpvClient::pressSeek(double seconds)
{
    if (!m_initialized || m_live || m_scrubActive)
        return;
    const double target = m_duration > 0.0 ? qBound(0.0, seconds, m_duration) : qMax(0.0, seconds);
    cancelFinalSeekForScrub();
    // 按住期间把内核临时按住，不把精确帧提前放出声；临时暂停不走 m_paused，界面暂停键不闪。
    if (!m_paused && !m_scrubPausedByUs) {
        int flag = 1;
        if (m_api->setProperty(m_mpv, "pause", MPV_FORMAT_FLAG, &flag) >= 0) {
            m_scrubPausedByUs = true;
            ++m_scrubPauseEcho;
        }
    }
    m_pressSeekActive = true;
    m_pressSeekOnShadow = false;
    m_pressSeekTarget = target;
    m_seekActive = true;
    m_seekSawTarget = qAbs(m_position - target) <= 0.10;
    m_seekTarget = target;
    m_seekSequenceTimer.restart();
    m_lastSeekExactMs = -1;
    m_refiningExact = false;
    m_refinePinActive = false;
    m_refinePinTarget = -1.0;
    if (m_seekWatchdog) {
        m_seekWatchdog->setInterval(4000);
        m_seekWatchdog->start();
    }
    const QByteArray value = QByteArray::number(target, 'f', 3);
    const char *mode = m_fastSeekMode ? "absolute+keyframes" : "absolute+exact";
    m_seekUsedExact = !m_fastSeekMode;
    m_fastHasPendingPos = false;
    m_fastPendingPos = -1.0;
    m_fastFrameWait.store(m_fastSeekMode);
    const char *args[] = {"seek", value.constData(), mode, nullptr};
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("按住预定位 seek 失败：%1").arg(target));
    m_lastSeekTimer.restart();
}

void MpvClient::seek(double seconds)
{
    if (!m_initialized)
        return;
    const double target = m_duration > 0.0 ? qBound(0.0, seconds, m_duration) : qMax(0.0, seconds);
    // 单主核直接命令：按下已对同一落点发过精确 seek，松手只放开临时暂停，不重发。
    if (m_pressSeekActive && qAbs(target - m_pressSeekTarget) <= 0.02) {
        m_pressSeekActive = false;
        m_pressSeekTarget = -1.0;
        m_pressSeekOnShadow = false;
        m_lastSeekTimer.restart();
        if (m_scrubPausedByUs) {
            m_scrubPausedByUs = false;
            if (!m_paused) {
                int flag = 0;
                m_api->setProperty(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
            }
        }
        if (!m_seekActive) {
            m_seekActive = true;
            m_seekSawTarget = qAbs(m_position - target) <= 0.10;
            m_seekTarget = target;
            m_seekSequenceTimer.restart();
            if (m_seekWatchdog) {
                m_seekWatchdog->setInterval(4000);
                m_seekWatchdog->start();
            }
            const QByteArray value = QByteArray::number(target, 'f', 3);
            const char *mode = m_fastSeekMode ? "absolute+keyframes" : "absolute+exact";
            m_seekUsedExact = !m_fastSeekMode;
            m_fastHasPendingPos = false;
    m_fastPendingPos = -1.0;
    m_fastFrameWait.store(m_fastSeekMode);
            const char *args[] = {"seek", value.constData(), mode, nullptr};
            if (m_api->command(m_mpv, args) < 0)
                Log::warn(QStringLiteral("精确定位 seek 失败：%1").arg(target));
        }
        return;
    }
    m_pressSeekActive = false;
    m_pressSeekTarget = -1.0;
    m_pressSeekOnShadow = false;
    fallbackSeekOnActive(target);
}

qint64 MpvClient::msSinceLastSeek() const
{
    if (!m_lastSeekTimer.isValid())
        return 1000000;
    return m_lastSeekTimer.elapsed();
}

void MpvClient::beginScrub()
{
    if (!m_initialized || m_live)
        return;
    if (m_scrubActive)
        return;
    // 上一回点击/松手发起的定位可能还在收束：让拖动会话接手状态，不重新写 pause。
    cancelFinalSeekForScrub();
    // 按下点一旦真的开始拖动，按住期那次精确预定位让位给关键帧预览。
    m_pressSeekActive = false;
    m_pressSeekTarget = -1.0;
    m_pressSeekOnShadow = false;
    m_scrubActive = true;
    m_scrubSeeking = false;
    m_scrubAnchor = qMax(0.0, m_position);
    m_scrubPendingTarget = -1.0;
    m_scrubLastExactTarget = -1.0;
    // 拖动期间静音但不暂停：暂停状态下解除 pause 时音频设备重启偶尔要等 400ms，
    // 画面和声音都会在松手后卡一下。保持播放只把音量静音，松手只解除静音，设备不用重建。
    if (!m_muted && !m_scrubMutedByUs) {
        int flag = 1;
        if (m_api->setProperty(m_mpv, "mute", MPV_FORMAT_FLAG, &flag) >= 0)
            m_scrubMutedByUs = true;
    }
}

void MpvClient::scrubTo(double seconds)
{
    if (!m_scrubActive || !m_initialized)
        return;
    const double target = m_duration > 0.0 ? qBound(0.0, seconds, m_duration) : qMax(0.0, seconds);
    m_scrubPendingTarget = target;
    m_shadowPrerollBlocked = false;
    // 同一时刻只让一个 seek 在飞：在飞期间只更新「最近要去的点」，等 PLAYBACK_RESTART 回来再发。
    // 反过来每来一次鼠标移动就发一条，内核会不停把上一条打回去重解，快拖时反而一帧都不出。
    if (!m_scrubSeeking)
        issueScrubSeek();
}

void MpvClient::issueScrubSeek()
{
    if (!m_scrubActive || !m_initialized || m_scrubPendingTarget < 0.0)
        return;
    const double target = m_scrubPendingTarget;
    m_scrubPendingTarget = -1.0;
    m_scrubSeeking = true;
    m_scrubLastExactTarget = target;
    const QByteArray value = QByteArray::number(target, 'f', 3);
    // 预览段只求跟手：关键帧定位在 4K 长 GOP 上约 70ms，精确帧交给松手后的 seek() 收束。
    const char *args[] = {"seek", value.constData(), "absolute+keyframes", nullptr};
    if (m_api->command(m_mpv, args) < 0) {
        Log::warn(QStringLiteral("拖动预览 seek 失败：%1").arg(target));
        m_scrubSeeking = false;
        return;
    }
    m_lastSeekTimer.restart();
    if (m_scrubWatchdog)
        m_scrubWatchdog->start();
}

void MpvClient::onScrubSeekSettled()
{
    if (m_scrubWatchdog)
        m_scrubWatchdog->stop();
    if (!m_scrubSeeking)
        return;
    m_scrubSeeking = false;
    // 停手前指针走到的最新位置在这里补上；没有新位置就到此为止（画面已停在目标帧）。
    if (m_scrubActive && m_scrubPendingTarget >= 0.0)
        issueScrubSeek();
}

void MpvClient::endScrub()
{
    if (m_scrubWatchdog)
        m_scrubWatchdog->stop();
    m_scrubPendingTarget = -1.0;
    m_scrubSeeking = false;
    if (!m_scrubActive)
        return;
    m_scrubActive = false;
    const bool ownedPause = m_scrubPausedByUs;
    const bool ownedMute = m_scrubMutedByUs;
    m_scrubPausedByUs = false;
    m_scrubMutedByUs = false;
    if (ownedPause && m_initialized && !m_paused) {
        int flag = 0;
        m_api->setProperty(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
    }
    if (ownedMute && m_initialized) {
        int flag = m_muted ? 1 : 0;
        m_api->setProperty(m_mpv, "mute", MPV_FORMAT_FLAG, &flag);
    }
}

void MpvClient::refreshFrame()
{
    if (!m_initialized || m_filePath.isEmpty())
        return;
    // 定位收束期间别插一条同位置 exact：会把正在跑的精确 seek 打回去重解。
    if (m_seekActive)
        return;
    // 暂停态不产生新帧：窗口被其它窗口遮挡后切回焦点，DWM 会保留遮挡期间的合成结果，
    // 表现为上一个窗口的画面残留在播放器上。同位置精确 seek 会让 mpv 重新渲染当前帧，
    // 时间戳不变（不会跳帧/前进），用于激活或最小化恢复时强制重绘。
    const QByteArray value = QByteArray::number(m_position, 'f', 3);
    const char *args[] = {"seek", value.constData(), "absolute+exact", nullptr};
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("刷新帧失败（暂停态 seek %1s）").arg(m_position));
}

// 生成的纯镜像标量属性的比较口径（值没变就不发信号，避免界面空转）。
#define PALUNE_CMP_FUZZY_CASE(name) (!qFuzzyCompare(value_##name + 1.0, m_##name + 1.0))
#define PALUNE_CMP_FUZZY_NEW(name, nv) (!qFuzzyCompare(nv + 1.0, m_##name + 1.0))
#define PALUNE_CMP_EXACT_CASE(name) (value_##name != m_##name)
#define PALUNE_CMP_EXACT_NEW(name, nv) (nv != m_##name)

// 生成属性的 setter：只写 mpv 与本地缓存，不做任何别的动作。
// 要「写完还要改界面或内核别的项」的属性不属于这一类，留在手写路径里。
#define PALUNE_PROP_SETTER_IMPL(Enum, Cap, name, type, fmt, mpvProp, cmp) \
    void MpvClient::set##Cap(type value) \
    { \
        if (!m_initialized) \
            return; \
        type v = value; \
        if (m_api->setProperty(m_mpv, mpvProp, fmt, &v) < 0) \
            return; \
        if (m_shadowMpv) \
            m_api->setProperty(m_shadowMpv, mpvProp, fmt, &v); \
        if (PALUNE_CMP_##cmp##_NEW(name, v)) { \
            m_##name = v; \
            emit name##Changed(); \
        } \
    }
PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_SETTER_IMPL)
#undef PALUNE_PROP_SETTER_IMPL

void MpvClient::setVolume(double volume)
{
    if (!m_initialized)
        return;
    const double v = qBound(0.0, volume, 100.0);
    if (m_api->setProperty(m_mpv, "volume", MPV_FORMAT_DOUBLE, const_cast<double *>(&v)) >= 0) {
        if (m_shadowMpv)
            m_api->setProperty(m_shadowMpv, "volume", MPV_FORMAT_DOUBLE, const_cast<double *>(&v));
        m_volume = v;
        emit volumeChanged();
    }
}

void MpvClient::toggleMute()
{
    if (!m_initialized)
        return;
    int flag = m_muted ? 0 : 1;
    if (m_api->setProperty(m_mpv, "mute", MPV_FORMAT_FLAG, &flag) >= 0) {
        if (m_shadowMpv) {
            int shadowFlag = 1;
            m_api->setProperty(m_shadowMpv, "mute", MPV_FORMAT_FLAG, &shadowFlag);
        }
        m_muted = flag != 0;
        emit mutedChanged();
    }
}

void MpvClient::stop()
{
    if (!m_initialized)
        return;
    const char *args[] = {"stop", nullptr};
    m_api->command(m_mpv, args);
    if (m_shadowMpv)
        m_api->command(m_shadowMpv, args);
    cancelShadowState();
    m_shadowLoaded = false;
    m_externalSubtitleFiles.clear();
    m_pendingFile = false;
    m_trackRefreshUntilMs = 0;
    clearVideoInfo();
}

void MpvClient::setSpeed(double speed)
{
    if (!m_initialized)
        return;
    const double v = qBound(0.25, speed, 4.0);
    double writable = v;
    if (m_api->setProperty(m_mpv, "speed", MPV_FORMAT_DOUBLE, &writable) >= 0) {
        if (m_shadowMpv) {
            double sv = v;
            m_api->setProperty(m_shadowMpv, "speed", MPV_FORMAT_DOUBLE, &sv);
        }
        m_speed = v;
        emit speedChanged();
        Log::info(QStringLiteral("播放速度设为 %1x").arg(v));
    }
}

// A-B 循环分两步落到 mpv：起点先只存在内存里，终点到位后才把两端一起写给 mpv。
// 只设 A 就推给 mpv 会让 mpv 以为「A 已定、B 为空」并立刻从 A 跳回 A，表现为卡在起点。
void MpvClient::updatePollInterval()
{
    // 有 A-B 循环时 5ms 兜底按位置判越界；其余时间 mpv 事件由 wakeup 推送，
    // 定时器只当断线看门狗，降到 50ms，减少空转唤醒。
    const bool abActive = m_abLoopA >= 0.0 && m_abLoopB > m_abLoopA;
    m_timer.setInterval(abActive ? 5 : 50);
}

void MpvClient::setAbLoopPointA(double seconds)
{
    if (!m_initialized)
        return;
    m_abLoopA = qMax(0.0, seconds);
    m_abLoopB = -1.0;
    setStringProperty("ab-loop-a", "no");
    setStringProperty("ab-loop-b", "no");
    updatePollInterval();
    emit abLoopChanged();
}

bool MpvClient::setAbLoopPointB(double seconds)
{
    if (!m_initialized || m_abLoopA < 0.0)
        return false;
    if (seconds <= m_abLoopA + 0.05)
        return false;
    double a = m_abLoopA;
    double b = seconds;
    if (m_api->setProperty(m_mpv, "ab-loop-a", MPV_FORMAT_DOUBLE, &a) < 0
        || m_api->setProperty(m_mpv, "ab-loop-b", MPV_FORMAT_DOUBLE, &b) < 0) {
        Log::warn(QStringLiteral("A-B 循环写入失败"));
        return false;
    }
    if (m_shadowMpv) {
        double sa = a;
        double sb = b;
        m_api->setProperty(m_shadowMpv, "ab-loop-a", MPV_FORMAT_DOUBLE, &sa);
        m_api->setProperty(m_shadowMpv, "ab-loop-b", MPV_FORMAT_DOUBLE, &sb);
    }
    m_abLoopB = b;
    updatePollInterval();
    emit abLoopChanged();
    Log::info(QStringLiteral("A-B 循环 %1s – %2s").arg(a, 0, 'f', 2).arg(b, 0, 'f', 2));
    return true;
}

void MpvClient::clearAbLoop()
{
    const bool had = m_abLoopA >= 0.0 || m_abLoopB >= 0.0;
    m_abLoopA = -1.0;
    m_abLoopB = -1.0;
    // 没有端点时不要发写命令：每次打开文件都会走这里，而 mpv 正在建视频输出时
    // 一条同步 set 要等核心锁（实测 234ms），纯属白等。
    if (m_initialized && had) {
        setStringProperty("ab-loop-a", "no");
        setStringProperty("ab-loop-b", "no");
    }
    if (had) {
        updatePollInterval();
        emit abLoopChanged();
    }
}

void MpvClient::frameStep(bool forward)
{
    if (!m_initialized)
        return;
    const char *args[] = {forward ? "frame-step" : "frame-back-step", nullptr};
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("逐帧步进失败：%1").arg(forward ? QStringLiteral("前进") : QStringLiteral("后退")));
}

void MpvClient::addSubtitleDelay(double delta)
{
    if (!m_initialized)
        return;
    const double v = qBound(-10.0, m_subtitleDelay + delta, 10.0);
    double writable = v;
    if (m_api->setProperty(m_mpv, "sub-delay", MPV_FORMAT_DOUBLE, &writable) >= 0) {
        if (m_shadowMpv) {
            double sv = v;
            m_api->setProperty(m_shadowMpv, "sub-delay", MPV_FORMAT_DOUBLE, &sv);
        }
        m_subtitleDelay = v;
        Log::info(QStringLiteral("字幕延迟 %1s").arg(v, 0, 'f', 2));
    }
}

void MpvClient::setAudioTrack(int id)
{
    if (!m_initialized)
        return;
    const QByteArray value = QByteArray::number(id);
    const char *args[] = {"set", "aid", value.constData(), nullptr};
    if (m_shadowMpv)
        m_api->command(m_shadowMpv, args);
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("切换音轨失败：%1").arg(id));
    else {
        // 轨道数不变时 refreshTrackList 会早退，selected 标记永远停在旧值，
        // 导致 cycleAudio 反复选中同一条。强制下一轮重读。
        m_trackCount = -1;
        m_trackRefreshUntilMs = QDateTime::currentMSecsSinceEpoch() + 300;
        // 不依赖 mpv 是否发 track-list 变更通知：换轨后自己补两次异步读（60/240ms）。
        for (const int delay : {60, 240})
            QTimer::singleShot(delay, this, [this]() { refreshTrackList(); });
        Log::info(QStringLiteral("音轨切换为 %1").arg(id));
    }
}

bool MpvClient::setSubtitleTrack(int id)
{
    if (!m_initialized)
        return false;
    // 用户自己动过字幕（包括关掉）：本文件不再自动选。
    m_subtitleAutoSelectDone = true;
    const QByteArray value = id < 0 ? QByteArray("no") : QByteArray::number(id);
    const char *args[] = {"set", "sid", value.constData(), nullptr};
    if (m_shadowMpv)
        m_api->command(m_shadowMpv, args);
    if (m_api->command(m_mpv, args) < 0) {
        Log::warn(QStringLiteral("切换字幕轨失败：%1").arg(id));
        return false;
    }
    m_trackCount = -1;
    // 「用户关字幕」的真实故障：自动选轨用的是异步写，命令排队期间用户按了关闭，
    // 排队中的 sid=1 会在 set sid no 之后落地，把字幕又打开一次（轨表 selected 回弹成 1）。
    // 因此关闭后开一个 2.5s 的守护窗口：只要轨表里还有字幕被选中就再写一次 no（最多 3 次）。
    if (id < 0) {
        m_noSubtitleUntilMs = QDateTime::currentMSecsSinceEpoch() + 2500;
        m_noSubtitleRetries = 0;
    } else {
        m_noSubtitleUntilMs = 0;
        m_noSubtitleRetries = 0;
    }
    // sid 应用是异步的：下一次轮询可能仍读到旧的 selected=0。留 300ms 强制重读窗口，
    // 让界面/自动选择校验拿到 mpv 的真实状态；并自己补两次异步读，不指望变更通知。
    m_trackRefreshUntilMs = QDateTime::currentMSecsSinceEpoch() + 300;
    for (const int delay : {60, 240})
        QTimer::singleShot(delay, this, [this]() { refreshTrackList(); });
    Log::info(QStringLiteral("字幕轨切换为 %1").arg(id < 0 ? QStringLiteral("关闭") : QString::number(id)));
    return true;
}

bool MpvClient::setSecondarySubtitleTrack(int id)
{
    if (!m_initialized)
        return false;
    // mpv 的第二字幕走 secondary-sid，与主字幕 sid 各管一条；
    // 关闭写 "no"（与 sid 同口径，属性写入比命令数组稳，DT-1075）。
    const QByteArray value = id < 0 ? QByteArray("no") : QByteArray::number(id);
    if (!setStringProperty("secondary-sid", value.constData())) {
        Log::warn(QStringLiteral("切换第二字幕轨失败：%1").arg(id));
        return false;
    }
    const int normalized = id < 0 ? -1 : id;
    if (m_secondarySubtitleId != normalized) {
        m_secondarySubtitleId = normalized;
        emit secondarySubtitleChanged();
    }
    // 位置是全局选项，换文件也留着；这里补写一次，避免首帧前就被别处改掉。
    setSecondarySubtitlePos(m_secondarySubtitlePos);
    Log::info(QStringLiteral("第二字幕轨切换为 %1")
                  .arg(normalized < 0 ? QStringLiteral("关闭") : QString::number(normalized)));
    return true;
}

void MpvClient::setSecondarySubtitlePos(int percentFromBottom)
{
    const int clamped = qBound(0, percentFromBottom, 60);
    if (m_secondarySubtitlePos != clamped) {
        m_secondarySubtitlePos = clamped;
        emit secondarySubtitleChanged();
    }
    // mpv 的 secondary-sub-pos 与 sub-pos 同向：100 = 贴底，越小越靠上。
    // 界面上给人看的是「距底部百分比」，所以这里取反。
    setStringProperty("secondary-sub-pos",
                      QByteArray::number(100 - clamped).constData());
}

void MpvClient::setSecondarySubtitleDelay(double seconds)
{
    if (!m_initialized)
        return;
    const double clamped = qBound(-10.0, seconds, 10.0);
    m_secondarySubtitleDelay = clamped;
    double writable = clamped;
    if (m_api->setProperty(m_mpv, "secondary-sub-delay", MPV_FORMAT_DOUBLE, &writable) < 0)
        Log::warn(QStringLiteral("第二字幕延迟设置失败：%1").arg(seconds, 0, 'f', 2));
    else
        Log::info(QStringLiteral("第二字幕延迟 %1s").arg(clamped, 0, 'f', 2));
}

bool MpvClient::setStringProperty(const char *name, const char *value)
{
    if (!m_initialized) {
        // 静默返回会让「设置页改了没效果」查不出原因（A6 就是栽在这里：
        // Preferences::applyAll 早于 mpv 实例创建，全部写入落空）。
        Log::debug(QStringLiteral("mpv 尚未初始化，属性写入被丢弃：%1").arg(QString::fromUtf8(name)));
        return false;
    }
    const int rc = m_api->setPropertyString(m_mpv, name, value);
    if (rc < 0) {
        Log::warn(QStringLiteral("mpv 属性写入失败：%1=%2（%3）")
                      .arg(QString::fromUtf8(name), QString::fromUtf8(value),
                           m_api->errorString(rc)));
        return false;
    }
    if (m_shadowMpv)
        m_api->setPropertyString(m_shadowMpv, name, value);
    return true;
}

void MpvClient::setSubtitleStyle(int fontSize, const QString &color, double outline,
                                 int positionPercent, const QString &fontFamily,
                                 const QString &fontWeight, const QString &background,
                                 double shadowOffset, double lineSpacing,
                                 const QString &assOverride,
                                 const QString &assColorCompat)
{
    // mpv 的 sub-font-size 以 720p 为基准（默认 55），界面上的 15 对应约 54。
    // 文本字幕（srt/ass）都由 libass 渲染；ASS 的样式归属由 sub-ass-override 决定：
    //   no    = 跟随文件（sub-font-size 等对 ASS 不生效）
    //   force = 字号/颜色/描边统一成这里的值，位置仍按文件排版
    //   strip = 连位置一起丢掉，只留文字
    // mpv 的 yes 对带样式表的 ASS 与 no 完全一样（2026-12-18 纯样式样片实测），不做成档位。
    // 以前这里固定走 mpv 默认，于是「设置了字号但某部片的字幕没变」只能靠猜。
    const QString override = assOverride.isEmpty() ? QStringLiteral("no") : assOverride;
    setStringProperty("sub-ass-override", override.toUtf8().constData());
    // libass 的 VSFilter 颜色近似档（mpv 0.42 的 sub-ass-vsfilter-color-compat）：
    //   no / basic(默认，按 1080p 换算) / full(按渲染分辨率完整换算) / force-601
    // 老版本的 blur-compat 已被上游移除（mpv 0.38 起），这里不再写，写了只会刷一条
    // "property not found" 的噪声日志（实测 2026-12-22）。
    const QString colorCompat = assColorCompat.trimmed().isEmpty()
        ? QStringLiteral("basic") : assColorCompat.trimmed();
    setStringProperty("sub-ass-vsfilter-color-compat", colorCompat.toUtf8().constData());
    const int scaled = qBound(8, qRound(fontSize * 3.6), 200);
    setStringProperty("sub-font-size", QByteArray::number(scaled).constData());
    setStringProperty("sub-color", color.toUtf8().constData());
    const int border = qBound(0, qRound(outline * 2.0), 12);
    setStringProperty("sub-border-size", QByteArray::number(border).constData());
    // sub-pos：100 为贴底，向上移动 = 减小数值。
    const int pos = qBound(0, 100 - positionPercent, 100);
    setStringProperty("sub-pos", QByteArray::number(pos).constData());
    // 字体族为空表示沿用 mpv 默认 sans-serif；显式设置后对纯文本字幕生效。
    if (!fontFamily.trimmed().isEmpty())
        setStringProperty("sub-font", fontFamily.trimmed().toUtf8().constData());
    setStringProperty("sub-bold", fontWeight == QLatin1String("bold") ? "yes" : "no");
    // 背景色格式为 #RRGGBBAA；空串/透明表示不加背景。
    setStringProperty("sub-back-color",
                      (background.isEmpty() ? QStringLiteral("#00000000") : background)
                          .toUtf8().constData());
    const int shadow = qBound(0, qRound(shadowOffset * 2.0), 12);
    setStringProperty("sub-shadow-offset", QByteArray::number(shadow).constData());
    const double spacing = qBound(0.0, lineSpacing, 10.0);
    setStringProperty("sub-spacing", QByteArray::number(spacing, 'f', 1).constData());
    // A6：字幕菜单里改样式要能证明「确实写到了 mpv」，而不是只改了界面数字。
    // 一次点击一行，频率等同于用户手速，不需要节流。
    Log::info(QStringLiteral("字幕样式：字号 %1（sub-font-size %2）描边 %3（%4）底部位置 %5%（sub-pos %6）ASS %7（颜色换算 %8）")
                  .arg(fontSize)
                  .arg(scaled)
                  .arg(outline, 0, 'f', 1)
                  .arg(border)
                  .arg(positionPercent)
                  .arg(pos)
                  .arg(override)
                  .arg(colorCompat));
}

void MpvClient::setSubtitleDelayAbsolute(double seconds)
{
    if (!m_initialized)
        return;
    m_subtitleDelay = qBound(-10.0, seconds, 10.0);
    double writable = m_subtitleDelay;
    if (m_api->setProperty(m_mpv, "sub-delay", MPV_FORMAT_DOUBLE, &writable) < 0)
        Log::warn(QStringLiteral("字幕延迟设置失败：%1").arg(seconds));
    else if (m_shadowMpv) {
        double sv = m_subtitleDelay;
        m_api->setProperty(m_shadowMpv, "sub-delay", MPV_FORMAT_DOUBLE, &sv);
    }
}

void MpvClient::setSubtitleAutoLoad(bool enabled)
{
    m_autoLoadSubtitles = enabled;
    setStringProperty("sub-auto", enabled ? "fuzzy" : "no");
}

// 无 default 标记的内嵌字幕，mpv 不会自动选中。选轨规则（固定、可测）：
//   1) 非评论轨优先于评论轨（多语片常见「正片字幕 + 导演评论字幕」）；
//   2) 语言：简中/繁中 > 日 > 英 > 其它；
//   3) 纯语种轨优先于双语轨（如「中英双语」排在纯中文之后，但仍排在其它语种之前）；
//   4) default 标记优先，其次 forced 标记；
//   5) 仍并列时取 track id 最小的一条。
// 已有选中轨时返回 0（不干预）。
namespace {

struct SubtitleRank {
    int commentary = 1; // 0 = 正片轨，1 = 评论轨
    int language = 3;   // 0 中 / 1 日 / 2 英 / 3 其它
    int bilingual = 1;  // 0 = 纯语种，1 = 双语
    int defaulted = 1;  // 0 = default 标记
    int forced = 1;     // 0 = forced 标记
    int id = 0;

    bool betterThan(const SubtitleRank &other) const
    {
        if (commentary != other.commentary)
            return commentary < other.commentary;
        if (language != other.language)
            return language < other.language;
        if (bilingual != other.bilingual)
            return bilingual < other.bilingual;
        if (defaulted != other.defaulted)
            return defaulted < other.defaulted;
        if (forced != other.forced)
            return forced < other.forced;
        return id < other.id;
    }
};

bool textHasAny(const QString &text, const QStringList &needles)
{
    for (const QString &needle : needles) {
        if (text.contains(needle))
            return true;
    }
    return false;
}

// 语言字段可能是 zh / zh-Hans / zho / chi / cmn / ja / jpn / en / eng，
// 也可能缺失，只能靠标题里的「简中 / 日语 / 英文」等关键词兜底。
void detectLanguage(const QVariantMap &track, int *tier, bool *bilingual)
{
    const QString lang = track.value(QStringLiteral("lang")).toString().toLower();
    const QString title = track.value(QStringLiteral("title")).toString().toLower();
    // lang 可能是 zh / zh-Hans / zh-en / zho / chi / cmn / ja / jpn / en / eng，
    // 按分隔符拆成 token 再匹配，"zh-en" 才能同时命中中文和英文。
    const QStringList tokens = lang.split(QRegularExpression(QStringLiteral("[^a-z0-9]+")),
                                          Qt::SkipEmptyParts);
    auto hasToken = [&tokens](const QStringList &candidates) {
        for (const QString &token : tokens) {
            if (candidates.contains(token))
                return true;
        }
        return false;
    };

    const bool zh = hasToken({QStringLiteral("zh"), QStringLiteral("zho"),
                              QStringLiteral("chi"), QStringLiteral("cmn")})
        || textHasAny(title, {QStringLiteral("简体"), QStringLiteral("简中"),
                              QStringLiteral("繁体"), QStringLiteral("繁中"),
                              QStringLiteral("中文"), QStringLiteral("中字"),
                              QStringLiteral("双语"), QStringLiteral("中英"),
                              QStringLiteral("chinese")});
    const bool ja = hasToken({QStringLiteral("ja"), QStringLiteral("jpn"),
                              QStringLiteral("jp")})
        || textHasAny(title, {QStringLiteral("日语"), QStringLiteral("日文"),
                              QStringLiteral("日本語"), QStringLiteral("japanese")});
    const bool en = hasToken({QStringLiteral("en"), QStringLiteral("eng")})
        || textHasAny(title, {QStringLiteral("英语"), QStringLiteral("英文"),
                              QStringLiteral("english")});

    *tier = zh ? 0 : (ja ? 1 : (en ? 2 : 3));
    // 双语轨：lang 同时含中英 token，或标题写明「双语 / 中英」。
    // 这类轨排在纯中文之后，但仍优先于纯英文。
    *bilingual = (zh && en)
        || textHasAny(title, {QStringLiteral("双语"), QStringLiteral("中英"),
                              QStringLiteral("bilingual")});
}

SubtitleRank rankOf(const QVariantMap &track)
{
    SubtitleRank rank;
    rank.id = track.value(QStringLiteral("id")).toInt();
    const QString title = track.value(QStringLiteral("title")).toString().toLower();
    rank.commentary = textHasAny(title, {QStringLiteral("评论"), QStringLiteral("commentary"),
                                         QStringLiteral("解说")})
        ? 1 : 0;
    bool bilingual = false;
    detectLanguage(track, &rank.language, &bilingual);
    rank.bilingual = bilingual ? 1 : 0;
    rank.defaulted = track.value(QStringLiteral("default")).toBool() ? 0 : 1;
    rank.forced = track.value(QStringLiteral("forced")).toBool() ? 0 : 1;
    return rank;
}

} // namespace

int MpvClient::autoSelectSubtitleId(const QVariantList &tracks)
{
    for (const QVariant &value : tracks) {
        if (value.toMap().value(QStringLiteral("selected")).toBool())
            return 0;
    }
    bool found = false;
    SubtitleRank best;
    for (const QVariant &value : tracks) {
        const QVariantMap track = value.toMap();
        if (track.value(QStringLiteral("id")).toInt() <= 0)
            continue;
        const SubtitleRank candidate = rankOf(track);
        if (!found || candidate.betterThan(best)) {
            best = candidate;
            found = true;
        }
    }
    return found ? best.id : 0;
}

void MpvClient::setSubtitleEncoding(const QString &encoding)
{
    // 内部值：auto / utf-8 / gb18030
    QByteArray value = "auto";
    if (encoding.compare(QLatin1String("utf-8"), Qt::CaseInsensitive) == 0)
        value = "utf-8";
    else if (encoding.compare(QLatin1String("gb18030"), Qt::CaseInsensitive) == 0)
        value = "gb18030";
    setStringProperty("sub-codepage", value.constData());
}

void MpvClient::addSubtitleFile(const QString &path)
{
    if (!m_initialized || path.isEmpty())
        return;
    const QString absoluteSub = QFileInfo(path).absoluteFilePath();
    const QByteArray file = absoluteSub.toUtf8();
    const char *args[] = {"sub-add", file.constData(), "select", nullptr};
    if (m_shadowMpv && (m_shadowLoaded || !m_filePath.isEmpty()))
        m_api->command(m_shadowMpv, args);
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("外挂字幕加载失败：%1").arg(path));
    else {
        if (!m_externalSubtitleFiles.contains(absoluteSub))
            m_externalSubtitleFiles.append(absoluteSub);
        Log::info(QStringLiteral("外挂字幕已加载：%1").arg(path));
    }
}

int MpvClient::chapterIndexAt(const QVariantList &chapters, double position)
{
    int index = -1;
    for (int i = 0; i < chapters.size(); ++i) {
        const double time = chapters.at(i).toMap().value(QStringLiteral("time")).toDouble();
        if (time <= position + kChapterTolerance)
            index = i;
        else
            break;
    }
    return index;
}

int MpvClient::chapterIndexAt(double position) const
{
    return chapterIndexAt(m_chapters, position);
}

void MpvClient::setChapter(int index)
{
    if (!m_initialized || index < 0 || index >= m_chapters.size())
        return;
    const QVariantMap chapter = m_chapters.at(index).toMap();
    const double time = chapter.value(QStringLiteral("time")).toDouble();
    seek(qMax(0.0, time));
    Log::info(QStringLiteral("跳转章节 %1：%2s")
                  .arg(chapter.value(QStringLiteral("title")).toString())
                  .arg(time, 0, 'f', 2));
}

void MpvClient::setAspectRatio(const QString &mode)
{
    if (!m_initialized)
        return;
    QString aspect = QStringLiteral("no");
    double panscan = 0.0;
    if (mode == QLatin1String("fill")) {
        panscan = 1.0;
    } else if (mode == QLatin1String("16:9") || mode == QLatin1String("4:3")
               || mode == QLatin1String("21:9") || mode == QLatin1String("1:1")) {
        aspect = mode;
    }
    setStringProperty("video-aspect-override", aspect.toUtf8().constData());
    double value = panscan;
    if (m_api->setProperty(m_mpv, "panscan", MPV_FORMAT_DOUBLE, &value) < 0)
        Log::warn(QStringLiteral("画面填充设置失败：%1").arg(mode));
    else if (m_shadowMpv) {
        double sv = panscan;
        m_api->setProperty(m_shadowMpv, "panscan", MPV_FORMAT_DOUBLE, &sv);
    }
    m_aspectRatio = mode.isEmpty() ? QStringLiteral("auto") : mode;
    emit aspectRatioChanged();
    Log::info(QStringLiteral("画面比例设为 %1").arg(m_aspectRatio));
}

void MpvClient::rotateVideo(int deltaDegrees)
{
    if (!m_initialized)
        return;
    // 只允许四档：竖屏素材转过一次就该准确落在 90，不留 37° 这种中间态。
    int next = (m_videoRotation + deltaDegrees) % 360;
    if (next < 0)
        next += 360;
    next = (next / 90) * 90;
    if (next == m_videoRotation)
        return;
    m_videoRotation = next;
    setStringProperty("video-rotate", QByteArray::number(m_videoRotation).constData());
    emit videoOrientationChanged();
    Log::info(QStringLiteral("画面旋转设为 %1°").arg(m_videoRotation));
}

void MpvClient::toggleVideoMirror()
{
    if (!m_initialized)
        return;
    const bool next = !m_videoMirror;
    // 镜像只能走视频滤镜链（mpv 没有独立的 mirror 属性）。这条链目前只归画面方向所有：
    // 以后要再加别的滤镜，必须改成 add/remove 单条，不能再整条覆盖。
    // 滤镜名是 hflip 不是 mirror：这台 libmpv 报「Option vf-set: 'mirror' isn't supported」，
    // 内置的左右翻转滤镜只有 hflip（vflip 是上下翻）。
    // 关闭用整条写空串而不是 `vf clr`：命令形式在这台 libmpv 上回
    // 「Command vf: required argument value not set.」，属性写入这条路才稳。
    if (!setStringProperty("vf", next ? "hflip" : "")) {
        Log::warn(QStringLiteral("镜像切换失败：%1").arg(next ? QStringLiteral("开") : QStringLiteral("关")));
        return;
    }
    m_videoMirror = next;
    emit videoOrientationChanged();
    Log::info(QStringLiteral("画面镜像：%1").arg(m_videoMirror ? QStringLiteral("开") : QStringLiteral("关")));
}

void MpvClient::resetVideoOrientation()
{
    if (!m_initialized)
        return;
    const bool changed = m_videoRotation != 0 || m_videoMirror;
    m_videoRotation = 0;
    m_videoMirror = false;
    setStringProperty("video-rotate", "0");
    setStringProperty("vf", "");
    if (changed) {
        emit videoOrientationChanged();
        Log::info(QStringLiteral("画面方向已复位"));
    }
}

QString MpvClient::screenshotFlag(bool withSubtitles)
{
    return withSubtitles ? QStringLiteral("subtitles") : QStringLiteral("video");
}

QString MpvClient::screenshotToDir(const QString &dir, bool withSubtitles)
{
    m_lastShotError.clear();
    if (!m_initialized || m_filePath.isEmpty()) {
        m_lastShotError = QCoreApplication::translate("MpvClient", "当前没有正在播放的画面");
        return {};
    }
    QDir target(dir.isEmpty() ? QDir::homePath() : dir);
    if (!target.exists() && !target.mkpath(QStringLiteral("."))) {
        m_lastShotError = QCoreApplication::translate("MpvClient", "截图目录无法创建：%1")
                              .arg(target.absolutePath());
        Log::warn(QStringLiteral("截图目录创建失败：%1").arg(target.absolutePath()));
        return {};
    }
    QString base = m_title.isEmpty() ? QFileInfo(m_filePath).completeBaseName() : m_title;
    base.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\r\\n]+")), QStringLiteral("_"));
    // mpv 的 title 在无元数据时就是文件名本身：剥掉后缀，否则会拼出「xxx.mp4-00h00m12s.png」。
    const QString suffix = QFileInfo(m_filePath).suffix();
    if (!suffix.isEmpty() && base.endsWith(QLatin1Char('.') + suffix, Qt::CaseInsensitive))
        base.chop(suffix.size() + 1);
    base = base.trimmed().left(80);
    if (base.isEmpty())
        base = QStringLiteral("palune");
    // 文件名用「片内时间码」而不是墙上时钟：同一部片截的一堆图按时间自然排序，
    // 事后翻找是「00h12m34s 那一帧」而不是「哪天几点截的」。
    const int total = qMax(0, int(m_position));
    const QString stamp = QStringLiteral("%1h%2m%3s")
                              .arg(total / 3600, 2, 10, QLatin1Char('0'))
                              .arg((total % 3600) / 60, 2, 10, QLatin1Char('0'))
                              .arg(total % 60, 2, 10, QLatin1Char('0'));
    QString path = target.absoluteFilePath(QStringLiteral("%1-%2.png").arg(base, stamp));
    for (int i = 1; QFileInfo::exists(path) && i < 100; ++i)
        path = target.absoluteFilePath(QStringLiteral("%1-%2-%3.png").arg(base, stamp).arg(i));

    // mpv 自己的截图命令。字幕与 OSD 由视频输出合成，所以这一档最保真；
    // 它要视频输出里有「当前帧」——没有帧时（文件还没打开、首帧还没渲染出来）
    // 会回一个笼统的 MPV_ERROR_COMMAND，真正的句子只出现在 mpv 自己的日志里。
    const QByteArray file = path.toUtf8();
    const QByteArray flag = screenshotFlag(withSubtitles).toUtf8();
    const char *args[] = {"screenshot-to-file", file.constData(), flag.constData(), nullptr};
    const int rc = m_api->command(m_mpv, args);
    if (rc >= 0 && QFileInfo::exists(path) && QFileInfo(path).size() > 0) {
        Log::info(QStringLiteral("截图已保存：%1").arg(path));
        return path;
    }
    const QString mpvReason = rc < 0 ? m_api->errorString(rc)
                                     : QStringLiteral("命令返回成功但没有产出文件");
    m_lastShotError = QCoreApplication::translate("MpvClient", "取不到当前画面帧（%1）").arg(mpvReason);
    Log::warn(QStringLiteral("截图失败：%1").arg(m_lastShotError));
    return {};
}

void MpvClient::captureThumbnailAsync(const QString &dir)
{
    if (!m_initialized || m_filePath.isEmpty() || !m_api->commandAsync)
        return;
    if (!m_pendingThumbPath.isEmpty())
        return;
    QDir target(dir.isEmpty() ? QDir::homePath() : dir);
    if (!target.exists() && !target.mkpath(QStringLiteral(".")))
        return;
    QString base = m_title.isEmpty() ? QFileInfo(m_filePath).completeBaseName() : m_title;
    base.replace(QRegularExpression(QStringLiteral("[\\\\/:*?\"<>|\\r\\n]+")), QStringLiteral("_"));
    const QString suffix = QFileInfo(m_filePath).suffix();
    if (!suffix.isEmpty() && base.endsWith(QLatin1Char('.') + suffix, Qt::CaseInsensitive))
        base.chop(suffix.size() + 1);
    base = base.trimmed().left(80);
    if (base.isEmpty())
        base = QStringLiteral("palune");
    const int total = qMax(0, int(m_position));
    const QString stamp = QStringLiteral("%1h%2m%3s")
                              .arg(total / 3600, 2, 10, QLatin1Char('0'))
                              .arg((total % 3600) / 60, 2, 10, QLatin1Char('0'))
                              .arg(total % 60, 2, 10, QLatin1Char('0'));
    QString path = target.absoluteFilePath(QStringLiteral("%1-%2.png").arg(base, stamp));
    for (int i = 1; QFileInfo::exists(path) && i < 100; ++i)
        path = target.absoluteFilePath(QStringLiteral("%1-%2-%3.png").arg(base, stamp).arg(i));
    const QByteArray file = path.toUtf8();
    const QByteArray flag = QStringLiteral("video").toUtf8();
    const char *args[] = {"screenshot-to-file", file.constData(), flag.constData(), nullptr};
    const int rc = m_api->commandAsync(m_mpv, 0x3000, args);
    if (rc < 0) {
        Log::warn(QStringLiteral("缩略图异步截图请求失败：%1").arg(m_api->errorString(rc)));
        return;
    }
    m_pendingThumbSource = m_filePath;
    m_pendingThumbPath = path;
}

void MpvClient::setAudioDelay(double seconds)
{
    if (!m_initialized)
        return;
    double writable = qBound(-10.0, seconds, 10.0);
    if (m_api->setProperty(m_mpv, "audio-delay", MPV_FORMAT_DOUBLE, &writable) < 0)
        Log::warn(QStringLiteral("音频延迟设置失败：%1").arg(seconds));
    else if (m_shadowMpv) {
        double sv = writable;
        m_api->setProperty(m_shadowMpv, "audio-delay", MPV_FORMAT_DOUBLE, &sv);
    }
}

void MpvClient::setAudioGain(double db)
{
    if (!m_initialized)
        return;
    double writable = qBound(-20.0, db, 20.0);
    if (m_api->setProperty(m_mpv, "volume-gain", MPV_FORMAT_DOUBLE, &writable) < 0)
        Log::warn(QStringLiteral("音频增益设置失败：%1").arg(db));
    else if (m_shadowMpv) {
        double sv = writable;
        m_api->setProperty(m_shadowMpv, "volume-gain", MPV_FORMAT_DOUBLE, &sv);
    }
}

void MpvClient::setAudioChannels(const QString &channels)
{
    // 只放行 mpv 真的认的布局名；写错（比如 "2.0" 之外的花样）mpv 会静默忽略，
    // 界面却仍显示已选中，用户以为切了其实没切。
    // 这份清单是逐个试写回读出来的（qa/runtime/mpvopt_chlayouts.py）：Atmos 高度布局
    // 5.1.2 / 5.1.4 / 7.1.2 / 7.1.4 / 9.1.6 在本版 mpv 上 rc=-9 不支持，故不接受。
    static const QStringList kLayouts = {
        QStringLiteral("auto"), QStringLiteral("mono"), QStringLiteral("stereo"),
        QStringLiteral("2.1"), QStringLiteral("3.0"), QStringLiteral("4.0"),
        QStringLiteral("quad"), QStringLiteral("5.0"), QStringLiteral("5.1"),
        QStringLiteral("5.1(side)"), QStringLiteral("6.1"), QStringLiteral("7.0"),
        QStringLiteral("7.1"), QStringLiteral("7.1(wide)")
    };
    const QString value = kLayouts.contains(channels) ? channels : QStringLiteral("auto");
    setStringProperty("audio-channels", value.toUtf8().constData());
}

void MpvClient::setAudioNormalizeDownmix(bool enabled)
{
    // 默认关（mpv 默认 false）。开了以后 5.1→立体声这种下混按功率归一，不再简单相加；
    // 只有真下混时才生效，上混与同布局直出不受影响。
    setStringProperty("audio-normalize-downmix", enabled ? "yes" : "no");
}

void MpvClient::setAudioSpdif(bool enabled)
{
    // 关闭写 "no" 而不是空串：audio-spdif 是 codec 列表属性，空串在部分 mpv
    // 版本里会被当成「没有例外」而保持原样，只有 "no" 是明确的「不直通」。
    setStringProperty("audio-spdif",
                      enabled ? "ac3,eac3,dts,dts-hd,truehd" : "no");
}

const QVector<int> &MpvClient::eqBandCenters()
{
    // ISO 倍频程十段。滑杆顺序与之一一对应，设置页标签直接读这份表，不另抄一遍。
    static const QVector<int> centers = {31, 62, 125, 250, 500, 1000, 2000, 4000, 8000, 16000};
    return centers;
}

QString MpvClient::equalizerChain(const QString &preset, const QString &eqBands)
{
    // 五档固定曲线 + 一条自定义曲线。
    //   - 预设：每条只写真正要动的频段（3–5 条），链短、好读日志；
    //   - 自定义：十段逐段写，|g| < 0.05 的段跳过——十段全 0 时链为空，等价于关，
    //     不会因为「选了自定义但都是 0」而留一条空转的 equalizer。
    // 都写成 libavfilter 的 equalizer（t=q, w=1 ≈ 1 个倍频程宽，正好盖住相邻段）。
    // 单位：f 为 Hz，g 为 dB（正增益）。
    struct Band { double hz; double gain; };
    QVector<Band> bands;
    if (preset == QLatin1String("custom")) {
        const QStringList parts = eqBands.split(QLatin1Char(','), Qt::SkipEmptyParts);
        const QVector<int> &centers = eqBandCenters();
        for (int i = 0; i < centers.size() && i < parts.size(); ++i) {
            bool ok = false;
            const double gain = parts.at(i).trimmed().toDouble(&ok);
            if (!ok || qAbs(gain) < 0.05)
                continue;
            bands.append({double(centers.at(i)), qBound(-12.0, gain, 12.0)});
        }
    } else if (preset == QLatin1String("vocal")) {
        // 人声：削掉掩盖对白的低频，抬 3k 附近的齿音区。
        bands = {{100, -3.0}, {300, -2.0}, {3000, 3.5}, {6000, 2.0}};
    } else if (preset == QLatin1String("bass")) {
        // 低音增强：抬下潜与鼓点，稍微收一点 300 免得糊。
        bands = {{60, 5.0}, {120, 4.0}, {300, -1.5}};
    } else if (preset == QLatin1String("cinema")) {
        // 影院：低频厚一点、中频让位、高频提亮，适合大场面。
        bands = {{60, 4.0}, {200, 1.5}, {1000, -1.0}, {4000, 2.0}, {8000, 2.5}};
    } else if (preset == QLatin1String("bright")) {
        // 清亮：收一点低频染色，抬 3k–12k 的空气感。
        bands = {{100, -2.0}, {3000, 3.0}, {8000, 4.0}, {12000, 3.0}};
    } else {
        return QString();
    }

    QStringList filters;
    for (const Band &band : bands) {
        filters << QStringLiteral("equalizer=f=%1:t=q:w=1:g=%2")
                       .arg(band.hz)
                       // 固定一位小数：'g' 精度是有效位数，1 位量级会把 6.0 写成 "6"，
                       // 日志与单测都得跟着猜格式；'f' 一位小数读起来稳定。
                       .arg(band.gain, 0, 'f', 1);
    }
    return filters.join(QLatin1Char(','));
}

QString MpvClient::audioFilterChain(bool normalize, bool nightMode, const QString &eqPreset,
                                    const QString &eqBands)
{
    // 全部是 libavfilter 的滤波器，mpv 侧必须经 lavfi 桥接（直接写 dynaudnorm
    // 会被 af 解析器当成未知的 mpv 内建滤波器）。
    // 顺序固定：均衡 → 归一化 → 压缩。
    //   - 均衡放最前：先把音色塑好，后面的响度处理才是在「用户要的声音」上做拉平；
    //     放在归一化之后，dynaudnorm 会跟着 EQ 的增益一起动，削峰又会把刚抬起来的
    //     频段压回去，等于自己抵消自己。
    //   - 归一化在压缩之前：先拉平整体响度、再削峰，夜间模式才真的在「削爆炸声、抬对白」。
    QStringList filters;
    const QString eq = equalizerChain(eqPreset, eqBands);
    if (!eq.isEmpty())
        filters << eq;
    if (normalize)
        filters << QStringLiteral("dynaudnorm=f=250:g=15");
    if (nightMode)
        filters << QStringLiteral("acompressor=threshold=-24dB:ratio=3:attack=20:release=400:makeup=2");
    return filters.join(QLatin1Char(','));
}

void MpvClient::setAudioFilters(bool normalize, bool nightMode, const QString &eqPreset,
                                const QString &eqBands)
{
    if (!m_initialized)
        return;
    m_audioNormalize = normalize;
    m_audioNightMode = nightMode;
    m_audioEq = eqPreset;
    m_audioEqBands = eqBands;
    m_afWritten.clear();
    writeAudioFilterChain();
}

void MpvClient::writeAudioFilterChain()
{
    if (!m_initialized)
        return;
    const QString chain = audioFilterChain(m_audioNormalize, m_audioNightMode, m_audioEq,
                                           m_audioEqBands);
    // 关闭同样写空串而不是 `af clr` 命令：与画面镜像那条链一样，属性写入是稳的，
    // 命令形式在这台 libmpv 上会回「required argument value not set」。
    // 方括号是 mpv 选项列表的引号语法，链里的逗号不会被当成分隔符。
    const QByteArray value = chain.isEmpty()
        ? QByteArray("")
        : QByteArray("lavfi=[") + chain.toUtf8() + QByteArray("]");
    if (!setStringProperty("af", value.constData())) {
        Log::warn(QStringLiteral("响度处理链写入失败：%1").arg(chain.isEmpty() ? QStringLiteral("关") : chain));
        return;
    }
    if (m_afWritten != chain) {
        m_afWritten = chain;
        Log::info(QStringLiteral("响度处理链：%1").arg(chain.isEmpty() ? QStringLiteral("关") : chain));
    }
}

void MpvClient::setAudioDevice(const QString &device)
{
    const QByteArray value = (device.isEmpty() || device == QLatin1String("auto"))
        ? QByteArray("auto") : device.toUtf8();
    setStringProperty("audio-device", value.constData());
}

QVariantList MpvClient::audioDevices() const
{
    QVariantList devices;
    if (!m_initialized)
        return devices;
    mpv_node node;
    memset(&node, 0, sizeof(node));
    if (m_api->getProperty(m_mpv, "audio-device-list", MPV_FORMAT_NODE, &node) < 0)
        return devices;
    if (node.format != MPV_FORMAT_NODE_ARRAY) {
        m_api->freeNodeContents(&node);
        return devices;
    }
    for (int i = 0; i < node.u.list->num; ++i) {
        const mpv_node &entry = node.u.list->values[i];
        if (entry.format != MPV_FORMAT_NODE_MAP)
            continue;
        QString name;
        QString description;
        for (int j = 0; j < entry.u.list->num; ++j) {
            const QString key = QString::fromUtf8(entry.u.list->keys[j]);
            const mpv_node &value = entry.u.list->values[j];
            if (value.format != MPV_FORMAT_STRING)
                continue;
            if (key == QLatin1String("name"))
                name = QString::fromUtf8(value.u.string);
            else if (key == QLatin1String("description"))
                description = QString::fromUtf8(value.u.string);
        }
        if (name.isEmpty())
            continue;
        QVariantMap item;
        item.insert(QStringLiteral("label"), description.isEmpty() ? name : description);
        item.insert(QStringLiteral("value"), name);
        devices.append(item);
    }
    m_api->freeNodeContents(&node);
    return devices;
}

void MpvClient::setHwdecMode(const QString &mode)
{
    QByteArray value = "auto-safe";
#if defined(Q_OS_WIN)
    // D3D11 渲染路径（单窗零拷贝与窗口式 VO）都直接走 d3d11va；显式 off 才关硬解。
    value = "d3d11va";
#elif defined(Q_OS_MACOS)
    value = "videotoolbox";
#endif
    if (mode == QLatin1String("off"))
        value = "no";
    else if (mode == QLatin1String("hardware")) {
#if defined(Q_OS_WIN)
        value = "d3d11va";
#elif defined(Q_OS_MACOS)
        value = "videotoolbox";
#else
        value = "auto-safe";
#endif
    }
    setStringProperty("hwdec", value.constData());
}

void MpvClient::setCacheSeconds(int seconds)
{
    if (!m_initialized)
        return;
    QString cacheValue = seconds > 0 ? QStringLiteral("yes") : QStringLiteral("auto");
    setStringProperty("cache", cacheValue.toUtf8().constData());
    int64_t secs = seconds > 0 ? seconds : 10;
    if (m_api->setProperty(m_mpv, "cache-secs", MPV_FORMAT_INT64, &secs) < 0)
        Log::warn(QStringLiteral("缓存时长设置失败：%1s").arg(secs));
    else if (m_shadowMpv) {
        int64_t sv = secs;
        m_api->setProperty(m_shadowMpv, "cache-secs", MPV_FORMAT_INT64, &sv);
    }
}

void MpvClient::setToneMapping(bool enabled, int targetPeakNits)
{
    setStringProperty("tone-mapping", enabled ? "bt.2390" : "auto");
    if (!m_initialized)
        return;
    int64_t peak = qBound(200, targetPeakNits, 2000);
    if (m_api->setProperty(m_mpv, "target-peak", MPV_FORMAT_INT64, &peak) < 0)
        Log::warn(QStringLiteral("目标峰值亮度设置失败：%1").arg(peak));
    else if (m_shadowMpv) {
        int64_t sv = peak;
        m_api->setProperty(m_shadowMpv, "target-peak", MPV_FORMAT_INT64, &sv);
    }
}

void MpvClient::setHdrPassthrough(bool enabled)
{
    // 只写开关、不探显示器：target-colorspace-hint 让 mpv 把「本窗口的着色空间」
    // 告诉显示链，HDR 屏上直出、SDR 屏上 mpv 仍按 tone-mapping 处理。
    setStringProperty("target-colorspace-hint", enabled ? "yes" : "no");
}

void MpvClient::setHdrComputePeak(bool enabled)
{
    setStringProperty("hdr-compute-peak", enabled ? "yes" : "no");
}

void MpvClient::setDeinterlace(const QString &mode)
{
    const QByteArray value = mode == QLatin1String("on") ? QByteArray("yes")
        : (mode == QLatin1String("off") ? QByteArray("no") : QByteArray("auto"));
    setStringProperty("deinterlace", value.constData());
}

void MpvClient::setScaleAlgorithm(const QString &algorithm)
{
    // auto 表示沿用 mpv 默认（gpu-next 自选），不写 scale 以免覆盖驱动/分辨率自适应的选择。
    if (algorithm.isEmpty() || algorithm == QLatin1String("auto"))
        return;
    if (!m_initialized)
        return;
    const QByteArray scaleValue = algorithm.toUtf8();
    if (m_api->setPropertyString(m_mpv, "scale", scaleValue.constData()) < 0)
        Log::warn(QStringLiteral("缩放算法设置失败：%1").arg(algorithm));
    else if (m_shadowMpv)
        m_api->setPropertyString(m_shadowMpv, "scale", scaleValue.constData());
}

QString MpvClient::videoCropSpec(int videoWidth, int videoHeight,
                                 int leftPercent, int topPercent,
                                 int rightPercent, int bottomPercent)
{
    const auto clampPct = [](int pct) { return qBound(0, pct, 40); };
    const int l = clampPct(leftPercent);
    const int t = clampPct(topPercent);
    const int r = clampPct(rightPercent);
    const int b = clampPct(bottomPercent);
    if (l == 0 && t == 0 && r == 0 && b == 0)
        return {};
    // 尺寸未知（音频文件、还没出画面）时不下发：mpv 会按 0×0 算出空矩形，反而报错。
    if (videoWidth <= 0 || videoHeight <= 0)
        return {};
    const int x = videoWidth * l / 100;
    const int y = videoHeight * t / 100;
    int w = videoWidth - x - videoWidth * r / 100;
    int h = videoHeight - y - videoHeight * b / 100;
    // 四边都拉到 40% 会只剩 20%，再各扣一点就可能归零：留 16px 下限，别把画面裁成 0。
    if (w < 16 || h < 16)
        return {};
    return QStringLiteral("%1x%2+%3+%4").arg(w).arg(h).arg(x).arg(y);
}

void MpvClient::setVideoCrop(int leftPercent, int topPercent,
                             int rightPercent, int bottomPercent)
{
    m_cropLeft = qBound(0, leftPercent, 40);
    m_cropTop = qBound(0, topPercent, 40);
    m_cropRight = qBound(0, rightPercent, 40);
    m_cropBottom = qBound(0, bottomPercent, 40);
    if (!m_initialized)
        return;
    // 尺寸从 mpv 读，而不是缓存上次解析的 width/height：这条路径要在换片后立刻可用。
    const int w = propertyString(QStringLiteral("width")).toInt();
    const int h = propertyString(QStringLiteral("height")).toInt();
    const QString spec = videoCropSpec(w, h,
                                       m_cropLeft, m_cropTop, m_cropRight, m_cropBottom);
    if (spec.isEmpty() && (m_cropLeft || m_cropTop || m_cropRight || m_cropBottom) && (w <= 0 || h <= 0)) {
        // 还没有视频：记住百分比，等 FILE_LOADED 再重放（不在日志里刷错误）。
        return;
    }
    setStringProperty("video-crop", spec.toUtf8().constData());
    Log::info(QStringLiteral("画面裁切：%1").arg(spec.isEmpty() ? QStringLiteral("关") : spec));
}

void MpvClient::setDebandStrength(int strength)
{
    m_debandStrength = qBound(0, strength, 3);
    if (!m_initialized)
        return;
    // 三档固定组合：轻=1 迭代/32，中=2/48，强=4/64；grain 跟着阈值走，避免去带后死板。
    static const int kIterations[] = {1, 1, 2, 4};
    static const int kThreshold[] = {48, 32, 48, 64};
    static const int kGrain[] = {32, 24, 32, 48};
    const int level = m_debandStrength;
    setStringProperty("deband", level > 0 ? "yes" : "no");
    if (level > 0) {
        setStringProperty("deband-iterations", QByteArray::number(kIterations[level]).constData());
        setStringProperty("deband-threshold", QByteArray::number(kThreshold[level]).constData());
        setStringProperty("deband-grain", QByteArray::number(kGrain[level]).constData());
    }
}

void MpvClient::setBrightness(int brightness)
{
    if (!m_initialized)
        return;
    const QByteArray brightValue = QByteArray::number(qBound(-100, brightness, 100));
    if (m_api->setPropertyString(m_mpv, "brightness", brightValue.constData()) < 0)
        Log::warn(QStringLiteral("亮度设置失败：%1").arg(brightness));
    else if (m_shadowMpv)
        m_api->setPropertyString(m_shadowMpv, "brightness", brightValue.constData());
}

void MpvClient::setColorAdjust(int brightness, int contrast, int saturation, int gamma)
{
    if (!m_initialized)
        return;
    const struct { const char *name; int value; } fields[] = {
        {"brightness", qBound(-100, brightness, 100)},
        {"contrast", qBound(-100, contrast, 100)},
        {"saturation", qBound(-100, saturation, 100)},
        {"gamma", qBound(-100, gamma, 100)},
    };
    for (const auto &field : fields) {
        const QByteArray value = QByteArray::number(field.value);
        if (m_api->setPropertyString(m_mpv, field.name, value.constData()) < 0) {
            Log::warn(QStringLiteral("画质参数设置失败：%1=%2")
                          .arg(QString::fromLatin1(field.name)).arg(field.value));
        } else if (m_shadowMpv) {
            m_api->setPropertyString(m_shadowMpv, field.name, value.constData());
        }
    }
}

void MpvClient::setTargetColor(const QString &prim, const QString &trc)
{
    if (!m_initialized)
        return;
    // 只写界面上真列出来的取值；auto 也照写（mpv 的 auto 就是默认值，写它等于显式归位）。
    static const QStringList kPrim = {
        QStringLiteral("auto"), QStringLiteral("bt.709"), QStringLiteral("bt.2020"),
        QStringLiteral("dci-p3"), QStringLiteral("display-p3")
    };
    static const QStringList kTrc = {
        QStringLiteral("auto"), QStringLiteral("bt.1886"), QStringLiteral("srgb"),
        QStringLiteral("pq"), QStringLiteral("hlg")
    };
    const QString p = kPrim.contains(prim) ? prim : QStringLiteral("auto");
    const QString t = kTrc.contains(trc) ? trc : QStringLiteral("auto");
    setStringProperty("target-prim", p.toUtf8().constData());
    setStringProperty("target-trc", t.toUtf8().constData());
}

void MpvClient::setIcc(const QString &profilePath, bool autoProfile)
{
    m_iccProfile = profilePath;
    m_iccAuto = autoProfile;
    if (!m_initialized)
        return;
    // icc-profile 认绝对路径，空串 = 不手动指定；icc-profile-auto 只认 yes/no
    // （实测写 0/1 直接 rc=-9），所以这里显式拼字符串。
    setStringProperty("icc-profile", m_iccProfile.toUtf8().constData());
    setStringProperty("icc-profile-auto", m_iccAuto ? "yes" : "no");
    Log::info(QStringLiteral("ICC：%1，系统配置文件 %2")
                  .arg(m_iccProfile.isEmpty() ? QStringLiteral("未指定") : m_iccProfile,
                       m_iccAuto ? QStringLiteral("开") : QStringLiteral("关")));
}

void MpvClient::setSharpen(int level)
{
    m_sharpenLevel = qBound(0, level, 3);
    if (!m_initialized)
        return;
    // mpv 的 sharpen 是浮点量（实测 -2…5 都收，自身不夹取）。界面只给四档：
    // 关 0 / 轻 0.3 / 中 0.6 / 强 1.0——再往上在 1080p 上是明显的白边。
    static const double kValues[] = {0.0, 0.3, 0.6, 1.0};
    const QByteArray value = QByteArray::number(kValues[m_sharpenLevel], 'f', 2);
    if (m_api->setPropertyString(m_mpv, "sharpen", value.constData()) < 0)
        Log::warn(QStringLiteral("锐化设置失败：%1").arg(m_sharpenLevel));
    else if (m_shadowMpv)
        m_api->setPropertyString(m_shadowMpv, "sharpen", value.constData());
}

QString MpvClient::propertyString(const QString &name) const
{
    if (!m_initialized || !m_api)
        return {};
    char *raw = m_api->getPropertyString(m_mpv, name.toUtf8().constData());
    if (!raw)
        return {};
    const QString value = QString::fromUtf8(raw);
    m_api->freeString(raw);
    return value;
}

void MpvClient::setLoopFile(bool enabled)
{
    if (!m_initialized)
        return;
    const char *args[] = {"set", "loop-file", enabled ? "inf" : "no", nullptr};
    if (m_shadowMpv)
        m_api->command(m_shadowMpv, args);
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("设置循环播放失败"));
}

void MpvClient::poll()
{
    if (!m_initialized)
        return;
    // 5ms 节拍只做两件低成本的事：收事件（非阻塞）、A-B 循环的本地兜底。
    // 属性与轨表都由 mpv 事件推送，详见 setupPropertyObservers()。
    // 这里的看门狗只在真出问题时说话：>120ms 说明又有人在 GUI 线程上同步等 mpv 了。
    QElapsedTimer probe;
    probe.start();
    handleEvents();
    // 影子内核事件与 active 分开收：它只更新后台状态（是否预热就绪/文件加载），
    // 不往界面发任何信号，只有切换接管那一刻才由 switchToShadowAndResume 统一刷新。
    handleShadowEvents();
    updateProperties();
    if (probe.elapsed() > 120)
        Log::warn(QStringLiteral("mpv 轮询阻塞 %1ms（GUI 线程在等 mpv 核心锁）").arg(probe.elapsed()));
}

void MpvClient::clearVideoInfo()
{
    if (m_videoCodec.isEmpty() && m_hwdec.isEmpty() && m_hdrMode.isEmpty()
        && m_videoFps == 0.0 && m_videoBitrate == 0.0) {
        return;
    }
    m_videoCodec.clear();
    m_hwdec.clear();
    m_hdrMode.clear();
    m_videoFps = 0.0;
    m_videoBitrate = 0.0;
    m_videoWidth = 0;
    m_videoHeight = 0;
    scheduleUiSignal(false);
}

namespace {

// 异步读的 reply_userdata 编号：一条轨表请求 + 一组视频信息字段。
constexpr uint64_t AsyncTrackList = 0x2000;
constexpr uint64_t AsyncChapters = 0x2001;
constexpr uint64_t AsyncVideoInfoBase = 0x2100;
const char *const kVideoInfoFields[] = {
    "video-codec", "hwdec-current", "video-params/primaries",
    "video-params/gamma", "container-fps", "estimated-vf-fps",
    "video-bitrate", "file-size", "duration",
    // 贴合视频比例要的显示尺寸：一起异步取，省掉加载瞬间那几次同步读。
    "video-params/dw", "video-params/dh",
    "video-params/w", "video-params/h",
};
constexpr int kVideoInfoFieldCount =
    static_cast<int>(sizeof(kVideoInfoFields) / sizeof(kVideoInfoFields[0]));

} // namespace

void MpvClient::updateVideoInfo()
{
    // 9 个字段一次性异步请求，回齐后统一结算。同步读在这里曾经一次卡 398ms。
    if (m_videoInfoPending > 0)
        return;
    m_videoInfoRaw = QStringList();
    for (int i = 0; i < kVideoInfoFieldCount; ++i)
        m_videoInfoRaw << QString();
    m_videoInfoPending = kVideoInfoFieldCount;
    for (int i = 0; i < kVideoInfoFieldCount; ++i) {
        const int rc = m_api->getPropertyAsync(m_mpv, AsyncVideoInfoBase + static_cast<uint64_t>(i),
                                               kVideoInfoFields[i], MPV_FORMAT_STRING);
        if (rc < 0)
            --m_videoInfoPending;
    }
    if (m_videoInfoPending <= 0) {
        m_videoInfoPending = 0;
        applyVideoInfo();
    }
}

void MpvClient::applyVideoInfo()
{
    auto field = [this](int index) {
        return index < m_videoInfoRaw.size() ? m_videoInfoRaw.at(index) : QString();
    };

    const QString codec = field(0);
    const QString hwdecCurrent = field(1);
    const QString primaries = field(2);
    const QString gamma = field(3);

    QString hdr;
    if (!primaries.isEmpty() || !gamma.isEmpty()) {
        if (gamma == QLatin1String("pq"))
            hdr = QStringLiteral("HDR10");
        else if (gamma == QLatin1String("hlg"))
            hdr = QStringLiteral("HLG");
        else if (primaries == QLatin1String("bt.2020"))
            hdr = QStringLiteral("HDR");
        else
            hdr = QStringLiteral("SDR");
    }

    double fps = field(4).toDouble();
    if (fps <= 0.0)
        fps = field(5).toDouble();
    double bitrate = field(6).toDouble();
    if (bitrate <= 0.0) {
        // 部分容器不提供 video-bitrate：用文件大小 / 时长折算整体码率（含音轨）。
        const double fileSize = field(7).toDouble();
        const double duration = field(8).toDouble();
        if (fileSize > 0.0 && duration > 0.0)
            bitrate = fileSize * 8.0 / duration;
    }

    int videoW = field(9).toInt();
    int videoH = field(10).toInt();
    if (videoW <= 0 || videoH <= 0) {
        videoW = field(11).toInt();
        videoH = field(12).toInt();
    }

    if (codec == m_videoCodec && hwdecCurrent == m_hwdec && hdr == m_hdrMode
        && qFuzzyCompare(fps + 1.0, m_videoFps + 1.0)
        && qFuzzyCompare(bitrate + 1.0, m_videoBitrate + 1.0)
        && m_videoWidth == videoW && m_videoHeight == videoH) {
        return;
    }
    m_videoCodec = codec;
    m_hwdec = hwdecCurrent;
    m_hdrMode = hdr;
    m_videoFps = fps;
    m_videoBitrate = bitrate;
    m_videoWidth = videoW;
    m_videoHeight = videoH;
    scheduleUiSignal(false);
}

void MpvClient::releaseUiQuietWindow(int extraMs)
{
    const qint64 target = QDateTime::currentMSecsSinceEpoch() + qMax(0, extraMs);
    if (m_uiQuietUntilMs > target)
        m_uiQuietUntilMs = target;
    if (m_uiEmitTimer && !m_uiEmitTimer->isActive()
        && (m_tracksEmitPending || m_videoInfoEmitPending)) {
        m_uiEmitTimer->start(qMax(0, extraMs) + 20);
    }
}

void MpvClient::scheduleUiSignal(bool tracks)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    if (now >= m_uiQuietUntilMs) {
        if (tracks) {
            m_tracksEmitPending = false;
            emit tracksChanged();
        } else {
            m_videoInfoEmitPending = false;
            emit videoInfoChanged();
        }
        return;
    }
    // 打开文件/建视频输出期间：先记账，等安静窗口结束再发一次（重复触发只发一次）。
    if (tracks)
        m_tracksEmitPending = true;
    else
        m_videoInfoEmitPending = true;
    if (!m_uiEmitTimer) {
        m_uiEmitTimer = new QTimer(this);
        m_uiEmitTimer->setSingleShot(true);
        connect(m_uiEmitTimer, &QTimer::timeout, this, [this]() {
            const qint64 t = QDateTime::currentMSecsSinceEpoch();
            if (t < m_uiQuietUntilMs) {
                m_uiEmitTimer->start(int(qMin<qint64>(m_uiQuietUntilMs - t, 1000)) + 20);
                return;
            }
            if (m_tracksEmitPending) {
                m_tracksEmitPending = false;
                emit tracksChanged();
            }
            if (m_videoInfoEmitPending) {
                m_videoInfoEmitPending = false;
                emit videoInfoChanged();
            }
        });
    }
    if (!m_uiEmitTimer->isActive())
        m_uiEmitTimer->start(int(qMin<qint64>(m_uiQuietUntilMs - now, 1000)) + 20);
}

void MpvClient::handleEvents()
{
    while (true) {
        mpv_event *event = m_api->waitEvent(m_mpv, 0.0);
        if (!event || event->event_id == MPV_EVENT_NONE)
            break;

        switch (event->event_id) {
        case MPV_EVENT_START_FILE:
            ++m_startFileCount;
            // 换文件后必须重读轨表：两个文件的轨道数可能相同，靠 count 比较会漏刷新。
            m_trackCount = -1;
            m_subtitleAutoSelectDone = false;
            m_subtitleAutoSelectAttempts = 0;
            m_noSubtitleUntilMs = 0;
            m_noSubtitleRetries = 0;
            m_trackRefreshUntilMs = 0;
            m_pendingFile = true;
            // 换片会打断拖动预览：停看门狗、清会话，别让上一部片的预览目标落到新片上。
            // 若拖动期把内核按住了（pause 是直写属性、不随文件重置），先放开再清账。
            if (m_scrubWatchdog)
                m_scrubWatchdog->stop();
            if (m_seekWatchdog)
                m_seekWatchdog->stop();
            if ((m_scrubPausedByUs) && !m_paused && m_api) {
                int flag = 0;
                m_api->setProperty(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
            }
            if (m_scrubMutedByUs && m_api) {
                int flag = m_muted ? 1 : 0;
                m_api->setProperty(m_mpv, "mute", MPV_FORMAT_FLAG, &flag);
            }
            m_scrubActive = false;
            m_scrubSeeking = false;
            m_scrubPausedByUs = false;
            m_scrubMutedByUs = false;
            m_scrubPauseEcho = 0;
            m_scrubPendingTarget = -1.0;
            m_scrubLastExactTarget = -1.0;
            m_seekActive = false;
            m_seekSawTarget = false;
            m_seekTarget = -1.0;
            m_pressSeekOnShadow = false;
            m_shadowSwitchPending = false;
            m_shadowSwitchTarget = -1.0;
            m_shadowSwitchPlay = false;
            // 打开文件到首帧这段时间 GUI 不要去碰 QML：mpv 正在建视频输出，一次界面刷新
            // 实测能被顶成 1.1s（见 scheduleUiSignal 注释）。
            m_uiQuietUntilMs = QDateTime::currentMSecsSinceEpoch() + 2500;
            // 换片必须收掉上一部片的 A-B：mpv 的端点跨文件保留，留着会静默循环到别的片子上。
            clearAbLoop();
            // 画面方向是 per-file 的临时视角：video-rotate 与 vf 链本来就随文件重置，
            // 这里同步状态位，别让菜单继续显示上一部片的「90°」。
            if (m_videoRotation != 0 || m_videoMirror) {
                m_videoRotation = 0;
                m_videoMirror = false;
                emit videoOrientationChanged();
            }
            // 第二字幕同样是 per-file 的：新片没有第二条字幕就别在菜单里留着上一部片的勾。
            // 轨号是 per-file 的，旧值可能正好命中新片的另一条字幕，所以必须显式写 no。
            if (m_secondarySubtitleId != -1) {
                m_secondarySubtitleId = -1;
                emit secondarySubtitleChanged();
            }
            setStringProperty("secondary-sid", "no");
            // af 是 per-file 选项：换片会被 mpv 清空，这里按记忆的开关重写一次，
            // 否则「开了归一化」的用户播到第二部片就悄悄失效。
            if (m_audioNormalize || m_audioNightMode || !m_audioEq.isEmpty())
                writeAudioFilterChain();
            Log::info(QStringLiteral("mpv START_FILE（第 %1 次）").arg(m_startFileCount));
            emit playbackEventsChanged();
            break;
        case MPV_EVENT_FILE_LOADED:
            m_pendingFile = false;
            // 文件真正加载完成后 af 才会被最终重置：这里再补写一次，保证这一部片从头就带着响度链。
            if (m_audioNormalize || m_audioNightMode || !m_audioEq.isEmpty()) {
                m_afWritten.clear();
                writeAudioFilterChain();
            }
            refreshChapterList();
            // 加载完成时轨道/sid 才最终确定：强制重读轨表，自动选择在本轮之后执行。
            m_trackCount = -1;
            Log::info(QStringLiteral("mpv FILE_LOADED"));
            // 轨表与视频信息改成「事件驱动 + 定点补读」：自动选字幕靠有限次重试，这里给三次机会。
            refreshTrackList();
            for (const int delay : {150, 450, 900})
                QTimer::singleShot(delay, this, [this]() { refreshTrackList(); });
            updateVideoInfo();
            // video-crop 与 deband 都是 per-file 选项：换片后 mpv 会清空，按记忆的档位重放。
            // 尺寸要等这一帧的视频参数出来，所以挪到 150ms 后（与轨表补读同一个时机）。
            QTimer::singleShot(150, this, [this]() {
                if (m_cropLeft || m_cropTop || m_cropRight || m_cropBottom) {
                    const QString spec = videoCropSpec(m_videoWidth, m_videoHeight,
                                                       m_cropLeft, m_cropTop,
                                                       m_cropRight, m_cropBottom);
                    if (!spec.isEmpty())
                        setStringProperty("video-crop", spec.toUtf8().constData());
                }
                if (m_debandStrength > 0)
                    setDebandStrength(m_debandStrength);
                // ICC 与锐化同样在换片后重放：新文件会重建视频链，ICC 与 sharpen
                // 若不重写，用户设置的档位就只在「设置那一刻」生效过一次。
                setIcc(m_iccProfile, m_iccAuto);
                setSharpen(m_sharpenLevel);
            });
            emit fileLoaded();
            break;
        case MPV_EVENT_PROPERTY_CHANGE:
            handlePropertyChange(event->reply_userdata,
                                 static_cast<mpv_event_property *>(event->data));
            break;
        case MPV_EVENT_GET_PROPERTY_REPLY: {
            // 注意：GET_PROPERTY_REPLY 的 data 由 mpv 自己回收，我们只读不释放。
            // 一开始按「调用方负责释放」写了 mpv_free / mpv_free_node_contents，
            // 结果是每次打开文件后堆破坏崩溃（ntdll 0xc0000374），别再加。
            auto *prop = static_cast<mpv_event_property *>(event->data);
            const uint64_t id = event->reply_userdata;
            if (id == AsyncTrackList) {
                if (event->error >= 0 && prop && prop->data)
                    parseTrackList(static_cast<mpv_node *>(prop->data));
                break;
            }
            if (id == AsyncChapters) {
                if (event->error >= 0 && prop && prop->data)
                    parseChapterList(static_cast<mpv_node *>(prop->data));
                break;
            }
            if (id >= AsyncVideoInfoBase && id < AsyncVideoInfoBase + kVideoInfoFieldCount) {
                const int index = static_cast<int>(id - AsyncVideoInfoBase);
                QString value;
                if (prop && prop->data && prop->format == MPV_FORMAT_STRING) {
                    const char *raw = *static_cast<char **>(prop->data);
                    if (event->error >= 0 && raw)
                        value = QString::fromUtf8(raw);
                }
                if (index < m_videoInfoRaw.size())
                    m_videoInfoRaw[index] = value;
                if (m_videoInfoPending > 0 && --m_videoInfoPending == 0)
                    applyVideoInfo();
                break;
            }
            break;
        }
        case MPV_EVENT_COMMAND_REPLY: {
            if (event->reply_userdata == 0x3000 && !m_pendingThumbPath.isEmpty()) {
                const QString shot = m_pendingThumbPath;
                const QString source = m_pendingThumbSource;
                m_pendingThumbPath.clear();
                m_pendingThumbSource.clear();
                if (event->error >= 0 && QFileInfo::exists(shot) && QFileInfo(shot).size() > 0)
                    emit thumbnailCaptured(source, shot);
                else
                    QFile::remove(shot);
            }
            break;
        }
        case MPV_EVENT_END_FILE: {
            ++m_endFileCount;
            m_pendingFile = false;
            if (m_seekWatchdog)
                m_seekWatchdog->stop();
            if ((m_scrubPausedByUs) && !m_paused && m_api) {
                int flag = 0;
                m_api->setProperty(m_mpv, "pause", MPV_FORMAT_FLAG, &flag);
            }
            if (m_scrubMutedByUs && m_api) {
                int flag = m_muted ? 1 : 0;
                m_api->setProperty(m_mpv, "mute", MPV_FORMAT_FLAG, &flag);
            }
            m_scrubPausedByUs = false;
            m_scrubMutedByUs = false;
            m_scrubActive = false;
            m_scrubSeeking = false;
            m_seekActive = false;
            m_seekSawTarget = false;
            m_seekTarget = -1.0;
            m_pressSeekActive = false;
            m_pressSeekTarget = -1.0;
            m_pressSeekOnShadow = false;
            m_shadowSwitchPending = false;
            m_shadowSwitchTarget = -1.0;
            m_shadowSwitchPlay = false;
            m_shadowWatchdog->stop();
            m_trackRefreshUntilMs = 0;
            // 直播结束/断开后不再显示「直播中」，否则进度区会一直停在直播态。
            m_seekableHint = -1;
            m_partiallySeekableHint = -1;
            m_liveDurationBaseline = -1.0;
            m_durationGrowing = false;
            if (m_live) {
                m_live = false;
                emit liveChanged();
            }
            emit playbackEventsChanged();
            auto *end = static_cast<mpv_event_end_file *>(event->data);
            m_paused = true;
            emit pausedChanged();
            if (end && end->reason == MPV_END_FILE_REASON_ERROR) {
                const QString msg = QStringLiteral("播放失败：%1")
                                        .arg(m_api->errorString(end->error));
                m_errorMessage = msg;
                emit errorMessageChanged();
                emit errorOccurred(msg);
                emit endFile(msg);
            } else {
                emit endFile(QStringLiteral("eof"));
            }
            break;
        }
        case MPV_EVENT_PLAYBACK_RESTART:
            // 拖动预览的单飞闸：这一次 seek 的帧出来了（暂停态也会发这条），再放行下一个预览目标。
            ++m_playbackRestartCount;
            m_lastPlaybackRestartMs = m_lastSeekTimer.isValid() ? m_lastSeekTimer.elapsed() : -1;
            onScrubSeekSettled();
            onFinalSeekRestart();
            break;
        case MPV_EVENT_VIDEO_RECONFIG:
            ++m_videoReconfigCount;
            // 解码器/输出重建后技术信息才会变；延迟 120ms 读一次，避开 mpv 正在重建窗口那一刻。
            QTimer::singleShot(120, this, [this]() { updateVideoInfo(); });
            break;
        case MPV_EVENT_LOG_MESSAGE: {
            auto *log = static_cast<mpv_event_log_message *>(event->data);
            if (log && log->text) {
                const QString text = QString::fromUtf8(log->text).trimmed();
                if (log->log_level <= MPV_LOG_LEVEL_ERROR)
                    Log::error(QStringLiteral("mpv: %1").arg(text));
                else
                    Log::warn(QStringLiteral("mpv: %1").arg(text));
            }
            break;
        }
        case MPV_EVENT_SHUTDOWN:
            m_timer.stop();
            break;
        default:
            break;
        }
    }
}

// 属性一律改成观察：mpv 在打开文件、初始化视频输出的那 1–2 秒里占着核心锁，
// GUI 线程上任何 mpv_get_property 都会一直等到锁放出来（实测单次 388ms、整段 1.7s），
// 表现就是「打开文件后界面冻住、遮罩迟迟不淡」。观察只走事件队列，非阻塞。
void MpvClient::setupPropertyObservers()
{
    setupPropertyObserversFor(m_mpv);
}

void MpvClient::setupPropertyObserversFor(mpv_handle *mpv)
{
    if (!m_api || !mpv)
        return;
    auto observe = [this, mpv](ObservedProperty id, const char *name, mpv_format format) {
        const int rc = m_api->observeProperty(mpv, id, name, format);
        if (rc < 0)
            Log::warn(QStringLiteral("mpv 属性观察失败：%1（%2）").arg(name, m_api->errorString(rc)));
    };
    observe(ObsTimePos, "time-pos", MPV_FORMAT_DOUBLE);
    observe(ObsDuration, "duration", MPV_FORMAT_DOUBLE);
    observe(ObsPause, "pause", MPV_FORMAT_FLAG);
    observe(ObsVolume, "volume", MPV_FORMAT_DOUBLE);
    observe(ObsMute, "mute", MPV_FORMAT_FLAG);
    observe(ObsEofReached, "eof-reached", MPV_FORMAT_FLAG);
    observe(ObsSpeed, "speed", MPV_FORMAT_DOUBLE);
    observe(ObsTitle, "media-title", MPV_FORMAT_STRING);
    observe(ObsCacheBuffering, "paused-for-cache", MPV_FORMAT_FLAG);
    observe(ObsBufferingPercent, "cache-buffering-state", MPV_FORMAT_INT64);
    // seekable 是 mpv 对「这条流能不能定位」的直接结论，直播源会是 no；
    // 拿它当一个信号，和 duration 一起判直播（见 updateLiveState）。
    observe(ObsSeekable, "seekable", MPV_FORMAT_FLAG);
    // HLS 直播通常是「seekable=1 但只能在滑动窗口里拖」，partially-seekable 就是这条信息；
    // 少了它，整个 HLS 直播会被判成点播（2026-12-20 实测：scte35 直播报 duration≈10 分钟）。
    observe(ObsPartiallySeekable, "partially-seekable", MPV_FORMAT_FLAG);
    // core-idle=true 表示 mpv 手上没有可播的东西（空态、刚失败）：这时不能停在「直播」。
    observe(ObsCoreIdle, "core-idle", MPV_FORMAT_FLAG);
    // 轨表/视频参数只用「变了」这一条低层通知（MPV_FORMAT_NONE，不带数据），
// 真值随后用 get_property_async 去取：既不用每 5ms 同步拉，也不用管节点内存归属。
    observe(ObsTrackList, "track-list", MPV_FORMAT_NONE);
    observe(ObsVideoParams, "video-params", MPV_FORMAT_NONE);
    // 音频输出时钟：只走事件推送，供定位探针异步观察音频真正恢复的时刻；
    // 绝不能在 GUI 线程同步 getProperty，核心锁被视频输出占住时会反过来拖慢定位。
    observe(ObsAudioPts, "audio-pts", MPV_FORMAT_DOUBLE);
    // 生成的纯镜像标量：属性名与格式都来自 specs/mpv-props.tsv
#define PALUNE_PROP_OBSERVE(Enum, Cap, name, type, fmt, mpvProp, cmp) \
    observe(Enum, mpvProp, fmt);
    PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_OBSERVE)
#undef PALUNE_PROP_OBSERVE
}

// 直播判定只看网络源：本地文件 duration 为 0 属于「读不出时长/文件坏了」，不是直播，
// 那种情况交给错误提示，不要把界面装扮成直播。判定本体在 LiveDetection.h，单测覆盖。
void MpvClient::updateLiveState()
{
    // 空态 / 加载失败时 mpv 会回到 core-idle，这时任何残留判断都不算直播。
    const bool live = !m_coreIdle
        && isLiveSource(isRemoteSource(m_filePath), m_seekableHint, m_duration,
                        m_partiallySeekableHint, m_durationGrowing);
    if (live == m_live)
        return;
    m_live = live;
    Log::info(QStringLiteral("直播判定：%1（seekable=%2 partially=%3 duration=%4 idle=%5）")
                  .arg(live ? QStringLiteral("直播") : QStringLiteral("点播"))
                  .arg(m_seekableHint)
                  .arg(m_partiallySeekableHint)
                  .arg(m_duration)
                  .arg(m_coreIdle));
    emit liveChanged();
}

void MpvClient::handlePropertyChange(uint64_t id, mpv_event_property *prop)
{
    if (!prop)
        return;
    // 低层通知（MPV_FORMAT_NONE）不带数据，必须在「data 为空」这条早退之前处理。
    if (id == ObsTrackList) {
        refreshTrackList();
        return;
    }
    if (id == ObsVideoParams) {
        updateVideoInfo();
        return;
    }
    // data 为空＝该属性当前不可用（例如还没打开文件时的 time-pos），按「忽略」处理，
    // 不要当成 0 写回成员变量。
    if (!prop->data)
        return;
    switch (id) {
    case ObsTimePos: {
        if (prop->format != MPV_FORMAT_DOUBLE)
            break;
        const double value = *static_cast<double *>(prop->data);
        if (!qFuzzyCompare(value + 1.0, m_position + 1.0)) {
            m_position = value;
            emit positionChanged();
        }
        // 播放中的精确 seek 以「时间真的越过落点」为完成：预览关键帧收尾的 PLAYBACK_RESTART
        // 可能比精确段早到（甚至落点在关键帧上时位置恰好等于目标），只有续播前进能证明已接上。
        if (m_seekActive && m_seekTarget >= 0.0) {
            if (qAbs(m_position - m_seekTarget) <= 0.10) {
                m_seekSawTarget = true;
            } else if (!m_paused && m_seekSawTarget && m_position > m_seekTarget + 0.005
                       && m_position < m_seekTarget + 1.0) {
                m_lastSeekExactMs = m_seekSequenceTimer.isValid()
                    ? m_seekSequenceTimer.elapsed() : -1;
                finishFinalSeek();
            }
        }
        break;
    }
    case ObsDuration: {
        if (prop->format != MPV_FORMAT_DOUBLE)
            break;
        const double value = *static_cast<double *>(prop->data);
        if (!qFuzzyCompare(value + 1.0, m_duration + 1.0)) {
            m_duration = value;
            emit durationChanged();
        }
        // 直播时移窗口（DVR）：播放中 duration 持续变长。点播的 duration 是常数，
        // 只有起播阶段会因为探测抖动变一两次，所以用 2 秒的余量 + 位置走过 3 秒来区分。
        if (isRemoteSource(m_filePath) && value > 0.0) {
            if (m_liveDurationBaseline < 0.0)
                m_liveDurationBaseline = value;
            else if (m_position > 3.0 && value > m_liveDurationBaseline + 2.0)
                m_durationGrowing = true;
        }
        // 时长是直播判定的另一半：HLS 点播会有 duration，真正的直播等到 EOF 前都报不出来。
        updateLiveState();
        break;
    }
    case ObsSeekable:
        if (prop->format != MPV_FORMAT_FLAG)
            break;
        m_seekableHint = *static_cast<int *>(prop->data) != 0 ? 1 : 0;
        updateLiveState();
        break;
    case ObsAudioPts:
        if (prop->format != MPV_FORMAT_DOUBLE)
            break;
        m_audioPts = *static_cast<double *>(prop->data);
        ++m_audioPtsChangeCount;
        m_lastAudioPtsChangeEpochMs = QDateTime::currentMSecsSinceEpoch();
        break;
    case ObsPartiallySeekable:
        if (prop->format != MPV_FORMAT_FLAG)
            break;
        m_partiallySeekableHint = *static_cast<int *>(prop->data) != 0 ? 1 : 0;
        updateLiveState();
        break;
    case ObsCoreIdle:
        if (prop->format != MPV_FORMAT_FLAG)
            break;
        m_coreIdle = *static_cast<int *>(prop->data) != 0;
        updateLiveState();
        break;
    case ObsPause: {
        if (prop->format != MPV_FORMAT_FLAG)
            break;
        const bool value = *static_cast<int *>(prop->data) != 0;
        // 拖动预览自己写 pause=1 的回执（见 beginScrub）：那是内核层的临时按住，不是用户意图，
        // 吞掉它，m_paused 与界面暂停键都不跟着变（松手后 endScrub 会把 pause 放回 0）。
        if (value && m_scrubPauseEcho > 0 && !m_paused) {
            --m_scrubPauseEcho;
            break;
        }
        if (value != m_paused) {
            m_paused = value;
            emit pausedChanged();
        }
        break;
    }
    case ObsVolume: {
        if (prop->format != MPV_FORMAT_DOUBLE)
            break;
        const double value = *static_cast<double *>(prop->data);
        if (!qFuzzyCompare(value + 1.0, m_volume + 1.0)) {
            m_volume = value;
            emit volumeChanged();
        }
        break;
    }
    case ObsMute: {
        if (prop->format != MPV_FORMAT_FLAG)
            break;
        const bool value = *static_cast<int *>(prop->data) != 0;
        // 拖动预览期间由我们自己静音，回执不写进 m_muted，界面静音图标不跟着闪。
        if (value && m_scrubMutedByUs && !m_muted)
            break;
        if (!value)
            m_scrubMutedByUs = false;
        if (value != m_muted) {
            m_muted = value;
            emit mutedChanged();
        }
        break;
    }
    case ObsEofReached:
        if (prop->format == MPV_FORMAT_FLAG)
            m_eofReached = *static_cast<int *>(prop->data) != 0;
        break;
    case ObsSpeed: {
        if (prop->format != MPV_FORMAT_DOUBLE)
            break;
        const double value = *static_cast<double *>(prop->data);
        if (!qFuzzyCompare(value + 1.0, m_speed + 1.0)) {
            m_speed = value;
            emit speedChanged();
        }
        break;
    }
    case ObsTitle: {
        if (prop->format != MPV_FORMAT_STRING)
            break;
        const char *raw = *static_cast<char **>(prop->data);
        const QString value = raw ? QString::fromUtf8(raw) : QString();
        if (value != m_title) {
            m_title = value;
            emit titleChanged();
        }
        break;
    }
    case ObsCacheBuffering:
        if (prop->format == MPV_FORMAT_FLAG) {
            const bool value = *static_cast<int *>(prop->data) != 0;
            if (value != m_cacheBuffering) {
                m_cacheBuffering = value;
                emit bufferingChanged();
            }
        }
        break;
    case ObsBufferingPercent: {
        if (prop->format != MPV_FORMAT_INT64)
            break;
        const int value = static_cast<int>(*static_cast<int64_t *>(prop->data));
        if (value != m_bufferingPercent) {
            m_bufferingPercent = value;
            emit bufferingChanged();
        }
        break;
    }
    // 生成的纯镜像标量：赋值 + 通知，没有副作用（有副作用的走上面的手写分支）
#define PALUNE_PROP_CASE(Enum, Cap, name, type, fmt, mpvProp, cmp) \
    case Enum: { \
        if (prop->format != fmt) \
            break; \
        const type value_##name = *static_cast<type *>(prop->data); \
        if (PALUNE_CMP_##cmp##_CASE(name)) { \
            m_##name = value_##name; \
            emit name##Changed(); \
        } \
        break; \
    }
    PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_CASE)
#undef PALUNE_PROP_CASE
    default:
        break;
    }
}

void MpvClient::updateProperties()
{
    // 这里只剩本地计算：属性值由观察事件推送，不再在 GUI 线程上做同步 mpv_get_property。
    // A-B 循环兜底：mpv 自己的 ab-loop 只在「自然跨过 B」时跳回，把 B 设成当前播放位置
    // 那一刻不会立刻进循环（实测写入成功、播放继续越过 B 到 20s）。轮询 5ms 按位置自己判。
    // 拖动预览期间不判：预览把位置带到 B 以外是用户的手指，不是播放越界，否则一拖就弹回 A。
    if (m_abLoopA >= 0.0 && m_abLoopB > m_abLoopA && !m_paused && !m_scrubActive
        && m_position >= m_abLoopB - 0.01) {
        seek(m_abLoopA);
    }
}

void MpvClient::refreshRuntimeStats()
{
    if (!m_initialized)
        return;
    int64_t i64 = 0;
    if (m_api->getProperty(m_mpv, "frame-drop-count", MPV_FORMAT_INT64, &i64) >= 0)
        m_frameDropCount = i64;
    if (m_api->getProperty(m_mpv, "mistimed-frame-count", MPV_FORMAT_INT64, &i64) >= 0)
        m_mistimedFrameCount = i64;
    double d = 0;
    if (m_api->getProperty(m_mpv, "audio-pts", MPV_FORMAT_DOUBLE, &d) >= 0)
        m_audioPts = d;
}

void MpvClient::refreshTrackList()
{
    // 只发请求，结果在 MPV_EVENT_GET_PROPERTY_REPLY 里解析：同步读会在 mpv 占核心锁时
    // 把 GUI 线程卡住（打开文件那 1–2 秒最明显）。
    const int rc = m_api->getPropertyAsync(m_mpv, AsyncTrackList, "track-list", MPV_FORMAT_NODE);
    if (rc < 0)
        Log::warn(QStringLiteral("track-list 请求失败（%1）").arg(m_api->errorString(rc)));
}

void MpvClient::parseTrackList(const mpv_node *node)
{
    if (!node || node->format != MPV_FORMAT_NODE_ARRAY)
        return;
    const mpv_node &root = *node;
    const int64_t count = root.u.list->num;
    // 切换音轨/字幕后有 300ms 强制窗口：轨道数不变，但 selected 标记会变。
    const bool forced =
        QDateTime::currentMSecsSinceEpoch() < m_trackRefreshUntilMs;
    if (!forced && count == m_trackCount)
        return;
    m_trackCount = count;

    QVariantList audio;
    QVariantList subtitles;
    for (int i = 0; i < node->u.list->num; ++i) {
        const mpv_node &entry = node->u.list->values[i];
        if (entry.format != MPV_FORMAT_NODE_MAP)
            continue;
        QVariantMap track;
        QString type;
        for (int j = 0; j < entry.u.list->num; ++j) {
            const QString key = QString::fromUtf8(entry.u.list->keys[j]);
            const mpv_node &value = entry.u.list->values[j];
            if (key == QLatin1String("id") && value.format == MPV_FORMAT_INT64)
                track.insert(QStringLiteral("id"), static_cast<int>(value.u.int64));
            else if (key == QLatin1String("type") && value.format == MPV_FORMAT_STRING)
                type = QString::fromUtf8(value.u.string);
            else if (key == QLatin1String("title") && value.format == MPV_FORMAT_STRING)
                track.insert(QStringLiteral("title"), QString::fromUtf8(value.u.string));
            else if (key == QLatin1String("lang") && value.format == MPV_FORMAT_STRING)
                track.insert(QStringLiteral("lang"), QString::fromUtf8(value.u.string));
            else if (key == QLatin1String("codec") && value.format == MPV_FORMAT_STRING)
                track.insert(QStringLiteral("codec"), QString::fromUtf8(value.u.string));
            else if (key == QLatin1String("selected") && value.format == MPV_FORMAT_FLAG)
                track.insert(QStringLiteral("selected"), value.u.flag != 0);
            else if (key == QLatin1String("default") && value.format == MPV_FORMAT_FLAG)
                track.insert(QStringLiteral("default"), value.u.flag != 0);
            else if (key == QLatin1String("forced") && value.format == MPV_FORMAT_FLAG)
                track.insert(QStringLiteral("forced"), value.u.flag != 0);
            else if (key == QLatin1String("external") && value.format == MPV_FORMAT_FLAG)
                track.insert(QStringLiteral("external"), value.u.flag != 0);
            else if (key == QLatin1String("external-filename") && value.format == MPV_FORMAT_STRING)
                track.insert(QStringLiteral("externalFile"), QString::fromUtf8(value.u.string));
        }
        if (track.contains(QStringLiteral("id"))) {
            track.insert(QStringLiteral("type"), type);
            if (type == QLatin1String("audio"))
                audio << track;
            else if (type == QLatin1String("sub"))
                subtitles << track;
        }
    }

    const QVariantList previousSubtitles = m_subtitleTracks;
    m_audioTracks = audio;
    m_subtitleTracks = subtitles;
    // 已经有字幕被选中（文件自带 default，或我们刚设过）就不再自动选：
    // 否则用户按 V 关掉字幕，下一轮解析又会把它打开。
    if (!m_subtitleAutoSelectDone) {
        for (const QVariant &value : subtitles) {
            if (value.toMap().value(QStringLiteral("selected")).toBool()) {
                m_subtitleAutoSelectDone = true;
                break;
            }
        }
    }

    // 用户关字幕的守护：排队中的异步 sid=1 可能后到，把字幕又打开。
    // 窗口内只要轨表显示仍有字幕被选中，就再写一次 no（最多 3 次，窗口 2.5s）。
    if (m_noSubtitleUntilMs > 0
        && QDateTime::currentMSecsSinceEpoch() < m_noSubtitleUntilMs
        && m_noSubtitleRetries < 3 && !subtitles.isEmpty()) {
        bool anySelected = false;
        for (const QVariant &value : subtitles) {
            if (value.toMap().value(QStringLiteral("selected")).toBool()) {
                anySelected = true;
                break;
            }
        }
        if (anySelected) {
            ++m_noSubtitleRetries;
            char *raw = const_cast<char *>("no");
            char *shadowRaw = raw;
            m_api->setPropertyAsync(m_mpv, 0, "sid", MPV_FORMAT_STRING, &raw);
            if (m_shadowMpv)
                m_api->setPropertyAsync(m_shadowMpv, 0, "sid", MPV_FORMAT_STRING, &shadowRaw);
            m_trackRefreshUntilMs = QDateTime::currentMSecsSinceEpoch() + 300;
            QTimer::singleShot(80, this, [this]() { refreshTrackList(); });
            Log::info(QStringLiteral("字幕关闭守护：轨表仍有选中项，重发 sid=no（第%1次）")
                          .arg(m_noSubtitleRetries));
        }
    }
    if (m_noSubtitleUntilMs > 0 && QDateTime::currentMSecsSinceEpoch() >= m_noSubtitleUntilMs) {
        m_noSubtitleUntilMs = 0;
        m_noSubtitleRetries = 0;
    }
    QElapsedTimer emitProbe;
    emitProbe.start();
    scheduleUiSignal(true);
    if (emitProbe.elapsed() > 80)
        Log::warn(QStringLiteral("轨表界面刷新耗时 %1ms").arg(emitProbe.elapsed()));

    if (subtitles != previousSubtitles && !subtitles.isEmpty()) {
        QStringList states;
        for (const QVariant &value : subtitles) {
            const QVariantMap track = value.toMap();
            states << QStringLiteral("%1:%2")
                          .arg(track.value(QStringLiteral("id")).toInt())
                          .arg(track.value(QStringLiteral("selected")).toBool() ? 1 : 0);
        }
        Log::info(QStringLiteral("轨表刷新：count=%1 字幕状态=%2 已加载=%3")
                      .arg(count)
                      .arg(states.join(QLatin1Char(',')))
                      .arg(m_pendingFile ? 0 : 1));
    }

    // 内嵌字幕若没有 default 标记，mpv 不会设 sid，用户看到「有字幕轨但没字幕」。
    // 必须等 FILE_LOADED 之后再设置：加载过程中写入的 sid 可能被文件默认值覆盖。
    // 每个文件最多尝试 3 次，用户随后按 V / Shift+V 关掉后不再被强制打开。
    // 这里用异步写：同步 set 要等 mpv 核心锁（打开文件时实测 1.6s），会冻住界面。
    if (!m_subtitleAutoSelectDone && m_autoLoadSubtitles && !m_pendingFile
        && !m_subtitleTracks.isEmpty()) {
        const int id = autoSelectSubtitleId(m_subtitleTracks);
        if (id <= 0) {
            // 已有选中轨，或没有合法 id：无需再试。
            m_subtitleAutoSelectDone = true;
        } else {
            QByteArray value = QByteArray::number(id);
            // MPV_FORMAT_STRING 的 data 是 char**（mpv 会先解引用），传 char* 会直接崩。
            char *raw = value.data();
            char *shadowRaw = value.data();
            const int rc = m_api->setPropertyAsync(m_mpv, 0, "sid", MPV_FORMAT_STRING, &raw);
            if (m_shadowMpv)
                m_api->setPropertyAsync(m_shadowMpv, 0, "sid", MPV_FORMAT_STRING, &shadowRaw);
            ++m_subtitleAutoSelectAttempts;
            if (m_subtitleAutoSelectAttempts >= 3)
                m_subtitleAutoSelectDone = true;
            if (rc < 0) {
                Log::warn(QStringLiteral("字幕自动选择请求失败：%1（%2）")
                              .arg(id).arg(m_api->errorString(rc)));
            } else {
                Log::info(QStringLiteral("字幕自动选择：轨数=%1，请求选中 id=%2")
                              .arg(m_subtitleTracks.size())
                              .arg(id));
            }
            // 写入到生效之间 selected 还没变：给一个短窗口让下一次轨表读拿到真实状态。
            m_trackRefreshUntilMs = QDateTime::currentMSecsSinceEpoch() + 300;
        }
    }
}

void MpvClient::refreshChapterList()
{
    // 同轨表：只发异步请求，节点在 GET_PROPERTY_REPLY 里解析（同步读实测 230ms）。
    const int rc = m_api->getPropertyAsync(m_mpv, AsyncChapters, "chapter-list",
                                           MPV_FORMAT_NODE);
    if (rc < 0)
        Log::warn(QStringLiteral("chapter-list 请求失败（%1）").arg(m_api->errorString(rc)));
}

void MpvClient::parseChapterList(const mpv_node *nodePtr)
{
    QVariantList chapters;
    int64_t count = 0;
    const mpv_node &nodeRef = *nodePtr;
    if (nodePtr->format == MPV_FORMAT_NODE_ARRAY) {
        count = nodeRef.u.list->num;
        for (int i = 0; i < nodeRef.u.list->num; ++i) {
            const mpv_node &entry = nodeRef.u.list->values[i];
            if (entry.format != MPV_FORMAT_NODE_MAP)
                continue;
            QVariantMap chapter;
            for (int j = 0; j < entry.u.list->num; ++j) {
                const QString key = QString::fromUtf8(entry.u.list->keys[j]);
                const mpv_node &value = entry.u.list->values[j];
                if (key == QLatin1String("title") && value.format == MPV_FORMAT_STRING)
                    chapter.insert(QStringLiteral("title"), QString::fromUtf8(value.u.string));
                else if (key == QLatin1String("time") && value.format == MPV_FORMAT_DOUBLE)
                    chapter.insert(QStringLiteral("time"), value.u.double_);
            }
            if (!chapter.contains(QStringLiteral("time")))
                continue;
            if (chapter.value(QStringLiteral("title")).toString().isEmpty())
                chapter.insert(QStringLiteral("title"),
                               QCoreApplication::translate("Palune", "章节 %1").arg(i + 1));
            chapter.insert(QStringLiteral("index"), i);
            chapters.append(chapter);
        }
    }
    if (count == m_chapterCount && chapters == m_chapters)
        return;
    m_chapterCount = count;
    m_chapters = chapters;
    emit chaptersChanged();
}

bool MpvClient::grabRawFrame(QByteArray *data, int *w, int *h, int *stride, QByteArray *pixFormat,
                             QString *error) const
{
    if (!m_initialized) {
        if (error) *error = QStringLiteral("mpv 未初始化");
        return false;
    }
    const char *args[] = {"screenshot-raw", "video", nullptr};
    mpv_node result;
    memset(&result, 0, sizeof(result));
    const int rc = m_api->commandRet(m_mpv, args, &result);
    if (rc < 0 || result.format != MPV_FORMAT_NODE_MAP) {
        if (error)
            *error = QStringLiteral("screenshot-raw 失败：%1").arg(m_api->errorString(rc));
        if (result.format != MPV_FORMAT_NONE)
            m_api->freeNodeContents(&result);
        return false;
    }

    int fw = 0;
    int fh = 0;
    int fstride = 0;
    QByteArray format;
    QByteArray pixels;
    auto *list = result.u.list;
    for (int i = 0; i < list->num; ++i) {
        const QString key = QString::fromUtf8(list->keys[i]);
        const mpv_node &value = list->values[i];
        if (key == QLatin1String("w") && value.format == MPV_FORMAT_INT64)
            fw = static_cast<int>(value.u.int64);
        else if (key == QLatin1String("h") && value.format == MPV_FORMAT_INT64)
            fh = static_cast<int>(value.u.int64);
        else if (key == QLatin1String("stride") && value.format == MPV_FORMAT_INT64)
            fstride = static_cast<int>(value.u.int64);
        else if (key == QLatin1String("format") && value.format == MPV_FORMAT_STRING)
            format = QByteArray(value.u.string);
        else if (key == QLatin1String("data") && value.format == MPV_FORMAT_BYTE_ARRAY) {
            pixels = QByteArray(reinterpret_cast<const char *>(value.u.ba->data),
                                static_cast<int>(value.u.ba->size));
        }
    }
    m_api->freeNodeContents(&result);

    if (fw <= 0 || fh <= 0 || fstride <= 0 || pixels.isEmpty()) {
        if (error)
            *error = QStringLiteral("screenshot-raw 返回空帧");
        return false;
    }
    if (data) *data = pixels;
    if (w) *w = fw;
    if (h) *h = fh;
    if (stride) *stride = fstride;
    if (pixFormat) *pixFormat = format;
    return true;
}

bool MpvClient::sampleVideoLuminance(double *mean, int *width, int *height, QString *error)
{
    QByteArray data;
    QByteArray format;
    int w = 0;
    int h = 0;
    int stride = 0;
    if (!grabRawFrame(&data, &w, &h, &stride, &format, error))
        return false;
    if (width) *width = w;
    if (height) *height = h;

    const int stepX = qMax(1, w / 64);
    const int stepY = qMax(1, h / 64);
    double sum = 0.0;
    int count = 0;
    const bool bgr = format.startsWith("bgr") || format == "bgra";
    for (int y = 0; y < h; y += stepY) {
        const uchar *row = reinterpret_cast<const uchar *>(data.constData()) + y * stride;
        for (int x = 0; x < w; x += stepX) {
            const uchar *px = row + x * 4;
            const double c0 = px[0], c1 = px[1], c2 = px[2];
            const double luma = bgr ? (0.114 * c0 + 0.587 * c1 + 0.299 * c2)
                                    : (0.299 * c0 + 0.587 * c1 + 0.114 * c2);
            sum += luma;
            ++count;
        }
    }
    if (mean) *mean = count ? sum / count : 0.0;
    return true;
}

} // namespace palune
