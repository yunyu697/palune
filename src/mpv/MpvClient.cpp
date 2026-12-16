#include "mpv/MpvClient.h"

#include "diag/Log.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include <cstring>

#if defined(Q_OS_UNIX)
#include <clocale>
#endif

extern "C" {
#include <mpv/client.h>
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
};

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
}

MpvClient::~MpvClient()
{
    m_timer.stop();
    if (m_api && m_mpv) {
        m_api->terminateDestroy(m_mpv);
        m_mpv = nullptr;
    }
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
        m_timer.start();
        Log::info(QStringLiteral("mpv 已初始化，wid=%1").arg(wid));
    }
    return true;
}

void MpvClient::applyOptions(qintptr wid)
{
    auto opt = [this](const char *k, const char *v) {
        const int rc = m_api->setOptionString(m_mpv, k, v);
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

    const QByteArray voEnv = qEnvironmentVariable("PALUNE_MPV_VO").toUtf8();
    opt("vo", voEnv.isEmpty() ? "gpu-next" : voEnv.constData());
    const QByteArray aoEnv = qEnvironmentVariable("PALUNE_MPV_AO").toUtf8();
    if (!aoEnv.isEmpty())
        opt("ao", aoEnv.constData());
#if defined(Q_OS_WIN)
    const QByteArray ctxEnv = qEnvironmentVariable("PALUNE_MPV_GPU_CONTEXT").toUtf8();
    opt("gpu-context", ctxEnv.isEmpty() ? "d3d11" : ctxEnv.constData());
    const QByteArray hwdecEnv = qEnvironmentVariable("PALUNE_MPV_HWDEC").toUtf8();
    opt("hwdec", hwdecEnv.isEmpty() ? "d3d11va" : hwdecEnv.constData());
#elif defined(Q_OS_MACOS)
    opt("hwdec", "videotoolbox");
    opt("gpu-api", "opengl");
#else
    opt("hwdec", "auto-safe");
#endif
    opt("keep-open", "yes");
    opt("idle", "yes");
    opt("osc", "no");
    opt("input-default", "no");
    opt("input-vo-keyboard", "no");
    opt("audio-display", "no");
    opt("cursor-autohide", "no");
    opt("terminal", "no");
    if (qEnvironmentVariableIsSet("PALUNE_MPV_VERBOSE"))
        opt("msg-level", "all=v");
    opt("screenshot-high-bit-depth", "yes");

    if (wid != 0 && !qEnvironmentVariableIsSet("PALUNE_MPV_NO_WID")) {
        int64_t handle = static_cast<int64_t>(wid);
        if (m_api->setOption(m_mpv, "wid", MPV_FORMAT_INT64, &handle) < 0)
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

void MpvClient::seek(double seconds)
{
    if (!m_initialized)
        return;
    const QByteArray value = QByteArray::number(seconds, 'f', 3);
    const char *args[] = {"seek", value.constData(), "absolute+exact", nullptr};
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("seek 失败：%1").arg(seconds));
}

void MpvClient::refreshFrame()
{
    if (!m_initialized || m_filePath.isEmpty())
        return;
    // 暂停态不产生新帧：窗口被其它窗口遮挡后切回焦点，DWM 会保留遮挡期间的合成结果，
    // 表现为上一个窗口的画面残留在播放器上。同位置精确 seek 会让 mpv 重新渲染当前帧，
    // 时间戳不变（不会跳帧/前进），用于激活或最小化恢复时强制重绘。
    const QByteArray value = QByteArray::number(m_position, 'f', 3);
    const char *args[] = {"seek", value.constData(), "absolute+exact", nullptr};
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("刷新帧失败（暂停态 seek %1s）").arg(m_position));
}

void MpvClient::setVolume(double volume)
{
    if (!m_initialized)
        return;
    const double v = qBound(0.0, volume, 100.0);
    if (m_api->setProperty(m_mpv, "volume", MPV_FORMAT_DOUBLE, const_cast<double *>(&v)) >= 0) {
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
        m_speed = v;
        emit speedChanged();
        Log::info(QStringLiteral("播放速度设为 %1x").arg(v));
    }
}

// A-B 循环分两步落到 mpv：起点先只存在内存里，终点到位后才把两端一起写给 mpv。
// 只设 A 就推给 mpv 会让 mpv 以为「A 已定、B 为空」并立刻从 A 跳回 A，表现为卡在起点。
void MpvClient::setAbLoopPointA(double seconds)
{
    if (!m_initialized)
        return;
    m_abLoopA = qMax(0.0, seconds);
    m_abLoopB = -1.0;
    setStringProperty("ab-loop-a", "no");
    setStringProperty("ab-loop-b", "no");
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
    m_abLoopB = b;
    emit abLoopChanged();
    Log::info(QStringLiteral("A-B 循环 %1s – %2s").arg(a, 0, 'f', 2).arg(b, 0, 'f', 2));
    return true;
}

void MpvClient::clearAbLoop()
{
    const bool had = m_abLoopA >= 0.0 || m_abLoopB >= 0.0;
    m_abLoopA = -1.0;
    m_abLoopB = -1.0;
    if (m_initialized) {
        setStringProperty("ab-loop-a", "no");
        setStringProperty("ab-loop-b", "no");
    }
    if (had)
        emit abLoopChanged();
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
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("切换音轨失败：%1").arg(id));
    else {
        // 轨道数不变时 refreshTrackList 会早退，selected 标记永远停在旧值，
        // 导致 cycleAudio 反复选中同一条。强制下一轮重读。
        m_trackCount = -1;
        m_trackRefreshUntilMs = QDateTime::currentMSecsSinceEpoch() + 300;
        Log::info(QStringLiteral("音轨切换为 %1").arg(id));
    }
}

bool MpvClient::setSubtitleTrack(int id)
{
    if (!m_initialized)
        return false;
    const QByteArray value = id < 0 ? QByteArray("no") : QByteArray::number(id);
    const char *args[] = {"set", "sid", value.constData(), nullptr};
    if (m_api->command(m_mpv, args) < 0) {
        Log::warn(QStringLiteral("切换字幕轨失败：%1").arg(id));
        return false;
    }
    m_trackCount = -1;
    // sid 应用是异步的：下一次轮询可能仍读到旧的 selected=0。留 300ms 强制重读窗口，
    // 让界面/自动选择校验拿到 mpv 的真实状态。
    m_trackRefreshUntilMs = QDateTime::currentMSecsSinceEpoch() + 300;
    Log::info(QStringLiteral("字幕轨切换为 %1").arg(id < 0 ? QStringLiteral("关闭") : QString::number(id)));
    return true;
}

bool MpvClient::setStringProperty(const char *name, const char *value)
{
    if (!m_initialized)
        return false;
    const int rc = m_api->setPropertyString(m_mpv, name, value);
    if (rc < 0) {
        Log::warn(QStringLiteral("mpv 属性写入失败：%1=%2（%3）")
                      .arg(QString::fromUtf8(name), QString::fromUtf8(value),
                           m_api->errorString(rc)));
        return false;
    }
    return true;
}

void MpvClient::setSubtitleStyle(int fontSize, const QString &color, double outline,
                                 int positionPercent, const QString &fontFamily,
                                 const QString &fontWeight, const QString &background,
                                 double shadowOffset, double lineSpacing)
{
    // mpv 的 sub-font-size 以 720p 为基准（默认 55），界面上的 15 对应约 54。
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
}

void MpvClient::setSubtitleDelayAbsolute(double seconds)
{
    if (!m_initialized)
        return;
    m_subtitleDelay = qBound(-10.0, seconds, 10.0);
    double writable = m_subtitleDelay;
    if (m_api->setProperty(m_mpv, "sub-delay", MPV_FORMAT_DOUBLE, &writable) < 0)
        Log::warn(QStringLiteral("字幕延迟设置失败：%1").arg(seconds));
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
    const QByteArray file = QFileInfo(path).absoluteFilePath().toUtf8();
    const char *args[] = {"sub-add", file.constData(), "select", nullptr};
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("外挂字幕加载失败：%1").arg(path));
    else
        Log::info(QStringLiteral("外挂字幕已加载：%1").arg(path));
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
    m_aspectRatio = mode.isEmpty() ? QStringLiteral("auto") : mode;
    emit aspectRatioChanged();
    Log::info(QStringLiteral("画面比例设为 %1").arg(m_aspectRatio));
}

QString MpvClient::screenshotFlag(bool withSubtitles)
{
    return withSubtitles ? QStringLiteral("subtitles") : QStringLiteral("video");
}

QString MpvClient::screenshotToDir(const QString &dir, bool withSubtitles)
{
    if (!m_initialized || m_filePath.isEmpty())
        return {};
    QDir target(dir.isEmpty() ? QDir::homePath() : dir);
    if (!target.exists() && !target.mkpath(QStringLiteral("."))) {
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
    const QByteArray file = path.toUtf8();
    const char *args[] = {"screenshot-to-file", file.constData(),
                          screenshotFlag(withSubtitles).toUtf8().constData(), nullptr};
    const int rc = m_api->command(m_mpv, args);
    if (rc < 0) {
        Log::warn(QStringLiteral("截图失败：%1").arg(m_api->errorString(rc)));
        return {};
    }
    Log::info(QStringLiteral("截图已保存：%1").arg(path));
    return path;
}

void MpvClient::setAudioDelay(double seconds)
{
    if (!m_initialized)
        return;
    double writable = qBound(-10.0, seconds, 10.0);
    if (m_api->setProperty(m_mpv, "audio-delay", MPV_FORMAT_DOUBLE, &writable) < 0)
        Log::warn(QStringLiteral("音频延迟设置失败：%1").arg(seconds));
}

void MpvClient::setAudioGain(double db)
{
    if (!m_initialized)
        return;
    double writable = qBound(-20.0, db, 20.0);
    if (m_api->setProperty(m_mpv, "volume-gain", MPV_FORMAT_DOUBLE, &writable) < 0)
        Log::warn(QStringLiteral("音频增益设置失败：%1").arg(db));
}

void MpvClient::setAudioChannels(const QString &channels)
{
    const QByteArray value = channels == QLatin1String("stereo") ? QByteArray("stereo")
        : (channels == QLatin1String("5.1") ? QByteArray("5.1") : QByteArray("auto"));
    setStringProperty("audio-channels", value.constData());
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
    // 自动：Windows 上仍是 d3d11va；显式 off 关闭硬解。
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
}

void MpvClient::setToneMapping(bool enabled, int targetPeakNits)
{
    setStringProperty("tone-mapping", enabled ? "bt.2390" : "auto");
    if (!m_initialized)
        return;
    int64_t peak = qBound(200, targetPeakNits, 2000);
    if (m_api->setProperty(m_mpv, "target-peak", MPV_FORMAT_INT64, &peak) < 0)
        Log::warn(QStringLiteral("目标峰值亮度设置失败：%1").arg(peak));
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
    if (m_api->setPropertyString(m_mpv, "scale", algorithm.toUtf8().constData()) < 0)
        Log::warn(QStringLiteral("缩放算法设置失败：%1").arg(algorithm));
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
    if (m_api->command(m_mpv, args) < 0)
        Log::warn(QStringLiteral("设置循环播放失败"));
}

void MpvClient::poll()
{
    if (!m_initialized)
        return;
    handleEvents();
    updateProperties();
    // 技术信息按时间节流（0.5s），而不是按 poll 次数：高码率 4K 解码时 poll 频率
    // 会明显下降，按次数计数会让编码/解码/HDR 信息 5–10 秒才刷新一次，短片一直空白。
    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (nowMs - m_lastVideoInfoMs >= 500) {
        m_lastVideoInfoMs = nowMs;
        updateVideoInfo();
    }
    refreshTrackList();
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
    emit videoInfoChanged();
}

void MpvClient::updateVideoInfo()
{
    auto stringProperty = [this](const char *name) {
        char *raw = m_api->getPropertyString(m_mpv, name);
        if (!raw)
            return QString();
        const QString value = QString::fromUtf8(raw);
        m_api->freeString(raw);
        return value;
    };

    const QString codec = stringProperty("video-codec");
    const QString hwdecCurrent = stringProperty("hwdec-current");
    const QString primaries = stringProperty("video-params/primaries");
    const QString gamma = stringProperty("video-params/gamma");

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

    double fps = 0.0;
    if (m_api->getProperty(m_mpv, "container-fps", MPV_FORMAT_DOUBLE, &fps) < 0
        && m_api->getProperty(m_mpv, "estimated-vf-fps", MPV_FORMAT_DOUBLE, &fps) < 0) {
        fps = 0.0;
    }
    double bitrate = 0.0;
    if (m_api->getProperty(m_mpv, "video-bitrate", MPV_FORMAT_DOUBLE, &bitrate) < 0)
        bitrate = 0.0;
    if (bitrate <= 0.0) {
        // 部分容器不提供 video-bitrate：用文件大小 / 时长折算整体码率（含音轨）。
        int64_t fileSize = 0;
        double duration = 0.0;
        if (m_api->getProperty(m_mpv, "file-size", MPV_FORMAT_INT64, &fileSize) >= 0
            && m_api->getProperty(m_mpv, "duration", MPV_FORMAT_DOUBLE, &duration) >= 0
            && duration > 0.0) {
            bitrate = static_cast<double>(fileSize) * 8.0 / duration;
        }
    }

    if (codec == m_videoCodec && hwdecCurrent == m_hwdec && hdr == m_hdrMode
        && qFuzzyCompare(fps + 1.0, m_videoFps + 1.0)
        && qFuzzyCompare(bitrate + 1.0, m_videoBitrate + 1.0)) {
        return;
    }
    m_videoCodec = codec;
    m_hwdec = hwdecCurrent;
    m_hdrMode = hdr;
    m_videoFps = fps;
    m_videoBitrate = bitrate;
    emit videoInfoChanged();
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
            m_trackRefreshUntilMs = 0;
            m_pendingFile = true;
            // 换片必须收掉上一部片的 A-B：mpv 的端点跨文件保留，留着会静默循环到别的片子上。
            clearAbLoop();
            Log::info(QStringLiteral("mpv START_FILE（第 %1 次）").arg(m_startFileCount));
            emit playbackEventsChanged();
            break;
        case MPV_EVENT_FILE_LOADED:
            m_pendingFile = false;
            refreshChapterList();
            // 加载完成时轨道/sid 才最终确定：强制重读轨表，自动选择在本轮之后执行。
            m_trackCount = -1;
            Log::info(QStringLiteral("mpv FILE_LOADED"));
            emit fileLoaded();
            break;
        case MPV_EVENT_END_FILE: {
            ++m_endFileCount;
            m_pendingFile = false;
            m_trackRefreshUntilMs = 0;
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
        case MPV_EVENT_VIDEO_RECONFIG:
            ++m_videoReconfigCount;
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

void MpvClient::updateProperties()
{
    double d = 0;
    if (m_api->getProperty(m_mpv, "time-pos", MPV_FORMAT_DOUBLE, &d) >= 0) {
        if (!qFuzzyCompare(d + 1.0, m_position + 1.0)) {
            m_position = d;
            emit positionChanged();
        }
    }
    // A-B 循环兜底：mpv 自己的 ab-loop 只在「自然跨过 B」时跳回，把 B 设成当前播放位置
    // 那一刻不会立刻进循环（实测写入成功、播放继续越过 B 到 20s）。轮询 5ms，按位置自己判，
    // 边界误差远小于 1 帧（25fps = 40ms）。
    if (m_abLoopA >= 0.0 && m_abLoopB > m_abLoopA && !m_paused
        && m_position >= m_abLoopB - 0.01) {
        seek(m_abLoopA);
    }
    if (m_api->getProperty(m_mpv, "duration", MPV_FORMAT_DOUBLE, &d) >= 0) {
        if (!qFuzzyCompare(d + 1.0, m_duration + 1.0)) {
            m_duration = d;
            emit durationChanged();
        }
    }
    int flag = 0;
    if (m_api->getProperty(m_mpv, "pause", MPV_FORMAT_FLAG, &flag) >= 0) {
        const bool p = flag != 0;
        if (p != m_paused) {
            m_paused = p;
            emit pausedChanged();
        }
    }
    if (m_api->getProperty(m_mpv, "volume", MPV_FORMAT_DOUBLE, &d) >= 0) {
        if (!qFuzzyCompare(d + 1.0, m_volume + 1.0)) {
            m_volume = d;
            emit volumeChanged();
        }
    }
    if (m_api->getProperty(m_mpv, "mute", MPV_FORMAT_FLAG, &flag) >= 0) {
        const bool muted = flag != 0;
        if (muted != m_muted) {
            m_muted = muted;
            emit mutedChanged();
        }
    }
    if (m_api->getProperty(m_mpv, "eof-reached", MPV_FORMAT_FLAG, &flag) >= 0)
        m_eofReached = flag != 0;

    int64_t i64 = 0;
    if (m_api->getProperty(m_mpv, "frame-drop-count", MPV_FORMAT_INT64, &i64) >= 0)
        m_frameDropCount = i64;
    if (m_api->getProperty(m_mpv, "mistimed-frame-count", MPV_FORMAT_INT64, &i64) >= 0)
        m_mistimedFrameCount = i64;

    if (m_api->getProperty(m_mpv, "speed", MPV_FORMAT_DOUBLE, &d) >= 0
        && !qFuzzyCompare(d + 1.0, m_speed + 1.0)) {
        m_speed = d;
        emit speedChanged();
    }
    if (m_api->getProperty(m_mpv, "audio-pts", MPV_FORMAT_DOUBLE, &d) >= 0)
        m_audioPts = d;

    char *title = m_api->getPropertyString(m_mpv, "media-title");
    if (title) {
        const QString t = QString::fromUtf8(title);
        m_api->freeString(title);
        if (t != m_title) {
            m_title = t;
            emit titleChanged();
        }
    }
}

void MpvClient::refreshTrackList()
{
    int64_t count = 0;
    if (m_api->getProperty(m_mpv, "track-list/count", MPV_FORMAT_INT64, &count) < 0) {
        Log::warn(QStringLiteral("track-list/count 读取失败"));
        return;
    }
    // 切换音轨/字幕后有 300ms 强制窗口：轨道数不变，但 selected 标记会变。
    const bool forced =
        QDateTime::currentMSecsSinceEpoch() < m_trackRefreshUntilMs;
    if (!forced && count == m_trackCount)
        return;

    mpv_node node;
    memset(&node, 0, sizeof(node));
    if (m_api->getProperty(m_mpv, "track-list", MPV_FORMAT_NODE, &node) < 0) {
        // 不缓存 count：读失败时下一轮还要重试，否则 count 相同会永久早退。
        Log::warn(QStringLiteral("track-list 读取失败（count=%1）").arg(count));
        return;
    }
    if (node.format != MPV_FORMAT_NODE_ARRAY) {
        m_api->freeNodeContents(&node);
        return;
    }
    m_trackCount = count;

    QVariantList audio;
    QVariantList subtitles;
    for (int i = 0; i < node.u.list->num; ++i) {
        const mpv_node &entry = node.u.list->values[i];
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
    m_api->freeNodeContents(&node);

    const QVariantList previousSubtitles = m_subtitleTracks;
    m_audioTracks = audio;
    m_subtitleTracks = subtitles;
    emit tracksChanged();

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
    if (!m_subtitleAutoSelectDone && m_autoLoadSubtitles && !m_pendingFile
        && !m_subtitleTracks.isEmpty()) {
        const int id = autoSelectSubtitleId(m_subtitleTracks);
        if (id <= 0) {
            // 已有选中轨，或没有合法 id：无需再试。
            m_subtitleAutoSelectDone = true;
        } else if (setSubtitleTrack(id)) {
            m_subtitleAutoSelectDone = true;
            m_subtitleAutoSelectAttempts = 0;
            Log::info(QStringLiteral("字幕自动选择：轨数=%1，选中 id=%2")
                          .arg(m_subtitleTracks.size())
                          .arg(id));
        } else {
            ++m_subtitleAutoSelectAttempts;
            if (m_subtitleAutoSelectAttempts >= 3) {
                m_subtitleAutoSelectDone = true;
                Log::warn(QStringLiteral("字幕自动选择放弃：连续 3 次设置 sid 失败"));
            } else {
                // 失败后不改变轨道数：给 100ms 重试窗口，否则 refreshTrackList 会早退。
                m_trackRefreshUntilMs = QDateTime::currentMSecsSinceEpoch() + 100;
            }
        }
    }
}

void MpvClient::refreshChapterList()
{
    mpv_node node;
    memset(&node, 0, sizeof(node));
    QVariantList chapters;
    int64_t count = 0;
    if (m_api->getProperty(m_mpv, "chapter-list", MPV_FORMAT_NODE, &node) >= 0
        && node.format == MPV_FORMAT_NODE_ARRAY) {
        count = node.u.list->num;
        for (int i = 0; i < node.u.list->num; ++i) {
            const mpv_node &entry = node.u.list->values[i];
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
    if (node.format != MPV_FORMAT_NONE)
        m_api->freeNodeContents(&node);
    if (count == m_chapterCount && chapters == m_chapters)
        return;
    m_chapterCount = count;
    m_chapters = chapters;
    emit chaptersChanged();
}

bool MpvClient::sampleVideoLuminance(double *mean, int *width, int *height, QString *error)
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

    int w = 0, h = 0, stride = 0;
    QByteArray format;
    QByteArray data;
    auto *list = result.u.list;
    for (int i = 0; i < list->num; ++i) {
        const QString key = QString::fromUtf8(list->keys[i]);
        const mpv_node &value = list->values[i];
        if (key == QLatin1String("w") && value.format == MPV_FORMAT_INT64)
            w = static_cast<int>(value.u.int64);
        else if (key == QLatin1String("h") && value.format == MPV_FORMAT_INT64)
            h = static_cast<int>(value.u.int64);
        else if (key == QLatin1String("stride") && value.format == MPV_FORMAT_INT64)
            stride = static_cast<int>(value.u.int64);
        else if (key == QLatin1String("format") && value.format == MPV_FORMAT_STRING)
            format = QByteArray(value.u.string);
        else if (key == QLatin1String("data") && value.format == MPV_FORMAT_BYTE_ARRAY) {
            data = QByteArray(reinterpret_cast<const char *>(value.u.ba->data),
                              static_cast<int>(value.u.ba->size));
        }
    }
    m_api->freeNodeContents(&result);

    if (w <= 0 || h <= 0 || stride <= 0 || data.isEmpty()) {
        if (error) *error = QStringLiteral("screenshot-raw 返回空帧");
        return false;
    }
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
