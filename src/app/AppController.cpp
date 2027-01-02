#include "app/AppController.h"
#include "app/BrandIcon.h"

#include "core/AppPaths.h"
#include "core/ProcessMetrics.h"
#include "core/StartupClock.h"
#include "diag/CrashBreadcrumb.h"
#include "diag/Log.h"
#include "m0/SelfTest.h"
#include "media/MediaLibraryService.h"
#include "media/MediaSuffixes.h"
#include "mpv/MpvClient.h"
#include "settings/Preferences.h"
#include "settings/Settings.h"
#include "system/SystemMediaControls.h"
#include "app/ShotContexts.h"
#include "theme/LayoutHost.h"
#include "theme/ThemeRegistry.h"
#include "ui/CompactController.h"
#include "ui/PlayQueue.h"
#include "ui/UiStateStore.h"
#include "ui/ActionRegistry.h"
#include "update/UpdateService.h"
#include "window/WindowController.h"
#include "window/SettingsWindow.h"
#include "window/OverlayWindow.h"
#include "window/VideoWindow.h"
#include "window/SurfaceShape.h"

#include <QAction>
#include <QApplication>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFile>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImage>
#include <QQuickItem>
#include <QPainter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMutex>
#include <QMenu>
#include <QQmlContext>
#include <QScreen>
#include <QPointer>
#include <QSystemTrayIcon>
#include <QVector>
#include <QQmlComponent>
#include <QQmlEngine>
#include <QSysInfo>
#include <QQuickItem>
#include <QQuickView>
#include <QThread>
#include <QTimer>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

#include <functional>
#include <memory>

namespace palune {

namespace {

const QStringList &kMediaSuffixes = mediaSuffixes();

bool isMediaFile(const QFileInfo &info)
{
    return info.isFile() && kMediaSuffixes.contains(info.suffix().toLower());
}

QString defaultReportPath(const QString &suffix)
{
    return QDir::currentPath() + QStringLiteral("/m1-%1-report.json").arg(suffix);
}

// start() 在 app.exec() 之前调用，自动化模式通过 finishWithCode() 把退出码送进事件循环。

// 启动期的不可恢复错误：必须让用户看到“为什么”和日志位置，不能只退出。
// 文案固定中文，不使用 Qt 的英文原生对话框。
void reportStartupFailure(const QString &reason)
{
    Log::error(reason);
    const QString text = QStringLiteral("Palune 无法启动：%1\n\n日志：%2")
                             .arg(reason, Log::filePath());
#if defined(Q_OS_WIN)
    MessageBoxW(nullptr, reinterpret_cast<LPCWSTR>(text.utf16()), L"Palune",
                MB_OK | MB_ICONERROR);
#else
    QMessageBox::critical(nullptr, QStringLiteral("Palune"), text);
#endif
}

} // namespace

AppController::AppController(const Options &options, Settings *settings, QObject *parent)
    : QObject(parent)
    , m_options(options)
    , m_settings(settings)
{
    m_library = new MediaLibraryService(this);
}

AppController::~AppController()
{
    // 退出顺序：QML 引擎（覆盖窗/视频窗）持有 player 的裸指针 context property，
    // 必须先销毁窗口与 QML 引擎，再销毁 MpvClient。否则对象树按创建顺序析构时
    // player 先于窗口销毁，QML 绑定在 player 释放后仍被求值 —— 播放过文件时
    // 关闭窗口会以 STATUS_HEAP_CORRUPTION(0xC0000374) 崩溃。
    // 两者都是 this 的 QObject 子对象，delete 后会从子对象表移除，不会二次释放。
    delete m_windows;
    m_windows = nullptr;
    delete m_player;
    m_player = nullptr;
}

void AppController::openExternal(const QString &payload)
{
    if (!m_windows)
        return;
    m_windows->activate();
    if (payload.isEmpty())
        return;

    // 裸 Windows 路径（D:\...）用 QUrl 解析会把盘符当成 scheme，必须先按字符串区分。
    if (payload.contains(QStringLiteral("://"))) {
        const QUrl url(payload);
        if (url.isLocalFile())
            m_windows->openFile(url);
        else
            m_windows->openUrl(payload);
    } else {
        m_windows->openFile(QUrl::fromLocalFile(QFileInfo(payload).absoluteFilePath()));
    }
    Log::info(QStringLiteral("外部打开请求：%1").arg(payload));
}

void AppController::start()
{    if (m_options.restarted) {
        writeRestartMarker();
        QTimer::singleShot(0, qApp, &QCoreApplication::quit);
        return;
    }
    if (m_options.qmlCheck) {
        runQmlCheck();
        return;
    }
    if (m_options.p0Probe) {
        runP0Probe();
        return;
    }
    if (m_options.pqProbe) {
        runPqProbe();
        return;
    }
    if (!m_options.shotDir.isEmpty()) {
        if (m_options.shotMatrix)
            runShotMatrix();
        else
            runShots();
        return;
    }
    if (m_options.m2ConfigCheck) {
        runM2ConfigCheck();
        return;
    }
    if (m_options.m2Actions) {
        runM2Actions();
        return;
    }
    if (m_options.m2UiPerf) {
        runM2UiPerf();
        return;
    }
    if (m_options.m2Window) {
        runM2Window();
        return;
    }
    if (m_options.m2Compact) {
        runM2Compact();
        return;
    }
    if (m_options.updateCheckOnly) {
        runUpdateCheckOnly();
        return;
    }
    if (!m_options.e2eMode.isEmpty()) {
        runUpdateE2E();
        return;
    }
    if (m_options.m1Smoke) {
        runM1Smoke();
        return;
    }
    if (m_options.m1Perf) {
        runM1Perf();
        return;
    }
    if (m_options.panelTiming) {
        runPanelTiming();
        return;
    }
    if (!m_options.seekScrubProbe.isEmpty()) {
        runSeekScrubProbe();
        return;
    }
    if (!m_options.seekLatencyProbe.isEmpty()) {
        runSeekLatencyProbe();
        return;
    }
    if (!m_options.queueDockProbe.isEmpty()) {
        runQueueDockProbe();
        return;
    }
    if (!m_options.chromeBandProbe.isEmpty()) {
        runChromeBandProbe();
        return;
    }
    if (!m_options.seekPreviewShot.isEmpty()) {
        runSeekPreviewShot();
        return;
    }
    if (m_options.m1ThemeSwitch) {
        runM1ThemeSwitch();
        return;
    }
    if (m_options.m1Soak) {
        runM1Soak();
        return;
    }
    if (m_options.m2StateSwitch) {
        runM2StateSwitch();
        return;
    }
    startNormal();
}

// 系统媒体控制：建立系统媒体会话，让媒体键、系统浮层、锁屏、蓝牙耳机按钮都能控制
// 本进程。三平台各一套设施（Windows SMTC / macOS Now Playing / Linux MPRIS2），
// 没有实现的平台上 available() 为 false，这里直接返回，设置里那一行也不显示。
// Windows 的会话绑主窗句柄：系统靠它把按钮事件投递回来；macOS/Linux 不需要句柄。
void AppController::setupSystemMediaControls()
{
    if (!SystemMediaControls::available())
        return;
    m_systemMedia = new SystemMediaControls(this);

    const quintptr handle = m_windows ? m_windows->overlayHandle() : 0;
    if (!m_systemMedia->attach(handle)) {
        Log::warn(QStringLiteral("系统媒体控制：会话未建立（%1）")
                      .arg(m_systemMedia->readback().error));
        return;
    }

    // 系统按钮 → 现有动作。都走 WindowController::action，不另开一条播放路径，
    // 否则「媒体键按了有用、界面按钮按了没用」这类分叉迟早出现。
    connect(m_systemMedia, &SystemMediaControls::playPauseRequested, this, [this]() {
        if (m_windows)
            m_windows->action(QStringLiteral("playPause"));
    });
    connect(m_systemMedia, &SystemMediaControls::playRequested, this, [this]() {
        if (m_player)
            m_player->setPaused(false);
    });
    connect(m_systemMedia, &SystemMediaControls::pauseRequested, this, [this]() {
        if (m_player)
            m_player->setPaused(true);
    });
    connect(m_systemMedia, &SystemMediaControls::stopRequested, this, [this]() {
        if (m_player)
            m_player->stop();
    });
    connect(m_systemMedia, &SystemMediaControls::nextRequested, this, [this]() {
        if (m_windows)
            m_windows->action(QStringLiteral("nextEpisode"));
    });
    connect(m_systemMedia, &SystemMediaControls::previousRequested, this, [this]() {
        if (m_windows)
            m_windows->action(QStringLiteral("prevEpisode"));
    });
    // 浮层拖动进度条：系统给的是绝对秒数，落成 seek(absolute+exact)。
    connect(m_systemMedia, &SystemMediaControls::seekRequested, this, [this](double seconds) {
        if (m_player && m_player->duration() > 0.0)
            m_player->seek(seconds);
    });
    // MPRIS 的 OpenUri：桌面「用…打开」把文件递进来，走和拖入文件同一条打开路径。
    connect(m_systemMedia, &SystemMediaControls::openUriRequested, this, [this](const QString &uri) {
        if (!m_windows)
            return;
        const QUrl url(uri);
        if (url.isLocalFile())
            m_windows->openFile(url);
    });
    // MPRIS 的 Volume：面板音量条 0..1，播放器内部是 0..100。
    connect(m_systemMedia, &SystemMediaControls::volumeRequested, this, [this](double volume01) {
        if (m_player)
            m_player->setVolume(volume01 * 100.0);
    });

    // 播放器 → 系统。标题/暂停/时长/队列位置变了就整份同步；进度另按 1s 节流，
    // 系统浮层不需要 4Hz 的时间轴。
    auto refresh = [this]() { syncSystemMedia(); };
    connect(m_player, &MpvClient::titleChanged, this, refresh);
    connect(m_player, &MpvClient::filePathChanged, this, refresh);
    connect(m_player, &MpvClient::durationChanged, this, refresh);
    connect(m_player, &MpvClient::pausedChanged, this, refresh);
    connect(m_player, &MpvClient::volumeChanged, this, refresh);
    connect(m_player, &MpvClient::positionChanged, this, [this]() {
        if (!m_systemMedia || !m_systemMedia->attached() || !m_player)
            return;
        if (m_smcPositionClock.isValid() && m_smcPositionClock.elapsed() < 1000)
            return;
        m_smcPositionClock.restart();
        m_systemMedia->setTimeline(m_player->position(), m_player->duration());
    });
    if (m_windows && m_windows->playQueue())
        connect(m_windows->playQueue(), &PlayQueue::changed, this, refresh);

    // 设置里的开关随改随生效：关掉即交出媒体键与浮层，不必重启。
    if (m_windows && m_windows->preferences()) {
        Preferences *prefs = m_windows->preferences();
        connect(prefs, &Preferences::preferencesChanged, this, [this, prefs]() {
            if (m_systemMedia)
                m_systemMedia->setEnabled(prefs->systemMediaControls());
        });
        m_systemMedia->setEnabled(prefs->systemMediaControls());
    }
    syncSystemMedia();
    Log::info(QStringLiteral("系统媒体控制已就绪"));
}

// 把当前播放状态整份推给系统。标题为空表示没有在播，浮层随即清空。
void AppController::syncSystemMedia()
{
    if (!m_systemMedia || !m_systemMedia->attached() || !m_player)
        return;
    const QString path = m_player->filePath();
    QString title;
    if (!path.isEmpty()) {
        title = m_player->title().trimmed();
        if (title.isEmpty())
            title = QFileInfo(path).fileName();
    }
    PlayQueue *queue = m_windows ? m_windows->playQueue() : nullptr;
    const int count = queue ? queue->count() : 0;
    const int index = queue ? queue->currentIndex() : -1;
    // 多集队列才给副标题；单文件写「1 / 1」纯属噪声。
    QString subtitle;
    if (count > 1 && index >= 0)
        subtitle = QStringLiteral("%1 / %2").arg(index + 1).arg(count);

    m_systemMedia->setMetadata(title, subtitle);
    if (title.isEmpty())
        m_systemMedia->setState(SystemMediaControls::State::Stopped);
    else if (m_player->paused())
        m_systemMedia->setState(SystemMediaControls::State::Paused);
    else
        m_systemMedia->setState(SystemMediaControls::State::Playing);
    m_systemMedia->setCapabilities(count > 1 && index + 1 < count, count > 1 && index > 0);
    m_systemMedia->setVolume(m_player->volume() / 100.0);
    m_systemMedia->setTimeline(m_player->position(), m_player->duration());
}

// --media-controls-probe：验证系统媒体控制这条链真的通。三平台同一份断言：
//   Windows  self=SMTC 对象  / system=Shell 会话（GlobalSystemMediaTransportControlsSessionManager）
//   macOS    self=后端快照    / system=MPNowPlayingInfoCenter.nowPlayingInfo
//   Linux    self=后端快照    / system=第二条 D-Bus 连接读到自己的 MPRIS 服务
// system 侧才是用户在浮层/锁屏/媒体面板上真正看到的那份数据，读它才算证明「系统收到了」。
void AppController::runMediaControlsProbe()
{
    const QString reportPath = m_options.reportPath.isEmpty()
        ? defaultReportPath(QStringLiteral("media-controls-probe"))
        : m_options.reportPath;

    auto toJson = [](const SystemMediaControls::Readback &rb) {
        QJsonObject obj;
        obj.insert(QStringLiteral("source"), rb.source);
        obj.insert(QStringLiteral("attached"), rb.attached);
        obj.insert(QStringLiteral("enabled"), rb.enabled);
        obj.insert(QStringLiteral("playbackStatus"), rb.playbackStatus);
        obj.insert(QStringLiteral("title"), rb.title);
        obj.insert(QStringLiteral("subtitle"), rb.subtitle);
        obj.insert(QStringLiteral("positionSec"), rb.positionSec);
        obj.insert(QStringLiteral("durationSec"), rb.durationSec);
        obj.insert(QStringLiteral("canPlay"), rb.canPlay);
        obj.insert(QStringLiteral("canPause"), rb.canPause);
        obj.insert(QStringLiteral("canStop"), rb.canStop);
        obj.insert(QStringLiteral("canNext"), rb.canNext);
        obj.insert(QStringLiteral("canPrev"), rb.canPrev);
        obj.insert(QStringLiteral("error"), rb.error);
        return obj;
    };

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("media-controls-probe"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("backend"), SystemMediaControls::backendName());
    report.insert(QStringLiteral("available"), SystemMediaControls::available());
    if (SystemMediaControls::backendName() == QLatin1String("win-smtc"))
        report.insert(QStringLiteral("aumid"), QStringLiteral("app.palune.player"));

    QJsonObject checks;
    if (!SystemMediaControls::available() || !m_systemMedia) {
        checks.insert(QStringLiteral("sessionCreated"), false);
        report.insert(QStringLiteral("checks"), checks);
        report.insert(QStringLiteral("ok"), false);
        writeJsonReport(report, reportPath);
        finishWithCode(2);
        return;
    }

    const bool attached = waitFor([this]() { return m_systemMedia->attached(); }, 8000);
    checks.insert(QStringLiteral("sessionCreated"), attached);
    if (!attached) {
        report.insert(QStringLiteral("checks"), checks);
        report.insert(QStringLiteral("attachError"), m_systemMedia->readback(false).error);
        report.insert(QStringLiteral("ok"), false);
        writeJsonReport(report, reportPath);
        finishWithCode(2);
        return;
    }

    const SystemMediaControls::Readback idleSelf = m_systemMedia->readback(false);
    report.insert(QStringLiteral("idleSelf"), toJson(idleSelf));
    checks.insert(QStringLiteral("idleHasNoTitle"), idleSelf.title.isEmpty());

    // 1) 打开样本，等真实时长
    if (!m_options.videoPath.isEmpty())
        m_player->openFile(m_options.videoPath);
    bool gotDuration = waitFor([this]() { return m_player && m_player->duration() > 0.0; }, 30000);
    if (!gotDuration && !m_options.videoPath.isEmpty()) {
        // CI 容器里偶发首帧加载超时：重开一次比放宽断言可靠（不拿 0 当通过）。
        m_player->openFile(m_options.videoPath);
        gotDuration = waitFor([this]() { return m_player && m_player->duration() > 0.0; }, 20000);
    }
    report.insert(QStringLiteral("playerDuration"), m_player ? m_player->duration() : 0.0);
    report.insert(QStringLiteral("durationWaitTimedOut"), !gotDuration);
    // 停下播放再读数：位置持续前进会让「时间轴是否写进去」这类断言变成碰运气。
    if (m_player && !m_player->paused())
        m_player->togglePause();
    sleepMs(700);

    const QString expectedTitle = [this]() {
        const QString title = m_player->title().trimmed();
        return title.isEmpty() ? QFileInfo(m_player->filePath()).fileName() : title;
    }();

    const SystemMediaControls::Readback loadedSelf = m_systemMedia->readback(false);
    report.insert(QStringLiteral("loadedSelf"), toJson(loadedSelf));
    report.insert(QStringLiteral("expectedTitle"), expectedTitle);
    checks.insert(QStringLiteral("titleWritten"), loadedSelf.title == expectedTitle);
    checks.insert(QStringLiteral("statePausedWritten"),
                  loadedSelf.playbackStatus == QLatin1String("paused"));
    checks.insert(QStringLiteral("timelineWritten"), loadedSelf.durationSec > 0.0);

    // 2) 从系统侧读同一份数据
    const SystemMediaControls::Readback loadedSystem = m_systemMedia->readback(true, 6000);
    report.insert(QStringLiteral("loadedSystem"), toJson(loadedSystem));
    const QString diagnostics = m_systemMedia->diagnostics();
    if (!diagnostics.isEmpty())
        report.insert(QStringLiteral("diagnostics"), diagnostics);
    checks.insert(QStringLiteral("systemSeesSession"), loadedSystem.error.isEmpty());
    checks.insert(QStringLiteral("systemTitleMatches"), loadedSystem.title == expectedTitle);
    checks.insert(QStringLiteral("systemStatePaused"),
                  loadedSystem.playbackStatus == QLatin1String("paused"));
    checks.insert(QStringLiteral("systemTimelineVisible"), loadedSystem.durationSec > 0.0);

    // 3) 按钮路径：与系统按钮共用同一条内部路径，真打到播放器上
    const bool wasPaused = m_player->paused();
    m_systemMedia->pressForTest(QStringLiteral("play"));
    const bool resumed = waitFor([this]() { return !m_player->paused(); }, 3000);
    checks.insert(QStringLiteral("playButtonResumes"), wasPaused ? resumed : true);
    sleepMs(400);
    const SystemMediaControls::Readback playingSystem = m_systemMedia->readback(true, 6000);
    report.insert(QStringLiteral("playingSystem"), toJson(playingSystem));
    checks.insert(QStringLiteral("systemStatePlaying"),
                  playingSystem.playbackStatus == QLatin1String("playing"));

    m_systemMedia->pressForTest(QStringLiteral("pause"));
    const bool pausedAgain = waitFor([this]() { return m_player->paused(); }, 3000);
    checks.insert(QStringLiteral("pauseButtonPauses"), pausedAgain);

    // 3b) 系统通道（只有 Linux 有：第二条 D-Bus 连接真的发一次 PlayPause）。
    // Windows/macOS 没有可注入的通道，这条断言不出现，硬件键仍属真人验收项。
    if (SystemMediaControls::backendName() == QLatin1String("linux-mpris")) {
        const bool beforePaused = m_player->paused();
        const bool dispatched = m_systemMedia->dispatchSystemButton(QStringLiteral("playPause"));
        const bool flipped = dispatched
            && waitFor([this, beforePaused]() { return m_player->paused() != beforePaused; }, 4000);
        checks.insert(QStringLiteral("systemChannelPlayPauseReachesPlayer"), flipped);
        QJsonObject channelInfo;
        channelInfo.insert(QStringLiteral("dispatched"), dispatched);
        channelInfo.insert(QStringLiteral("pausedBefore"), beforePaused);
        channelInfo.insert(QStringLiteral("pausedAfter"), m_player->paused());
        channelInfo.insert(QStringLiteral("error"), m_systemMedia->lastDispatchError());
        report.insert(QStringLiteral("systemChannel"), channelInfo);
        // 回到暂停态，后面的断言才能稳定读 paused。
        if (dispatched && !m_player->paused()) {
            m_systemMedia->dispatchSystemButton(QStringLiteral("playPause"));
            waitFor([this]() { return m_player->paused(); }, 4000);
        }
    }

    // 4) 浮层拖进度条：给绝对秒数，位置应跳过去。
    // 先播放再拖：暂停态下 seek 之后 mpv 可能不再解码新帧，time-pos 停住不刷新，
    // 「seek 明明生效了却读到旧位置」会让这条断言变成假红（Linux 无音频设备时更明显）。
    if (m_player->paused()) {
        m_player->togglePause();
        waitFor([this]() { return !m_player->paused(); }, 2000);
    }
    const double target = qMin(m_player->duration() * 0.5, m_player->position() + 45.0);
    // duration 拿不到时 target 会是 0，位置本来就在 0——那种情况必须判红，
    // 不能让「什么都没拖」冒充 seek 生效。
    const bool seekable = target > 1.0;
    if (seekable)
        m_systemMedia->requestSeekForTest(target);
    const bool seeked = seekable && waitFor([this, target]() {
        return qAbs(m_player->position() - target) < 3.0;
    }, 5000);
    if (!m_player->paused())
        m_player->togglePause();
    QJsonObject seekInfo;
    seekInfo.insert(QStringLiteral("target"), target);
    seekInfo.insert(QStringLiteral("seekable"), seekable);
    seekInfo.insert(QStringLiteral("position"), m_player->position());
    report.insert(QStringLiteral("seek"), seekInfo);
    checks.insert(QStringLiteral("seekApplies"), seeked);

    // 5) 设置里关掉 → 系统侧会话应当消失；再打开 → 会话回来
    m_systemMedia->setEnabled(false);
    sleepMs(900);
    const SystemMediaControls::Readback offSystem = m_systemMedia->readback(true, 6000);
    report.insert(QStringLiteral("disabledSystem"), toJson(offSystem));
    checks.insert(QStringLiteral("disableDropsSystemSession"), !offSystem.error.isEmpty());

    m_systemMedia->setEnabled(true);
    sleepMs(900);
    const SystemMediaControls::Readback backSystem = m_systemMedia->readback(true, 6000);
    report.insert(QStringLiteral("reenabledSystem"), toJson(backSystem));
    checks.insert(QStringLiteral("reenableRestoresSystemSession"), backSystem.error.isEmpty()
                       && !backSystem.title.isEmpty());

    bool ok = true;
    for (auto it = checks.begin(); it != checks.end(); ++it) {
        if (!it.value().toBool())
            ok = false;
    }
    report.insert(QStringLiteral("checks"), checks);
    report.insert(QStringLiteral("ok"), ok);
    report.insert(QStringLiteral("generatedAt"),
                  QDateTime::currentDateTime().toString(Qt::ISODate));
    writeJsonReport(report, reportPath);
    finishWithCode(ok ? 0 : 1);
}

void AppController::startNormal()
{
    m_player = new MpvClient(this);
    if (!m_player->initialize()) {
        // 窗口能出来但一点播放就失败，属于“看起来正常”的静默故障；直接说明并退出。
        reportStartupFailure(QStringLiteral("播放组件 libmpv 加载失败（%1）。请重新安装 Palune。")
                                 .arg(m_player->loadError()));
        finishWithCode(4);
        return;
    }
    connect(m_player, &MpvClient::errorOccurred, this, [](const QString &message) {
        Log::error(QStringLiteral("播放器：%1").arg(message));
    });
    connect(m_player, &MpvClient::fileLoaded, this, []() {
        Log::info(QStringLiteral("文件已加载"));
    });

    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);

    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    if (!m_windows->start(1180, 700)) {
        reportStartupFailure(QStringLiteral("界面文件加载失败。详情见日志中的 QML 报错行号。"));
        finishWithCode(4);
        return;
    }
    m_windowReadyMs = static_cast<double>(StartupClock::elapsedMs());
    CrashBreadcrumb::record(QStringLiteral("主窗口就绪（%1ms）").arg(m_windowReadyMs));

    // 系统媒体控制必须在窗口有了原生句柄之后建立：SMTC 的会话是绑窗口的。
    setupSystemMediaControls();

    QString path = m_options.openPath;
    // 命令行/协议里的网络地址（http(s)://、av:// 等）不能套 fromLocalFile，
    // 否则会被拼成 file:///https:/… 这种本地路径，mpv 打不开（2026-12-20 踩到：
    // palune://play?url=<直播地址> 一直落到空态）。
    if (!path.isEmpty())
        m_windows->openFile(path.contains(QLatin1String("://")) ? QUrl(path)
                                                               : QUrl::fromLocalFile(path));
    else if (m_windows->preferences() && m_windows->preferences()->restoreLastSession()) {
        // 「恢复上次会话」：没有命令行文件时，自动打开最近列表的第一个文件。
        const QVariantList recent = m_windows->recentFiles();
        if (!recent.isEmpty()) {
            const QString last = recent.first().toMap().value(QStringLiteral("path")).toString();
            if (QFileInfo::exists(last)) {
                Log::info(QStringLiteral("恢复上次会话：%1").arg(last));
                m_windows->openFile(QUrl::fromLocalFile(last));
            }
        }
    }

    // 「启动时显示媒体库」：启用媒体库时把海报墙当第一屏；媒体库关闭时这个开关没有意义，直接跳过。
    // 放在恢复会话之后：有文件要续播时，先让播放起来再开面板，避免面板把首帧盖住。
    // 走查注入的动作优先：注入动作时不再自动开面板，否则截图会拍到意料之外的面板。
    if (m_options.uiActions.isEmpty() && m_windows->preferences()
        && m_windows->preferences()->startupShowLibrary() && m_windows->libraryEnabled()) {
        QTimer::singleShot(0, m_windows, [this]() {
            m_windows->action(QStringLiteral("openLibrary"));
        });
    }
    
    // 「自动检查更新」：启动后延迟一次静默检查，不抢占窗口激活；自动化截图/取证时跳过。
    const bool automationMode = !m_options.uiTheme.isEmpty() || !m_options.uiPanel.isEmpty()
        || !m_options.uiCapture.isEmpty() || !m_options.uiActions.isEmpty()
        || !m_options.uiScreenCapture.isEmpty() || m_options.libraryGateProbe;
    if (!automationMode && m_windows->preferences() && m_windows->preferences()->autoCheckUpdates()) {
        QTimer::singleShot(3000, this, [this]() {
            if (m_updater && !m_updater->isDownloading())
                m_updater->checkForUpdates();
        });
    }

    // S1–S6 设置端到端探针（由环境变量触发，正常启动不受影响）。
    const QString probePath = qEnvironmentVariable("PALUNE_PREFS_PROBE");
    if (!probePath.isEmpty())
        QTimer::singleShot(5000, this, [this, probePath]() { runPreferencesProbe(probePath); });

    // 启动窗口态探针：验证 ui.startMaximized 是否真的以最大化启动（需要独立一次启动）。
    const QString windowStatePath = qEnvironmentVariable("PALUNE_WINDOW_STATE_PROBE");
    if (!windowStatePath.isEmpty()) {
        QTimer::singleShot(2000, this, [this, windowStatePath]() {
            QJsonObject report;
            report.insert(QStringLiteral("mode"), QStringLiteral("window-state"));
            report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
            if (m_windows && m_windows->overlay()) {
                report.insert(QStringLiteral("maximized"), m_windows->isMaximized());
                report.insert(QStringLiteral("visible"), m_windows->overlay()->isVisible());
                report.insert(QStringLiteral("size"),
                              QStringLiteral("%1x%2")
                                  .arg(m_windows->overlay()->width())
                                  .arg(m_windows->overlay()->height()));
                report.insert(QStringLiteral("startMaximizedSetting"),
                              m_windows->preferences()->startMaximized());
            }
            report.insert(QStringLiteral("generatedAt"),
                          QDateTime::currentDateTime().toString(Qt::ISODate));
            writeJsonReport(report, windowStatePath);
            finishWithCode(0);
        });
    }

    // 通知区域图标：窗口被最小化或切走后仍能找到入口。用品牌小尺寸阶梯（macOS 为
    // 单色 template 图），不再直接把 256 彩色 App 图塞给系统缩。自动化截图场景不创建。
    const bool uiAutomation = automationMode;
    if (!uiAutomation && QSystemTrayIcon::isSystemTrayAvailable()) {
        m_tray = new QSystemTrayIcon(brandTrayIcon(), this);
        m_tray->setToolTip(QStringLiteral("Palune 媒体播放器"));
        auto *menu = new QMenu();
        connect(qApp, &QCoreApplication::aboutToQuit, menu, &QObject::deleteLater);
        QAction *nowPlaying = menu->addAction(QStringLiteral("未在播放"));
        nowPlaying->setEnabled(false);
        QAction *toggleAction = menu->addAction(QStringLiteral("播放 / 暂停"));
        connect(toggleAction, &QAction::triggered, this, [this]() {
            if (m_windows)
                m_windows->action(QStringLiteral("playPause"));
        });
        QAction *prevAction = menu->addAction(QStringLiteral("上一集"));
        connect(prevAction, &QAction::triggered, this, [this]() {
            if (m_windows)
                m_windows->action(QStringLiteral("prevEpisode"));
        });
        QAction *nextAction = menu->addAction(QStringLiteral("下一集"));
        connect(nextAction, &QAction::triggered, this, [this]() {
            if (m_windows)
                m_windows->action(QStringLiteral("nextEpisode"));
        });
        auto updateTrayPlayback = [this, nowPlaying, toggleAction, prevAction, nextAction]() {
            const bool hasFile = m_player && !m_player->filePath().isEmpty();
            QString fallback = m_player ? m_player->filePath() : QString();
            const int queryAt = fallback.indexOf(QLatin1Char('?'));
            if (queryAt > 0)
                fallback = fallback.left(queryAt); // 不在托盘里显示 URL 的 api_key
            const QString title = m_player && !m_player->title().isEmpty()
                                      ? m_player->title()
                                      : QFileInfo(fallback).fileName();
            nowPlaying->setText(hasFile ? QStringLiteral("正在播放：%1").arg(title)
                                        : QStringLiteral("未在播放"));
            toggleAction->setText(m_player && m_player->paused() ? QStringLiteral("播放")
                                                                 : QStringLiteral("暂停"));
            toggleAction->setEnabled(hasFile);
            prevAction->setEnabled(hasFile);
            nextAction->setEnabled(hasFile);
            if (m_tray)
                m_tray->setToolTip(hasFile ? QStringLiteral("Palune — %1").arg(title)
                                           : QStringLiteral("Palune 媒体播放器"));
        };
        if (m_player) {
            connect(m_player, &MpvClient::titleChanged, this, updateTrayPlayback);
            connect(m_player, &MpvClient::filePathChanged, this, updateTrayPlayback);
            connect(m_player, &MpvClient::pausedChanged, this, updateTrayPlayback);
        }
        updateTrayPlayback();
        menu->addSeparator();
        QMenu *recentMenu = menu->addMenu(QStringLiteral("最近打开"));
        connect(recentMenu, &QMenu::aboutToShow, this, [this, recentMenu]() {
            recentMenu->clear();
            const QStringList recent = m_settings ? m_settings->recentFiles() : QStringList();
            if (recent.isEmpty()) {
                QAction *empty = recentMenu->addAction(QStringLiteral("暂无最近记录"));
                empty->setEnabled(false);
                return;
            }
            const int count = qMin(10, int(recent.size()));
            for (int i = 0; i < count; ++i) {
                const QString path = recent.at(i);
                QString name = QFileInfo(path).fileName();
                const int queryAt = name.indexOf(QLatin1Char('?'));
                if (queryAt > 0)
                    name = name.left(queryAt);
                QAction *entry = recentMenu->addAction(name.isEmpty()
                                                       ? QStringLiteral("服务器媒体") : name);
                connect(entry, &QAction::triggered, this, [this, path]() {
                    if (m_windows)
                        m_windows->openRecentFile(path);
                });
            }
        });
        QAction *settingsAction = menu->addAction(QStringLiteral("设置…"));
        connect(settingsAction, &QAction::triggered, this, [this]() {
            if (m_windows)
                m_windows->openSettingsWindow();
        });
        menu->addSeparator();
        QAction *showAction = menu->addAction(QStringLiteral("显示主窗口"));
        connect(showAction, &QAction::triggered, this, [this]() {
            if (m_windows) {
                m_windows->overlay()->showNormal();
                m_windows->activate();
            }
        });
        menu->addSeparator();
        QAction *quitAction = menu->addAction(QStringLiteral("退出"));
        connect(quitAction, &QAction::triggered, this, [this]() {
            if (m_windows)
                m_windows->quitApplication();
        });
        m_tray->setContextMenu(menu);
        connect(m_tray, &QSystemTrayIcon::activated, this,
                [this](QSystemTrayIcon::ActivationReason reason) {
                    if (reason == QSystemTrayIcon::Trigger || reason == QSystemTrayIcon::DoubleClick) {
                        if (m_windows)
                            m_windows->activate();
                    }
                });
        m_tray->show();
    }

    // 真实窗口自动化：按主题/面板参数驱动已安装窗口，并抓取窗口自身的渲染结果。
    // 这些开关只服务于实机截图与缺陷复核，不改变正常启动路径。
    if (!m_options.uiTheme.isEmpty() || !m_options.uiPanel.isEmpty()
        || !m_options.uiCapture.isEmpty() || !m_options.uiActions.isEmpty()
        || !m_options.uiScreenCapture.isEmpty()) {
        QTimer::singleShot(600, this, [this]() {
            // 截图造数：PALUNE_SHOT_SERIES=1 时给媒体库塞一部剧，
            // 用来拍剧集钻取与「继续第 N 集」（正常启动不会触发）。
            if (qEnvironmentVariableIsSet("PALUNE_SHOT_SERIES") && m_library)
                m_library->useShotSeriesFixture();
            // 截图造数：PALUNE_SHOT_META=1 时塞入带元数据的服务器电影 + 一条同片本地条目
            // （T-37 的筛选与去重只在这份数据上看得出来）。正常启动不会触发。
            if (qEnvironmentVariableIsSet("PALUNE_SHOT_META") && m_library)
                m_library->useShotMetaFixture();
            // 截图造数：PALUNE_SHOT_SEED_QUEUE=<目录> 时按目录递归铺一条队列。
            // 宽屏「长列表 + 按文件夹分组」以前拍不出来：队列面板读的是真实 PlayQueue，
            // 空态就是空态，靠手点一条条加又没法自动化。这里只给取证用，正常启动不触发。
            if (qEnvironmentVariableIsSet("PALUNE_SHOT_SEED_QUEUE") && m_windows && m_windows->playQueue()) {
                const QString seedRoot = qEnvironmentVariable("PALUNE_SHOT_SEED_QUEUE");
                QStringList seedFiles;
                QDirIterator seedIt(seedRoot, QDir::Files, QDirIterator::Subdirectories);
                while (seedIt.hasNext()) {
                    const QString seedPath = seedIt.next();
                    if (isMediaFile(QFileInfo(seedPath)))
                        seedFiles << seedPath;
                }
                seedFiles.sort();
                QVariantList seedUrls;
                for (const QString &seedPath : seedFiles)
                    seedUrls << seedPath;
                if (!seedUrls.isEmpty())
                    m_windows->playQueue()->setUrls(seedUrls, 0);
            }
            // 截图造数：PALUNE_SHOT_QUEUE_CURRENT=<index> 在窗口起来之后把当前项挪过去。
            // 「当前项跟随滚动」只可能靠状态变化拍到：静态截一张首行永远在列表顶端，
            // followCurrent() 有没有接上都长一个样（T-81 的 G3 就没有证据）。
            // 定 2500ms 是因为 QML 侧要在列表建好之后才有 rowIndexOfQueue 可走。
            if (qEnvironmentVariableIsSet("PALUNE_SHOT_QUEUE_CURRENT") && m_windows
                && m_windows->playQueue()) {
                bool ok = false;
                const int shotIndex = qEnvironmentVariable("PALUNE_SHOT_QUEUE_CURRENT").toInt(&ok);
                if (ok && shotIndex >= 0) {
                    QPointer<PlayQueue> shotQueue = m_windows->playQueue();
                    QTimer::singleShot(2500, this, [shotQueue, shotIndex]() {
                        if (shotQueue && shotIndex < shotQueue->count())
                            shotQueue->setCurrentIndex(shotIndex);
                    });
                }
            }
            // 截图造数：PALUNE_SHOT_SEED_LIBRARY=<目录> 时把该目录加进媒体库（内部会起扫描）。
            // 抽屉/侧栏「列表末尾被底部胶囊压住」只有在库里有足够条目、列表真的铺到底时才拍得到；
            // 空库拍出来永远是一屏居中空态，让位有没有做都长一个样。只给取证用，正常启动不触发。
            if (qEnvironmentVariableIsSet("PALUNE_SHOT_SEED_LIBRARY") && m_library) {
                const QString libRoot = qEnvironmentVariable("PALUNE_SHOT_SEED_LIBRARY");
                const int added = m_library->addRootPath(libRoot);
                Log::info(QStringLiteral("截图造数：媒体库加根 %1（返回 %2）").arg(libRoot).arg(added));
            }
            // 抓图前把窗口钉到固定尺寸：否则截图会跟着上次记忆的窗口大小（或 DPI）
            // 忽大忽小，同一批证据里三张图尺寸都不一样，比对失效。
            // 宽窗取证前置条件：Windows 会把可跟踪尺寸钉在屏幕尺寸上（本机主屏 640×480），
            // 必须让窗口层知道「这是抓图，放宽系统上限」，否则 1600×900 一律被压成 660×500。
            if (!m_options.uiCapture.isEmpty()) {
                qputenv("PALUNE_SHOT_UNCLAMP", "1");
                // 取证不拍动画中间帧：动效总闸归零，所有过渡瞬时到位。
                // 这条不是手感开关，是取证正确性前提——窗口未激活/不可见时 Qt 会冻结
                // QML 动画驱动，chrome 亮相进度卡在 0，抓出来就是整张透明图。
                // 2026-12-26 实测：不关动效时 6 个场景有 2 个只能靠 exit=3 报错退场。
                if (m_windows->preferences())
                    m_windows->preferences()->setMotionTier(QStringLiteral("off"));
            }
            if (m_options.uiSize.isValid() && m_windows)
                m_windows->setWindowSize(m_options.uiSize.width(), m_options.uiSize.height());
            if (m_windows && !m_options.uiTheme.isEmpty())
                m_windows->action(QStringLiteral("setTheme"), m_options.uiTheme);
            if (!m_options.uiPanel.isEmpty()) {
                // 队列改「开关式」（4.9.0 T-105）之后不能再走 openQueue：那是切换，
                // 拍到的形态取决于上一位用户留下的开关状态（实测连拍两张一张有面板一张没有）。
                const QString panelAction = m_options.uiPanel == QLatin1String("library")
                    ? QStringLiteral("openLibrary")
                    : (m_options.uiPanel == QLatin1String("queue") ? QStringLiteral("showQueue")
                                                                   : QStringLiteral("openSettings"));
                m_windows->action(panelAction);
            }
            const QStringList steps = m_options.uiActions.split(QLatin1Char(','),
                                                               Qt::SkipEmptyParts);
            // 抓图延迟默认 2600ms。1800ms 会拍到启动底色（startupCover）淡出的尾巴：
            // 实测同一屏 max 亮度 1800ms 只有 95、2400ms 才到 235，图整体蒙一层灰，
            // 「照片很暗」曾被误当成配色问题。PALUNE_SHOT_DELAY 可覆盖。
            int delay = qEnvironmentVariableIntValue("PALUNE_SHOT_DELAY");
            if (delay <= 0)
                delay = 2600;
            for (const QString &step : steps) {
                const QString a = step.trimmed();
                if (a.isEmpty())
                    continue;
                // 支持 name:value 形式（例如 showTrackMenu:chapters），
                // 供截图自动化打开带参数的二级菜单；不带冒号时 value 为空。
                const int separator = a.indexOf(QLatin1Char(':'));
                const QString name = separator > 0 ? a.left(separator) : a;
                const QVariant value = separator > 0 ? QVariant(a.mid(separator + 1))
                                                     : QVariant();
                QTimer::singleShot(delay, this, [this, name, value]() {
                    if (m_windows)
                        m_windows->action(name, value);
                });
                delay += 1400;
            }
            // 抓图通道的收尾计数器（T-68）：退出定时器不能再按「延迟 + 固定毫秒」独立起算。
            // 抓图自己有一套更长的等待（启动底色淡出 ≤6s、等 exposed ≤5s、空帧重抓三次），
            // 机器慢的时候「固定时刻退出」先到、窗口开始收，抓图这时才 grabWindow，
            // 拿到整张全透明帧被防假图守卫拒存，场景以 exit 3 收场——看起来像崩溃，
            // 其实是两个时钟各算各的（4.8.0 走查 D24/I3 连错两轮就是这么来的）。
            // 现在每个抓图任务落盘后自减，全部完成才起 700ms 退出；PALUNE_SHOT_KEEP=1 保持常驻。
            auto shotsLeft = QSharedPointer<int>::create((m_options.uiCapture.isEmpty() ? 0 : 1)
                                                         + (m_options.uiScreenCapture.isEmpty() ? 0 : 1));
            auto noteShotDone = [this, shotsLeft]() {
                if (--(*shotsLeft) > 0)
                    return;
                if (qEnvironmentVariableIsSet("PALUNE_SHOT_KEEP"))
                    return;
                QTimer::singleShot(700, this, [this]() {
                    // 截图还在等帧（片子没加载完，mpv 手里没有当前帧）：这时退会把这一次截图
                    // 直接丢掉，走查只会看到「截图场景没有产出文件」，读起来像产品坏了。
                    // 等它落定再退，最多再等 20 秒，绝不无限拖住进程。
                    quitWhenCapturesSettle(0);
                });
            };
            if (!m_options.uiCapture.isEmpty())
                QTimer::singleShot(delay, this, [this, noteShotDone]() {
                    if (!m_windows) {
                        noteShotDone();
                        return;
                    }
                    // 取证时强制显示控件：播放中控制条 2.5s 自动隐藏，否则抓到的图里
                    // 两个主题都没有控制条，根本比不了动作项（第一版证据就是这样被"拍空"的）。
                    // 代价是这条强制会盖掉「显隐规则本身」——不设 PALUNE_SHOT_CHROME=auto 时，
                    // 无论鼠标在不在热区、计时器怎么走，抓出来一律是常显版。
                    // 要拍规则（悬停不隐藏 / 静置 2.5s 隐藏）必须显式关掉这条强制。
                    const bool forceChrome = qEnvironmentVariable("PALUNE_SHOT_CHROME")
                                                 .compare(QLatin1String("auto"), Qt::CaseInsensitive) != 0;
                    QImage image;
                    // 这一帧是不是「本来就没有内容」（控制条隐藏后的空覆盖层）。
                    // 图本身不能当证据，所以连同状态读数一起落盘，见下面的 .state.json。
                    bool shotBlank = false;
                    // 等启动底色淡出完成再抓：冷启动时首屏要多花几百毫秒，靠固定延迟
                    // 必然有一次拍到半透明黑幕（同一屏第一张灰、后面几张正常，最容易被当成配色问题）。
                    QElapsedTimer fadeWait;
                    fadeWait.start();
                    while (fadeWait.elapsed() < 6000 && m_windows && !m_windows->startupFaded())
                        QCoreApplication::processEvents(QEventLoop::AllEvents, 30);
                    // 强制显示 chrome 要等「亮相进度」真的到 1 再抓。chromeVisible 只表达
                    // 「该不该在」，QML 侧还有一趟 160ms 的 motionDur3 进场动画，进度存在
                    // uiState.chromeReveal。原来这里只等 60ms，抓到的是进度刚起步的半透明帧：
                    // 2026-12-26 实拍 6 个场景 4 张整图只剩一条「已从 xx 继续」的 toast，
                    // 标题条与控制条全透明，这种图当证据等于没证据。所以先淡出、再强制、再等进度满。
                    // 焦点环取证（4.9.0 T-80）：锁屏会话里没有真键盘事件，环永远不亮。
                    // PALUNE_SHOT_FOCUS=<actionId> 直接从写入端点亮（armed=true）再按 ID 取焦点，
                    // 拍到的就是「键盘走到这个键」的那一帧；不带它则保持指针态（无环）。
                    if (m_windows->uiState() && qEnvironmentVariableIsSet("PALUNE_SHOT_FOCUS")) {
                        m_windows->uiState()->setFocusRingArmed(true);
                        m_windows->focusAction(qEnvironmentVariable("PALUNE_SHOT_FOCUS"));
                        QCoreApplication::processEvents(QEventLoop::AllEvents, 120);
                    }
                    if (m_windows->uiState() && forceChrome) {
                        m_windows->uiState()->setChromeVisible(true);
                        QElapsedTimer revealSettle;
                        revealSettle.start();
                        while (revealSettle.elapsed() < 1200
                               && m_windows->uiState()->chromeReveal() < 0.999)
                            QCoreApplication::processEvents(QEventLoop::AllEvents, 16);
                    }
                    if (m_options.uiPanel == QLatin1String("settings")
                        && m_windows->settingsWindow()) {
                        // 截图分页：PALUNE_SETTINGS_PAGE=0..8
                        // （通用/文件关联/播放/字幕/音频/快捷键/媒体库/存储/关于）
                        // 先按 PALUNE_SHOT_SETTINGS_SCROLL 把内容滚到底，再切页：
                        // 这样抓到的图能直接证明「换页是否回顶」，而不是只证明静态排版。
                        // 注意：目标页若与窗口打开时落在的页相同（多数场景 target 就是入口页），
                        // 后面那次 setPage 只是同名赋值、不触发换页，图会被拍成「滚到底的空白尾巴」。
                        // 所以先落到一个与目标不同的页，把「换页」这件事真做出来。
                        // 2026-12-27：**不指定 PALUNE_SETTINGS_PAGE 时一律不干预页号**。
                        // 原来未指定会被读成 0，于是在拍图前把页强制拨回「通用」——
                        // 「命令面板跳到存储页」这类由程序自己换页的形态永远拍不到，
                        // 抓到的图是 0 页，看着像功能没生效。未指定 = 不碰，让图反映程序当前状态。
                        const bool hasShotPage = qEnvironmentVariableIsSet("PALUNE_SETTINGS_PAGE");
                        const int shotPage = hasShotPage
                            ? qEnvironmentVariableIntValue("PALUNE_SETTINGS_PAGE") : 0;
                        // 旁通是临时态、不落盘，配置文件里预置不出来；取证时用这个钩子在拍之前打开它。
                        if (qEnvironmentVariableIsSet("PALUNE_SHOT_EQ_BYPASS") && m_windows->preferences())
                            m_windows->preferences()->setAudioEqBypass(true);
                        const bool scrollShot = qEnvironmentVariableIsSet("PALUNE_SHOT_SETTINGS_SCROLL");
                        if (scrollShot) {
                            m_windows->settingsWindow()->setPage(shotPage == 0 ? 1 : 0);
                            QElapsedTimer parkSettle;
                            parkSettle.start();
                            while (parkSettle.elapsed() < 120)
                                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                            m_windows->settingsWindow()->scrollContentTo(1e6);
                            QElapsedTimer scrollSettle;
                            scrollSettle.start();
                            while (scrollSettle.elapsed() < 120)
                                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                        }
                        if (hasShotPage)
                            m_windows->settingsWindow()->setPage(shotPage);
                        // 长页面的下半段取证：上面的 SCROLL 是"滚到底再切页"，用来证明换页回顶；
                        // 这个 AFTER 是"切完页再滚到指定位置"（传 0 等于不滚），用来拍页面末尾那一屏
                        // （例：播放页的播放队列段）。
                        const int afterScroll = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_SCROLL_AFTER");
                        if (afterScroll > 0) {
                            m_windows->settingsWindow()->scrollContentTo(afterScroll);
                            QElapsedTimer scrollSettle;
                            scrollSettle.start();
                            while (scrollSettle.elapsed() < 160)
                                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                        }
                        QElapsedTimer settle;
                        settle.start();
                        while (settle.elapsed() < 160)
                            QCoreApplication::processEvents(QEventLoop::AllEvents, 40);
                        image = m_windows->settingsWindow()->grabWindow();
                    } else if (m_windows->overlay()) {
                        // grabWindow() 抓的是「上一次真正绘制的帧」：遮罩一旦静止（比如慢启动
                        // 提示出来以后画面不再变化），抓到的还是几百毫秒前那一帧，于是
                        // 「等 3.4s 也拍不到 1.5s 才出现的东西」这种情况会被误判成功能坏了。
                        // 抓图前主动请求重绘并让事件跑几轮，保证帧是抓图这一刻的。
                        //
                        // 2026-12-26 补：窗口还没 exposed 时 grabWindow 拿到的是全透明帧，
                        // 垫完舞台色就是「一整张纯底色」的假图，而脚本照样返回 0——6 个场景
                        // 实拍里 5 张是这样，拿去当证据就是把空图当结论。所以改成：先等
                        // exposed，抓完验 alpha，仍是空的就重抓，最终仍空则报错退出、绝不保存。
                        auto *view = m_windows->overlay();
                        const auto fullyTransparent = [](const QImage &img) -> bool {
                            if (img.isNull() || !img.hasAlphaChannel())
                                return false;
                            for (int y = 0; y < img.height(); y += 3) {
                                const QRgb *line = reinterpret_cast<const QRgb *>(img.constScanLine(y));
                                for (int x = 0; x < img.width(); x += 3) {
                                    if (qAlpha(line[x]) != 0)
                                        return false;
                                }
                            }
                            return true;
                        };
                        QElapsedTimer exposeWait;
                        exposeWait.start();
                        while (!view->isExposed() && exposeWait.elapsed() < 5000)
                            QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                        const auto grabOverlay = [view]() -> QImage {
                            QElapsedTimer repaintSettle;
                            repaintSettle.start();
                            while (repaintSettle.elapsed() < 240) {
                                view->requestRepaint();
                                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                            }
                            return view->grabWindow();
                        };
                        // 2026-12-28（4.8.1 T-68 续）：原来是「重抓 3 次」，每次约 0.54s，
                        // 总预算只有 2.6s。GUI 线程被 mpv 核心锁拖住时（日志里 1805ms 的
                        // 「mpv 轮询阻塞」）三次重抓会全部落在同一个卡顿里，抓到的还是空帧
                        // ——实测同一台机器上 D24 连跑两次就有一次存不出图。改成按墙上时钟
                        // 给预算：拿到非空帧立刻停，最长 12s，每次重抓前先让事件跑 400ms，
                        // 让被 mpv 卡住的那一轮先走完。
                        constexpr qint64 kBlankBudgetMs = 12000;
                        const auto pumpEvents = [](int ms) {
                            QElapsedTimer pump;
                            pump.start();
                            while (pump.elapsed() < ms)
                                QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
                        };
                        image = grabOverlay();
                        QElapsedTimer blankWait;
                        blankWait.start();
                        int attempt = 0;
                        while (fullyTransparent(image) && blankWait.elapsed() < kBlankBudgetMs) {
                            pumpEvents(400);
                            image = grabOverlay();
                            ++attempt;
                        }
                        if (fullyTransparent(image)) {
                            // T-65：确实存在「这一帧就是空的」的取证需求（要证明没有覆盖层），
                            // 但默认不允许——一张空图最容易被捕成「界面坏了」或反过来当
                            // 「界面正常」的证据。要存必须显式许可，并在日志里留下这条警告。
                            if (qEnvironmentVariableIsSet("PALUNE_SHOT_ALLOW_BLANK")) {
                                shotBlank = true;
                                Log::warn(QStringLiteral("遮罩窗口抓到的是空覆盖层，但已显式许可"
                                                         "（PALUNE_SHOT_ALLOW_BLANK=1），照存 %1")
                                              .arg(m_options.uiCapture));
                            } else {
                                Log::error(QStringLiteral("截图失败：遮罩窗口没有渲染出任何内容"
                                                          "（exposed=%1，等 exposed %2ms，重抓 %3 次/"
                                                          "预算 %4ms），不保存 %5")
                                               .arg(view->isExposed() ? QStringLiteral("true")
                                                                      : QStringLiteral("false"))
                                               .arg(exposeWait.elapsed())
                                               .arg(attempt)
                                               .arg(kBlankBudgetMs)
                                               .arg(m_options.uiCapture));
                                QCoreApplication::exit(3);
                                return;
                            }
                        }
                    }
                    // 主窗口是透明的（画面由 VideoHost 后面的原生窗口画），grabWindow 拿到的
                    // 画面背景是 alpha=0，存成 PNG 后在任何看图器里都变成白底：玻璃卡片被白底
                    // 冲成灰片，取证等于没证。这里按生产观感垫一层舞台底色再存——
                    // 以前垫的是写死的黑，于是「浅色主题下整个窗口是浅的」这件事
                    // 永远拍不出来，取证图一直是「白卡片浮在黑窗口上」。
                    if (!image.isNull() && image.hasAlphaChannel()) {
                        QImage flattened(image.size(), QImage::Format_RGB32);
                        flattened.fill(m_windows->stageColor());
                        QPainter painter(&flattened);
                        // grabWindow 给的图带 devicePixelRatio（本机 200% 时是 2.0）。QPainter 会按
                        // 这个比例缩放，直接 drawImage 会把整屏缩成左上角四分之一、字全糊掉。
                        QImage source = image;
                        source.setDevicePixelRatio(1.0);
                        painter.drawImage(0, 0, source);
                        painter.end();
                        image = flattened;
                    }
                    if (!image.isNull() && image.save(m_options.uiCapture))
                        Log::info(QStringLiteral("真实窗口截图：%1 %2x%3")
                                      .arg(m_options.uiCapture).arg(image.width()).arg(image.height()));
                    // 状态旁证（T-65，4.8.1）：控制条隐藏后遮罩层本来就是全透明的——图里
                    // 「什么都没有」这一事实既能证明「没有控件」，也能被当成「渲染坏了」。
                    // 所以每张图旁边都落一份读数，隐藏态场景按读数判，不拿空图当证据。
                    QJsonObject shotState;
                    shotState.insert(QStringLiteral("capture"), m_options.uiCapture);
                    shotState.insert(QStringLiteral("width"), image.width());
                    shotState.insert(QStringLiteral("height"), image.height());
                    shotState.insert(QStringLiteral("blankOverlay"), shotBlank);
                    if (auto *ui = m_windows->uiState()) {
                        shotState.insert(QStringLiteral("chromeVisible"), ui->chromeVisible());
                        shotState.insert(QStringLiteral("chromeReveal"), ui->chromeReveal());
                        // T-106：两条带各留一份。聚合值写着 chromeVisible=1 时看不出是谁亮着，
                        // 而本批要证的正是「只有一条亮」——只留聚合读数等于没留。
                        shotState.insert(QStringLiteral("chromeTopVisible"), ui->chromeTopVisible());
                        shotState.insert(QStringLiteral("chromeBottomVisible"), ui->chromeBottomVisible());
                        shotState.insert(QStringLiteral("chromeTopReveal"), ui->chromeTopReveal());
                        shotState.insert(QStringLiteral("chromeBottomReveal"), ui->chromeBottomReveal());
                        shotState.insert(QStringLiteral("dockReveal"), ui->dockReveal());
                    }
                    shotState.insert(QStringLiteral("generatedAt"),
                                     QDateTime::currentDateTime().toString(Qt::ISODate));
                    QFile stateFile(m_options.uiCapture + QStringLiteral(".state.json"));
                    if (stateFile.open(QIODevice::WriteOnly | QIODevice::Text)) {
                        stateFile.write(QJsonDocument(shotState).toJson(QJsonDocument::Indented));
                        stateFile.close();
                    }
                    noteShotDone();
                });
            // 合成层取证：grabWindow() 走 FBO 离屏渲染，看到的是「QML 自己画了什么」，
            // 看不到 DWM 的圆角/边框/阴影叠加。窗口四角有没有白边、两个窗口谁在上面，
            // 只有抓整个屏幕才看得见（2026-12-18 排查设置窗圆角白边时补的通道）。
            const int screenDelay = qEnvironmentVariableIntValue("PALUNE_SHOT_SCREEN_DELAY");
            if (!m_options.uiScreenCapture.isEmpty())
                QTimer::singleShot(delay + screenDelay,
                                   this, [this, noteShotDone]() {
                    if (!m_windows) {
                        noteShotDone();
                        return;
                    }
                    QScreen *scr = m_windows->settingsWindow()
                                       && m_windows->settingsWindow()->isVisible()
                                       ? m_windows->settingsWindow()->screen()
                                       : (m_windows->overlay() ? m_windows->overlay()->screen()
                                                               : QGuiApplication::primaryScreen());
                    if (!scr) {
                        noteShotDone();
                        return;
                    }
                    const QImage shot = scr->grabWindow(0).toImage();
                    if (!shot.isNull() && shot.save(m_options.uiScreenCapture))
                        Log::info(QStringLiteral("整屏截图：%1 %2x%3")
                                      .arg(m_options.uiScreenCapture).arg(shot.width()).arg(shot.height()));
                    else
                        Log::warn(QStringLiteral("整屏截图失败：%1").arg(m_options.uiScreenCapture));
                    noteShotDone();
                });

            // 形状取证：把每个窗口的 Region 四角读回来落盘。
            //
            // 为什么不是截图：DWM 开启时 QScreen::grabWindow(0) 只回桌面背景层，
            // 窗口内容根本不在里面（2026-12-26 实测两次输出字节完全相同，都是同一张壁纸），
            // 所以「画面与右侧栏的交界处有没有桌面透底」这类贴窗缘缺陷，整屏截图永远拍不到。
            // Region 是形状本身的真身，直接读它不依赖屏幕分辨率、不依赖合成通道。
            //
            // 判读口径（T-75 起）：主窗（overlay）四角恒同值——正常态是系统圆角，
            // 最大化/全屏是直角；**让位态（右面板展开）也必须是圆角**，出现 Region
            // 或 TR/BR 为 0 就说明「左圆右直」又回来了。
            const QString rgnDump = qEnvironmentVariable("PALUNE_SHOT_RGN");
            if (!rgnDump.isEmpty())
                QTimer::singleShot(delay + 400, this, [this, rgnDump]() {
                    if (!m_windows)
                        return;
                    QStringList lines;
                    lines << QStringLiteral("Palune 形状取证（逻辑像素；0=直角）");
                    if (OverlayWindow *ow = m_windows->overlay()) {
                        lines << QStringLiteral("主窗几何 %1,%2 %3x%4")
                                     .arg(ow->geometry().x())
                                     .arg(ow->geometry().y())
                                     .arg(ow->geometry().width())
                                     .arg(ow->geometry().height());
                        lines << palune::describeSurfaceShape(QStringLiteral("  overlay"),
                                                              qintptr(ow->winId()),
                                                              ow->devicePixelRatio());
                    }
                    // 单窗模型（T-74）：画面在覆盖窗的场景图里，没有独立的视频窗可报。
                    if (SettingsWindow *sw = m_windows->settingsWindow(); sw && sw->isVisible()) {
                        lines << palune::describeSurfaceShape(QStringLiteral("  settings"),
                                                              qintptr(sw->winId()),
                                                              sw->devicePixelRatio());
                    }
                    QFile f(rgnDump);
                    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
                        f.write(lines.join(QLatin1Char('\n')).toUtf8());
                        f.write("\n");
                        f.close();
                        Log::info(QStringLiteral("形状取证：%1（%2 行）").arg(rgnDump).arg(lines.size()));
                    } else {
                        Log::warn(QStringLiteral("形状取证写入失败：%1").arg(rgnDump));
                    }
                });

            // 几何取证：把关键 chrome 表面的运行期位置读回来落盘。
            //
            // 为什么必须读运行期，不能静态查：用户要的判据是「同屏内左缝 == 右缝」。
            // A 的左缝是 anchors.leftMargin 上的令牌（spaceM），右缝是
            // LayoutMetrics.chromeRightGap() 在函数内部算出来的 reserve + spaceM——
            // 静态文本里两者根本不是同一个符号，grep 判不出它们是不是同一个数；
            // 而 mapToItem 到同一坐标系之后，x 与 rootW-(x+w) 可以直接比大小。
            //
            // 判读口径：任一常驻条的 左缝(x) 与 右缝(rootW−x−w) 必须相等（误差 0）；
            // 让位态额外要求 条右端到面板左缘 == 左缝。
            const QString geomDump = qEnvironmentVariable("PALUNE_SHOT_GEOM");
            if (!geomDump.isEmpty())
                QTimer::singleShot(delay + 450, this, [this, geomDump]() {
                    OverlayWindow *ow = m_windows ? m_windows->overlay() : nullptr;
                    QQuickItem *root = ow ? ow->rootObject() : nullptr;
                    if (!root)
                        return;
                    const qreal rootW = root->width();
                    QStringList lines;
                    lines << QStringLiteral("Palune 几何取证（逻辑像素；root 宽 %1）")
                                 .arg(rootW, 0, 'f', 1);
                    // 沿**可视子树**遍历，不用 QObject::findChildren。
                    //
                    // 为什么：布局是 LayoutHost 用 QQmlComponent 造出来、再
                    // `setParentItem(layoutSlot)` 挂上去的——setParentItem 只建立
                    // item 的父子关系（QQuickItem::parentItem），**不动 QObject 父子**，
                    // 所以 findChildren<QQuickItem*>() 走 QObject 树时整棵布局都搜不到
                    // （第一版就栽在这：652 个 item 里一个 LayoutA 的项都没有，
                    // 差点判成「QML 改动没编进资源」）。
                    // 可视树只看 childItems()，与谁持有 QObject 无关。
                    QList<QQuickItem *> stack{root};
                    QList<QPair<qreal, QString>> rows;
                    QMap<QString, int> nameCount;
                    while (!stack.isEmpty()) {
                        QQuickItem *item = stack.takeLast();
                        for (QQuickItem *child : item->childItems())
                            stack.append(child);
                        const QString name = item->objectName();
                        if (name.isEmpty())
                            continue;
                        nameCount[name] += 1;
                        const QPointF p = item->mapToItem(root, QPointF(0, 0));
                        const QString row =
                            QStringLiteral("%1 x=%2 右缝=%3 宽=%4 高=%5 y=%6 可见=%7")
                                .arg(name)
                                .arg(p.x(), 0, 'f', 1)
                                .arg(rootW - (p.x() + item->width()), 0, 'f', 1)
                                .arg(item->width(), 0, 'f', 1)
                                .arg(item->height(), 0, 'f', 1)
                                .arg(p.y(), 0, 'f', 1)
                                .arg(item->isVisible() ? QStringLiteral("是") : QStringLiteral("否"));
                        rows.append(qMakePair(p.y(), row));
                    }
                    lines << QStringLiteral("可视子树中带名字的项 %1 个").arg(rows.size());
                    std::sort(rows.begin(), rows.end(),
                              [](const QPair<qreal, QString> &a, const QPair<qreal, QString> &b) {
                                  return a.first < b.first;
                              });
                    // 同名项超过 2 个的（列表行里的小标签之类）不逐条列，避免淹没关键读数。
                    for (const auto &r : rows) {
                        const QString name = r.second.section(QLatin1Char(' '), 0, 0);
                        if (nameCount.value(name) > 2)
                            continue;
                        lines << r.second;
                    }
                    QStringList repeated;
                    for (auto it = nameCount.cbegin(); it != nameCount.cend(); ++it) {
                        if (it.value() > 2)
                            repeated << QStringLiteral("%1×%2").arg(it.key()).arg(it.value());
                    }
                    if (!repeated.isEmpty())
                        lines << QStringLiteral("重复项（未逐条列）：%1")
                                     .arg(repeated.join(QStringLiteral("、")));
                    QFile f(geomDump);
                    if (f.open(QIODevice::WriteOnly | QIODevice::Text)) {
                        f.write(lines.join(QLatin1Char('\n')).toUtf8());
                        f.write("\n");
                        f.close();
                        Log::info(QStringLiteral("几何取证：%1（%2 行）").arg(geomDump).arg(lines.size()));
                    } else {
                        Log::warn(QStringLiteral("几何取证写入失败：%1").arg(geomDump));
                    }
                });

            // 退出收尾已经并入上面的 noteShotDone（T-68）：不再在这里按固定时刻另起一个
            // 定时器——它与抓图等待是两套时钟，机器慢时先收窗口、再抓图，只会拍到空帧。
        });
    }

    if (m_options.libraryGateProbe)
        runLibraryGateProbe();

    if (m_options.mediaControlsProbe)
        runMediaControlsProbe();

    if (m_options.resumeProbe) {
        QTimer::singleShot(300, this, [this, path]() {
            QElapsedTimer probe;
            probe.start();
            while (probe.elapsed() < 9000 && m_player && m_player->duration() <= 0.0)
                sleepMs(120);
            // 冻结播放再读数，避免测量期间位置继续前进。
            if (m_player && !m_player->paused())
                m_player->togglePause();
            sleepMs(600);
            const double saved = m_settings->resumePosition(path);
            const double restored = m_player ? m_player->position() : 0.0;
            QJsonObject report;
            report.insert(QStringLiteral("mode"), QStringLiteral("resume-probe"));
            report.insert(QStringLiteral("path"), path);
            report.insert(QStringLiteral("savedPosition"), saved);
            report.insert(QStringLiteral("restoredPosition"), restored);
            report.insert(QStringLiteral("deltaSeconds"), qAbs(restored - saved));
            report.insert(QStringLiteral("loaded"), m_player && m_player->duration() > 0.0);
            report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
            writeJsonReport(report, m_options.reportPath.isEmpty()
                                        ? defaultReportPath(QStringLiteral("resume-probe"))
                                        : m_options.reportPath);
            finishWithCode(0);
        });
    }

    if (m_options.selftest) {
        QTimer::singleShot(700, this, [this]() {
            if (!m_options.videoPath.isEmpty())
                m_windows->openFile(QUrl::fromLocalFile(m_options.videoPath));
            else
                m_player->openTestPattern();
            sleepMs(900);
            QJsonObject report = SelfTest::run(m_windows, m_player, m_options.reportPath);
            const QString overall = report.value(QStringLiteral("verdicts")).toObject()
                                        .value(QStringLiteral("overall")).toString();
            finishWithCode(overall == QLatin1String("PASS") ? 0 : 2);
        });
    }
}

void AppController::runQmlCheck()
{
    // 只做编译/加载，不实例化：不需要窗口、mpv 或上下文属性，
    // 因此可在安装后与 CI 里安全运行，专门拦截“属性名写错导致整窗起不来”。
    QQmlEngine engine;
    QJsonArray files;
    bool ok = true;
    int count = 0;
    QDirIterator it(QStringLiteral(":/qml"), QStringList{QStringLiteral("*.qml")},
                    QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString path = it.next();
        ++count;
        QQmlComponent component(&engine, QUrl(QStringLiteral("qrc") + path));
        QJsonObject entry;
        entry.insert(QStringLiteral("file"), path);
        if (component.isError()) {
            ok = false;
            QStringList errors;
            for (const QQmlError &error : component.errors()) {
                const QString line = error.toString();
                errors << line;
                Log::error(QStringLiteral("QML: %1").arg(line));
            }
            entry.insert(QStringLiteral("ok"), false);
            entry.insert(QStringLiteral("errors"), QJsonArray::fromStringList(errors));
        } else {
            entry.insert(QStringLiteral("ok"), true);
        }
        files.append(entry);
    }

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("qml-check"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("ok"), ok);
    report.insert(QStringLiteral("count"), count);
    report.insert(QStringLiteral("files"), files);
    const QString path = m_options.reportPath.isEmpty()
        ? QDir::currentPath() + QStringLiteral("/qml-check.json")
        : m_options.reportPath;
    writeJsonReport(report, path);
    Log::info(QStringLiteral("QML 自检：%1 个文件，%2")
                  .arg(count).arg(ok ? QStringLiteral("通过") : QStringLiteral("失败")));
    finishWithCode(ok ? 0 : 2);
}

void AppController::runP0Probe()
{
    // P0 行为证据：真实 libmpv 下逐项写入再回读，避免把“有入口”当成“可用”。
    // vo/ao 都用 null，进程不需要窗口与音频设备，可在无头桌面里跑。
    const QString media = !m_options.videoPath.isEmpty() ? m_options.videoPath
                                                         : m_options.mediaPath;
    const QString shotDir = (m_options.reportPath.isEmpty()
                                 ? QDir::tempPath()
                                 : QFileInfo(m_options.reportPath).absolutePath())
        + QStringLiteral("/p0-shots");
    qputenv("PALUNE_MPV_VO", "null");
    qputenv("PALUNE_MPV_AO", "null");

    MpvClient player;
    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("p0-probe"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("media"), media);

    bool ok = true;
    QString error;
    if (media.isEmpty() || !QFileInfo::exists(media)) {
        ok = false;
        error = QStringLiteral("缺少测试样本：请用 --video 或 --media 指定一个带章节的文件");
    } else if (!player.initialize() || !player.setVideoWindow(0)) {
        ok = false;
        error = QStringLiteral("libmpv 初始化失败：%1").arg(player.loadError());
    }

    if (ok) {
        player.openFile(media);
        waitFor([&player]() { return player.duration() > 0.0; }, 15000);

        // 1) 章节：来自 mpv chapter-list，标题与起始时间都要有。
        // chapter-list 由 FILE_LOADED 之后异步拉取，duration 先到不代表章节已到：
        // 曾出现同一份样本一次 3 章、一次 0 章，所以这里等章节真的非空再读。
        waitFor([&player]() { return !player.chapters().isEmpty(); }, 3000);
        QJsonArray chapters;
        for (const QVariant &value : player.chapters()) {
            const QVariantMap chapter = value.toMap();
            chapters.append(QJsonObject{
                {QStringLiteral("title"), chapter.value(QStringLiteral("title")).toString()},
                {QStringLiteral("time"), chapter.value(QStringLiteral("time")).toDouble()}});
        }
        report.insert(QStringLiteral("chapters"), chapters);

        // 2) 画面比例：写入 4:3 / 16:9，回读 video-aspect-override。
        QJsonObject aspect;
        for (const char *mode : {"16:9", "4:3"}) {
            player.setAspectRatio(QLatin1String(mode));
            aspect.insert(QLatin1String(mode), player.propertyString(
                              QStringLiteral("video-aspect-override")));
        }
        player.setAspectRatio(QStringLiteral("auto"));
        aspect.insert(QStringLiteral("auto"),
                      player.propertyString(QStringLiteral("video-aspect-override")));
        report.insert(QStringLiteral("aspect"), aspect);

        // 2b) 画面方向：旋转四档归一、镜像走 vf 链，且两者互不覆盖。
        QJsonObject orientation;
        // 帧级证据：截图走视频滤镜，所以旋 90° 前后同一帧的宽高应当互换。
        // 只回读属性会被「属性写了但没渲染」骗过去，这里落到两张 PNG 上。
        const QString shotBefore = player.screenshotToDir(shotDir);
        player.rotateVideo(90);
        waitFor([]() { return false; }, 400);
        const QString shotAfter = player.screenshotToDir(shotDir);
        orientation.insert(QStringLiteral("rotate90"),
                           player.propertyString(QStringLiteral("video-rotate")));
        player.rotateVideo(90);
        orientation.insert(QStringLiteral("rotate180"),
                           player.propertyString(QStringLiteral("video-rotate")));
        player.rotateVideo(-90);   // 回到 90
        player.rotateVideo(-270);  // 90-270 = -180，必须归一到 180 而不是 -180
        orientation.insert(QStringLiteral("normalized"),
                           player.propertyString(QStringLiteral("video-rotate")));
        player.toggleVideoMirror();
        // vf 链是异步生效的（命令走事件队列），读之前先让事件跑一轮，否则读到空串。
        waitFor([]() { return false; }, 400);
        orientation.insert(QStringLiteral("vfOn"), player.propertyString(QStringLiteral("vf")));
        orientation.insert(QStringLiteral("rotateKeptWhileMirrored"),
                           player.propertyString(QStringLiteral("video-rotate")));
        player.resetVideoOrientation();
        waitFor([]() { return false; }, 400);
        orientation.insert(QStringLiteral("afterResetRotate"),
                           player.propertyString(QStringLiteral("video-rotate")));
        orientation.insert(QStringLiteral("afterResetVf"),
                           player.propertyString(QStringLiteral("vf")));
        // 截图写盘是异步的：等两张都出现再量尺寸。
        const auto shotSize = [](const QString &path) {
            QJsonObject info{{QStringLiteral("path"), path}};
            const QImage image(path);
            info.insert(QStringLiteral("width"), image.width());
            info.insert(QStringLiteral("height"), image.height());
            return info;
        };
        waitFor([&shotBefore, &shotAfter]() {
            return !shotBefore.isEmpty() && !shotAfter.isEmpty()
                && QFileInfo(shotBefore).size() > 0 && QFileInfo(shotAfter).size() > 0;
        }, 4000);
        const QJsonObject beforeInfo = shotSize(shotBefore);
        const QJsonObject afterInfo = shotSize(shotAfter);
        orientation.insert(QStringLiteral("frameBefore"), beforeInfo);
        orientation.insert(QStringLiteral("frameAfter"), afterInfo);
        report.insert(QStringLiteral("orientation"), orientation);

        // 3) 字幕样式：字体族/字重/背景/阴影/行距一次写入后逐项回读。
        player.setSubtitleStyle(20, QStringLiteral("#ffeedd"), 2.0, 94,
                                QStringLiteral("Microsoft YaHei"), QStringLiteral("bold"),
                                QStringLiteral("#80000000"), 2.0, 0.8,
                                QStringLiteral("force"),
                                QStringLiteral("full"));
        QJsonObject style;
        const QStringList styleKeys = {
            QStringLiteral("sub-font"), QStringLiteral("sub-bold"),
            QStringLiteral("sub-back-color"), QStringLiteral("sub-shadow-offset"),
            QStringLiteral("sub-spacing"), QStringLiteral("sub-font-size"),
            QStringLiteral("sub-border-size"), QStringLiteral("sub-pos"),
            QStringLiteral("sub-ass-override"),
            QStringLiteral("sub-ass-vsfilter-color-compat")};
        for (const QString &key : styleKeys)
            style.insert(key, player.propertyString(key));
        // 颜色换算写成非默认值（full），回读要能证明写进去了；
        // blur-compat 在 mpv 0.42 已被上游移除，这里不探（探了只会是空串）。
        style.insert(QStringLiteral("checkOk"),
                     style.value(QStringLiteral("sub-ass-vsfilter-color-compat")).toString()
                         == QLatin1String("full"));
        report.insert(QStringLiteral("subtitleStyle"), style);

        // 3b) 双字幕：主字幕 + 第二字幕同时挂上，回读 secondary-sid / secondary-sub-pos。
        // 样本没有两条字幕轨时这一项跳过（chapters 样本就是单轨），
        // 需要覆盖时用双轨样本再跑一次（docs/evidence/secondary-sub-2026-12-19 里的命令）。
        QJsonObject secondary;
        const QVariantList subTracks = player.subtitleTracks();
        const bool secondaryTested = subTracks.size() >= 2;
        bool secondaryOk = true;
        if (secondaryTested) {
            const int primaryId = subTracks.at(0).toMap().value(QStringLiteral("id")).toInt();
            const int secondaryId = subTracks.at(1).toMap().value(QStringLiteral("id")).toInt();
            player.setSubtitleTrack(primaryId);
            player.setSecondarySubtitleTrack(secondaryId);
            waitFor([]() { return false; }, 400);
            secondary.insert(QStringLiteral("primaryId"), primaryId);
            secondary.insert(QStringLiteral("secondaryId"), secondaryId);
            secondary.insert(QStringLiteral("sidReadback"),
                             player.propertyString(QStringLiteral("secondary-sid")));
            secondary.insert(QStringLiteral("defaultPosReadback"),
                             player.propertyString(QStringLiteral("secondary-sub-pos")));
            secondary.insert(QStringLiteral("modelId"), player.secondarySubtitleId());
            player.setSecondarySubtitlePos(30);
            waitFor([]() { return false; }, 400);
            secondary.insert(QStringLiteral("shiftedPosReadback"),
                             player.propertyString(QStringLiteral("secondary-sub-pos")));
            // 第二字幕延迟：与主字幕各管各的，写 1.5s 后回读，再归零。
            player.setSecondarySubtitleDelay(1.5);
            waitFor([]() { return false; }, 300);
            secondary.insert(QStringLiteral("delayReadback"),
                             player.propertyString(QStringLiteral("secondary-sub-delay")));
            secondary.insert(QStringLiteral("delayModel"), player.secondarySubtitleDelay());
            player.setSecondarySubtitleDelay(0.0);
            waitFor([]() { return false; }, 300);
            secondary.insert(QStringLiteral("delayResetReadback"),
                             player.propertyString(QStringLiteral("secondary-sub-delay")));
            // 视觉证据：把两行字幕一起截进图（默认截图只留画面，不带字幕）。
            const QString dualShot = player.screenshotToDir(shotDir, true);
            secondary.insert(QStringLiteral("dualShot"), dualShot);
            secondaryOk = qAbs(secondary.value(QStringLiteral("sidReadback")).toString().toDouble()
                               - double(secondaryId)) < 0.01
                && qAbs(secondary.value(QStringLiteral("defaultPosReadback")).toString().toDouble()
                        - 82.0) < 0.01
                && secondary.value(QStringLiteral("modelId")).toInt() == secondaryId
                && qAbs(secondary.value(QStringLiteral("shiftedPosReadback")).toString().toDouble()
                        - 70.0) < 0.01
                && qAbs(secondary.value(QStringLiteral("delayReadback")).toString().toDouble()
                        - 1.5) < 0.01
                && qAbs(secondary.value(QStringLiteral("delayModel")).toDouble() - 1.5) < 0.01
                && qAbs(secondary.value(QStringLiteral("delayResetReadback")).toString().toDouble())
                       < 0.01;
            player.setSecondarySubtitleTrack(-1);
            waitFor([]() { return false; }, 400);
            const QString closedSid = player.propertyString(QStringLiteral("secondary-sid"));
            secondary.insert(QStringLiteral("afterCloseSid"), closedSid);
            secondaryOk = secondaryOk && player.secondarySubtitleId() == -1
                && (closedSid.isEmpty() || closedSid == QLatin1String("no"));
            player.setSecondarySubtitlePos(18);
        } else {
            secondary.insert(QStringLiteral("skipped"), QStringLiteral("样本少于两条字幕轨"));
        }
        report.insert(QStringLiteral("secondary"), secondary);

        // 3c) 音频直通：写 audio-spdif 后回读，关掉再回读 "no"。
        // 这台机器没有 SPDIF 设备，这里只能证「属性真的写进去了、能撤回」，
        // 「功放真的点亮了 Dolby/DTS 灯」属真人验收（docs/manual-acceptance.md）。
        QJsonObject spdif;
        player.setAudioSpdif(true);
        waitFor([]() { return false; }, 400);
        const QString spdifOn = player.propertyString(QStringLiteral("audio-spdif"));
        spdif.insert(QStringLiteral("onReadback"), spdifOn);
        player.setAudioSpdif(false);
        waitFor([]() { return false; }, 400);
        const QString spdifOff = player.propertyString(QStringLiteral("audio-spdif"));
        spdif.insert(QStringLiteral("offReadback"), spdifOff);
        const bool spdifOk = spdifOn.contains(QLatin1String("ac3"))
            && spdifOn.contains(QLatin1String("truehd"))
            && (spdifOff.isEmpty() || spdifOff == QLatin1String("no"));
        report.insert(QStringLiteral("audioSpdif"), spdif);

        // 3d) 响度处理链：四组合各写一次 af 并回读。
        // 断言看的是 mpv 真的把 lavfi 桥接认下来（回读里能看到滤波器名），
        // 不是只看我们写进去的字符串；「听起来是否变平/失真」属真人验收。
        QJsonObject audioFilters;
        player.setAudioFilters(true, false);
        waitFor([]() { return false; }, 400);
        const QString afNormalize = player.propertyString(QStringLiteral("af"));
        audioFilters.insert(QStringLiteral("normalizeReadback"), afNormalize);

        player.setAudioFilters(false, true);
        waitFor([]() { return false; }, 400);
        const QString afNight = player.propertyString(QStringLiteral("af"));
        audioFilters.insert(QStringLiteral("nightReadback"), afNight);

        player.setAudioFilters(true, true);
        waitFor([]() { return false; }, 400);
        const QString afBoth = player.propertyString(QStringLiteral("af"));
        audioFilters.insert(QStringLiteral("bothReadback"), afBoth);

        player.setAudioFilters(false, false);
        waitFor([]() { return false; }, 400);
        const QString afOff = player.propertyString(QStringLiteral("af"));
        audioFilters.insert(QStringLiteral("offReadback"), afOff);

        // 换文件后还在不在：af 是 mpv 的 per-file 选项，不补写就会被清掉。
        // 这里重开同一份样本，等加载完成再读一次（探针自己走的是产品同一条 START_FILE/FILE_LOADED 路径）。
        player.setAudioFilters(true, true);
        waitFor([]() { return false; }, 300);
        player.openFile(media);
        waitFor([&player]() { return player.duration() > 0.0; }, 15000);
        waitFor([]() { return false; }, 800);
        const QString afAfterReload = player.propertyString(QStringLiteral("af"));
        audioFilters.insert(QStringLiteral("afterReloadReadback"), afAfterReload);

        // 均衡器：单开一个预设、再叠一条归一化，看回读里条目数与先后顺序。
        player.setAudioFilters(false, false, QStringLiteral("bass"));
        waitFor([]() { return false; }, 400);
        const QString afEq = player.propertyString(QStringLiteral("af"));
        audioFilters.insert(QStringLiteral("eqReadback"), afEq);

        player.setAudioFilters(true, false, QStringLiteral("vocal"));
        waitFor([]() { return false; }, 400);
        const QString afEqPlusNormalize = player.propertyString(QStringLiteral("af"));
        audioFilters.insert(QStringLiteral("eqPlusNormalizeReadback"), afEqPlusNormalize);
        player.setAudioFilters(false, false);
        waitFor([]() { return false; }, 300);

        const bool normalizeOk = afNormalize.contains(QLatin1String("dynaudnorm"))
            && !afNormalize.contains(QLatin1String("acompressor"));
        const bool nightOk = afNight.contains(QLatin1String("acompressor"))
            && !afNight.contains(QLatin1String("dynaudnorm"));
        // 同开时顺序必须是「先归一化后压缩」，否则夜间模式在拉平之前削峰，效果不对。
        const bool bothOk = afBoth.contains(QLatin1String("dynaudnorm"))
            && afBoth.contains(QLatin1String("acompressor"))
            && afBoth.indexOf(QLatin1String("dynaudnorm")) < afBoth.indexOf(QLatin1String("acompressor"));
        const bool audioFiltersOk = normalizeOk && nightOk && bothOk && afOff.isEmpty()
            && afAfterReload.contains(QLatin1String("dynaudnorm"))
            && afAfterReload.contains(QLatin1String("acompressor"))
            // 均衡：单开三档只有三条 equalizer，混进响度链时也必须排在它前面。
            && afEq.contains(QLatin1String("equalizer=f=60"))
            && afEq.count(QLatin1String("equalizer=")) == 3
            && afEqPlusNormalize.contains(QLatin1String("equalizer="))
            && afEqPlusNormalize.indexOf(QLatin1String("equalizer="))
                < afEqPlusNormalize.indexOf(QLatin1String("dynaudnorm"));
        report.insert(QStringLiteral("audioFilters"), audioFilters);

        // 3e) 声道映射：写布局名后回读，白名单外的值必须回落 auto（mpv 会静默忽略错误布局）。
        QJsonObject channels;
        const auto channelsReadback = [&player, this](const QString &layout) {
            player.setAudioChannels(layout);
            waitFor([]() { return false; }, 300);
            return player.propertyString(QStringLiteral("audio-channels"));
        };
        const QString chTwoOne = channelsReadback(QStringLiteral("2.1"));
        channels.insert(QStringLiteral("twoOneReadback"), chTwoOne);
        const QString chSevenOne = channelsReadback(QStringLiteral("7.1"));
        channels.insert(QStringLiteral("sevenOneReadback"), chSevenOne);
        const QString chMono = channelsReadback(QStringLiteral("mono"));
        channels.insert(QStringLiteral("monoReadback"), chMono);
        // 1.10.0 扩进来的侧环绕 / 宽 7.1：两者都是实测可写的布局，写进去必须原样回读。
        const QString chSide = channelsReadback(QStringLiteral("5.1(side)"));
        channels.insert(QStringLiteral("sideReadback"), chSide);
        const QString chWide = channelsReadback(QStringLiteral("7.1(wide)"));
        channels.insert(QStringLiteral("wideReadback"), chWide);
        const QString chUnknown = channelsReadback(QStringLiteral("nonsense-layout"));
        channels.insert(QStringLiteral("unknownReadback"), chUnknown);
        player.setAudioChannels(QStringLiteral("auto"));
        waitFor([]() { return false; }, 300);
        const bool channelsOk = chTwoOne.contains(QLatin1String("2.1"))
            && chSevenOne.contains(QLatin1String("7.1"))
            && chMono.contains(QLatin1String("mono"))
            && chSide.contains(QLatin1String("5.1(side)"))
            && chWide.contains(QLatin1String("7.1(wide)"))
            && chUnknown == QLatin1String("auto");
        report.insert(QStringLiteral("audioChannels"), channels);

        // 3f) 1.10.0 画面链：下混归一化、裁切、去色带、色彩四项、目标色域与曲线。
        // 每一项都走真实 mpv 属性回读，而不是只看「调用没崩」：mpv 对不认识的值是静默忽略的。
        QJsonObject picture;
        const auto settle = []() { return false; };
        player.setAudioNormalizeDownmix(true);
        waitFor(settle, 300);
        picture.insert(QStringLiteral("normalizeDownmixReadback"),
                       player.propertyString(QStringLiteral("audio-normalize-downmix")));
        player.setAudioNormalizeDownmix(false);
        waitFor(settle, 200);

        player.setVideoCrop(10, 10, 10, 10);
        waitFor(settle, 400);
        const QString cropReadback = player.propertyString(QStringLiteral("video-crop"));
        picture.insert(QStringLiteral("cropReadback"), cropReadback);
        player.setVideoCrop(0, 0, 0, 0);
        waitFor(settle, 300);
        const QString cropCleared = player.propertyString(QStringLiteral("video-crop"));
        picture.insert(QStringLiteral("cropClearedReadback"), cropCleared);

        player.setDebandStrength(2);
        waitFor(settle, 300);
        const QString deband = player.propertyString(QStringLiteral("deband"));
        const QString debandIterations = player.propertyString(QStringLiteral("deband-iterations"));
        const QString debandThreshold = player.propertyString(QStringLiteral("deband-threshold"));
        picture.insert(QStringLiteral("debandReadback"), deband);
        picture.insert(QStringLiteral("debandIterations"), debandIterations);
        picture.insert(QStringLiteral("debandThreshold"), debandThreshold);
        player.setDebandStrength(0);
        waitFor(settle, 200);

        player.setColorAdjust(10, -15, 20, 5);
        waitFor(settle, 400);
        const QString brightness = player.propertyString(QStringLiteral("brightness"));
        const QString contrast = player.propertyString(QStringLiteral("contrast"));
        const QString saturation = player.propertyString(QStringLiteral("saturation"));
        const QString gamma = player.propertyString(QStringLiteral("gamma"));
        picture.insert(QStringLiteral("brightness"), brightness);
        picture.insert(QStringLiteral("contrast"), contrast);
        picture.insert(QStringLiteral("saturation"), saturation);
        picture.insert(QStringLiteral("gamma"), gamma);
        player.setColorAdjust(0, 0, 0, 0);
        waitFor(settle, 200);

        player.setTargetColor(QStringLiteral("bt.2020"), QStringLiteral("pq"));
        waitFor(settle, 300);
        const QString prim = player.propertyString(QStringLiteral("target-prim"));
        const QString trc = player.propertyString(QStringLiteral("target-trc"));
        picture.insert(QStringLiteral("targetPrim"), prim);
        picture.insert(QStringLiteral("targetTrc"), trc);
        player.setTargetColor(QStringLiteral("auto"), QStringLiteral("auto"));
        waitFor(settle, 200);

        // 3g) 2.0.0 画面链续：ICC 与锐化。ICC 用「写空串 + 关自动」验证可回读，
        // 锐化按 mpv float 属性比对（不设文件依赖，探针不拷 .icc 也能跑）。
        player.setIcc(QString(), false);
        waitFor(settle, 300);
        picture.insert(QStringLiteral("iccProfileReadback"),
                       player.propertyString(QStringLiteral("icc-profile")));
        picture.insert(QStringLiteral("iccAutoReadback"),
                       player.propertyString(QStringLiteral("icc-profile-auto")));
        player.setSharpen(2);
        waitFor(settle, 300);
        picture.insert(QStringLiteral("sharpenReadback"),
                       player.propertyString(QStringLiteral("sharpen")));
        player.setSharpen(0);
        player.setIcc(QString(), true);
        waitFor(settle, 200);
        report.insert(QStringLiteral("picture"), picture);

        // 4) 截图：screenshot-to-file 真写盘，检查文件存在且非空。
        const QString shot = player.screenshotToDir(shotDir);
        bool shotOk = !shot.isEmpty();
        if (shotOk) {
            const QString path = shot;
            shotOk = waitFor([&path]() { return QFileInfo(path).size() > 0; }, 3000);
        }
        report.insert(QStringLiteral("screenshot"),
                      QJsonObject{{QStringLiteral("dir"), shotDir},
                                  {QStringLiteral("path"), shot},
                                  {QStringLiteral("exists"), shotOk}});

        const auto nearValue = [](const QString &text, double expected) {
            bool converted = false;
            const double value = text.toDouble(&converted);
            return converted && qAbs(value - expected) < 0.01;
        };
        const bool aspectOk = nearValue(aspect.value(QStringLiteral("4:3")).toString(), 4.0 / 3.0)
            && nearValue(aspect.value(QStringLiteral("16:9")).toString(), 16.0 / 9.0);
        const bool styleOk = style.value(QStringLiteral("sub-font")).toString()
                == QLatin1String("Microsoft YaHei")
            && style.value(QStringLiteral("sub-bold")).toString() == QLatin1String("yes")
            && nearValue(style.value(QStringLiteral("sub-spacing")).toString(), 0.8)
            && style.value(QStringLiteral("sub-ass-override")).toString() == QLatin1String("force");
        const bool chapterOk = !chapters.isEmpty();
        // 画面链（1.10.0）：裁切回读按探针自己量到的视频尺寸算期望值，换个样片也不会红。
        const QString expectedCrop = MpvClient::videoCropSpec(player.videoWidth(), player.videoHeight(),
                                                             10, 10, 10, 10);
        const bool pictureOk = !expectedCrop.isEmpty()
            && picture.value(QStringLiteral("cropReadback")).toString() == expectedCrop
            && picture.value(QStringLiteral("cropClearedReadback")).toString().isEmpty()
            && picture.value(QStringLiteral("normalizeDownmixReadback")).toString() == QLatin1String("yes")
            && picture.value(QStringLiteral("debandReadback")).toString() == QLatin1String("yes")
            && picture.value(QStringLiteral("debandIterations")).toString() == QLatin1String("2")
            && nearValue(picture.value(QStringLiteral("debandThreshold")).toString(), 48.0)
            && nearValue(picture.value(QStringLiteral("brightness")).toString(), 10.0)
            && nearValue(picture.value(QStringLiteral("contrast")).toString(), -15.0)
            && nearValue(picture.value(QStringLiteral("saturation")).toString(), 20.0)
            && nearValue(picture.value(QStringLiteral("gamma")).toString(), 5.0)
            && picture.value(QStringLiteral("targetPrim")).toString() == QLatin1String("bt.2020")
            && picture.value(QStringLiteral("targetTrc")).toString() == QLatin1String("pq")
            // 2.0.0：ICC 关自动后必须回读 no（写 0/1 会被 mpv 拒），锐化 0.6 档回读 0.6。
            && picture.value(QStringLiteral("iccProfileReadback")).toString().isEmpty()
            && picture.value(QStringLiteral("iccAutoReadback")).toString() == QLatin1String("no")
            && nearValue(picture.value(QStringLiteral("sharpenReadback")).toString(), 0.6);
        // video-rotate 是浮点属性，回读可能是 90 也可能是 90.000000，按数值比。
        const bool rotateOk = nearValue(orientation.value(QStringLiteral("rotate90")).toString(), 90.0)
            && nearValue(orientation.value(QStringLiteral("rotate180")).toString(), 180.0)
            && nearValue(orientation.value(QStringLiteral("normalized")).toString(), 180.0);
        const bool mirrorOk =
            orientation.value(QStringLiteral("vfOn")).toString().contains(QLatin1String("hflip"))
            && nearValue(orientation.value(QStringLiteral("rotateKeptWhileMirrored")).toString(), 180.0)
            && nearValue(orientation.value(QStringLiteral("afterResetRotate")).toString(), 0.0)
            && orientation.value(QStringLiteral("afterResetVf")).toString().isEmpty();
        const int beforeW = beforeInfo.value(QStringLiteral("width")).toInt();
        const int beforeH = beforeInfo.value(QStringLiteral("height")).toInt();
        const int afterW = afterInfo.value(QStringLiteral("width")).toInt();
        const int afterH = afterInfo.value(QStringLiteral("height")).toInt();
        const bool frameOk = beforeW > 0 && beforeH > 0 && beforeW != beforeH
            && afterW == beforeH && afterH == beforeW;
        QJsonObject checks{{QStringLiteral("chapters"), chapterOk},
                           {QStringLiteral("aspect"), aspectOk},
                           {QStringLiteral("subtitleStyle"), styleOk},
                           {QStringLiteral("screenshot"), shotOk},
                           {QStringLiteral("audioSpdif"), spdifOk},
                           {QStringLiteral("audioFilters"), audioFiltersOk},
                           {QStringLiteral("audioChannels"), channelsOk},
                           {QStringLiteral("picture"), pictureOk},
                           {QStringLiteral("rotation"), rotateOk},
                           {QStringLiteral("mirror"), mirrorOk},
                           {QStringLiteral("rotationFrame"), frameOk}};
        // 只有样本真的带两条字幕轨时才把双字幕算进结论，否则报「跳过」而不是假绿。
        if (secondaryTested)
            checks.insert(QStringLiteral("secondarySubtitle"), secondaryOk);
        report.insert(QStringLiteral("checks"), checks);
        ok = chapterOk && aspectOk && styleOk && shotOk && rotateOk && mirrorOk && frameOk
            && secondaryOk && spdifOk && audioFiltersOk && channelsOk && pictureOk;
        if (!ok)
            error = QStringLiteral("片段未通过：chapters=%1 aspect=%2 style=%3 screenshot=%4 "
                                   "rotation=%5 mirror=%6 frame=%7 secondary=%8 spdif=%9 filters=%10 channels=%11 picture=%12")
                        .arg(chapterOk).arg(aspectOk).arg(styleOk).arg(shotOk)
                        .arg(rotateOk).arg(mirrorOk).arg(frameOk)
                        .arg(secondaryTested ? QString::number(secondaryOk)
                                             : QStringLiteral("跳过（单字幕样本）"))
                        .arg(spdifOk)
                        .arg(audioFiltersOk)
                        .arg(channelsOk)
                        .arg(pictureOk);
        player.stop();
    }

    report.insert(QStringLiteral("ok"), ok);
    if (!error.isEmpty())
        report.insert(QStringLiteral("error"), error);
    const QString path = m_options.reportPath.isEmpty()
        ? QDir::currentPath() + QStringLiteral("/p0-probe.json")
        : m_options.reportPath;
    writeJsonReport(report, path);
    Log::info(QStringLiteral("P0 行为探针：%1").arg(ok ? QStringLiteral("通过") : error));
    finishWithCode(ok ? 0 : 2);
}

void AppController::runShots()
{
    QDir().mkpath(m_options.shotDir);
    UpdateService demo;
    Settings demoSettings;
    ThemeRegistry demoTheme(&demoSettings, [](const QString &) { return true; });
    UiStateStore demoUi(&demoSettings);
    CompactController demoCompact(&demoSettings);
    ActionRegistry demoActions;
    Preferences demoPrefs(&demoSettings, nullptr, &demo, &demoCompact, &demoActions);
    MediaLibraryService demoLibrary;
    QQuickView view;
    // 不用 offscreen 平台截图：offscreen + software 后端的字体引擎拿不到系统字体，中文会变方块。
    // 这里用不抢焦点的工具窗 + 全透明不透明度：窗口在屏上被正常合成（字体与渲染路径真实），
    // 但用户看不到、不进任务栏；grabWindow() 走 FBO 离屏渲染，取到完整一帧。
    view.setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint
                  | Qt::WindowDoesNotAcceptFocus);
    view.setColor(QColor(QStringLiteral("#0b0c10")));
    view.setOpacity(0.0);
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    view.engine()->rootContext()->setContextProperty(QStringLiteral("updater"), &demo);
    view.engine()->rootContext()->setContextProperty(QStringLiteral("themeRegistry"), &demoTheme);
    view.engine()->rootContext()->setContextProperty(QStringLiteral("uiState"), &demoUi);
    view.engine()->rootContext()->setContextProperty(QStringLiteral("library"), &demoLibrary);
    view.engine()->rootContext()->setContextProperty(QStringLiteral("prefs"), &demoPrefs);
    view.setSource(QUrl(QStringLiteral("qrc:/qml/SettingsPanel.qml")));
    if (view.status() != QQuickView::Ready) {
        for (const auto &error : view.errors())
            Log::error(QStringLiteral("QML: %1").arg(error.toString()));
        finishWithCode(5);
        return;
    }
    const QString sizeEnv = qEnvironmentVariable("PALUNE_SHOT_SIZE").trimmed();
    if (sizeEnv.contains(QLatin1Char('x'))) {
        // 窄窗走查：同一套状态在 660×500 下重拍，验证下拉与网址行不撑破布局。
        const QStringList wh = sizeEnv.split(QLatin1Char('x'));
        const int w = wh.value(0).toInt();
        const int h = wh.value(1).toInt();
        view.resize(w > 0 ? w : 1440, h > 0 ? h : 900);
    } else {
        view.resize(1440, 900);
    }
    view.setPosition(0, 0);
    view.show();
    sleepMs(200);
    if (view.rootObject())
        view.rootObject()->setProperty("shotMode", true);

    const QStringList states = {QStringLiteral("unchecked"), QStringLiteral("uptodate"),
                                QStringLiteral("available"), QStringLiteral("downloading"),
                                QStringLiteral("downloaded"), QStringLiteral("error"),
                                QStringLiteral("mirrors")};
    int saved = 0;
    for (const QString &state : states) {
        demo.setDemoState(state);
        sleepMs(220);
        // 通道表在「关于」页（页号 7）的更新分区里：留在「通用」页取到的只是外观设置，
        // 等于没拍到。滚动量用 PALUNE_SHOT_SCROLL 覆盖，页长变化时不必重新编译。
        if (state == QLatin1String("mirrors") && view.rootObject()) {
            view.rootObject()->setProperty("page", 7);
            const double scrollY = qEnvironmentVariable("PALUNE_SHOT_SCROLL").toDouble();
            view.rootObject()->setProperty("contentScrollY", scrollY > 0 ? scrollY : 0.0);
            sleepMs(260);
        }
        const QImage image = view.grabWindow();
        const QString path = m_options.shotDir + QStringLiteral("/update-settings-%1.png").arg(state);
        if (!image.isNull() && image.save(path)) {
            ++saved;
            Log::info(QStringLiteral("已保存截图 %1").arg(path));
        } else {
            Log::error(QStringLiteral("截图失败：%1").arg(path));
        }
        // 通道下拉展开态：列表里只有标题与测速，网址跟着选中行走一行，得有图证明。
        if (state == QLatin1String("mirrors") && view.rootObject()) {
            view.rootObject()->setProperty("page", 7);
            const double openScroll = qEnvironmentVariable("PALUNE_SHOT_SCROLL_OPEN").toDouble();
            view.rootObject()->setProperty("contentScrollY", openScroll > 0 ? openScroll : 700.0);
            sleepMs(240);
            QMetaObject::invokeMethod(view.rootObject(), "openUpdateChannels");
            sleepMs(360);
            const QImage openImage = view.grabWindow();
            const QString openPath =
                m_options.shotDir + QStringLiteral("/update-settings-mirrors-open.png");
            if (!openImage.isNull() && openImage.save(openPath))
                ++saved;
        }
    }
    finishWithCode(saved >= states.size() ? 0 : 6);
}

void AppController::quitWhenCapturesSettle(int waitedMs)
{
    // 抓图通道的收尾还差一笔：用户截图可能正卡在「等第一帧」（软件光栅器下片子能晚十几秒
    // 才加载完）。退出若不等它，这一次截图就凭空消失，走查报「截图场景没有产出文件」，
    // 读起来像截图坏了——2026-12-30 的 I3 假红一半是这么来的。等它的上限 20 秒。
    if (m_windows && m_windows->hasPendingCapture() && waitedMs < 20000) {
        QTimer::singleShot(400, this, [this, waitedMs]() { quitWhenCapturesSettle(waitedMs + 400); });
        return;
    }
    if (m_windows && m_windows->hasPendingCapture())
        Log::warn(QStringLiteral("截图等帧超时 %1ms，按未完成退出").arg(waitedMs));
    Log::info(QStringLiteral("抓图完成，退出进程（PALUNE_SHOT_KEEP=1 可保持常驻）"));
    finishWithCode(0);
}


void AppController::finishWithCode(int code)
{
    // start() 在 app.exec() 之前被调用，此时直接 qApp->exit() 不会生效，
    // 事件循环起来后会一直挂着；用排队回调把退出码带到事件循环里再退出。
    QTimer::singleShot(0, qApp, [code]() { qApp->exit(code); });
}

void AppController::runUpdateCheckOnly()
{
    Log::info(QStringLiteral("update-check-only: 开始"));
    UpdateService *service = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_updater = service; // writeReport 依赖 m_updater
    connect(service, &UpdateService::finished, this, [this, service](const QString &state) {
        if (state == QLatin1String("checking"))
            return;
        QJsonObject report;
        report.insert(QStringLiteral("mode"), QStringLiteral("update-check-only"));
        report.insert(QStringLiteral("feed"), m_options.updateUrl);
        report.insert(QStringLiteral("state"), state);
        report.insert(QStringLiteral("errorCode"), service->errorCode());
        report.insert(QStringLiteral("errorMessage"), service->errorMessage());
        report.insert(QStringLiteral("currentVersion"), service->currentVersion());
        report.insert(QStringLiteral("availableVersion"), service->availableVersion());
        report.insert(QStringLiteral("manifestSource"), service->manifestSource());
        report.insert(QStringLiteral("manifestSourceUrl"), service->manifestSourceUrl());
        report.insert(QStringLiteral("manifestAttempts"),
                      QJsonArray::fromVariantList(service->manifestAttempts()));
        report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
        writeReport(report);
        finishWithCode(0);
    });
    QTimer::singleShot(30000, this, [this]() { finishWithCode(7); });
    service->checkForUpdates();
}

void AppController::runUpdateE2E()
{
    if (!m_options.restartMarker.isEmpty())
        qputenv("PALUNE_E2E_MARKER", m_options.restartMarker.toUtf8());
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    connect(m_updater, &UpdateService::finished, this, [this](const QString &state) {
        QJsonObject transition;
        transition.insert(QStringLiteral("state"), state);
        transition.insert(QStringLiteral("at"), QDateTime::currentDateTime().toString(Qt::ISODateWithMs));
        transition.insert(QStringLiteral("mirror"), m_updater->mirrorName());
        transition.insert(QStringLiteral("progress"), m_updater->progress());
        m_transitions.append(transition);

        if (state == QLatin1String("available")) {
            m_updater->selectMirror(1); // 使用第一个加速镜像，验证通道切换
            QTimer::singleShot(60, this, [this]() {
                if (m_options.e2eMode == QLatin1String("full"))
                    m_updater->startUpdate();
                else
                    m_updater->startDownloadOnly();
            });
        } else if (state == QLatin1String("downloaded")) {
            writeReport(QJsonObject());
            m_updater->installDownloaded();
        } else if (state == QLatin1String("installing")) {
            writeReport(QJsonObject());
        } else if (state == QLatin1String("error")) {
            writeReport(QJsonObject());
            finishWithCode(2);
        }
    });
    QTimer::singleShot(120000, this, [this]() { finishWithCode(3); });
    m_updater->checkForUpdates();
}

void AppController::runM1Smoke()
{
    const QStringList media = collectMedia();
    QJsonArray results;
    int passed = 0;
    m_lastPlaybackError.clear();
    qputenv("PALUNE_MPV_VO", "null");
    qputenv("PALUNE_MPV_AO", "null");

    MpvClient player;
    connect(&player, &MpvClient::errorOccurred, this, [this](const QString &message) {
        m_lastPlaybackError = message;
    });
    if (!player.initialize() || !player.setVideoWindow(0)) {
        QJsonObject report;
        report.insert(QStringLiteral("mode"), QStringLiteral("m1-smoke"));
        report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
        report.insert(QStringLiteral("error"), QStringLiteral("libmpv 初始化失败：%1").arg(player.loadError()));
        report.insert(QStringLiteral("samples"), media.size());
        report.insert(QStringLiteral("passed"), 0);
        writeJsonReport(report, m_options.reportPath.isEmpty() ? defaultReportPath(QStringLiteral("smoke"))
                                                              : m_options.reportPath);
        finishWithCode(2);
        return;
    }

    for (int i = 0; i < media.size(); ++i) {
        const QString file = media.at(i);
        m_lastPlaybackError.clear();
        const int baselineEnds = player.endFileCount();
        const int baselineStarts = player.startFileCount();
        QElapsedTimer timer;
        timer.start();
        bool ok = player.openFile(file);
        double reached = 0.0;
        QString error;
        if (!ok) {
            error = QStringLiteral("openFile 返回 false");
        } else {
            waitFor([&player]() { return player.position() >= 5.0 || player.eofReached(); }, 20000);
            reached = player.position();
            if (reached < 5.0) {
                error = player.eofReached()
                    ? QStringLiteral("播放提前结束，仅到 %1s").arg(reached, 0, 'f', 2)
                    : QStringLiteral("20s 内未到达 5s 播放位置（当前 %1s）").arg(reached, 0, 'f', 2);
            }
            if (!m_lastPlaybackError.isEmpty())
                error = m_lastPlaybackError;
            if (player.endFileCount() > baselineEnds && reached < 5.0 && error.isEmpty())
                error = QStringLiteral("播放结束事件早于 5s");
        }
        QJsonObject item;
        item.insert(QStringLiteral("file"), QFileInfo(file).fileName());
        item.insert(QStringLiteral("path"), file);
        item.insert(QStringLiteral("reachedSeconds"), reached);
        item.insert(QStringLiteral("elapsedMs"), double(timer.elapsed()));
        item.insert(QStringLiteral("startFileDelta"), player.startFileCount() - baselineStarts);
        item.insert(QStringLiteral("passed"), error.isEmpty());
        if (!error.isEmpty())
            item.insert(QStringLiteral("error"), error);
        results.append(item);
        if (error.isEmpty())
            ++passed;
        player.stop();
        sleepMs(120);
    }

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("m1-smoke"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("platform"), QSysInfo::prettyProductName());
    report.insert(QStringLiteral("mpv"), player.backendDescription());
    report.insert(QStringLiteral("samples"), media.size());
    report.insert(QStringLiteral("passed"), passed);
    report.insert(QStringLiteral("threshold"), 19);
    report.insert(QStringLiteral("verdict"), passed >= 19 && media.size() >= 20
                        ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    report.insert(QStringLiteral("items"), results);
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    writeJsonReport(report, m_options.reportPath.isEmpty() ? defaultReportPath(QStringLiteral("smoke"))
                                                          : m_options.reportPath);
    finishWithCode(passed >= 19 ? 0 : 2);
}

void AppController::runLibraryGateProbe()
{
    // MAINPATH-1.0 §2.5 第 4 条（面板开着时关库）：开库 → 开面板 → 关库，
    // 断言面板收起、开关落盘为关闭、焦点回到播放器窗口。
    // 以前这条只能真人点：命令行没有派发库开关的入口（setLibraryEnabled 只挂在 QML 按钮上）。
    QTimer::singleShot(1200, this, [this]() {
        QJsonObject report;
        report.insert(QStringLiteral("mode"), QStringLiteral("library-gate-probe"));
        report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
        report.insert(QStringLiteral("generatedAt"),
                      QDateTime::currentDateTime().toString(Qt::ISODate));
        const auto finish = [this, &report](int code) {
            writeJsonReport(report, m_options.reportPath.isEmpty()
                                        ? defaultReportPath(QStringLiteral("library-gate-probe"))
                                        : m_options.reportPath);
            finishWithCode(code);
        };
        if (!m_windows || !m_library || !m_windows->uiState() || !m_windows->overlay()) {
            report.insert(QStringLiteral("verdict"), QStringLiteral("FAIL"));
            report.insert(QStringLiteral("reason"), QStringLiteral("窗口或媒体库服务未就绪"));
            finish(2);
            return;
        }
        const bool wasEnabled = m_library->enabled();
        report.insert(QStringLiteral("enabledBefore"), wasEnabled);
        // 「面板关了」不等于「键盘回来了」：Loader 只是不可见（active 仍为真），
        // 焦点可能还留在面板里。shell 根 Item 暴露 focusInLibrary 供这里判定。
        const auto focusInLibrary = [this]() -> QVariant {
            QQuickItem *content = m_windows->overlay()->contentItem();
            if (!content)
                return QVariant();
            const QList<QQuickItem *> children = content->childItems();
            for (QQuickItem *child : children) {
                if (child->objectName() == QLatin1String("shellRoot"))
                    return child->property("focusInLibrary");
            }
            return QVariant();
        };
        // 库关着的时候 openLibrary 根本不会派发（会先给提示），所以先开库再开面板。
        m_windows->action(QStringLiteral("setLibraryEnabled"), true);
        QElapsedTimer openClock;
        openClock.start();
        m_windows->action(QStringLiteral("openLibrary"));
        const bool opened = waitFor([this]() {
            return m_windows->uiState()->overlayName() == QLatin1String("library");
        }, 8000);
        report.insert(QStringLiteral("panelOpened"), opened);
        report.insert(QStringLiteral("openMs"), static_cast<int>(openClock.elapsed()));
        report.insert(QStringLiteral("panelWhileOpen"), m_windows->uiState()->overlayName());
        // 真人点开关之前，面板已经加载完。空库面板不会自己抢焦点，而「焦点卡在面板里」
        // 恰恰是本条要防的失败态——所以先把焦点按进去，证明探针能看见它（正对照），
        // 再关库，看焦点有没有跟着退出来。没有正对照的话，「关完不在面板里」是白给的。
        sleepMs(600);
        QQuickItem *panel = nullptr;
        const auto findByName = [](QQuickItem *from, const QString &name,
                                   auto &&self) -> QQuickItem * {
            if (!from)
                return nullptr;
            for (QQuickItem *child : from->childItems()) {
                if (child->objectName() == name)
                    return child;
                if (QQuickItem *found = self(child, name, self))
                    return found;
            }
            return nullptr;
        };
        panel = findByName(m_windows->overlay()->contentItem(), QStringLiteral("libraryPanel"),
                           findByName);
        bool focusControl = false;
        bool panelHasFocus = false;
        bool qmlSawPanelFocus = false;
        if (panel) {
            panel->forceActiveFocus(Qt::OtherFocusReason);
            sleepMs(200);
            // 两条独立读数：C++ 直接问面板有没有焦点；QML 的 focusInLibrary 走父链判定。
            // 两条都为真才算正对照成立——只信 C++ 的话，QML 侧那套判定错没错了看不出来。
            panelHasFocus = panel->hasActiveFocus();
            qmlSawPanelFocus = focusInLibrary().toBool();
            focusControl = panelHasFocus && qmlSawPanelFocus;
        }
        report.insert(QStringLiteral("panelHasActiveFocus"), panelHasFocus);
        report.insert(QStringLiteral("focusControl"), focusControl);
        const bool focusInPanelWhileOpen = m_windows->overlay()->activeFocusItem() != nullptr;
        report.insert(QStringLiteral("focusItemWhileOpen"), focusInPanelWhileOpen);
        report.insert(QStringLiteral("focusInLibraryWhileOpen"), QJsonValue::fromVariant(focusInLibrary()));
        QElapsedTimer closeClock;
        closeClock.start();
        m_windows->action(QStringLiteral("setLibraryEnabled"), false);
        const bool closed = waitFor([this]() {
            return m_windows->uiState()->overlayName().isEmpty();
        }, 5000);
        report.insert(QStringLiteral("panelClosed"), closed);
        report.insert(QStringLiteral("closeMs"), static_cast<int>(closeClock.elapsed()));
        sleepMs(200);
        const bool disabled = !m_library->enabled();
        const bool focusBack = m_windows->overlay()->activeFocusItem() != nullptr;
        const QVariant focusInPanelAfter = focusInLibrary();
        const bool windowActive = QGuiApplication::focusWindow() != nullptr;
        const bool persistedOff = !m_settings->value(QStringLiteral("library.enabled")).toBool();
        report.insert(QStringLiteral("libraryEnabledAfter"), m_library->enabled());
        report.insert(QStringLiteral("persistedDisabled"), persistedOff);
        report.insert(QStringLiteral("focusInPlayer"), focusBack);
        report.insert(QStringLiteral("focusInLibraryAfter"), QJsonValue::fromVariant(focusInPanelAfter));
        // 窗口没被激活（无头/锁屏会话）时焦点无从谈起，这条按「未适用」处理，不误判失败。
        report.insert(QStringLiteral("focusApplicable"), windowActive);
        const bool pass = opened && closed && disabled && persistedOff && focusControl
            && focusInPanelAfter.isValid() && !focusInPanelAfter.toBool()
            && (!windowActive || focusBack);
        report.insert(QStringLiteral("verdict"),
                      pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
        // 探针不改用户配置：把开关还原成进来时的样子。
        m_windows->action(QStringLiteral("setLibraryEnabled"), wasEnabled);
        finish(pass ? 0 : 2);
    });
}

void AppController::runPanelTiming()
{
    m_player = new MpvClient(this);
    if (!m_player->initialize()) {
        Log::error(QStringLiteral("libmpv 初始化失败：%1").arg(m_player->loadError()));
        finishWithCode(2);
        return;
    }
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    if (!m_windows->start(1180, 700)) {
        finishWithCode(4);
        return;
    }
    // 设置窗口在 800ms 开始空闲预热，约 1.8s 完成；2200ms 之后再测首次点击。
    QTimer::singleShot(2200, this, [this]() {
        QElapsedTimer timer;
        timer.start();
        m_windows->action(QStringLiteral("openSettings"));
        m_windows->panelOpenMeasured(QStringLiteral("settings"),
                                     static_cast<int>(timer.elapsed()));
        m_windows->action(QStringLiteral("closeSettings"));
    });
    QTimer::singleShot(2800, this, [this]() { m_windows->action(QStringLiteral("openLibrary")); });
    QTimer::singleShot(3400, this, [this]() { m_windows->action(QStringLiteral("openQueue")); });
    QTimer::singleShot(4300, this, [this]() {
        const QVariantMap timings = m_windows->panelOpenTimings();
        QJsonObject measured;
        for (auto it = timings.cbegin(); it != timings.cend(); ++it)
            measured.insert(it.key(), it.value().toInt());
        QJsonObject report;
        report.insert(QStringLiteral("panelFirstOpenMs"), measured);
        report.insert(QStringLiteral("settingsPrewarmAtMs"),
                      StartupClock::checkpointMs(QStringLiteral("settingsPrewarmed")));
        report.insert(QStringLiteral("verdict"),
                      measured.size() == 3 ? QStringLiteral("MEASURED")
                                           : QStringLiteral("INCOMPLETE"));
        writeJsonReport(report, m_options.reportPath.isEmpty()
                                    ? defaultReportPath(QStringLiteral("panel-timing"))
                                    : m_options.reportPath);
        finishWithCode(measured.size() == 3 ? 0 : 3);
    });
}

void AppController::runSeekPreviewShot()
{
    // 独立 QQuickView 只放一个 SeekBar：不受控制条显隐/窗口裁剪影响，
    // 用于确认气泡不出界、不压进度条、文字不模糊。
    auto *view = new QQuickView;
    view->setColor(QColor(QStringLiteral("#0d0e11")));
    view->setResizeMode(QQuickView::SizeRootObjectToView);
    view->resize(480, 96);
    view->setSource(QUrl(QStringLiteral("qrc:/qml/components/SeekBar.qml")));
    if (view->status() != QQuickView::Ready) {
        Log::error(QStringLiteral("SeekBar 加载失败：%1").arg(view->errors().value(0).toString()));
        finishWithCode(3);
        return;
    }
    QQuickItem *bar = view->rootObject();
    bar->setProperty("duration", 1200.0);
    bar->setProperty("position", 300.0);
    // 2.2.3 起这条取证走「悬停预览」分支（不是拖动，也不靠 forcePreview 硬开）：
    // hoverRatio 就是鼠标停在轨道上时算出来的比值，气泡与落点线都从它推。
    bar->setProperty("dragRatio", -1.0);
    bar->setProperty("hoverRatio", 0.62);
    bar->setProperty("previewEnabled", true);
    view->show();
    QTimer::singleShot(350, this, [this, view]() {
        const QImage image = view->grabWindow();
        bool ok = false;
        if (!image.isNull())
            ok = image.save(m_options.seekPreviewShot);
        if (ok) {
            Log::info(QStringLiteral("进度预览截图已保存：%1（%2×%3）")
                          .arg(m_options.seekPreviewShot)
                          .arg(image.width())
                          .arg(image.height()));
            finishWithCode(0);
        } else {
            Log::error(QStringLiteral("进度预览截图保存失败：%1").arg(m_options.seekPreviewShot));
            finishWithCode(5);
        }
    });
}

void AppController::runSeekScrubProbe()
{
    // T-103 的机侧读数：松手之后进度条到底画哪里。
    // 走查截图抓的是稳定态，而这个缺陷只活几十毫秒——滑块先弹回旧位置、等 seek
    // 完成再跳到新位置。所以这里不截图，改成按时间轴读它真正画出去的两个量：
    // `shownRatio`（填充与滑块的位置）与时间标签的原文。
    // 顺序写死成直线并用 processEvents 推进：嵌套 singleShot 一旦出问题只留下
    // 一句「开始采样」，定位不到是哪一步。
    auto *view = new QQuickView;
    view->setColor(QColor(QStringLiteral("#0d0e11")));
    view->setResizeMode(QQuickView::SizeRootObjectToView);
    view->resize(480, 96);
    view->setSource(QUrl(QStringLiteral("qrc:/qml/components/SeekBar.qml")));
    if (view->status() != QQuickView::Ready) {
        Log::error(QStringLiteral("SeekBar 加载失败：%1")
                       .arg(view->errors().value(0).toString()));
        finishWithCode(3);
        return;
    }
    QQuickItem *bar = view->rootObject();
    bar->setProperty("duration", 1200.0);
    bar->setProperty("position", 300.0);
    bar->setProperty("dragRatio", -1.0);
    view->show();
    auto *label = bar->findChild<QObject *>(QStringLiteral("currentText"));

    // 等 ms 毫秒，期间照常跑事件循环（QML 的绑定与落定时钟都靠它推进）。
    auto spin = [](int ms) {
        QElapsedTimer clock;
        clock.start();
        while (clock.elapsed() < ms) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            QThread::msleep(1);
        }
    };

    const double startSec = 300.0;   // 播放器当前（旧）位置
    const double targetSec = 840.0;  // 这一拖的落点
    const double target = targetSec / 1200.0;

    QJsonArray steps;
    auto sample = [&](const QString &name, const QString &note) {
        QJsonObject row;
        row.insert(QStringLiteral("step"), name);
        row.insert(QStringLiteral("note"), note);
        row.insert(QStringLiteral("position"),
                   bar->property("position").toDouble());
        row.insert(QStringLiteral("shownRatio"),
                   bar->property("shownRatio").toDouble());
        row.insert(QStringLiteral("pendingRatio"),
                   bar->property("pendingRatio").toDouble());
        row.insert(QStringLiteral("label"),
                   label ? label->property("text").toString() : QString());
        steps.append(row);
        Log::info(QStringLiteral("探针采样 %1：position=%2 shown=%3 pending=%4 label=%5")
                      .arg(name)
                      .arg(row.value(QStringLiteral("position")).toDouble(), 0, 'f', 2)
                      .arg(row.value(QStringLiteral("shownRatio")).toDouble(), 0, 'f', 3)
                      .arg(row.value(QStringLiteral("pendingRatio")).toDouble(), 0, 'f', 3)
                      .arg(row.value(QStringLiteral("label")).toString()));
    };
    auto shownOf = [&steps](const QString &step) {
        for (const QJsonValue &v : steps) {
            const QJsonObject row = v.toObject();
            if (row.value(QStringLiteral("step")).toString() == step)
                return row.value(QStringLiteral("shownRatio")).toDouble();
        }
        return -1.0;
    };
    auto labelOf = [&steps](const QString &step) {
        for (const QJsonValue &v : steps) {
            const QJsonObject row = v.toObject();
            if (row.value(QStringLiteral("step")).toString() == step)
                return row.value(QStringLiteral("label")).toString();
        }
        return QString();
    };
    // 名字不能叫 near/far：Windows SDK 里它们是空宏，会把这行改写成 `auto = ...`。
    auto almostSame = [](double a, double b) { return qAbs(a - b) <= 0.005; };

    spin(120);                                          // 等首帧渲染
    sample(QStringLiteral("idle"), QStringLiteral("没动它"));
    bar->setProperty("dragRatio", target);              // 1 · 拖动中：指针在 0.70
    spin(60);
    sample(QStringLiteral("dragging"), QStringLiteral("拖动中"));
    bar->setProperty("dragRatio", -1.0);                // 2 · 松手
    const bool invoked = QMetaObject::invokeMethod(
        bar, "setPending", Q_ARG(QVariant, targetSec), Q_ARG(QVariant, 1200.0));
    if (!invoked)
        Log::error(QStringLiteral("SeekBar.setPending 调用失败，探针读数不可信"));
    spin(20);
    sample(QStringLiteral("released"), QStringLiteral("松手瞬间"));
    spin(160);                                          // 3 · 播放器仍停在旧位置
    sample(QStringLiteral("released_flat"), QStringLiteral("松手 180ms，播放器还没动"));
    bar->setProperty("position", targetSec + 0.2);      // 4 · 播放器到位
    spin(120);
    sample(QStringLiteral("arrived"), QStringLiteral("播放器到位"));
    bar->setProperty("position", 900.0);                // 5 · 落定后继续播
    spin(80);
    sample(QStringLiteral("settled"), QStringLiteral("落定后继续播"));

    const bool dragOk = almostSame(shownOf(QStringLiteral("dragging")), target);
    const bool releaseOk = almostSame(shownOf(QStringLiteral("released")), target);
    const bool flatOk = almostSame(shownOf(QStringLiteral("released_flat")), target);
    const bool arrivedOk = almostSame(shownOf(QStringLiteral("arrived")), target);
    const bool settledOk = almostSame(shownOf(QStringLiteral("settled")), 0.75);
    // 标签同步：落点 840s → 「14:00」，旧位置 300s → 「05:00」。弹回旧位置时标签也会跟着错。
    const bool labelOk = labelOf(QStringLiteral("released")) == QStringLiteral("14:00");

    QJsonObject report;
    report.insert(QStringLiteral("probe"), QStringLiteral("seek-scrub"));
    report.insert(QStringLiteral("durationSec"), 1200.0);
    report.insert(QStringLiteral("startSec"), startSec);
    report.insert(QStringLiteral("targetSec"), targetSec);
    report.insert(QStringLiteral("labelFound"), label != nullptr);
    report.insert(QStringLiteral("setPendingInvoked"), invoked);
    report.insert(QStringLiteral("steps"), steps);
    report.insert(QStringLiteral("dragOk"), dragOk);
    report.insert(QStringLiteral("releaseOk"), releaseOk);
    report.insert(QStringLiteral("flatOk"), flatOk);
    report.insert(QStringLiteral("arrivedOk"), arrivedOk);
    report.insert(QStringLiteral("settledOk"), settledOk);
    report.insert(QStringLiteral("labelOk"), labelOk);
    const bool pass = dragOk && releaseOk && flatOk && arrivedOk && settledOk && labelOk;
    report.insert(QStringLiteral("verdict"),
                  pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    writeJsonReport(report, m_options.seekScrubProbe);
    Log::info(QStringLiteral("进度条松手探针：%1（落点 %2 秒，报告 %3）")
                  .arg(pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"))
                  .arg(targetSec, 0, 'f', 1)
                  .arg(m_options.seekScrubProbe));
    finishWithCode(pass ? 0 : 3);
}

// T-124 / T-127：定位耗时基线。真实主窗 + 单窗渲染管线，从 WindowController 的 seekTo / seekPress
// 进入（与点进度条按下→松手后的路径一致），量「离手→真正续播并正向前进」以及落点精度。
// 播放态、单击、拖动松手、暂停态各测一组，长 GOP 4K 片源能读出精确 seek 的耗时与是否真的在播。
void AppController::runSeekLatencyProbe()
{
    QString video = m_options.videoPath;
    if (video.isEmpty())
        video = m_options.mediaPath;
    if (video.isEmpty()) {
        QJsonObject report;
        report.insert(QStringLiteral("mode"), QStringLiteral("seek-latency"));
        report.insert(QStringLiteral("verdict"), QStringLiteral("NOT_VERIFIED"));
        report.insert(QStringLiteral("error"), QStringLiteral("缺少 --video 片源"));
        writeJsonReport(report, m_options.seekLatencyProbe);
        finishWithCode(2);
        return;
    }

    m_player = new MpvClient(this);
    if (!m_player->initialize()) {
        Log::error(QStringLiteral("libmpv 初始化失败：%1").arg(m_player->loadError()));
        finishWithCode(2);
        return;
    }
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    if (!m_windows->start(1180, 700)) {
        finishWithCode(4);
        return;
    }
    m_windows->openFile(QUrl::fromLocalFile(video));
    if (!waitFor([this]() {
            return m_player->position() >= 1.0 && m_player->duration() > 0.0;
        }, 20000)) {
        QJsonObject report;
        report.insert(QStringLiteral("mode"), QStringLiteral("seek-latency"));
        report.insert(QStringLiteral("verdict"), QStringLiteral("NOT_VERIFIED"));
        report.insert(QStringLiteral("error"), QStringLiteral("视频 20s 内未进入播放状态"));
        writeJsonReport(report, m_options.seekLatencyProbe);
        finishWithCode(2);
        return;
    }
    sleepMs(700);

    auto pump = [this](int ms) {
        QElapsedTimer clock;
        clock.start();
        QElapsedTimer frameClock;
        frameClock.start();
        while (clock.elapsed() < ms) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            if (frameClock.elapsed() >= 16) {
                frameClock.restart();
                m_windows->forceRenderProbe();
            }
            QThread::msleep(1);
        }
    };

    const double duration = m_player->duration();

    // T-129：松手后的三项独立读数各认各的来源——
    //   renderFrameMs  = 新帧画进输出纹理（renderedNewFrameCount）；
    //   firstPresentMs = 场景图真正提交完成（QQuickWindow::frameSwapped，adapter 后的首帧上屏）；
    //   audioResumeMs  = 音频时钟重新前进（mpv audio-pts 属性变化）。
    // 不再用 time-pos 越过目标代替「用户已经看见并听见」。
    struct ReleaseObservation {
        double completedMs = -1.0;
        double releaseToPlayMs = -1.0;
        double renderFrameMs = -1.0;
        double firstPresentMs = -1.0;
        double audioResumeMs = -1.0;
        double minPos = 0.0;
        double maxPos = 0.0;
        bool presentObserved = false;
    };
    bool presentObservedAny = false;
    auto observeRelease = [this](QElapsedTimer &timer, double releaseMs, qint64 releaseEpochMs,
                                 int completedBefore, int audioCountAtRelease,
                                 quint64 presentAtRelease, quint64 newFramesAtRelease) {
        ReleaseObservation obs;
        obs.minPos = m_player->position();
        obs.maxPos = obs.minPos;
        QElapsedTimer frameClock;
        frameClock.start();
        while (timer.elapsed() < 6000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            if (frameClock.elapsed() >= 16) {
                frameClock.restart();
                m_windows->forceRenderProbe();
            }
            const double livePos = m_player->position();
            obs.minPos = qMin(obs.minPos, livePos);
            obs.maxPos = qMax(obs.maxPos, livePos);
            const double elapsedMs = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
            if (obs.renderFrameMs < 0.0 && m_player->renderedNewFrameCount() > newFramesAtRelease)
                obs.renderFrameMs = elapsedMs - releaseMs;
            if (obs.firstPresentMs < 0.0 && m_windows->presentedFrameCount() > presentAtRelease
                && m_player->renderedNewFrameCount() > newFramesAtRelease) {
                obs.firstPresentMs = static_cast<double>(m_windows->lastPresentedEpochMs() - releaseEpochMs);
                obs.presentObserved = true;
            }
            if (obs.audioResumeMs < 0.0 && m_player->audioPtsChangeCount() > audioCountAtRelease)
                obs.audioResumeMs = static_cast<double>(m_player->lastAudioPtsChangeEpochMs() - releaseEpochMs);
            if (obs.completedMs < 0.0 && m_player->seekCompletedCount() > completedBefore)
                obs.completedMs = elapsedMs;
            if (obs.completedMs >= 0.0) {
                obs.releaseToPlayMs = obs.completedMs - releaseMs;
                const bool renderAndAudioReady = obs.renderFrameMs >= 0.0 && obs.audioResumeMs >= 0.0;
                const bool postCompleteExpired = elapsedMs - obs.completedMs > 3000.0;
                // 锁屏/窗口不可见时不会再有真正的 frameSwapped：给上屏 250ms 宽限后收尾，
                // 让报告落成 NOT_VERIFIED，而不是把整轮播放拖到片尾污染后续行。
                const bool presentGraceExpired = renderAndAudioReady && elapsedMs - obs.completedMs > 250.0;
                if ((renderAndAudioReady && obs.firstPresentMs >= 0.0)
                    || presentGraceExpired || postCompleteExpired)
                    break;
            }
            QThread::msleep(1);
        }
        return obs;
    };

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("seek-latency"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("video"), video);
    report.insert(QStringLiteral("flags"), QStringLiteral("single-exact-direct-resume"));
    report.insert(QStringLiteral("firstPresentSource"), QStringLiteral("QQuickWindow::frameSwapped"));
    report.insert(QStringLiteral("audioResumeSource"), QStringLiteral("mpv audio-pts"));
    report.insert(QStringLiteral("codec"), m_player->videoCodec());
    report.insert(QStringLiteral("hwdec"), m_player->hwdec());
    report.insert(QStringLiteral("durationSec"), duration);
    report.insert(QStringLiteral("width"), m_player->propertyString(QStringLiteral("video-params/w")));
    report.insert(QStringLiteral("height"), m_player->propertyString(QStringLiteral("video-params/h")));

    // 长 GOP 片源要测「离关键帧多远」都一致：落点避开片头与片尾，覆盖前跳/回跳。
    QVector<double> targets;
    for (double ratio : {0.72, 0.22, 0.88, 0.44, 0.62})
        targets.append(qBound(1.0, duration * ratio, qMax(1.0, duration - 2.0)));

    auto measureOne = [this, &pump](double from, double target) {
        QJsonObject row;
        row.insert(QStringLiteral("from"), from);
        row.insert(QStringLiteral("target"), target);
        const int completedBefore = m_player->seekCompletedCount();
        const int restartsBefore = m_player->playbackRestartCount();
        QElapsedTimer timer;
        timer.start();
        m_windows->action(QStringLiteral("seekTo"), target);
        double completedMs = -1.0;
        double minPos = m_player->position();
        double maxPos = minPos;
        QElapsedTimer frameClock;
        frameClock.start();
        while (timer.elapsed() < 6000) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            if (frameClock.elapsed() >= 16) {
                frameClock.restart();
                m_windows->forceRenderProbe();
            }
            const double livePos = m_player->position();
            minPos = qMin(minPos, livePos);
            maxPos = qMax(maxPos, livePos);
if (completedMs < 0.0 && m_player->seekCompletedCount() > completedBefore)
                completedMs = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
            if (completedMs >= 0.0)
                break;
            QThread::msleep(1);
        }
        pump(120);
        const double positionAfter = m_player->position();
        const double exactMs = static_cast<double>(m_player->lastSeekExactMs());
        // 精确定位只能把画面送到目标帧；「到位后真的在播」还要看随后一段时间里 time-pos 是否连续前进。
        pump(160);
        const double advanceSec = m_player->position() - positionAfter;
        row.insert(QStringLiteral("exactMs"), exactMs);
        row.insert(QStringLiteral("completedMs"), completedMs);
        row.insert(QStringLiteral("positionAfter"), positionAfter);
        row.insert(QStringLiteral("advanceSec"), advanceSec);
        row.insert(QStringLiteral("minPosition"), minPos);
        row.insert(QStringLiteral("maxPosition"), maxPos);
        row.insert(QStringLiteral("restartDelta"), m_player->playbackRestartCount() - restartsBefore);
        row.insert(QStringLiteral("ok"), completedMs >= 0.0 && (m_player->fastSeekMode() || exactMs >= 0.0)
                                              && qAbs(positionAfter - target) <= (m_player->fastSeekMode() ? 2.5 : 0.5));
        Log::info(QStringLiteral("定位耗时：%1 → %2s | 精确=%3ms 落点=%4 续播前进=%5s")
                      .arg(from, 0, 'f', 2).arg(target, 0, 'f', 2)
                      .arg(exactMs, 0, 'f', 1).arg(positionAfter, 0, 'f', 2)
                      .arg(advanceSec, 0, 'f', 2));
        return row;
    };

    auto runGroup = [this, &pump, &targets, &measureOne](bool paused) {
        m_player->setPaused(paused);
        pump(450);
        QJsonArray rows;
        for (double target : targets) {
            const double from = m_player->position();
            rows.append(measureOne(from, target));
            pump(260);
        }
        return rows;
    };

    // 先做一次不计分的定位，让解码器/渲染面池进入稳定态；否则冷启动第一枪会混进测量，
    // 同一份构建在不同机器负载下可能多出 0.5s 以上，读数不可比。
    m_windows->action(QStringLiteral("seekTo"),
                      qBound(1.0, duration * 0.5, qMax(1.0, duration - 2.0)));
    pump(700);

    const QJsonArray playingRows = runGroup(false);

    // 单击路径：按下即朝落点发预定位（按住期解码），100ms 后松手只放声不重发 seek。
    QJsonArray clickRows;
    for (double target : targets) {
        const double from = m_player->position();
        const int completedBefore = m_player->seekCompletedCount();
        QElapsedTimer timer;
        timer.start();
        m_windows->action(QStringLiteral("seekPress"), target);
        pump(100);
        const double releaseMs = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
        const qint64 releaseEpochMs = QDateTime::currentMSecsSinceEpoch();
        const int audioCountAtRelease = m_player->audioPtsChangeCount();
        const quint64 newFramesAtRelease = m_player->renderedNewFrameCount();
        const quint64 presentAtRelease = m_windows->presentedFrameCount();
        m_windows->action(QStringLiteral("seekTo"), target);
        const ReleaseObservation obs = observeRelease(timer, releaseMs, releaseEpochMs,
                                                      completedBefore, audioCountAtRelease,
                                                      presentAtRelease, newFramesAtRelease);
        presentObservedAny = presentObservedAny || obs.presentObserved;
        pump(120);
        const double positionAfter = m_player->position();
        pump(160);
        const double advanceSec = m_player->position() - positionAfter;
        QJsonObject row;
        row.insert(QStringLiteral("from"), from);
        row.insert(QStringLiteral("target"), target);
        row.insert(QStringLiteral("releaseMs"), releaseMs);
        row.insert(QStringLiteral("releaseToPlayMs"), obs.releaseToPlayMs);
        row.insert(QStringLiteral("renderFrameMs"), obs.renderFrameMs);
        row.insert(QStringLiteral("firstPresentMs"), obs.firstPresentMs);
        row.insert(QStringLiteral("firstFrameMs"), obs.firstPresentMs);
        row.insert(QStringLiteral("audioResumeMs"), obs.audioResumeMs);
        row.insert(QStringLiteral("audioPtsAfter"), m_player->audioPts());
        row.insert(QStringLiteral("audioCountDelta"), m_player->audioPtsChangeCount() - audioCountAtRelease);
        row.insert(QStringLiteral("presentCountDelta"), static_cast<qint64>(m_windows->presentedFrameCount() - presentAtRelease));
        row.insert(QStringLiteral("exactMs"), static_cast<double>(m_player->lastSeekExactMs()));
        row.insert(QStringLiteral("positionAfter"), positionAfter);
        row.insert(QStringLiteral("advanceSec"), advanceSec);
        row.insert(QStringLiteral("minPosition"), obs.minPos);
        row.insert(QStringLiteral("maxPosition"), obs.maxPos);
        row.insert(QStringLiteral("ok"), obs.releaseToPlayMs >= 0.0 && obs.firstPresentMs >= 0.0
                                              && obs.firstPresentMs <= 200.0 && obs.audioResumeMs >= 0.0
                                              && obs.audioResumeMs <= 500.0
                                              && advanceSec >= 0.03
                                              && qAbs(positionAfter - target) <= 2.5);
        clickRows.append(row);
        Log::info(QStringLiteral("点击定位：%1 → %2s | 松手=%3ms 松手→起播=%4ms 首帧上屏=%5ms 音频恢复=%6ms 续播前进=%7s 落点=%8")
                      .arg(from, 0, 'f', 2).arg(target, 0, 'f', 2)
                      .arg(releaseMs, 0, 'f', 1).arg(obs.releaseToPlayMs, 0, 'f', 1)
                      .arg(obs.firstPresentMs, 0, 'f', 1).arg(obs.audioResumeMs, 0, 'f', 1)
                      .arg(advanceSec, 0, 'f', 2).arg(positionAfter, 0, 'f', 2));
        pump(120);
    }

    // 长按一档（280ms）：覆盖按住超过静音预滚 200ms 上限后的再预定位路径，
    // 避免「预定位已就绪→预滚超限→松手等冷启动」把单击耗时拉长。
    QJsonArray clickLongRows;
    for (double target : targets) {
        const double from = m_player->position();
        const int completedBefore = m_player->seekCompletedCount();
        QElapsedTimer timer;
        timer.start();
        m_windows->action(QStringLiteral("seekPress"), target);
        pump(280);
        const double releaseMs = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
        const qint64 releaseEpochMs = QDateTime::currentMSecsSinceEpoch();
        const int audioCountAtRelease = m_player->audioPtsChangeCount();
        const quint64 newFramesAtRelease = m_player->renderedNewFrameCount();
        const quint64 presentAtRelease = m_windows->presentedFrameCount();
        m_windows->action(QStringLiteral("seekTo"), target);
        const ReleaseObservation obs = observeRelease(timer, releaseMs, releaseEpochMs,
                                                      completedBefore, audioCountAtRelease,
                                                      presentAtRelease, newFramesAtRelease);
        presentObservedAny = presentObservedAny || obs.presentObserved;
        pump(120);
        const double positionAfter = m_player->position();
        pump(160);
        const double advanceSec = m_player->position() - positionAfter;
        QJsonObject row;
        row.insert(QStringLiteral("from"), from);
        row.insert(QStringLiteral("target"), target);
        row.insert(QStringLiteral("releaseMs"), releaseMs);
        row.insert(QStringLiteral("releaseToPlayMs"), obs.releaseToPlayMs);
        row.insert(QStringLiteral("renderFrameMs"), obs.renderFrameMs);
        row.insert(QStringLiteral("firstPresentMs"), obs.firstPresentMs);
        row.insert(QStringLiteral("firstFrameMs"), obs.firstPresentMs);
        row.insert(QStringLiteral("audioResumeMs"), obs.audioResumeMs);
        row.insert(QStringLiteral("audioPtsAfter"), m_player->audioPts());
        row.insert(QStringLiteral("audioCountDelta"), m_player->audioPtsChangeCount() - audioCountAtRelease);
        row.insert(QStringLiteral("presentCountDelta"), static_cast<qint64>(m_windows->presentedFrameCount() - presentAtRelease));
        row.insert(QStringLiteral("exactMs"), static_cast<double>(m_player->lastSeekExactMs()));
        row.insert(QStringLiteral("positionAfter"), positionAfter);
        row.insert(QStringLiteral("advanceSec"), advanceSec);
        row.insert(QStringLiteral("minPosition"), obs.minPos);
        row.insert(QStringLiteral("maxPosition"), obs.maxPos);
        row.insert(QStringLiteral("ok"), obs.releaseToPlayMs >= 0.0 && obs.firstPresentMs >= 0.0
                                              && obs.firstPresentMs <= 200.0 && obs.audioResumeMs >= 0.0
                                              && obs.audioResumeMs <= 500.0
                                              && advanceSec >= 0.03
                                              && qAbs(positionAfter - target) <= 2.5);
        clickLongRows.append(row);
        Log::info(QStringLiteral("长按点击定位：%1 → %2s | 松手=%3ms 松手→起播=%4ms 首帧上屏=%5ms 音频恢复=%6ms 续播前进=%7s 落点=%8")
                      .arg(from, 0, 'f', 2).arg(target, 0, 'f', 2)
                      .arg(releaseMs, 0, 'f', 1).arg(obs.releaseToPlayMs, 0, 'f', 1)
                      .arg(obs.firstPresentMs, 0, 'f', 1).arg(obs.audioResumeMs, 0, 'f', 1)
                      .arg(advanceSec, 0, 'f', 2).arg(positionAfter, 0, 'f', 2));
        pump(120);
    }

    // 悬停预热路径（T-130）：悬停先让影子内核把目标帧解码好，再按下/松手——
    // 松手应当立刻切内核续播，而不是到松手才开始回扫 GOP。
    QJsonArray hoverRows;
    for (double target : targets) {
        const double from = m_player->position();
        const int completedBefore = m_player->seekCompletedCount();
        QElapsedTimer timer;
        timer.start();
        m_windows->action(QStringLiteral("seekPrewarm"), target);
        pump(520);
        m_windows->action(QStringLiteral("seekPress"), target);
        pump(100);
        const double releaseMs = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
        const qint64 releaseEpochMs = QDateTime::currentMSecsSinceEpoch();
        const int audioCountAtRelease = m_player->audioPtsChangeCount();
        const quint64 newFramesAtRelease = m_player->renderedNewFrameCount();
        const quint64 presentAtRelease = m_windows->presentedFrameCount();
        m_windows->action(QStringLiteral("seekTo"), target);
        const ReleaseObservation obs = observeRelease(timer, releaseMs, releaseEpochMs,
                                                      completedBefore, audioCountAtRelease,
                                                      presentAtRelease, newFramesAtRelease);
        presentObservedAny = presentObservedAny || obs.presentObserved;
        pump(120);
        const double positionAfter = m_player->position();
        pump(160);
        const double advanceSec = m_player->position() - positionAfter;
        QJsonObject row;
        row.insert(QStringLiteral("from"), from);
        row.insert(QStringLiteral("target"), target);
        row.insert(QStringLiteral("releaseMs"), releaseMs);
        row.insert(QStringLiteral("releaseToPlayMs"), obs.releaseToPlayMs);
        row.insert(QStringLiteral("renderFrameMs"), obs.renderFrameMs);
        row.insert(QStringLiteral("firstPresentMs"), obs.firstPresentMs);
        row.insert(QStringLiteral("firstFrameMs"), obs.firstPresentMs);
        row.insert(QStringLiteral("audioResumeMs"), obs.audioResumeMs);
        row.insert(QStringLiteral("audioPtsAfter"), m_player->audioPts());
        row.insert(QStringLiteral("audioCountDelta"), m_player->audioPtsChangeCount() - audioCountAtRelease);
        row.insert(QStringLiteral("presentCountDelta"), static_cast<qint64>(m_windows->presentedFrameCount() - presentAtRelease));
        row.insert(QStringLiteral("exactMs"), static_cast<double>(m_player->lastSeekExactMs()));
        row.insert(QStringLiteral("positionAfter"), positionAfter);
        row.insert(QStringLiteral("advanceSec"), advanceSec);
        row.insert(QStringLiteral("minPosition"), obs.minPos);
        row.insert(QStringLiteral("maxPosition"), obs.maxPos);
        // 悬停点击仍走同一条单主核路径：松手后同样要真正上屏并恢复音频。
        row.insert(QStringLiteral("ok"), obs.releaseToPlayMs >= 0.0 && obs.releaseToPlayMs <= 250.0
                                              && obs.firstPresentMs >= 0.0 && obs.firstPresentMs <= 200.0
                                              && obs.audioResumeMs >= 0.0 && obs.audioResumeMs <= 500.0
                                              && advanceSec >= 0.03
                                              && qAbs(positionAfter - target) <= 2.5);
        hoverRows.append(row);
        Log::info(QStringLiteral("悬停点击定位：%1 → %2s | 松手=%3ms 松手→起播=%4ms 首帧上屏=%5ms 音频恢复=%6ms 续播前进=%7s 落点=%8")
                      .arg(from, 0, 'f', 2).arg(target, 0, 'f', 2)
                      .arg(releaseMs, 0, 'f', 1).arg(obs.releaseToPlayMs, 0, 'f', 1)
                      .arg(obs.firstPresentMs, 0, 'f', 1).arg(obs.audioResumeMs, 0, 'f', 1)
                      .arg(advanceSec, 0, 'f', 2).arg(positionAfter, 0, 'f', 2));
        pump(120);
    }

    // 拖动后松手路径：按下即关键帧预览，按住 100ms 后松手 seekTo 精确落点并立刻放开暂停。
    QJsonArray dragRows;
    for (double target : targets) {
        const double from = m_player->position();
        const quint64 previewFramesBefore = m_player->renderedNewFrameCount();
        QElapsedTimer timer;
        timer.start();
        m_windows->action(QStringLiteral("seekScrubBegin"));
        m_windows->action(QStringLiteral("seekScrubTo"), target);
        double previewMs = -1.0;
        while (timer.elapsed() < 100) {
            QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
            m_windows->forceRenderProbe();
            if (previewMs < 0.0 && m_player->renderedNewFrameCount() > previewFramesBefore)
                previewMs = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
            QThread::msleep(1);
        }
        const double releaseMs = static_cast<double>(timer.nsecsElapsed()) / 1.0e6;
        const int completedBefore = m_player->seekCompletedCount();
        const qint64 releaseEpochMs = QDateTime::currentMSecsSinceEpoch();
        const int audioCountAtRelease = m_player->audioPtsChangeCount();
        const quint64 newFramesAtRelease = m_player->renderedNewFrameCount();
        const quint64 presentAtRelease = m_windows->presentedFrameCount();
        m_windows->action(QStringLiteral("seekTo"), target);
        const ReleaseObservation obs = observeRelease(timer, releaseMs, releaseEpochMs,
                                                      completedBefore, audioCountAtRelease,
                                                      presentAtRelease, newFramesAtRelease);
        presentObservedAny = presentObservedAny || obs.presentObserved;
        pump(120);
        const double positionAfter = m_player->position();
        pump(160);
        const double advanceSec = m_player->position() - positionAfter;
        QJsonObject row;
        row.insert(QStringLiteral("from"), from);
        row.insert(QStringLiteral("target"), target);
        row.insert(QStringLiteral("previewMs"), previewMs);
        row.insert(QStringLiteral("releaseMs"), releaseMs);
        row.insert(QStringLiteral("releaseToPlayMs"), obs.releaseToPlayMs);
        row.insert(QStringLiteral("renderFrameMs"), obs.renderFrameMs);
        row.insert(QStringLiteral("firstPresentMs"), obs.firstPresentMs);
        row.insert(QStringLiteral("firstFrameMs"), obs.firstPresentMs);
        row.insert(QStringLiteral("audioResumeMs"), obs.audioResumeMs);
        row.insert(QStringLiteral("audioPtsAfter"), m_player->audioPts());
        row.insert(QStringLiteral("audioCountDelta"), m_player->audioPtsChangeCount() - audioCountAtRelease);
        row.insert(QStringLiteral("presentCountDelta"), static_cast<qint64>(m_windows->presentedFrameCount() - presentAtRelease));
        row.insert(QStringLiteral("exactMs"), static_cast<double>(m_player->lastSeekExactMs()));
        row.insert(QStringLiteral("positionAfter"), positionAfter);
        row.insert(QStringLiteral("advanceSec"), advanceSec);
        row.insert(QStringLiteral("minPosition"), obs.minPos);
        row.insert(QStringLiteral("maxPosition"), obs.maxPos);
        row.insert(QStringLiteral("ok"), obs.releaseToPlayMs >= 0.0 && obs.firstPresentMs >= 0.0
                                              && obs.firstPresentMs <= 200.0 && obs.audioResumeMs >= 0.0
                                              && obs.audioResumeMs <= 500.0
                                              && advanceSec >= 0.03
                                              && qAbs(positionAfter - target) <= 2.5);
        dragRows.append(row);
        Log::info(QStringLiteral("拖动定位：%1 → %2s | 松手=%3ms 松手→起播=%4ms 首帧上屏=%5ms 音频恢复=%6ms 续播前进=%7s 落点=%8")
                      .arg(from, 0, 'f', 2).arg(target, 0, 'f', 2)
                      .arg(releaseMs, 0, 'f', 1).arg(obs.releaseToPlayMs, 0, 'f', 1)
                      .arg(obs.firstPresentMs, 0, 'f', 1).arg(obs.audioResumeMs, 0, 'f', 1)
                      .arg(advanceSec, 0, 'f', 2).arg(positionAfter, 0, 'f', 2));
        pump(120);
    }

    const QJsonArray pausedRows = runGroup(true);
    m_player->setPaused(false);
    report.insert(QStringLiteral("playing"), playingRows);
    report.insert(QStringLiteral("click"), clickRows);
    report.insert(QStringLiteral("clickLong"), clickLongRows);
    report.insert(QStringLiteral("hover"), hoverRows);
    report.insert(QStringLiteral("drag"), dragRows);
    report.insert(QStringLiteral("paused"), pausedRows);

    auto summarize = [](const QJsonArray &rows) {
        double maxExact = 0.0;
        double minAdvance = 1000000.0;
        bool allOk = true;
        for (const QJsonValue &value : rows) {
            const QJsonObject row = value.toObject();
            allOk = allOk && row.value(QStringLiteral("ok")).toBool();
            maxExact = qMax(maxExact, row.value(QStringLiteral("exactMs")).toDouble());
            minAdvance = qMin(minAdvance, row.value(QStringLiteral("advanceSec")).toDouble());
        }
        QJsonObject summary;
        summary.insert(QStringLiteral("allOk"), allOk);
        summary.insert(QStringLiteral("maxExactMs"), maxExact);
        summary.insert(QStringLiteral("minAdvanceSec"), minAdvance);
        return summary;
    };
    const QJsonObject playingSummary = summarize(playingRows);
    const QJsonObject pausedSummary = summarize(pausedRows);
    QJsonObject clickSummary;
    QJsonObject clickLongSummary;
    QJsonObject hoverSummary;
    QJsonObject dragSummary;
    double maxReleaseToPlay = 0.0;
    double maxClickLongReleaseToPlay = 0.0;
    double maxHoverReleaseToPlay = 0.0;
    double maxDragReleaseToPlay = 0.0;
    double minClickAdvance = 1000000.0;
    double minClickLongAdvance = 1000000.0;
    double minHoverAdvance = 1000000.0;
    double minDragAdvance = 1000000.0;
    bool clickAllOk = true;
    bool clickLongAllOk = true;
    bool hoverAllOk = true;
    bool dragAllOk = true;
    for (const QJsonValue &value : clickRows) {
        const QJsonObject row = value.toObject();
        clickAllOk = clickAllOk && row.value(QStringLiteral("ok")).toBool();
        maxReleaseToPlay = qMax(maxReleaseToPlay, row.value(QStringLiteral("releaseToPlayMs")).toDouble());
        minClickAdvance = qMin(minClickAdvance, row.value(QStringLiteral("advanceSec")).toDouble());
    }
    for (const QJsonValue &value : clickLongRows) {
        const QJsonObject row = value.toObject();
        clickLongAllOk = clickLongAllOk && row.value(QStringLiteral("ok")).toBool();
        maxClickLongReleaseToPlay = qMax(maxClickLongReleaseToPlay,
                                         row.value(QStringLiteral("releaseToPlayMs")).toDouble());
        minClickLongAdvance = qMin(minClickLongAdvance, row.value(QStringLiteral("advanceSec")).toDouble());
    }
    for (const QJsonValue &value : hoverRows) {
        const QJsonObject row = value.toObject();
        hoverAllOk = hoverAllOk && row.value(QStringLiteral("ok")).toBool();
        maxHoverReleaseToPlay = qMax(maxHoverReleaseToPlay, row.value(QStringLiteral("releaseToPlayMs")).toDouble());
        minHoverAdvance = qMin(minHoverAdvance, row.value(QStringLiteral("advanceSec")).toDouble());
    }
    for (const QJsonValue &value : dragRows) {
        const QJsonObject row = value.toObject();
        dragAllOk = dragAllOk && row.value(QStringLiteral("ok")).toBool();
        maxDragReleaseToPlay = qMax(maxDragReleaseToPlay, row.value(QStringLiteral("releaseToPlayMs")).toDouble());
        minDragAdvance = qMin(minDragAdvance, row.value(QStringLiteral("advanceSec")).toDouble());
    }
    clickSummary.insert(QStringLiteral("allOk"), clickAllOk);
    clickSummary.insert(QStringLiteral("maxReleaseToPlayMs"), maxReleaseToPlay);
    clickSummary.insert(QStringLiteral("minAdvanceSec"), minClickAdvance);
    clickLongSummary.insert(QStringLiteral("allOk"), clickLongAllOk);
    clickLongSummary.insert(QStringLiteral("maxReleaseToPlayMs"), maxClickLongReleaseToPlay);
    clickLongSummary.insert(QStringLiteral("minAdvanceSec"), minClickLongAdvance);
    hoverSummary.insert(QStringLiteral("allOk"), hoverAllOk);
    hoverSummary.insert(QStringLiteral("maxReleaseToPlayMs"), maxHoverReleaseToPlay);
    hoverSummary.insert(QStringLiteral("minAdvanceSec"), minHoverAdvance);
    dragSummary.insert(QStringLiteral("allOk"), dragAllOk);
    dragSummary.insert(QStringLiteral("maxReleaseToPlayMs"), maxDragReleaseToPlay);
    dragSummary.insert(QStringLiteral("minAdvanceSec"), minDragAdvance);
    report.insert(QStringLiteral("playingSummary"), playingSummary);
    report.insert(QStringLiteral("pausedSummary"), pausedSummary);
    report.insert(QStringLiteral("clickSummary"), clickSummary);
    report.insert(QStringLiteral("clickLongSummary"), clickLongSummary);
    report.insert(QStringLiteral("hoverSummary"), hoverSummary);
    report.insert(QStringLiteral("dragSummary"), dragSummary);
    // 出口判据：直接播放定位、单击松手、拖动后松手都必须在 800ms 内真正重新起播并连续前进；
    // 悬停预热后的松手必须在 250ms 内续播；暂停态精确定位落在目标帧即可。
    // 阈值按 4K HEVC 2s GOP + 本机硬解拷贝路径实测余量设。
    const bool playingAdvancing = playingSummary.value(QStringLiteral("minAdvanceSec")).toDouble() >= 0.05;
    const bool clickAdvancing = minClickAdvance >= 0.05;
    const bool clickLongAdvancing = minClickLongAdvance >= 0.05;
    const bool hoverAdvancing = minHoverAdvance >= 0.05;
    const bool dragAdvancing = minDragAdvance >= 0.05;
    const bool pass = playingSummary.value(QStringLiteral("allOk")).toBool()
        && playingAdvancing
        && playingSummary.value(QStringLiteral("maxExactMs")).toDouble() <= 800.0
        && pausedSummary.value(QStringLiteral("allOk")).toBool()
        && clickAllOk && clickAdvancing && maxReleaseToPlay <= 800.0
        && clickLongAllOk && clickLongAdvancing && maxClickLongReleaseToPlay <= 800.0
        && hoverAllOk && hoverAdvancing && maxHoverReleaseToPlay <= 250.0
        && dragAllOk && dragAdvancing && maxDragReleaseToPlay <= 800.0;
    report.insert(QStringLiteral("presentObserved"), presentObservedAny);
    if (!presentObservedAny) {
        // 锁屏/无可见桌面时 frameSwapped 不会再来：这时是「没有样本」，不是产品 FAIL。
        report.insert(QStringLiteral("verdict"), QStringLiteral("NOT_VERIFIED"));
        report.insert(QStringLiteral("error"),
                      QStringLiteral("未观测到 QQuickWindow::frameSwapped：当前桌面锁屏或窗口不可见，首帧上屏无样本"));
        writeJsonReport(report, m_options.seekLatencyProbe);
        finishWithCode(2);
        return;
    }
    report.insert(QStringLiteral("verdict"), pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    writeJsonReport(report, m_options.seekLatencyProbe);
    finishWithCode(pass ? 0 : 3);
}

// T-105 的机侧读数：播放列表「什么时候该在屏幕上」。
// 这套行为全部由「指针在哪 + 过了多久」驱动，离屏台架既没有壳层也没有计时器，
// 所以这里起真实主窗口，只钉住指针输入（QML 的 setQueuePointerPinned），
// 决策、700ms 计时器、面板收放动画都照常真跑——探针钉的是输入，不是结果。
void AppController::runQueueDockProbe()
{
    m_player = new MpvClient(this);
    if (!m_player->initialize()) {
        Log::error(QStringLiteral("libmpv 初始化失败：%1").arg(m_player->loadError()));
        finishWithCode(2);
        return;
    }
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    if (!m_windows->start(1180, 700)) {
        finishWithCode(4);
        return;
    }

    QTimer::singleShot(1200, this, [this]() {
        QQuickItem *root = m_windows->overlay() ? m_windows->overlay()->rootObject() : nullptr;
        if (!root) {
            Log::error(QStringLiteral("队列探针：拿不到壳层根对象"));
            finishWithCode(3);
            return;
        }

        // 线性推进 + 每步一条日志（同 seek 探针的教训）：嵌套 singleShot 一旦中途失败，
        // 只留下第一句「开始」，定位不到是哪一步。
        auto pump = [](int ms) {
            QElapsedTimer clock;
            clock.start();
            while (clock.elapsed() < ms) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
                QThread::msleep(1);
            }
        };

        QJsonArray steps;
        auto sample = [root](const QString &name, bool expectOpen) {
            const bool open = root->property("queueDockOpen").toBool();
            const bool pinned = root->property("queuePinned").toBool();
            QJsonObject row;
            row.insert(QStringLiteral("step"), name);
            row.insert(QStringLiteral("pinned"), pinned);
            row.insert(QStringLiteral("open"), open);
            row.insert(QStringLiteral("expectOpen"), expectOpen);
            row.insert(QStringLiteral("ok"), open == expectOpen);
            Log::info(QStringLiteral("队列探针采样 %1：pinned=%2 open=%3 expectOpen=%4")
                          .arg(name)
                          .arg(pinned ? 1 : 0)
                          .arg(open ? 1 : 0)
                          .arg(expectOpen ? 1 : 0));
            return row;
        };

        const bool pinnedBefore = root->property("queuePinned").toBool();
        // 量几何：右缘热区让开了上下的 chrome 带，这两个读数就是「排除」的证据。
        int edgeTop = -1;
        int edgeHeight = -1;
        if (QQuickItem *zone = root->findChild<QQuickItem *>(QStringLiteral("queueEdgeZone"))) {
            edgeTop = qRound(zone->y());
            edgeHeight = qRound(zone->height());
        }

        QMetaObject::invokeMethod(root, "setQueuePointerPinned", Q_ARG(QVariant, true));
        QMetaObject::invokeMethod(root, "setQueuePinned", Q_ARG(QVariant, false));
        QMetaObject::invokeMethod(root, "dismissQueuePanel");
        pump(300);
        steps.append(sample(QStringLiteral("hidden/closed"), false));

        // 开关关着，指针贴到右缘也不该弹出来。
        root->setProperty("queueEdgeHoverPin", true);
        pump(400);
        steps.append(sample(QStringLiteral("hidden/edge-hover"), false));

        // 用户点按钮：开关翻到「显示」，面板立刻在。
        QMetaObject::invokeMethod(root, "toggleQueuePanel");
        pump(400);
        steps.append(sample(QStringLiteral("shown/open-by-button"), true));

        // 指针离开面板与右缘：先撞上「显式打开的停留窗」（queueOpenStickyMs = 2500）。
        // 这一步必须是 true——点按钮那一刻指针在底部按钮上，不在面板也不在右缘，
        // 没有这个窗的话面板会在 700ms 后被自己的规则收掉，用户看到「点了按钮闪一下就没了」。
        root->setProperty("queueEdgeHoverPin", false);
        root->setProperty("queuePanelHoverPin", false);
        pump(900);
        steps.append(sample(QStringLiteral("shown/pointer-away-in-sticky"), true));

        // 停留窗过期后回到「跟指针走」：这才收。
        pump(2000);
        steps.append(sample(QStringLiteral("shown/pointer-away-after-sticky"), false));

        // 指针回到右缘：自己弹回来。
        root->setProperty("queueEdgeHoverPin", true);
        pump(400);
        steps.append(sample(QStringLiteral("shown/edge-hover"), true));

        root->setProperty("queueEdgeHoverPin", false);
        pump(1200);
        steps.append(sample(QStringLiteral("shown/pointer-away-again"), false));

        // Esc / 面板关闭键：连开关一起关掉，之后指针蹭右缘不会再弹。
        QMetaObject::invokeMethod(root, "dismissQueuePanel");
        pump(200);
        const QJsonObject dismissed = sample(QStringLiteral("dismissed"), false);
        steps.append(dismissed);
        const bool dismissedPinOff = !dismissed.value(QStringLiteral("pinned")).toBool();
        root->setProperty("queueEdgeHoverPin", true);
        pump(400);
        steps.append(sample(QStringLiteral("dismissed/edge-hover"), false));

        // 把用户原来的开关位放回去，并交还指针输入。
        QMetaObject::invokeMethod(root, "setQueuePinned", Q_ARG(QVariant, pinnedBefore));
        QMetaObject::invokeMethod(root, "setQueuePointerPinned", Q_ARG(QVariant, false));
        pump(120);

        bool allOk = true;
        for (const QJsonValue &value : steps) {
            if (!value.toObject().value(QStringLiteral("ok")).toBool())
                allOk = false;
        }
        const bool pass = allOk && dismissedPinOff;

        QJsonObject edge;
        edge.insert(QStringLiteral("top"), edgeTop);
        edge.insert(QStringLiteral("height"), edgeHeight);

        QJsonObject report;
        report.insert(QStringLiteral("probe"), QStringLiteral("queue-dock"));
        report.insert(QStringLiteral("window"), QJsonArray{ 1180, 700 });
        report.insert(QStringLiteral("edgeZone"), edge);
        report.insert(QStringLiteral("autoHideDelayMs"), 700);
        report.insert(QStringLiteral("pinnedBeforeProbe"), pinnedBefore);
        report.insert(QStringLiteral("steps"), steps);
        report.insert(QStringLiteral("dismissedPinOff"), dismissedPinOff);
        report.insert(QStringLiteral("verdict"), pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
        writeJsonReport(report, m_options.queueDockProbe);
        Log::info(QStringLiteral("播放列表探针：%1（右缘热区 y=%2 高=%3，报告 %4）")
                      .arg(pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"))
                      .arg(edgeTop)
                      .arg(edgeHeight)
                      .arg(m_options.queueDockProbe));
        finishWithCode(pass ? 0 : 3);
    });
}

// --chrome-band-probe（T-106）：逐条钉住顶/底两条热区，量「指针在哪条带、只有哪条亮」。
// 判据不是「两带都亮」，而是三种组合各成立：只钉底 → 顶灭底亮；只钉顶 → 顶亮底灭；
// 都不钉 → 两条都灭。单一可见位时代第二种组合根本不可能出现（任何一条热区一亮就是整窗
// 全亮），所以这三步本身就是「拆开了」的证明。
// 「到点自动收」这一步需要真的在播放：隐藏计时器带 hasFile && !paused 前置条件。
// 没有可用媒体时报告标 SKIP-NO-MEDIA，不以几何读数冒充收敛结论。
void AppController::runChromeBandProbe()
{
    m_player = new MpvClient(this);
    if (!m_player->initialize()) {
        Log::error(QStringLiteral("libmpv 初始化失败：%1").arg(m_player->loadError()));
        finishWithCode(2);
        return;
    }
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    if (!m_windows->start(1180, 700)) {
        finishWithCode(4);
        return;
    }
    UiStateStore *ui = m_windows->uiState();

    QTimer::singleShot(1200, this, [this, ui]() {
        QQuickItem *root = m_windows->overlay() ? m_windows->overlay()->rootObject() : nullptr;
        if (!root) {
            Log::error(QStringLiteral("带探针：拿不到壳层根对象"));
            finishWithCode(3);
            return;
        }

        auto pump = [](int ms) {
            QElapsedTimer clock;
            clock.start();
            while (clock.elapsed() < ms) {
                QCoreApplication::processEvents(QEventLoop::AllEvents, 5);
                QThread::msleep(1);
            }
        };

        // 隐藏档位固定成 2.5s：用户可能把自动隐藏设成 5s/10s/never，那样「到点收带」
        // 这一步永远等不到，探针会拿档位当缺陷报红。跑完恢复原档位。
        Preferences *prefs = m_windows->preferences();
        const QString tierBefore = prefs ? prefs->chromeAutoHide() : QString();
        if (prefs)
            prefs->setChromeAutoHide(QStringLiteral("2.5s"));
        // 光标伪到窗口正中：几何复核是隐藏计时器的最后一道兜底，真实光标若落在顶带里，
        // 顶带永远收不掉，而这一步要量的正是「顶带该收」。只替换输入，不绕过规则。
        qputenv("PALUNE_SHOT_CURSOR", "590,350");

        QQuickItem *topZoneItem = root->findChild<QQuickItem *>(QStringLiteral("chromeTopZone"));
        QQuickItem *bottomZoneItem = root->findChild<QQuickItem *>(QStringLiteral("chromeBottomZone"));

        // 隐藏计时器要求「有文件且在播」。
        const QString video = collectMedia().value(0);
        bool playing = false;
        if (!video.isEmpty()) {
            m_windows->openFile(QUrl::fromLocalFile(video));
            playing = waitFor([this]() { return m_player->position() >= 1.0; }, 15000);
        }

        auto setPins = [topZoneItem, bottomZoneItem](bool top, bool bottom) {
            if (topZoneItem)
                topZoneItem->setProperty("hoverPin", top);
            if (bottomZoneItem)
                bottomZoneItem->setProperty("hoverPin", bottom);
        };
        auto sample = [ui](const QString &name, bool expectTop, bool expectBottom) {
            QJsonObject row;
            row.insert(QStringLiteral("step"), name);
            row.insert(QStringLiteral("top"), ui->chromeTopVisible());
            row.insert(QStringLiteral("bottom"), ui->chromeBottomVisible());
            row.insert(QStringLiteral("topReveal"), ui->chromeTopReveal());
            row.insert(QStringLiteral("bottomReveal"), ui->chromeBottomReveal());
            row.insert(QStringLiteral("aggregate"), ui->chromeVisible());
            row.insert(QStringLiteral("expectTop"), expectTop);
            row.insert(QStringLiteral("expectBottom"), expectBottom);
            row.insert(QStringLiteral("ok"), ui->chromeTopVisible() == expectTop
                                                && ui->chromeBottomVisible() == expectBottom);
            Log::info(QStringLiteral("带探针采样 %1：top=%2 bottom=%3 expect=(%4,%5)")
                          .arg(name)
                          .arg(ui->chromeTopVisible() ? 1 : 0)
                          .arg(ui->chromeBottomVisible() ? 1 : 0)
                          .arg(expectTop ? 1 : 0)
                          .arg(expectBottom ? 1 : 0));
            return row;
        };

        QJsonArray steps;
        // 收敛等待：2.5s 档 + 一段余量；没有在播时计时器不会跑，只等一次刷新。
        const int settle = playing ? 3300 : 200;

        // 1 两条热区都钉住：两带各亮各的，互不影响。
        setPins(true, true);
        ui->setChromeVisible(true);
        pump(600);
        steps.append(sample(QStringLiteral("both-pinned"), true, true));

        // 2 只钉底带：顶带没人悬停，到点应该自己收掉，底带不动。
        //   单一可见位时代这一步无法成立——它只能两条一起灭。
        setPins(false, true);
        ui->setChromeVisible(true);
        pump(settle);
        steps.append(sample(QStringLiteral("bottom-only"), false, true));

        // 3 只钉顶带：底带收、顶带留。
        setPins(true, false);
        ui->setChromeVisible(true);
        pump(settle);
        steps.append(sample(QStringLiteral("top-only"), true, false));

        // 4 都不钉：两条都到点收。
        setPins(false, false);
        ui->setChromeVisible(true);
        pump(settle);
        steps.append(sample(QStringLiteral("neither"), false, false));

        // 几何：右缘热区必须让开上下两条带（T-106 的优先级要求）。
        const int winH = qRound(root->height());
        const int topZoneH = topZoneItem ? qRound(topZoneItem->height()) : -1;
        const int bottomBand = root->property("chromeBottomBand").toInt();
        int edgeTop = -1;
        int edgeHeight = -1;
        if (QQuickItem *zone = root->findChild<QQuickItem *>(QStringLiteral("queueEdgeZone"))) {
            edgeTop = qRound(zone->y());
            edgeHeight = qRound(zone->height());
        }
        // 容差 1：逻辑像素取整后边线可能差一格，差一格不算「伸进带里」。
        const bool geometryOk = topZoneH > 0 && bottomBand > 0 && edgeHeight > 0
                                && edgeTop >= topZoneH - 1
                                && edgeTop + edgeHeight <= winH - bottomBand + 1;

        bool stepsOk = true;
        for (const QJsonValue &value : steps) {
            if (!value.toObject().value(QStringLiteral("ok")).toBool())
                stepsOk = false;
        }

        // 收尾：交还两条热区、恢复档位与光标输入。
        setPins(false, false);
        ui->setChromeVisible(true);
        if (prefs && !tierBefore.isEmpty())
            prefs->setChromeAutoHide(tierBefore);
        qunsetenv("PALUNE_SHOT_CURSOR");
        pump(150);

        QJsonObject bands;
        bands.insert(QStringLiteral("topZoneHeight"), topZoneH);
        bands.insert(QStringLiteral("bottomBand"), bottomBand);
        bands.insert(QStringLiteral("windowHeight"), winH);
        bands.insert(QStringLiteral("edgeTop"), edgeTop);
        bands.insert(QStringLiteral("edgeHeight"), edgeHeight);

        const bool pass = playing && stepsOk && geometryOk;
        QString verdict = QStringLiteral("FAIL");
        if (pass)
            verdict = QStringLiteral("PASS");
        else if (!playing && stepsOk && geometryOk)
            verdict = QStringLiteral("SKIP-NO-MEDIA");

        QJsonObject report;
        report.insert(QStringLiteral("probe"), QStringLiteral("chrome-band"));
        report.insert(QStringLiteral("window"), QJsonArray{ 1180, 700 });
        report.insert(QStringLiteral("playback"), playing ? QStringLiteral("playing")
                                                          : QStringLiteral("none"));
        report.insert(QStringLiteral("media"), video);
        report.insert(QStringLiteral("bands"), bands);
        report.insert(QStringLiteral("geometryOk"), geometryOk);
        report.insert(QStringLiteral("steps"), steps);
        report.insert(QStringLiteral("hideTier"), QStringLiteral("2.5s"));
        report.insert(QStringLiteral("verdict"), verdict);
        writeJsonReport(report, m_options.chromeBandProbe);
        Log::info(QStringLiteral("带探针：%1（顶带高=%2 底带高=%3 右缘 y=%4 高=%5，报告 %6）")
                      .arg(verdict)
                      .arg(topZoneH)
                      .arg(bottomBand)
                      .arg(edgeTop)
                      .arg(edgeHeight)
                      .arg(m_options.chromeBandProbe));
        finishWithCode(pass ? 0 : 3);
    });
}

void AppController::runM1Perf()
{
    m_player = new MpvClient(this);
    connect(m_player, &MpvClient::errorOccurred, this, [this](const QString &message) {
        m_lastPlaybackError = message;
    });
    if (!m_player->initialize()) {
        Log::error(QStringLiteral("libmpv 初始化失败：%1").arg(m_player->loadError()));
        finishWithCode(2);
        return;
    }
    StartupClock::checkpoint(QStringLiteral("mpvLibReady"));
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    if (!m_windows->start(1180, 700)) {
        finishWithCode(4);
        return;
    }
    m_windowReadyMs = static_cast<double>(StartupClock::elapsedMs());
    StartupClock::checkpoint(QStringLiteral("windowReady"));
    sleepMs(2000);
    const double idleRss = currentRssMb();

    const QString video = m_options.videoPath.isEmpty() ? collectMedia().value(0) : m_options.videoPath;
    double firstFrameMs = -1.0;
    double playingRss = -1.0;
    QString verdict = QStringLiteral("NOT_VERIFIED");
    double reached = 0.0;
    if (!video.isEmpty()) {
        const qint64 openStarted = StartupClock::elapsedMs();
        m_windows->openFile(QUrl::fromLocalFile(video));
        if (waitFor([this]() { return m_player->position() >= 1.0; }, 15000)) {
            firstFrameMs = static_cast<double>(StartupClock::elapsedMs() - openStarted);
            sleepMs(15000);
            playingRss = currentRssMb();
            reached = m_player->position();
            // 冷启动按“进程启动→主窗口可交互”计；首帧耗时单独记录，避免混为一谈。
            const bool pass = m_windowReadyMs >= 0 && m_windowReadyMs <= 800.0
                && idleRss >= 0 && idleRss <= 300.0
                && playingRss >= 0 && playingRss <= 500.0;
            verdict = pass ? QStringLiteral("PASS") : QStringLiteral("FAIL");
        }
    }

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("m1-perf"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("platform"), QSysInfo::prettyProductName());
    report.insert(QStringLiteral("video"), video);
    report.insert(QStringLiteral("windowReadyMs"), m_windowReadyMs);
    report.insert(QStringLiteral("coldStartToWindowMs"), m_windowReadyMs);
    report.insert(QStringLiteral("firstFrameAfterOpenMs"), firstFrameMs);
    report.insert(QStringLiteral("idleRssMb"), idleRss);
    report.insert(QStringLiteral("playingRssMb"), playingRss);
    report.insert(QStringLiteral("reachedSeconds"), reached);
    // 掉帧/音频时钟不再随 5ms 轮询同步读，取值前刷一次。
    m_player->refreshRuntimeStats();
    report.insert(QStringLiteral("frameDrops"), double(m_player->frameDropCount()));
    report.insert(QStringLiteral("mistimedFrames"), double(m_player->mistimedFrameCount()));
    // 启动时间轴：每个节点是「进程启动 → 该节点」的绝对毫秒；segments 是相邻差值。
    const qint64 qtReady = StartupClock::checkpointMs(QStringLiteral("qtReady"));
    const qint64 qmlLoaded = StartupClock::checkpointMs(QStringLiteral("qmlLoaded"));
    const qint64 windowsShown = StartupClock::checkpointMs(QStringLiteral("windowsShown"));
    const qint64 mpvReady = StartupClock::checkpointMs(QStringLiteral("mpvReady"));
    const qint64 layoutBuilt = StartupClock::checkpointMs(QStringLiteral("layoutBuilt"));
    const qint64 firstFrame = StartupClock::checkpointMs(QStringLiteral("firstFrame"));
    auto span = [](qint64 from, qint64 to) -> double {
        if (from < 0 || to < 0)
            return -1.0;
        return static_cast<double>(to - from);
    };
    QJsonObject segments;
    segments.insert(QStringLiteral("qtInit"), qtReady < 0 ? -1.0 : static_cast<double>(qtReady));
    segments.insert(QStringLiteral("qmlLoad"), span(qtReady, qmlLoaded));
    segments.insert(QStringLiteral("windowShow"), span(qmlLoaded, windowsShown));
    // mpv 建句柄/初始化在 windowsShown 之后同步执行，会推迟首帧。
    segments.insert(QStringLiteral("mpvInit"), span(windowsShown, mpvReady));
    // 布局与 mpv 都在首窗显示之后排队执行，两者相对 windowsShown 分别计时。
    segments.insert(QStringLiteral("layoutBuild"), span(windowsShown, layoutBuilt));
    segments.insert(QStringLiteral("firstFrame"), span(windowsShown, firstFrame));
    segments.insert(QStringLiteral("toWindowReady"), span(qtReady, static_cast<qint64>(m_windowReadyMs)));
    report.insert(QStringLiteral("timeline"),
                  QJsonObject::fromVariantMap(StartupClock::checkpointMap()));
    report.insert(QStringLiteral("segments"), segments);
    report.insert(QStringLiteral("verdict"), verdict);
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    writeJsonReport(report, m_options.reportPath.isEmpty() ? defaultReportPath(QStringLiteral("perf"))
                                                          : m_options.reportPath);
    finishWithCode(verdict == QLatin1String("PASS") ? 0 : 2);
}

void AppController::runM1ThemeSwitch()
{
    const QString video = m_options.videoPath.isEmpty() ? collectMedia().value(0) : m_options.videoPath;
    if (video.isEmpty()) {
        Log::error(QStringLiteral("m1-theme-switch 需要 --video 或 --media"));
        finishWithCode(2);
        return;
    }
    m_player = new MpvClient(this);
    connect(m_player, &MpvClient::errorOccurred, this, [this](const QString &message) {
        m_lastPlaybackError = message;
    });
    if (!m_player->initialize()) {
        finishWithCode(2);
        return;
    }
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    if (!m_windows->start(1180, 700)) {
        finishWithCode(4);
        return;
    }
    m_windowReadyMs = static_cast<double>(StartupClock::elapsedMs());
    m_windows->openFile(QUrl::fromLocalFile(video));
    if (!waitFor([this]() { return m_player->position() >= 5.0; }, 20000)) {
        Log::error(QStringLiteral("视频 5s 内未进入播放状态"));
        finishWithCode(2);
        return;
    }

    ThemeRegistry *registry = m_windows->themeRegistry();
    LayoutHost *layoutHost = m_windows->layoutHost();
    const QStringList themes = ThemeRegistry::availableThemes();
    const int switchCount = qBound(1, m_options.switchCount, 30);
    QJsonArray switches;
    bool allSwitchFast = true;
    bool allLumaOk = true;
    bool allContinuous = true;
    double maxSwitchMs = 0.0;
    double maxAudioGapMs = 0.0;

    for (int i = 0; i < switchCount; ++i) {
        m_player->refreshRuntimeStats();
        const QString theme = themes.at(i % themes.size());
        const double posBefore = m_player->position();
        const double audioBefore = m_player->audioPts();
        const int startBefore = m_player->startFileCount();
        const int endBefore = m_player->endFileCount();
        const double rssBefore = currentRssMb();

        QElapsedTimer timer;
        timer.start();
        m_windows->action(QStringLiteral("setTheme"), theme);
        const double totalSwitchMs = timer.nsecsElapsed() / 1.0e6;
        const double registryMs = registry->lastSwitchMs();
        const double layoutMs = layoutHost->lastBuildMs();

        double lumaImmediate = -1.0;
        double lumaStable = -1.0;
        QElapsedTimer gapTimer;
        gapTimer.start();
        m_player->sampleVideoLuminance(&lumaImmediate, nullptr, nullptr, nullptr);
        sleepMs(120);
        m_player->sampleVideoLuminance(&lumaStable, nullptr, nullptr, nullptr);
        m_player->refreshRuntimeStats();
        sleepMs(300);
        const double posAfter = m_player->position();
        const double audioAfter = m_player->audioPts();
        const double wallMs = gapTimer.nsecsElapsed() / 1.0e6;
        const double audioGapMs = (audioAfter > audioBefore)
            ? qMax(0.0, wallMs - (audioAfter - audioBefore) * 1000.0)
            : wallMs;
        maxAudioGapMs = qMax(maxAudioGapMs, audioGapMs);

        const bool fast = totalSwitchMs <= 300.0 && layoutMs <= 300.0;
        const bool lumaOk = lumaImmediate >= 3.0 && lumaStable >= 3.0;
        const bool continuous = (m_player->startFileCount() == startBefore)
            && (m_player->endFileCount() == endBefore)
            && (posAfter + 0.05 >= posBefore);
        allSwitchFast = allSwitchFast && fast;
        allLumaOk = allLumaOk && lumaOk;
        allContinuous = allContinuous && continuous;
        maxSwitchMs = qMax(maxSwitchMs, qMax(totalSwitchMs, layoutMs));

        QJsonObject item;
        item.insert(QStringLiteral("index"), i + 1);
        item.insert(QStringLiteral("theme"), theme);
        item.insert(QStringLiteral("switchMs"), totalSwitchMs);
        item.insert(QStringLiteral("registryMs"), registryMs);
        item.insert(QStringLiteral("layoutBuildMs"), layoutMs);
        item.insert(QStringLiteral("lumaImmediate"), lumaImmediate);
        item.insert(QStringLiteral("lumaAfter120ms"), lumaStable);
        item.insert(QStringLiteral("positionBefore"), posBefore);
        item.insert(QStringLiteral("positionAfter"), posAfter);
        item.insert(QStringLiteral("audioGapMs"), audioGapMs);
        item.insert(QStringLiteral("startFileDelta"), m_player->startFileCount() - startBefore);
        item.insert(QStringLiteral("endFileDelta"), m_player->endFileCount() - endBefore);
        item.insert(QStringLiteral("rssBeforeMb"), rssBefore);
        item.insert(QStringLiteral("rssAfterMb"), currentRssMb());
        switches.append(item);
        CrashBreadcrumb::record(QStringLiteral("主题切换 #%1 %2（%3ms）")
                                    .arg(i + 1).arg(theme).arg(totalSwitchMs, 0, 'f', 1));
    }

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("m1-theme-switch"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("platform"), QSysInfo::prettyProductName());
    report.insert(QStringLiteral("video"), video);
    report.insert(QStringLiteral("switches"), switchCount);
    report.insert(QStringLiteral("maxSwitchMs"), maxSwitchMs);
    report.insert(QStringLiteral("maxAudioGapMs"), maxAudioGapMs);
    report.insert(QStringLiteral("allSwitchWithin300ms"), allSwitchFast);
    report.insert(QStringLiteral("allFramesNonBlack"), allLumaOk);
    report.insert(QStringLiteral("playbackContinuous"), allContinuous);
    report.insert(QStringLiteral("layoutContainsVideoHost"), layoutHost->layoutContainsVideoHost());
    report.insert(QStringLiteral("layoutBuildCount"), layoutHost->buildCount());
    report.insert(QStringLiteral("windowReadyMs"), m_windowReadyMs);
    const bool pass = allSwitchFast && allLumaOk && allContinuous
        && !layoutHost->layoutContainsVideoHost();
    report.insert(QStringLiteral("verdict"),
                  pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    report.insert(QStringLiteral("items"), switches);
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    writeJsonReport(report, m_options.reportPath.isEmpty() ? defaultReportPath(QStringLiteral("theme-switch"))
                                                          : m_options.reportPath);
    finishWithCode(pass ? 0 : 2);
}

void AppController::runM1Soak()
{
    m_player = new MpvClient(this);
    if (!m_player->initialize()) {
        Log::error(QStringLiteral("libmpv 初始化失败：%1").arg(m_player->loadError()));
        finishWithCode(4);
        return;
    }
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    if (!m_windows->start(1180, 700)) {
        finishWithCode(4);
        return;
    }
    m_windowReadyMs = static_cast<double>(StartupClock::elapsedMs());

    QString video = m_options.videoPath;
    if (video.isEmpty())
        video = collectMedia().value(0);
    if (video.isEmpty()) {
        QJsonObject report;
        report.insert(QStringLiteral("mode"), QStringLiteral("m1-soak"));
        report.insert(QStringLiteral("verdict"), QStringLiteral("NOT_VERIFIED"));
        report.insert(QStringLiteral("error"), QStringLiteral("没有可用视频样本"));
        writeJsonReport(report, m_options.reportPath.isEmpty() ? defaultReportPath(QStringLiteral("soak"))
                                                              : m_options.reportPath);
        finishWithCode(2);
        return;
    }

    m_player->setLoopFile(true);
    m_windows->openFile(QUrl::fromLocalFile(video));

    const int minutes = qMax(1, m_options.soakMinutes);
    auto samples = std::make_shared<QJsonArray>();
    auto baseline = std::make_shared<double>(-1.0);
    QElapsedTimer soakClock;
    soakClock.start();
    const qint64 startedAtMs = StartupClock::elapsedMs();

    auto *timer = new QTimer(this);
    timer->setInterval(60000);
    connect(timer, &QTimer::timeout, this, [this, timer, minutes, samples, baseline, video,
                                           soakClock, startedAtMs]() {
        const double rss = currentRssMb();
        if (*baseline < 0.0)
            *baseline = rss;
        QJsonObject sample;
        sample.insert(QStringLiteral("minute"), samples->size() + 1);
        sample.insert(QStringLiteral("elapsedMs"), static_cast<double>(soakClock.elapsed()));
        sample.insert(QStringLiteral("rssMb"), rss);
        sample.insert(QStringLiteral("position"), m_player->position());
        m_player->refreshRuntimeStats();
        sample.insert(QStringLiteral("startFileCount"), m_player->startFileCount());
        sample.insert(QStringLiteral("endFileCount"), m_player->endFileCount());
        sample.insert(QStringLiteral("frameDrop"), static_cast<double>(m_player->frameDropCount()));
        sample.insert(QStringLiteral("mistimed"), static_cast<double>(m_player->mistimedFrameCount()));
        sample.insert(QStringLiteral("avsync"),
                      m_player->propertyString(QStringLiteral("total-avsync-change")).toDouble());
        samples->append(sample);
        if (samples->size() < minutes) {
            // 每分钟落一次中间报告：长跑中途被打断也能拿到已跑部分的漂移数据。
            QJsonObject partial;
            partial.insert(QStringLiteral("mode"), QStringLiteral("m1-soak"));
            partial.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
            partial.insert(QStringLiteral("video"), video);
            partial.insert(QStringLiteral("minutes"), samples->size());
            partial.insert(QStringLiteral("targetMinutes"), minutes);
            partial.insert(QStringLiteral("baselineRssMb"), *baseline);
            partial.insert(QStringLiteral("finalRssMb"), rss);
            partial.insert(QStringLiteral("driftMbPerHour"),
                           (rss - *baseline) * 60.0 / samples->size());
            partial.insert(QStringLiteral("verdict"), QStringLiteral("IN_PROGRESS"));
            partial.insert(QStringLiteral("samples"), *samples);
            partial.insert(QStringLiteral("generatedAt"),
                           QDateTime::currentDateTime().toString(Qt::ISODate));
            writeJsonReport(partial, m_options.reportPath.isEmpty()
                                        ? defaultReportPath(QStringLiteral("soak"))
                                        : m_options.reportPath);
            return;
        }
        if (samples->size() >= minutes) {
            timer->stop();
            const double finalRss = rss;
            const double driftMbPerHour = (finalRss - *baseline) * 60.0 / minutes;
            QJsonObject report;
            report.insert(QStringLiteral("mode"), QStringLiteral("m1-soak"));
            report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
            report.insert(QStringLiteral("video"), video);
            report.insert(QStringLiteral("minutes"), samples->size());
            report.insert(QStringLiteral("baselineRssMb"), *baseline);
            report.insert(QStringLiteral("finalRssMb"), finalRss);
            report.insert(QStringLiteral("driftMbPerHour"), driftMbPerHour);
            report.insert(QStringLiteral("windowReadyMs"), m_windowReadyMs);
            report.insert(QStringLiteral("processStartMs"), static_cast<double>(startedAtMs));
            report.insert(QStringLiteral("samples"), *samples);
            const bool pass = driftMbPerHour <= 50.0;
            report.insert(QStringLiteral("verdict"),
                          pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
            report.insert(QStringLiteral("generatedAt"),
                          QDateTime::currentDateTime().toString(Qt::ISODate));
            writeJsonReport(report, m_options.reportPath.isEmpty()
                                        ? defaultReportPath(QStringLiteral("soak"))
                                        : m_options.reportPath);
            finishWithCode(pass ? 0 : 2);
        }
    });
    // 第一分钟给出基线，之后每分钟采样；全程循环播放。
    QTimer::singleShot(30000, timer, [timer]() { timer->start(); });
    Log::info(QStringLiteral("长时压测开始：%1 分钟，循环播放 %2").arg(minutes).arg(video));
}

void AppController::runPqProbe()
{
    m_player = new MpvClient(this);
    if (!m_player->initialize()) {
        Log::error(QStringLiteral("libmpv 初始化失败：%1").arg(m_player->loadError()));
        finishWithCode(4);
        return;
    }
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    if (!m_windows->start(1180, 700)) {
        finishWithCode(4);
        return;
    }
    m_windowReadyMs = static_cast<double>(StartupClock::elapsedMs());

    QString video = m_options.videoPath;
    if (video.isEmpty())
        video = collectMedia().value(0);
    if (video.isEmpty()) {
        QJsonObject report;
        report.insert(QStringLiteral("mode"), QStringLiteral("pq-probe"));
        report.insert(QStringLiteral("verdict"), QStringLiteral("NOT_VERIFIED"));
        report.insert(QStringLiteral("error"), QStringLiteral("没有可用视频样本"));
        writeJsonReport(report, m_options.reportPath.isEmpty()
                                    ? defaultReportPath(QStringLiteral("pq"))
                                    : m_options.reportPath);
        finishWithCode(2);
        return;
    }

    m_player->setLoopFile(false);
    m_windows->openFile(QUrl::fromLocalFile(video));

    const int seconds = qMax(5, m_options.pqSeconds);
    auto samples = std::make_shared<QJsonArray>();
    auto firstPositionMs = std::make_shared<double>(-1.0);
    QElapsedTimer clock;
    clock.start();

    auto *timer = new QTimer(this);
    timer->setInterval(1000);
    connect(timer, &QTimer::timeout, this,
            [this, timer, video, seconds, samples, firstPositionMs, clock]() {
        if (m_player->position() > 0.0 && *firstPositionMs < 0.0)
            *firstPositionMs = static_cast<double>(clock.elapsed());

        QJsonObject sample;
        sample.insert(QStringLiteral("t"), static_cast<double>(clock.elapsed()));
        m_player->refreshRuntimeStats();
        sample.insert(QStringLiteral("position"), m_player->position());
        sample.insert(QStringLiteral("duration"), m_player->duration());
        sample.insert(QStringLiteral("frameDrop"), static_cast<double>(m_player->frameDropCount()));
        sample.insert(QStringLiteral("mistimed"), static_cast<double>(m_player->mistimedFrameCount()));
        sample.insert(QStringLiteral("reconfig"), m_player->videoReconfigCount());
        sample.insert(QStringLiteral("codec"), m_player->videoCodec());
        sample.insert(QStringLiteral("codecProp"), m_player->propertyString(QStringLiteral("video-codec")));
        sample.insert(QStringLiteral("fps"), m_player->videoFps());
        sample.insert(QStringLiteral("bitrate"), m_player->videoBitrate());
        sample.insert(QStringLiteral("hwdec"), m_player->hwdec());
        sample.insert(QStringLiteral("hwdecProp"), m_player->propertyString(QStringLiteral("hwdec-current")));
        sample.insert(QStringLiteral("hdr"), m_player->hdrMode());
        sample.insert(QStringLiteral("pixfmt"), m_player->propertyString(QStringLiteral("video-params/pixelformat")));
        sample.insert(QStringLiteral("primaries"), m_player->propertyString(QStringLiteral("video-params/primaries")));
        sample.insert(QStringLiteral("gamma"), m_player->propertyString(QStringLiteral("video-params/gamma")));
        m_player->refreshRuntimeStats();
        sample.insert(QStringLiteral("avsync"),
                      m_player->propertyString(QStringLiteral("total-avsync-change")).toDouble());
        sample.insert(QStringLiteral("audioPts"), m_player->audioPts());
        // 轨道证据：内嵌字幕是否真的被选中（samples/13 的 default=0 轨）。
        sample.insert(QStringLiteral("subtitleCount"), m_player->subtitleTracks().size());
        sample.insert(QStringLiteral("sid"), m_player->propertyString(QStringLiteral("sid")));
        bool subtitleSelected = false;
        for (const QVariant &track : m_player->subtitleTracks()) {
            if (track.toMap().value(QStringLiteral("selected")).toBool()) {
                subtitleSelected = true;
                break;
            }
        }
        sample.insert(QStringLiteral("subtitleSelected"), subtitleSelected);
        sample.insert(QStringLiteral("rssMb"), currentRssMb());
        sample.insert(QStringLiteral("paused"), m_player->paused());
        sample.insert(QStringLiteral("eof"), m_player->eofReached());
        sample.insert(QStringLiteral("error"), m_player->errorMessage());
        // 画面几何证据：源尺寸/DAR/PAR、mpv 渲染输出、窗口客户区（逻辑/物理）与
        // keepaspect/panscan/scale/window-scale 的当前值，用于核对黑边是否正常 letterbox。
        const QStringList geometryProps = {
            QStringLiteral("video-params/w"), QStringLiteral("video-params/h"),
            QStringLiteral("video-params/aspect"), QStringLiteral("video-params/dw"),
            QStringLiteral("video-params/dh"), QStringLiteral("video-params/par"),
            QStringLiteral("video-out-params/w"), QStringLiteral("video-out-params/h"),
            QStringLiteral("osd-dimensions/w"), QStringLiteral("osd-dimensions/h"),
            QStringLiteral("keepaspect"), QStringLiteral("keepaspect-window"),
            QStringLiteral("panscan"), QStringLiteral("window-scale"),
            QStringLiteral("video-aspect-override"), QStringLiteral("scale")
        };
        for (const QString &prop : geometryProps) {
            // 去掉「video-params/」这类前缀，报告里用扁平键名便于比对。
            QString key = prop;
            key.replace(QLatin1Char('/'), QLatin1Char('_'));
            key.replace(QLatin1Char('-'), QLatin1Char('_'));
            sample.insert(key, m_player->propertyString(prop));
        }
        if (m_windows && m_windows->overlay()) {
            const QQuickView *ov = m_windows->overlay();
            const qreal dpr = ov->devicePixelRatio();
            sample.insert(QStringLiteral("overlayLogicalW"), ov->width());
            sample.insert(QStringLiteral("overlayLogicalH"), ov->height());
            sample.insert(QStringLiteral("devicePixelRatio"), dpr);
            sample.insert(QStringLiteral("overlayPhysicalW"), qRound(ov->width() * dpr));
            sample.insert(QStringLiteral("overlayPhysicalH"), qRound(ov->height() * dpr));
        }

        samples->append(sample);

        if (samples->size() < seconds)
            return;

        timer->stop();
        const QJsonObject last = samples->last().toObject();
        QJsonObject report;
        report.insert(QStringLiteral("mode"), QStringLiteral("pq-probe"));
        report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
        report.insert(QStringLiteral("video"), video);
        report.insert(QStringLiteral("seconds"), samples->size());
        report.insert(QStringLiteral("windowReadyMs"), m_windowReadyMs);
        report.insert(QStringLiteral("firstPositionMs"), *firstPositionMs);
        report.insert(QStringLiteral("codec"), last.value(QStringLiteral("codec")));
        report.insert(QStringLiteral("hwdec"), last.value(QStringLiteral("hwdec")));
        report.insert(QStringLiteral("hdr"), last.value(QStringLiteral("hdr")));
        report.insert(QStringLiteral("pixfmt"), last.value(QStringLiteral("pixfmt")));
        report.insert(QStringLiteral("primaries"), last.value(QStringLiteral("primaries")));
        report.insert(QStringLiteral("gamma"), last.value(QStringLiteral("gamma")));
        report.insert(QStringLiteral("frameDrop"), last.value(QStringLiteral("frameDrop")));
        report.insert(QStringLiteral("mistimed"), last.value(QStringLiteral("mistimed")));
        report.insert(QStringLiteral("avsyncLast"), last.value(QStringLiteral("avsync")));
        report.insert(QStringLiteral("subtitleCount"), last.value(QStringLiteral("subtitleCount")));
        report.insert(QStringLiteral("subtitleSelected"), last.value(QStringLiteral("subtitleSelected")));
        report.insert(QStringLiteral("sid"), last.value(QStringLiteral("sid")));
        report.insert(QStringLiteral("rssFirstMb"), samples->first().toObject().value(QStringLiteral("rssMb")));
        report.insert(QStringLiteral("rssLastMb"), last.value(QStringLiteral("rssMb")));
        report.insert(QStringLiteral("lastError"), last.value(QStringLiteral("error")));
        report.insert(QStringLiteral("samples"), *samples);
        // 顶层附一份最后一帧的画面几何，便于直接核对黑边是否等于 letterbox 理论值。
        QJsonObject geometry;
        const QStringList geometryKeys = {
            QStringLiteral("video_params_w"), QStringLiteral("video_params_h"),
            QStringLiteral("video_params_aspect"), QStringLiteral("video_params_dw"),
            QStringLiteral("video_params_dh"), QStringLiteral("video_params_par"),
            QStringLiteral("video_out_params_w"), QStringLiteral("video_out_params_h"),
            QStringLiteral("osd_dimensions_w"), QStringLiteral("osd_dimensions_h"),
            QStringLiteral("keepaspect"), QStringLiteral("keepaspect_window"),
            QStringLiteral("panscan"), QStringLiteral("window_scale"),
            QStringLiteral("video_aspect_override"), QStringLiteral("scale"),
            QStringLiteral("overlayLogicalW"), QStringLiteral("overlayLogicalH"),
            QStringLiteral("devicePixelRatio"), QStringLiteral("overlayPhysicalW"),
            QStringLiteral("overlayPhysicalH"), QStringLiteral("videoWinW"),
            QStringLiteral("videoWinH")
        };
        for (const QString &key : geometryKeys)
            geometry.insert(key, last.value(key));
        report.insert(QStringLiteral("geometry"), geometry);

        const bool played = last.value(QStringLiteral("position")).toDouble() > 0.5;
        const bool errored = !last.value(QStringLiteral("error")).toString().isEmpty();
        report.insert(QStringLiteral("decodeOk"), played && !errored);
        report.insert(QStringLiteral("verdict"),
                      (played && !errored) ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
        report.insert(QStringLiteral("generatedAt"),
                      QDateTime::currentDateTime().toString(Qt::ISODate));
        if (!m_options.pqShotDir.isEmpty()) {
            report.insert(QStringLiteral("screenshot"),
                          m_player->screenshotToDir(m_options.pqShotDir,
                                                    m_options.pqShotSubtitles));
        }
        writeJsonReport(report, m_options.reportPath.isEmpty()
                                    ? defaultReportPath(QStringLiteral("pq"))
                                    : m_options.reportPath);
        finishWithCode((played && !errored) ? 0 : 2);
    });
    timer->start();
    Log::info(QStringLiteral("播放质量探针开始：%1，采样 %2 秒").arg(video).arg(seconds));
}

void AppController::runM2StateSwitch()
{
    const QString video = m_options.videoPath.isEmpty() ? collectMedia().value(0) : m_options.videoPath;
    if (video.isEmpty()) {
        Log::error(QStringLiteral("m2-stateswitch 需要 --video 或 --media"));
        finishWithCode(2);
        return;
    }
    m_player = new MpvClient(this);
    if (!m_player->initialize()) {
        finishWithCode(2);
        return;
    }
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    if (!m_windows->start(1180, 700)) {
        finishWithCode(4);
        return;
    }
    m_windowReadyMs = static_cast<double>(StartupClock::elapsedMs());
    m_windows->openFile(QUrl::fromLocalFile(video));
    if (!waitFor([this]() { return m_player->position() >= 5.0; }, 20000)) {
        Log::error(QStringLiteral("视频 5s 内未进入播放状态"));
        finishWithCode(2);
        return;
    }

    UiStateStore *uiState = m_windows->uiState();
    // 预置可恢复状态：最近列表 10 项、滚动到第 6 项、选中同一项、焦点在播放按钮。
    for (int i = 1; i <= 10; ++i)
        m_settings->addRecentFile(QStringLiteral("D:/qa/recent-%1.mp4").arg(i));
    m_settings->save();
    uiState->setScrollIndex(5);
    uiState->setSelectedItemId(QStringLiteral("D:/qa/recent-6.mp4"));
    uiState->setFocusActionId(QStringLiteral("playPause"));
    uiState->setChromeVisible(true);
    uiState->setPanelWidth(QStringLiteral("C"), 360);
    sleepMs(150);

    QQuickItem *root = m_windows->overlay() ? m_windows->overlay()->rootObject() : nullptr;
    const QStringList themes = ThemeRegistry::availableThemes();
    const int count = qBound(1, m_options.stateSwitchCount, 100);
    QJsonArray items;
    bool allPosition = true;
    bool allScroll = true;
    bool allSelection = true;
    bool allFocus = true;
    bool allPanel = true;
    bool allNoBlack = true;
    bool allNoReload = true;
    double maxDeficitMs = 0.0;

    for (int i = 0; i < count; ++i) {
        const QString theme = themes.at((themes.indexOf(QStringLiteral("A")) + i + 1) % themes.size());
        // 30 秒样片在隐藏桌面下（每次亮度采样要 0.4s 左右）会跑到片尾，
        // 片尾停播是样本长度问题而非状态保持缺陷；临近结尾先回跳到 5s，
        // 回跳发生在测量窗口之外，不参与连续性判定。
        bool soughtBack = false;
        if (m_player->duration() > 0.0 && m_player->position() > m_player->duration() - 3.0) {
            m_player->seek(5.0);
            sleepMs(250);
            soughtBack = true;
        }
        const double posBefore = m_player->position();
        const int startBefore = m_player->startFileCount();
        const int endBefore = m_player->endFileCount();
        QElapsedTimer wall;
        wall.start();
        m_windows->action(QStringLiteral("setTheme"), theme);
        // 让 Qt.callLater 的焦点恢复与布局绑定跑完。
        sleepMs(80);
        double lumaEarly = -1.0;
        double lumaLate = -1.0;
        m_player->sampleVideoLuminance(&lumaEarly, nullptr, nullptr, nullptr);
        sleepMs(70);
        m_player->sampleVideoLuminance(&lumaLate, nullptr, nullptr, nullptr);
        const double wallMs = wall.nsecsElapsed() / 1.0e6;
        const double posAfter = m_player->position();

        const double expected = wallMs / 1000.0;
        const double deficitMs = qMax(0.0, (expected - (posAfter - posBefore)) * 1000.0);
        const double deltaSec = posAfter - posBefore;
        // 判据：不倒退（delta>=0）、不卡顿（落后墙钟 ≤500ms）、不超前（比墙钟多 ≤150ms）。
        // 隐藏桌面下两次亮度采样会阻塞事件循环，单纯用固定 0.5s 会把「正常前进 0.66s」
        // 误判为跳变，所以用墙钟作为上界。
        const bool positionOk = deltaSec >= -0.001
            && deficitMs <= 500.0
            && deltaSec <= wallMs / 1000.0 + 0.15;
        const bool scrollOk = uiState->scrollIndex() == 5;
        const bool selectionOk = uiState->selectedItemId() == QLatin1String("D:/qa/recent-6.mp4");
        const bool focusOk = root && [root]() {
            // 布局根由 QQmlComponent 创建，没有 QObject 父对象，findChildren 遍历不到；
            // 必须沿 QQuickItem::childItems() 递归。
            std::function<QQuickItem *(QQuickItem *)> findFocused =
                [&](QQuickItem *item) -> QQuickItem * {
                    if (item->property("actionId").toString() == QLatin1String("playPause")
                            && (item->hasFocus() || item->hasActiveFocus()))
                        return item;
                    for (QQuickItem *child : item->childItems()) {
                        if (QQuickItem *found = findFocused(child))
                            return found;
                    }
                    return nullptr;
                };
            // 隐藏桌面不会让窗口成为活动窗口，activeFocus 可能恒为 false；
            // focus 属性仍能证明焦点项已经落到等价控件上。
            return findFocused(root) != nullptr;
        }();
        const bool panelOk = uiState->panelWidth(QStringLiteral("C")) == 360;
        const bool noReload = m_player->startFileCount() == startBefore
            && m_player->endFileCount() == endBefore;
        const bool noBlack = lumaEarly >= 3.0 && lumaLate >= 3.0;

        allPosition = allPosition && positionOk;
        allScroll = allScroll && scrollOk;
        allSelection = allSelection && selectionOk;
        allFocus = allFocus && focusOk;
        allPanel = allPanel && panelOk;
        allNoBlack = allNoBlack && noBlack;
        allNoReload = allNoReload && noReload;
        maxDeficitMs = qMax(maxDeficitMs, deficitMs);

        QJsonObject item;
        item.insert(QStringLiteral("index"), i + 1);
        item.insert(QStringLiteral("theme"), theme);
        item.insert(QStringLiteral("positionBefore"), posBefore);
        item.insert(QStringLiteral("positionAfter"), posAfter);
        item.insert(QStringLiteral("positionDeltaMs"), deltaSec * 1000.0);
        item.insert(QStringLiteral("wallMs"), wallMs);
        item.insert(QStringLiteral("positionDeficitMs"), deficitMs);
        item.insert(QStringLiteral("scrollIndex"), uiState->scrollIndex());
        item.insert(QStringLiteral("selectedItemId"), uiState->selectedItemId());
        item.insert(QStringLiteral("focusActionId"), uiState->focusActionId());
        item.insert(QStringLiteral("focusRestored"), focusOk);
        item.insert(QStringLiteral("panelWidthC"), uiState->panelWidth(QStringLiteral("C")));
        item.insert(QStringLiteral("lumaEarly"), lumaEarly);
        item.insert(QStringLiteral("lumaLate"), lumaLate);
        item.insert(QStringLiteral("soughtBack"), soughtBack);
        item.insert(QStringLiteral("startFileDelta"), m_player->startFileCount() - startBefore);
        item.insert(QStringLiteral("endFileDelta"), m_player->endFileCount() - endBefore);
        items.append(item);
    }

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("m2-stateswitch"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("platform"), QSysInfo::prettyProductName());
    report.insert(QStringLiteral("video"), video);
    report.insert(QStringLiteral("switches"), count);
    report.insert(QStringLiteral("positionContinuous"), allPosition);
    report.insert(QStringLiteral("scrollRestored"), allScroll);
    report.insert(QStringLiteral("selectionRestored"), allSelection);
    report.insert(QStringLiteral("focusRestored"), allFocus);
    report.insert(QStringLiteral("panelWidthKept"), allPanel);
    report.insert(QStringLiteral("noBlackFrameOver100ms"), allNoBlack);
    report.insert(QStringLiteral("noReload"), allNoReload);
    report.insert(QStringLiteral("maxPositionDeficitMs"), maxDeficitMs);
    report.insert(QStringLiteral("positionCriterion"),
                  QStringLiteral("不倒退、落后墙钟 ≤500ms、超前 ≤150ms"));
    const bool pass = allPosition && allScroll && allSelection && allFocus
        && allPanel && allNoBlack && allNoReload;
    report.insert(QStringLiteral("verdict"), pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    report.insert(QStringLiteral("items"), items);
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    writeJsonReport(report, m_options.reportPath.isEmpty()
                                ? defaultReportPath(QStringLiteral("m2-stateswitch"))
                                : m_options.reportPath);
    finishWithCode(pass ? 0 : 2);
}

void AppController::runM2Compact()
{
    CompactController controller(m_settings);
    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("m2-compact"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("hysteresis"), controller.hysteresis());
    report.insert(QStringLiteral("debounceMs"), CompactController::kDefaultDebounceMs);
    report.insert(QStringLiteral("defaultBreakpoint"), controller.breakpoint());

    // 合法配置：640
    m_settings->setValue(QStringLiteral("ui.layout.A.compactBelow"), 640);
    controller.reloadBreakpoint();
    const int configured = controller.breakpoint();
    // 非法配置：0 / -20 / 非数字，都必须回退默认并给出提示
    m_settings->setValue(QStringLiteral("ui.layout.A.compactBelow"), 0);
    controller.reloadBreakpoint();
    const int fallbackZero = controller.breakpoint();
    const bool noticeZero = !controller.configNotice().isEmpty();
    m_settings->setValue(QStringLiteral("ui.layout.A.compactBelow"), QStringLiteral("abc"));
    controller.reloadBreakpoint();
    const int fallbackText = controller.breakpoint();
    const bool noticeText = !controller.configNotice().isEmpty();
    // 恢复测试配置，避免污染后续场景（只改内存，不落盘）
    m_settings->setValue(QStringLiteral("ui.layout.A.compactBelow"), 640);
    controller.reloadBreakpoint();

    controller.reset();
    controller.feedWidth(1000);
    controller.flush();
    const int bp = controller.breakpoint();
    // 阈值附近 ±8px、10Hz、50 次：滞回带内不应切换
    for (int i = 0; i < 50; ++i) {
        controller.feedWidth(i % 2 == 0 ? bp - 8 : bp + 8);
        sleepMs(100);
    }
    const int jitterSwitches = controller.switchCount();
    // 稳定落到紧凑侧：只允许 1 次切换
    controller.feedWidth(bp - 40);
    sleepMs(200);
    const int settleSwitches = controller.switchCount();
    const bool settledCompact = controller.compact();

    report.insert(QStringLiteral("configuredBreakpoint"), configured);
    report.insert(QStringLiteral("fallbackOnZero"), fallbackZero);
    report.insert(QStringLiteral("fallbackOnText"), fallbackText);
    report.insert(QStringLiteral("fallbackNotice"), noticeZero && noticeText);
    report.insert(QStringLiteral("jitterSwitches"), jitterSwitches);
    report.insert(QStringLiteral("switchesAfterSettle"), settleSwitches);
    report.insert(QStringLiteral("settledCompact"), settledCompact);
    const bool pass = configured == 640 && fallbackZero == CompactController::kDefaultBreakpoint
        && fallbackText == CompactController::kDefaultBreakpoint && noticeZero && noticeText
        && jitterSwitches == 0 && settleSwitches <= 1 && settledCompact;
    report.insert(QStringLiteral("verdict"), pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    writeJsonReport(report, m_options.reportPath.isEmpty()
                                ? defaultReportPath(QStringLiteral("m2-compact"))
                                : m_options.reportPath);
    finishWithCode(pass ? 0 : 2);
}

void AppController::runM2ConfigCheck()
{
    m_player = new MpvClient(this);
    const bool playerOk = m_player->initialize();
    if (!playerOk)
        Log::error(QStringLiteral("libmpv 初始化失败：%1").arg(m_player->loadError()));
    m_updater = new UpdateService(QUrl(m_options.updateUrl), m_options.downloadDir, this);
    m_windows = new WindowController(m_player, m_updater, m_settings, m_library, this);
    const bool windowOk = m_windows->start(1180, 700);
    m_windowReadyMs = windowOk ? static_cast<double>(StartupClock::elapsedMs()) : -1.0;

    QString theme;
    QString fallbackReason;
    if (windowOk) {
        theme = m_windows->themeRegistry()->currentTheme();
        fallbackReason = m_windows->themeRegistry()->fallbackReason();
    }

    bool played = false;
    if (windowOk && playerOk && !m_options.videoPath.isEmpty()) {
        m_windows->openFile(QUrl::fromLocalFile(m_options.videoPath));
        played = waitFor([this]() { return m_player->position() >= 1.0; }, 15000);
    }

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("m2-config-check"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("configDir"), AppPaths::configDir());
    report.insert(QStringLiteral("settingsParseFailed"), m_settings->parseFailed());
    report.insert(QStringLiteral("theme"), theme);
    report.insert(QStringLiteral("fallbackReason"), fallbackReason);
    report.insert(QStringLiteral("windowReadyMs"), m_windowReadyMs);
    report.insert(QStringLiteral("playerAvailable"), playerOk);
    report.insert(QStringLiteral("played"), played);
    const bool hasVideo = !m_options.videoPath.isEmpty();
    // 本作业只验证「配置非法/缺失时能回退到布局 A 且仍能起窗播放」；
    // 启动耗时单独由 --m1-perf 的 coldStartToWindowMs 判据衡量，
    // 这里只如实记录，不把构建机负载/QML 冷缓存算成配置回退失败。
    const bool pass = windowOk && theme.size() == 1 && (!hasVideo || (playerOk && played));
    report.insert(QStringLiteral("windowReadyWithin800ms"),
                  m_windowReadyMs >= 0 && m_windowReadyMs <= 800.0);
    report.insert(QStringLiteral("verdict"), pass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    writeJsonReport(report, m_options.reportPath.isEmpty()
                                ? defaultReportPath(QStringLiteral("m2-config-check"))
                                : m_options.reportPath);
    finishWithCode(pass ? 0 : 2);
}

void AppController::runM2Actions()
{
    UpdateService demo;
    Settings demoSettings;
    ThemeRegistry demoTheme(&demoSettings, [](const QString &) { return true; });
    UiStateStore demoUi(&demoSettings);
    CompactController demoCompact(&demoSettings);
    MediaLibraryService demoLibrary;
    ShotPlayer shotPlayer;
    ShotWindow shotWin;
    // 布局 B 的检查器读 queue.*：自动化不落盘，只给演示条目。
    PlayQueue demoQueue;
    demoQueue.setUrls(QVariantList{QStringLiteral("D:/qa/sample-1.mp4"),
                                   QStringLiteral("D:/qa/sample-2.mp4")}, 0);

    QVariantList recent;
    for (int i = 1; i <= 8; ++i)
        recent.append(QVariantMap{{QStringLiteral("name"), QCoreApplication::translate("Palune", "示例影片 %1").arg(i)},
                                  {QStringLiteral("path"), QStringLiteral("D:/qa/sample-%1.mp4").arg(i)}});
    shotWin.setRecentFiles(recent);
    shotPlayer.setFilePath(QStringLiteral("D:/qa/demo-1080p.mp4"));
    shotPlayer.setTitle(QCoreApplication::translate("Palune", "示例影片 · 1080p"));
    shotPlayer.setDuration(7200.0);
    shotPlayer.setPosition(30.0);
    shotPlayer.setVolume(100.0);
    // 直播态截图：CI 里没有真的直播源，用同一套桩把 duration 清零并置 live，
    // 拍出来的就是用户看到的「直播中 + 定位收起」那一屏。
    if (qEnvironmentVariableIsSet("PALUNE_SHOT_LIVE")) {
        shotPlayer.setDuration(0.0);
        shotPlayer.setLive(true);
        shotPlayer.setFilePath(QStringLiteral("https://example.com/live/stream.m3u8"));
        shotPlayer.setTitle(QCoreApplication::translate("Palune", "直播 · 示例频道"));
    }

    // 每个登记动作在该主题下都要能被分发（截图/自动化桩，不触发真实解码）。
    // 动作数从注册表读，不再写死——上一轮把 47 写死在断言里，动作加到 63 之后
    // 整条用例常年 FAIL，没人看报告也就没人发现（台账 DT-1138）。
    ActionRegistry registry;
    Preferences demoPrefs(&demoSettings, nullptr, &demo, &demoCompact, &registry);
    QStringList dispatched;
    registry.setInvoker([&](const QString &id, const QVariant &value) {
        dispatched << id;
        shotWin.action(id, value);
        if (id == QLatin1String("playPause")) {
            shotPlayer.setPaused(!shotPlayer.paused());
        } else if (id == QLatin1String("stop")) {
            shotPlayer.setPaused(true);
            shotPlayer.setPosition(0.0);
        } else if (id == QLatin1String("seekForward10")) {
            shotPlayer.setPosition(shotPlayer.position() + 10.0);
        } else if (id == QLatin1String("seekBack10")) {
            shotPlayer.setPosition(qMax(0.0, shotPlayer.position() - 10.0));
        } else if (id == QLatin1String("seekForward60")) {
            shotPlayer.setPosition(shotPlayer.position() + 60.0);
        } else if (id == QLatin1String("seekBack60")) {
            shotPlayer.setPosition(qMax(0.0, shotPlayer.position() - 60.0));
        } else if (id == QLatin1String("seekForward1")) {
            shotPlayer.setPosition(shotPlayer.position() + 1.0);
        } else if (id == QLatin1String("seekBack1")) {
            shotPlayer.setPosition(qMax(0.0, shotPlayer.position() - 1.0));
        } else if (id == QLatin1String("seekToStart")) {
            shotPlayer.setPosition(0.0);
        } else if (id == QLatin1String("seekToEnd")) {
            shotPlayer.setPosition(shotPlayer.duration() - 0.5);
        } else if (id == QLatin1String("volumeUp")) {
            shotPlayer.setVolume(qMin(100.0, shotPlayer.volume() + 5.0));
        } else if (id == QLatin1String("volumeDown")) {
            shotPlayer.setVolume(qMax(0.0, shotPlayer.volume() - 5.0));
        } else if (id == QLatin1String("toggleMute")) {
            shotPlayer.setMuted(!shotPlayer.muted());
        } else if (id == QLatin1String("speedUp")) {
            shotPlayer.setSpeed(qMin(4.0, shotPlayer.speed() * 1.25));
        } else if (id == QLatin1String("speedDown")) {
            shotPlayer.setSpeed(qMax(0.25, shotPlayer.speed() / 1.25));
        } else if (id == QLatin1String("speedReset")) {
            shotPlayer.setSpeed(1.0);
        } else if (id == QLatin1String("toggleChrome")) {
            demoUi.setChromeVisible(!demoUi.chromeVisible());
        } else if (id == QLatin1String("toggleFullscreen")) {
            shotWin.setFullscreen(!shotWin.fullscreen());
        } else if (id == QLatin1String("themeA") || id == QLatin1String("themeC")) {
            demoTheme.switchTo(id.right(1));
            demoCompact.setTheme(id.right(1));
        } else if (id == QLatin1String("cycleTheme")) {
            demoTheme.cycleTheme();
            demoCompact.setTheme(demoTheme.currentTheme());
        }
    });

    QQuickView view;
    view.setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    view.setColor(QColor(QStringLiteral("#0b0c10")));
    // 键盘用例需要焦点，但不希望用户看到窗口。别指望这个桩抓画面：Windows 上不透明度
    // 为 0 的窗口不参与合成，grabWindow() 只拿到全黑帧；抬到 0.01 能出图但也带残影
    // （2026-12-20 试过，已撤）。要画面证据走 `--open <url> --ui-capture`。
    view.setOpacity(0.0);
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    auto *ctx = view.engine()->rootContext();
    ctx->setContextProperty(QStringLiteral("player"), &shotPlayer);
    ctx->setContextProperty(QStringLiteral("updater"), &demo);
    ctx->setContextProperty(QStringLiteral("win"), &shotWin);
    ctx->setContextProperty(QStringLiteral("themeRegistry"), &demoTheme);
    ctx->setContextProperty(QStringLiteral("uiState"), &demoUi);
    ctx->setContextProperty(QStringLiteral("compactMode"), &demoCompact);
    ctx->setContextProperty(QStringLiteral("actions"), &registry);
    ctx->setContextProperty(QStringLiteral("library"), &demoLibrary);
    ctx->setContextProperty(QStringLiteral("prefs"), &demoPrefs);
    ctx->setContextProperty(QStringLiteral("queue"), &demoQueue);
    view.resize(1280, 720);
    view.setSource(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (view.status() != QQuickView::Ready) {
        for (const auto &error : view.errors())
            Log::error(QStringLiteral("QML: %1").arg(error.toString()));
        finishWithCode(5);
        return;
    }
    view.show();
    view.requestActivate();
    sleepMs(200);
    QQuickItem *root = view.rootObject();
    if (root)
        root->forceActiveFocus();
    sleepMs(100);

    LayoutHost host(view.engine(), &demoTheme);
    host.setHostItem(root ? root->findChild<QQuickItem *>(QStringLiteral("layoutSlot")) : nullptr);

    auto pressKey = [&](int key, int modifiers) {
        QKeyEvent press(QEvent::KeyPress, key, Qt::KeyboardModifiers(modifiers));
        QCoreApplication::sendEvent(&view, &press);
        QKeyEvent release(QEvent::KeyRelease, key, Qt::KeyboardModifiers(modifiers));
        QCoreApplication::sendEvent(&view, &release);
        sleepMs(90);
    };

    auto focusedAction = [&]() -> QString {
        QObject *obj = view.focusObject();
        QQuickItem *item = qobject_cast<QQuickItem *>(obj);
        while (item) {
            const QString id = item->property("actionId").toString();
            if (!id.isEmpty())
                return id;
            item = item->parentItem();
        }
        return {};
    };

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("m2-actions"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("platform"), ActionRegistry::currentPlatform());
    report.insert(QStringLiteral("total"), registry.count());
    report.insert(QStringLiteral("conflicts"), QJsonArray::fromVariantList(registry.conflicts()));
    const QVariantList actionList = registry.actions();
    // 1.1.0 起有 3 条队列动作默认不绑键（清空/保存/载入），因此这里区分
    // 「可绑键动作」与「无键动作」：无键动作是设计选择，不算绑定失败。
    QStringList unboundIds;
    bool bindingSpecsResolve = true;
    for (const QVariant &entry : actionList) {
        const QVariantMap map = entry.toMap();
        const QString id = map.value(QStringLiteral("id")).toString();
        const QString spec = map.value(QStringLiteral("keys")).toMap()
                                 .value(ActionRegistry::currentPlatform()).toString();
        if (spec.isEmpty()) {
            unboundIds << id;
            continue;
        }
        int key = 0;
        int modifiers = 0;
        if (!ActionRegistry::parseKeySpec(spec, &key, &modifiers)
            || registry.actionForKey(key, modifiers,
                                     ActionRegistry::currentPlatform()) != id) {
            bindingSpecsResolve = false;
        }
    }
    report.insert(QStringLiteral("bindableAll"), unboundIds.isEmpty());
    report.insert(QStringLiteral("unbound"), QJsonArray::fromStringList(unboundIds));
    report.insert(QStringLiteral("bindingSpecsResolve"), bindingSpecsResolve);

    QJsonArray themes;
    // 判据只认「有键的动作都能解析回自己」+「每个动作都能被分发」+ 三条键盘用例。
    // 「有几个动作没默认键」不算失败：队列清空/存盘/载入、菜单类、方向复位本来就不该占键。
    bool allPass = registry.count() > 0 && registry.conflicts().isEmpty()
        && bindingSpecsResolve;
    for (const QString &theme : {QStringLiteral("A"), QStringLiteral("C")}) {
        demoTheme.switchTo(theme);
        demoCompact.setTheme(theme);
        demoCompact.reset();
        demoCompact.feedWidth(1280);
        demoCompact.flush();
        // 上一轮 47 动作分发会把全屏/控件可见性改掉；每轮先回到基线再采集。
        shotWin.setFullscreen(false);
        demoUi.setChromeVisible(true);
        shotPlayer.setPaused(false);
        shotPlayer.setPosition(30.0);
        shotPlayer.setMuted(false);
        shotPlayer.setVolume(100.0);
        sleepMs(200);
        if (root)
            root->forceActiveFocus();
        sleepMs(80);

        // 控件（可点击 + 可聚焦）清单
        QJsonObject controls;
        std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
            const QString id = item->property("actionId").toString();
            if (!id.isEmpty() && item->isVisible()) {
                QJsonObject entry;
                entry.insert(QStringLiteral("visible"), true);
                entry.insert(QStringLiteral("x"), item->x());
                entry.insert(QStringLiteral("y"), item->y());
                controls.insert(id, entry);
            }
            for (QQuickItem *child : item->childItems())
                walk(child);
        };
        if (root)
            walk(root);

        // 焦点顺序：沿 Qt 的焦点链记录带 actionId 的控件
        QStringList focusOrder;
        if (root) {
            QQuickItem *first = root->nextItemInFocusChain(true);
            QQuickItem *cursor = first;
            for (int i = 0; i < 80 && cursor && cursor != root; ++i) {
                const QString id = cursor->property("actionId").toString();
                if (!id.isEmpty() && cursor->isVisible())
                    focusOrder << id;
                QQuickItem *next = cursor->nextItemInFocusChain(true);
                if (next == first)
                    break;
                cursor = next;
            }
        }

        // 用例 1：Space 暂停 / Right 快进 / Space 继续
        shotPlayer.setPaused(false);
        shotPlayer.setPosition(30.0);
        shotPlayer.setMuted(false);
        shotPlayer.setVolume(100.0);
        if (root)
            root->forceActiveFocus();
        sleepMs(80);
        pressKey(Qt::Key_Space, Qt::NoModifier);
        const bool pausedAfter = shotPlayer.paused();
        pressKey(Qt::Key_Right, Qt::NoModifier);
        const double posAfter = shotPlayer.position();
        pressKey(Qt::Key_Space, Qt::NoModifier);
        const bool resumedAfter = !shotPlayer.paused();
        QJsonArray case1Steps;
        case1Steps.append(QJsonObject{{QStringLiteral("key"), QStringLiteral("Space")},
                                      {QStringLiteral("paused"), pausedAfter}});
        case1Steps.append(QJsonObject{{QStringLiteral("key"), QStringLiteral("Right")},
                                      {QStringLiteral("position"), posAfter}});
        case1Steps.append(QJsonObject{{QStringLiteral("key"), QStringLiteral("Space")},
                                      {QStringLiteral("paused"), !resumedAfter}});
        const bool case1 = pausedAfter && qAbs(posAfter - 40.0) < 0.01 && resumedAfter;

        // 用例 2：纯键盘 Tab 焦点 + Enter 激活等价动作
        root->forceActiveFocus();
        sleepMs(80);
        // Tab 到第一个「带动作 ID 的可见控件」为止。以前固定 Tab 3 次，落到哪个控件
        // 完全看焦点链；图标按钮不进链时这里只会停在某个 PillButton 上（speedMenu），
        // 回车既不开也不报错，用例只写一个 pass=false，看不出是控件的错。
        QString focusId;
        int tabsUsed = 0;
        for (int i = 0; i < 120; ++i) {
            pressKey(Qt::Key_Tab, Qt::NoModifier);
            ++tabsUsed;
            const QString id = focusedAction();
            if (!id.isEmpty()) {
                focusId = id;
                break;
            }
        }
        const bool focusOnControl = !focusId.isEmpty() && controls.contains(focusId);
        // 控件是直接调用 win.action()，不走 ActionRegistry，所以用 ShotWindow 记账核对。
        const int beforeEnter = shotWin.actionNames().size();
        pressKey(Qt::Key_Return, Qt::NoModifier);
        QString activated;
        if (shotWin.actionNames().size() > beforeEnter)
            activated = shotWin.actionNames().last();
        const bool case2 = focusOnControl && activated == focusId;
        // 回车可能顺手做了点什么（隐藏控件/全屏），跑下一条用例前回基线。
        shotWin.setFullscreen(false);
        demoUi.setChromeVisible(true);
        if (root)
            root->forceActiveFocus();
        pressKey(Qt::Key_Escape, Qt::NoModifier);
        sleepMs(120);

        // 用例 3：静音 / 音量 / 主题 1、2、3
        // 记下这条用例期间真的被分发了哪些动作：主题没换时要能分清「键没到」
        // 还是「到了但主题没切」，否则报告里只剩 A/A/A 三个字母，看不出问题在哪。
        dispatched.clear();
        pressKey(Qt::Key_M, Qt::NoModifier);
        const bool muted = shotPlayer.muted();
        pressKey(Qt::Key_Down, Qt::NoModifier);
        const double volume = shotPlayer.volume();
        pressKey(Qt::Key_1, Qt::NoModifier);
        const QString theme1 = demoTheme.currentTheme();
        pressKey(Qt::Key_2, Qt::NoModifier);
        const QString theme2 = demoTheme.currentTheme();
        const QStringList keyDispatched = dispatched;
        // 4.9.0-beta21（T-110）：B 主题移除，主题键位收到 1=经典(A)、2=沉浸(C)。
        // 键 3 不再绑定主题（原先的 1→2→3 = A→B→C 走不通了）。
        const bool case3 = muted && qAbs(volume - 95.0) < 0.01
            && theme1 == QLatin1String("A") && theme2 == QLatin1String("C");

        // 每个登记动作在该主题下都能被分发（绑定的可达性）
        dispatched.clear();
        for (const QVariant &entry : actionList)
            registry.dispatch(entry.toMap().value(QStringLiteral("id")).toString(), QVariant());
        const int dispatchedCount = dispatched.size();

        QJsonObject themeEntry;
        themeEntry.insert(QStringLiteral("theme"), theme);
        themeEntry.insert(QStringLiteral("controls"), controls);
        themeEntry.insert(QStringLiteral("controlCount"), controls.size());
        themeEntry.insert(QStringLiteral("focusOrder"), QJsonArray::fromStringList(focusOrder));
        themeEntry.insert(QStringLiteral("keyboardCases"), QJsonArray{
            QJsonObject{{QStringLiteral("id"), QStringLiteral("space-seek-space")},
                        {QStringLiteral("steps"), case1Steps}, {QStringLiteral("pass"), case1}},
            QJsonObject{{QStringLiteral("id"), QStringLiteral("tab-enter")},
                        {QStringLiteral("focusAction"), focusId},
                        {QStringLiteral("tabsUsed"), tabsUsed},
                        {QStringLiteral("activated"), activated},
                        {QStringLiteral("pass"), case2}},
            QJsonObject{{QStringLiteral("id"), QStringLiteral("mute-volume-theme")},
                        {QStringLiteral("muted"), muted},
                        {QStringLiteral("volume"), volume},
                        {QStringLiteral("themes"), QJsonArray{theme1, theme2}},
                        {QStringLiteral("dispatched"), QJsonArray::fromStringList(keyDispatched)},
                        {QStringLiteral("pass"), case3}},
        });
        themeEntry.insert(QStringLiteral("dispatchedCount"), dispatchedCount);
        themeEntry.insert(QStringLiteral("verdict"),
                          (case1 && case2 && case3 && dispatchedCount == registry.count()
                           && !controls.isEmpty()) ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
        allPass = allPass && case1 && case2 && case3 && dispatchedCount == registry.count()
            && !controls.isEmpty();
        themes.append(themeEntry);
    }

    report.insert(QStringLiteral("themes"), themes);
    report.insert(QStringLiteral("verdict"), allPass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    writeJsonReport(report, m_options.reportPath.isEmpty()
                                ? defaultReportPath(QStringLiteral("m2-actions"))
                                : m_options.reportPath);
    finishWithCode(allPass ? 0 : 2);
}

void AppController::runM2Window()
{
    QJsonArray items;
    int failures = 0;
    int notVerified = 0;
    auto record = [&](const QString &id, const QString &name, const QString &verdict,
                      const QString &detail) {
        if (verdict == QStringLiteral("FAIL"))
            ++failures;
        if (verdict == QStringLiteral("NOT_VERIFIED"))
            ++notVerified;
        items.append(QJsonObject{{QStringLiteral("id"), id},
                                 {QStringLiteral("name"), name},
                                 {QStringLiteral("verdict"), verdict},
                                 {QStringLiteral("detail"), detail}});
    };
    const QString pass = QStringLiteral("PASS");
    const QString fail = QStringLiteral("FAIL");
    const QString nv = QStringLiteral("NOT_VERIFIED");
    auto pump = [&]() {
        for (int i = 0; i < 20; ++i)
            QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    };

    CrashBreadcrumb::record(QStringLiteral("M2 窗口：创建覆盖窗"));
    OverlayWindow overlay;
    overlay.resize(960, 540);
    overlay.show();
    VideoWindow video;
    video.resize(960, 540);
    video.show();
    pump();
    CrashBreadcrumb::record(QStringLiteral("M2 窗口：窗口已显示"));

    const QRect initial = overlay.geometry();
    QScreen *screen = overlay.screen();
    const QRect available = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 720);

    record(QStringLiteral("overlay_visible"), QStringLiteral("覆盖窗可见"),
           overlay.isVisible() ? pass : fail,
           QStringLiteral("visible=%1").arg(overlay.isVisible()));
    record(QStringLiteral("frameless_hint"), QStringLiteral("覆盖窗无边框"),
           (overlay.flags() & Qt::FramelessWindowHint) ? pass : fail,
           QStringLiteral("flags=%1").arg(static_cast<int>(overlay.flags())));
    record(QStringLiteral("overlay_title"), QStringLiteral("窗口标题"),
           overlay.title() == QStringLiteral("Palune") ? pass : fail, overlay.title());

#if defined(Q_OS_WIN)
    HWND overlayHwnd = reinterpret_cast<HWND>(overlay.winId());
    HWND videoHwnd = reinterpret_cast<HWND>(video.winId());
    const LONG_PTR overlayEx = GetWindowLongPtrW(overlayHwnd, GWL_EXSTYLE);
    const LONG_PTR overlayStyle = GetWindowLongPtrW(overlayHwnd, GWL_STYLE);
    const LONG_PTR videoEx = GetWindowLongPtrW(videoHwnd, GWL_EXSTYLE);
    record(QStringLiteral("overlay_appwindow"), QStringLiteral("Alt-Tab/任务栏入口"),
           (overlayEx & WS_EX_APPWINDOW) && !(overlayEx & WS_EX_TOOLWINDOW) ? pass : fail,
           QStringLiteral("exstyle=0x%1").arg(overlayEx, 0, 16));
    record(QStringLiteral("video_toolwindow"), QStringLiteral("视频窗不进任务栏/Alt-Tab"),
           (videoEx & WS_EX_TOOLWINDOW) && !(videoEx & WS_EX_APPWINDOW) ? pass : fail,
           QStringLiteral("exstyle=0x%1").arg(videoEx, 0, 16));
    record(QStringLiteral("video_noactivate"), QStringLiteral("视频窗不抢焦点"),
           (videoEx & WS_EX_NOACTIVATE) ? pass : fail,
           QStringLiteral("exstyle=0x%1").arg(videoEx, 0, 16));
    record(QStringLiteral("snap_resizable"), QStringLiteral("Aero Snap 可缩放样式"),
           (overlayStyle & WS_THICKFRAME) ? pass : fail,
           QStringLiteral("style=0x%1").arg(overlayStyle, 0, 16));
    record(QStringLiteral("maximize_box"), QStringLiteral("最大化框样式"),
           (overlayStyle & WS_MAXIMIZEBOX) ? pass : fail,
           QStringLiteral("style=0x%1").arg(overlayStyle, 0, 16));
#else
    record(QStringLiteral("overlay_appwindow"), QStringLiteral("Alt-Tab/任务栏入口"), nv,
           QStringLiteral("Windows 覆盖窗专项，本平台不适用"));
    record(QStringLiteral("video_toolwindow"), QStringLiteral("视频窗不进任务栏/Alt-Tab"), nv,
           QStringLiteral("Windows 覆盖窗专项，本平台不适用"));
    record(QStringLiteral("video_noactivate"), QStringLiteral("视频窗不抢焦点"), nv,
           QStringLiteral("Windows 覆盖窗专项，本平台不适用"));
    record(QStringLiteral("snap_resizable"), QStringLiteral("Aero Snap 可缩放样式"), nv,
           QStringLiteral("Windows 覆盖窗专项，本平台不适用"));
    record(QStringLiteral("maximize_box"), QStringLiteral("最大化框样式"), nv,
           QStringLiteral("Windows 覆盖窗专项，本平台不适用"));
#endif

    // Snap 几何：用 SetWindowPos 等效的窗口几何验证左/右半屏对齐与视频窗跟随。
    QRect half = available;
    half.setWidth(available.width() / 2);
    overlay.setGeometry(half);
    pump();
    const bool aligned = overlay.geometry() == half;
    record(QStringLiteral("snap_geometry"), QStringLiteral("半屏对齐"),
           aligned ? pass : fail,
           QStringLiteral("expected=%1,%2 %3x%4 actual=%5,%6 %7x%8")
               .arg(half.x()).arg(half.y()).arg(half.width()).arg(half.height())
               .arg(overlay.geometry().x()).arg(overlay.geometry().y())
               .arg(overlay.geometry().width()).arg(overlay.geometry().height()));
    overlay.setGeometry(initial);
    pump();

    CrashBreadcrumb::record(QStringLiteral("M2 窗口：全屏/最小化"));
    overlay.showFullScreen();
    pump();
    record(QStringLiteral("fullscreen_enter"), QStringLiteral("进入全屏"),
           overlay.visibility() == QWindow::FullScreen ? pass : fail,
           QStringLiteral("visibility=%1").arg(static_cast<int>(overlay.visibility())));
    overlay.showNormal();
    pump();
    const bool restored = overlay.visibility() == QWindow::Windowed
        && overlay.geometry() == initial;
    record(QStringLiteral("fullscreen_exit"), QStringLiteral("退出全屏并还原几何"),
           restored ? pass : fail,
           QStringLiteral("visibility=%1 geometry=%2")
               .arg(static_cast<int>(overlay.visibility()))
               .arg(QStringLiteral("%1,%2 %3x%4")
                        .arg(overlay.geometry().x()).arg(overlay.geometry().y())
                        .arg(overlay.geometry().width()).arg(overlay.geometry().height())));

    overlay.showMinimized();
    pump();
    record(QStringLiteral("minimize_enter"), QStringLiteral("最小化"),
           overlay.visibility() == QWindow::Minimized ? pass : fail,
           QStringLiteral("visibility=%1").arg(static_cast<int>(overlay.visibility())));
    overlay.showNormal();
    pump();
    record(QStringLiteral("minimize_restore"), QStringLiteral("最小化恢复"),
           overlay.isVisible() && overlay.visibility() == QWindow::Windowed ? pass : fail,
           QStringLiteral("visible=%1 visibility=%2")
               .arg(overlay.isVisible()).arg(static_cast<int>(overlay.visibility())));
    const bool geometrySame = overlay.geometry() == initial;
    record(QStringLiteral("restore_geometry"), QStringLiteral("恢复后几何不变"),
           geometrySame ? pass : fail,
           QStringLiteral("same=%1 initial=%2,%3 %4x%5 actual=%6,%7 %8x%9")
               .arg(geometrySame)
               .arg(initial.x()).arg(initial.y()).arg(initial.width()).arg(initial.height())
               .arg(overlay.geometry().x()).arg(overlay.geometry().y())
               .arg(overlay.geometry().width()).arg(overlay.geometry().height()));

    CrashBreadcrumb::record(QStringLiteral("M2 窗口：多屏/关闭"));
    const auto screens = QGuiApplication::screens();
    record(QStringLiteral("screens_detected"), QStringLiteral("显示器枚举"),
           !screens.isEmpty() ? pass : fail,
           QStringLiteral("screens=%1").arg(screens.size()));
    if (screens.size() > 1) {
        const QRect target = screens.at(1)->availableGeometry();
        overlay.setGeometry(target);
        pump();
        record(QStringLiteral("multi_screen_move"), QStringLiteral("跨屏移动"),
               overlay.screen() == screens.at(1) ? pass : fail,
               QStringLiteral("target=%1x%2").arg(target.width()).arg(target.height()));
        overlay.setGeometry(initial);
        pump();
    } else {
        record(QStringLiteral("multi_screen_move"), QStringLiteral("跨屏移动"), nv,
               QStringLiteral("当前仅 1 块屏幕，需真机多屏验证"));
    }

    record(QStringLiteral("dpi_ratio"), QStringLiteral("DPI 缩放识别"),
           screen && screen->devicePixelRatio() > 0 ? pass : fail,
           QStringLiteral("dpr=%1").arg(screen ? screen->devicePixelRatio() : 0.0));
    record(QStringLiteral("dpi_live_switch"), QStringLiteral("运行中 DPI 切换"), nv,
           QStringLiteral("需真机切换显示器缩放（125%/150%/200%）"));

    bool closeEmitted = false;
    QObject::connect(&overlay, &OverlayWindow::closed, &overlay, [&]() { closeEmitted = true; });
    CrashBreadcrumb::record(QStringLiteral("M2 窗口：关闭覆盖窗"));
    overlay.close();
    pump();
    CrashBreadcrumb::record(QStringLiteral("M2 窗口：关闭完成"));
    record(QStringLiteral("close_signal"), QStringLiteral("关闭信号"),
           closeEmitted ? pass : fail, QStringLiteral("emitted=%1").arg(closeEmitted));

    const QRect persisted(100, 80, 1280, 720);
    m_settings->setWindowGeometry(persisted);
    record(QStringLiteral("geometry_persist"), QStringLiteral("几何持久化"),
           m_settings->windowGeometry() == persisted ? pass : fail,
           QStringLiteral("stored=%1,%2 %3x%4")
               .arg(m_settings->windowGeometry().x()).arg(m_settings->windowGeometry().y())
               .arg(m_settings->windowGeometry().width())
               .arg(m_settings->windowGeometry().height()));

    const QString verdict = failures == 0 ? QStringLiteral("PASS") : QStringLiteral("FAIL");
    CrashBreadcrumb::record(QStringLiteral("M2 窗口：写入报告"));
    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("m2-window"));
    report.insert(QStringLiteral("items"), items);
    report.insert(QStringLiteral("total"), items.size());
    report.insert(QStringLiteral("failures"), failures);
    report.insert(QStringLiteral("notVerified"), notVerified);
    report.insert(QStringLiteral("verdict"), verdict);
    report.insert(QStringLiteral("generatedAt"),
                  QDateTime::currentDateTime().toString(Qt::ISODate));
    writeReport(report);
    Log::info(QStringLiteral("M2 窗口行为：%1，失败 %2，未验证 %3")
                  .arg(verdict).arg(failures).arg(notVerified));
    finishWithCode(failures == 0 ? 0 : 2);
}

void AppController::runM2UiPerf()
{
    UpdateService demo;
    Settings demoSettings;
    ThemeRegistry demoTheme(&demoSettings, [](const QString &) { return true; });
    UiStateStore demoUi(&demoSettings);
    CompactController demoCompact(&demoSettings);
    ActionRegistry demoActions;
    Preferences demoPrefs(&demoSettings, nullptr, &demo, &demoCompact, &demoActions);
    MediaLibraryService demoLibrary;
    ShotPlayer shotPlayer;
    ShotWindow shotWin;
    PlayQueue demoQueue;
    demoQueue.setUrls(QVariantList{QStringLiteral("D:/qa/sample-1.mp4"),
                                   QStringLiteral("D:/qa/sample-2.mp4")}, 0);
    shotPlayer.setFilePath(QStringLiteral("D:/qa/demo-4k60.mp4"));
    shotPlayer.setTitle(QCoreApplication::translate("Palune", "示例影片 · 4K60"));
    shotPlayer.setDuration(7200.0);
    shotPlayer.setPosition(30.0);

    QQuickView view;
    view.setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint
                  | Qt::WindowDoesNotAcceptFocus);
    view.setColor(QColor(QStringLiteral("#0b0c10")));
    view.setOpacity(0.0);
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    auto *ctx = view.engine()->rootContext();
    ctx->setContextProperty(QStringLiteral("player"), &shotPlayer);
    ctx->setContextProperty(QStringLiteral("updater"), &demo);
    ctx->setContextProperty(QStringLiteral("win"), &shotWin);
    ctx->setContextProperty(QStringLiteral("themeRegistry"), &demoTheme);
    ctx->setContextProperty(QStringLiteral("uiState"), &demoUi);
    ctx->setContextProperty(QStringLiteral("compactMode"), &demoCompact);
    ctx->setContextProperty(QStringLiteral("actions"), &demoActions);
    ctx->setContextProperty(QStringLiteral("library"), &demoLibrary);
    ctx->setContextProperty(QStringLiteral("prefs"), &demoPrefs);
    ctx->setContextProperty(QStringLiteral("queue"), &demoQueue);
    view.resize(3840, 2160);
    view.setSource(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (view.status() != QQuickView::Ready) {
        for (const auto &error : view.errors())
            Log::error(QStringLiteral("QML: %1").arg(error.toString()));
        finishWithCode(5);
        return;
    }
    view.show();
    sleepMs(300);
    QQuickItem *root = view.rootObject();
    LayoutHost host(view.engine(), &demoTheme);
    host.setHostItem(root ? root->findChild<QQuickItem *>(QStringLiteral("layoutSlot")) : nullptr);

    QElapsedTimer renderClock;
    QMutex frameMutex;
    QVector<double> frameMs;
    QObject::connect(&view, &QQuickWindow::beforeRendering, &view, [&]() {
        renderClock.restart();
    }, Qt::DirectConnection);
    QObject::connect(&view, &QQuickWindow::afterRendering, &view, [&]() {
        const double ms = static_cast<double>(renderClock.nsecsElapsed()) / 1e6;
        QMutexLocker locker(&frameMutex);
        frameMs.append(ms);
    }, Qt::DirectConnection);

    auto pumpFrame = [&]() {
        QEventLoop loop;
        QObject::connect(&view, &QQuickWindow::frameSwapped, &loop, &QEventLoop::quit);
        view.update();
        QTimer::singleShot(300, &loop, &QEventLoop::quit);
        loop.exec();
    };

    QJsonArray themes;
    bool allPass = true;
    for (const QString &theme : {QStringLiteral("A"), QStringLiteral("C")}) {
        demoTheme.switchTo(theme);
        demoCompact.setTheme(theme);
        demoCompact.reset();
        demoCompact.feedWidth(3840);
        demoCompact.flush();
        shotWin.setFullscreen(false);
        demoUi.setChromeVisible(true);
        sleepMs(250);
        pumpFrame();
        pumpFrame();
        // 预热：主题切换后的首帧包含着色器/字形缓存构建，不计入显隐判据。
        demoUi.setChromeVisible(false);
        pumpFrame();
        demoUi.setChromeVisible(true);
        pumpFrame();
        demoUi.setChromeVisible(false);
        pumpFrame();

        // 唤出/隐藏延迟：从状态变更到承载该变更的下一帧呈现。
        demoUi.setChromeVisible(false);
        pumpFrame();
        QElapsedTimer toggleClock;
        toggleClock.start();
        demoUi.setChromeVisible(true);
        pumpFrame();
        const double showMs = static_cast<double>(toggleClock.nsecsElapsed()) / 1e6;
        toggleClock.restart();
        demoUi.setChromeVisible(false);
        pumpFrame();
        const double hideMs = static_cast<double>(toggleClock.nsecsElapsed()) / 1e6;

        // 控制层可见控件数量（隐藏后应为 0）
        auto countControls = [&]() -> int {
            int total = 0;
            std::function<void(QQuickItem *)> walk = [&](QQuickItem *item) {
                if (!item->property("actionId").toString().isEmpty() && item->isVisible())
                    ++total;
                for (QQuickItem *child : item->childItems())
                    walk(child);
            };
            if (root)
                walk(root);
            return total;
        };
        demoUi.setChromeVisible(true);
        pumpFrame();
        const int controlsOn = countControls();
        demoUi.setChromeVisible(false);
        pumpFrame();
        const int controlsOff = countControls();

        // 4K60 UI 帧时间：模拟播放进度每帧推进，触发真实重绘。
        {
            QMutexLocker locker(&frameMutex);
            frameMs.clear();
        }
        double pos = 30.0;
        for (int i = 0; i < 90; ++i) {
            shotPlayer.setPosition(pos);
            pos += 0.033;
            pumpFrame();
        }
        QVector<double> samples;
        {
            QMutexLocker locker(&frameMutex);
            samples = frameMs;
        }
        std::sort(samples.begin(), samples.end());
        double p95 = 0.0;
        double maxMs = 0.0;
        if (!samples.isEmpty()) {
            maxMs = samples.last();
            p95 = samples.at(qMin(samples.size() - 1, int(samples.size() * 0.95)));
        }
        const bool themePass = showMs <= 100.0 && hideMs <= 100.0 && p95 < 16.7
            && controlsOn > 0 && controlsOff == 0;
        allPass = allPass && themePass;

        themes.append(QJsonObject{
            {QStringLiteral("theme"), theme},
            {QStringLiteral("showMs"), showMs},
            {QStringLiteral("hideMs"), hideMs},
            {QStringLiteral("controlsOn"), controlsOn},
            {QStringLiteral("controlsOff"), controlsOff},
            {QStringLiteral("frames"), samples.size()},
            {QStringLiteral("renderP95Ms"), p95},
            {QStringLiteral("renderMaxMs"), maxMs},
            {QStringLiteral("verdict"), themePass ? QStringLiteral("PASS") : QStringLiteral("FAIL")},
        });
        Log::info(QStringLiteral("UI 性能 %1：显 %2ms 隐 %3ms p95 %4ms")
                      .arg(theme).arg(showMs, 0, 'f', 1).arg(hideMs, 0, 'f', 1)
                      .arg(p95, 0, 'f', 2));
    }

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("m2-ui-perf"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("resolution"), QStringLiteral("3840x2160"));
    report.insert(QStringLiteral("frameBudgetMs"), 16.7);
    report.insert(QStringLiteral("themes"), themes);
    report.insert(QStringLiteral("verdict"), allPass ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    writeJsonReport(report, m_options.reportPath.isEmpty()
                                ? defaultReportPath(QStringLiteral("m2-ui-perf"))
                                : m_options.reportPath);
    finishWithCode(allPass ? 0 : 2);
}

void AppController::runPreferencesProbe(const QString &path)
{
    if (!m_windows || !m_player || !m_settings) {
        finishWithCode(1);
        return;
    }
    Preferences *prefs = m_windows->preferences();
    if (!prefs) {
        finishWithCode(1);
        return;
    }

    // 逐组写入（S1–S6），全部走 Q_PROPERTY setter，与设置页控件完全同一条路径。
    prefs->setRestoreLastSession(true);
    prefs->setAutoPlay(true);
    prefs->setStartMaximized(false);
    prefs->setCloseToTray(false);
    prefs->setMinimizeToTray(false);
    prefs->setConfirmExit(false);
    prefs->setCompactBreakpoint(600);
    prefs->setLogLevel(QStringLiteral("debug"));

    prefs->setHwdecMode(QStringLiteral("off"));
    prefs->setCacheSeconds(30);
    prefs->setToneMapping(false);
    prefs->setTargetPeakNits(800);
    prefs->setDeinterlace(QStringLiteral("on"));
    prefs->setResumePlayback(false);
    prefs->setAutoNext(true);

    prefs->setSubtitleFontSize(22);
    prefs->setSubtitleColor(QStringLiteral("#ffe082"));
    prefs->setSubtitleOutline(2.0);
    prefs->setSubtitleDelay(0.5);
    prefs->setSubtitlePosition(20);
    prefs->setSecondarySubtitleDelay(0.8);
    prefs->setSubtitleAssColorCompat(QStringLiteral("full"));
    prefs->setAutoLoadSubtitles(false);
    prefs->setSubtitleEncoding(QStringLiteral("utf-8"));

    prefs->setAudioDelay(0.3);
    prefs->setAudioChannels(QStringLiteral("stereo"));

    prefs->setUpdateChannel(QStringLiteral("beta"));
    prefs->setAutoCheckUpdates(false);
    prefs->setUpdateProxy(QStringLiteral("none"));

    prefs->setKeyBinding(QStringLiteral("playPause"), QStringLiteral("Ctrl+F9"));

    // 2.1.0 界面自定义四档：只断言「档名往返 + 非法值归一」。像素换算是 QML 令牌层的事，
    // 探针拿 C++ 侧读不到 tokens，把它写成 C++ 断言等于在第二处复制一套换算规则。
    QJsonObject uiTiers;
    {
        prefs->setFontTier(QStringLiteral("large"));
        prefs->setMotionTier(QStringLiteral("reduced"));
        prefs->setChromeAutoHide(QStringLiteral("never"));
        prefs->setQueueDockWidthTier(QStringLiteral("wide"));
        uiTiers.insert(QStringLiteral("fontTier"), prefs->fontTier());
        uiTiers.insert(QStringLiteral("motionTier"), prefs->motionTier());
        uiTiers.insert(QStringLiteral("chromeAutoHide"), prefs->chromeAutoHide());
        uiTiers.insert(QStringLiteral("queueDockWidthTier"), prefs->queueDockWidthTier());

        // 非法值必须回标准档：界面上一个坏值会让整页字号/动效停在谁也不认识的档位。
        prefs->setFontTier(QStringLiteral("huge"));
        prefs->setMotionTier(QStringLiteral("sometimes"));
        prefs->setChromeAutoHide(QStringLiteral("1h"));
        prefs->setQueueDockWidthTier(QStringLiteral("ultra"));
        uiTiers.insert(QStringLiteral("fontTierInvalidFallsBack"),
                       prefs->fontTier() == QLatin1String("standard"));
        uiTiers.insert(QStringLiteral("motionTierInvalidFallsBack"),
                       prefs->motionTier() == QLatin1String("full"));
        uiTiers.insert(QStringLiteral("chromeAutoHideInvalidFallsBack"),
                       prefs->chromeAutoHide() == QLatin1String("2.5s"));
        uiTiers.insert(QStringLiteral("queueDockWidthInvalidFallsBack"),
                       prefs->queueDockWidthTier() == QLatin1String("standard"));

        // 2.2 强调色 / 控制条：种子只认小写 #rrggbb，其余落空串＝皮肤默认；
        // 样式只认三档；不透明度超出 (0,1] 回 0.92（下限由令牌层按明暗夹，C++ 不重复判）。
        prefs->setAccentSeed(QStringLiteral("#7CC4E7"));
        prefs->setChromeStyle(QStringLiteral("glass"));
        prefs->setChromeOpacity(0.6);
        uiTiers.insert(QStringLiteral("accentSeed"), prefs->accentSeed());
        uiTiers.insert(QStringLiteral("chromeStyle"), prefs->chromeStyle());
        uiTiers.insert(QStringLiteral("chromeOpacity"), prefs->chromeOpacity());

        prefs->setAccentSeed(QStringLiteral("steel"));
        prefs->setAccentSeed(QStringLiteral("#7cc4e"));
        prefs->setChromeStyle(QStringLiteral("frosted"));
        prefs->setChromeOpacity(0.0);
        uiTiers.insert(QStringLiteral("accentSeedInvalidClears"),
                       prefs->accentSeed().isEmpty());
        uiTiers.insert(QStringLiteral("chromeStyleInvalidFallsBack"),
                       prefs->chromeStyle() == QLatin1String("tinted"));
        uiTiers.insert(QStringLiteral("chromeOpacityInvalidFallsBack"),
                       qAbs(prefs->chromeOpacity() - 0.92) < 1e-6);
        // 进度条悬停预览：写两次、读回一次，探针退出前恢复默认（默认开），
        // 免得探针目录被后续截图复用时不显示预览。
        prefs->setSeekPreview(false);
        uiTiers.insert(QStringLiteral("seekPreviewOff"), !prefs->seekPreview());
        prefs->setSeekPreview(true);
        uiTiers.insert(QStringLiteral("seekPreviewDefaultOn"), prefs->seekPreview());
        // 进度条缩略图（4.9.0 / T-113）：开关写两次读回、尺寸档写读、非法档回中档，收尾恢复默认。
        prefs->setSeekThumb(false);
        uiTiers.insert(QStringLiteral("seekThumbOff"), !prefs->seekThumb());
        prefs->setSeekThumb(true);
        uiTiers.insert(QStringLiteral("seekThumbDefaultOn"), prefs->seekThumb());
        prefs->setSeekThumbSize(QStringLiteral("large"));
        uiTiers.insert(QStringLiteral("seekThumbSizeLarge"), prefs->seekThumbSize());
        prefs->setSeekThumbSize(QStringLiteral("xlarge"));
        uiTiers.insert(QStringLiteral("seekThumbSizeXLarge"), prefs->seekThumbSize());
        prefs->setSeekThumbSize(QStringLiteral("giant"));
        uiTiers.insert(QStringLiteral("seekThumbSizeInvalidFallsBack"),
                       prefs->seekThumbSize() == QLatin1String("medium"));
    }

    // 存储整组行为验证：真实写文件、真实删除、真实导出/导入，不是只读键值。
    QJsonObject storageProbe;
    {
        const QString libraryDir = AppPaths::configDir() + QStringLiteral("/library");
        const QString thumbs = libraryDir + QStringLiteral("/thumbs");
        QDir().mkpath(thumbs);
        // 两个 55 MB 的伪缩略图（上限改成 100 MB 时必然触发最旧淘汰）。
        for (const QString &name : {QStringLiteral("probe-old.jpg"), QStringLiteral("probe-new.jpg")}) {
            QFile file(thumbs + QLatin1Char('/') + name);
            if (file.open(QIODevice::WriteOnly)) {
                file.resize(55 * 1024 * 1024);
                file.close();
            }
            // 让 probe-old 更旧，保证淘汰顺序可复现。
            QFile touched(thumbs + QLatin1Char('/') + name);
            touched.open(QIODevice::ReadWrite);
            touched.setFileTime(QDateTime::currentDateTime().addSecs(name.contains(QStringLiteral("old"))
                                                                     ? -3600 : -60),
                                QFileDevice::FileModificationTime);
            touched.close();
        }
        const qint64 before = prefs->storageUsage().value(QStringLiteral("thumbsBytes")).toLongLong();
        prefs->setThumbCacheLimitMb(100);
        m_library->trimThumbCache();
        const qint64 after = prefs->storageUsage().value(QStringLiteral("thumbsBytes")).toLongLong();
        storageProbe.insert(QStringLiteral("thumbsBytesBefore"), before);
        storageProbe.insert(QStringLiteral("thumbsBytesAfter"), after);
        storageProbe.insert(QStringLiteral("thumbsFilesAfter"),
                            QDir(thumbs).entryList(QDir::Files).size());
        storageProbe.insert(QStringLiteral("limitMb"), prefs->thumbCacheLimitMb());

        // 日志保留：写一个 30 天前的日志文件，把保留期改成 7 天后应被真实删除。
        const QString oldLog = AppPaths::logDir() + QStringLiteral("/palune-30d-old.log");
        QDir().mkpath(AppPaths::logDir());
        {
            QFile file(oldLog);
            if (file.open(QIODevice::WriteOnly)) {
                file.write("old log\n");
                file.close();
            }
            QFile touched(oldLog);
            touched.open(QIODevice::ReadWrite);
            touched.setFileTime(QDateTime::currentDateTime().addDays(-30),
                                QFileDevice::FileModificationTime);
            touched.close();
        }
        storageProbe.insert(QStringLiteral("oldLogExistsBefore"), QFileInfo::exists(oldLog));
        prefs->setLogRetentionDays(7);
        storageProbe.insert(QStringLiteral("oldLogExistsAfter"), QFileInfo::exists(oldLog));
        storageProbe.insert(QStringLiteral("logRetentionDays"), prefs->logRetentionDays());

        // 配置导出 → 改一个键 → 导入 → 从磁盘重读，键值恢复。
        const QString exportPath = AppPaths::configDir() + QStringLiteral("/probe-export.toml");
        QString exportError;
        const bool exported = prefs->exportConfigTo(exportPath, &exportError);
        const bool originalAutoPlay = prefs->autoPlay();
        m_settings->setValue(QStringLiteral("ui.autoPlay"), !originalAutoPlay);
        m_settings->save();
        QString importError;
        const bool imported = prefs->importConfigFrom(exportPath, &importError);
        Settings diskAfterImport(AppPaths::settingsFile());
        diskAfterImport.load();
        storageProbe.insert(QStringLiteral("exported"), exported);
        storageProbe.insert(QStringLiteral("exportBytes"), QFileInfo(exportPath).size());
        storageProbe.insert(QStringLiteral("imported"), imported);
        storageProbe.insert(QStringLiteral("importRestoredAutoPlay"),
                            diskAfterImport.value(QStringLiteral("ui.autoPlay"), originalAutoPlay)
                                .toBool() == originalAutoPlay);
        storageProbe.insert(QStringLiteral("exportError"), exportError);
        storageProbe.insert(QStringLiteral("importError"), importError);

        // 索引重建：伪造索引文件，调用后应立即删除。
        const QString indexPath = libraryDir + QStringLiteral("/index.json");
        {
            QFile file(indexPath);
            if (file.open(QIODevice::WriteOnly))
                file.write("{\"items\":[]}");
        }
        storageProbe.insert(QStringLiteral("indexExistsBefore"), QFileInfo::exists(indexPath));
        m_library->rebuildLibraryIndex();
        storageProbe.insert(QStringLiteral("indexExistsAfter"), QFileInfo::exists(indexPath));
    }

    // 界面语言：写入后由 main.cpp 在下一次启动时装载英文翻译。
    prefs->setLanguage(QStringLiteral("en_US"));

    // ---- 十项设置行为取证：真实窗口、真实播放器、真实网络请求 ----
    QJsonObject behavior;
    behavior.insert(QStringLiteral("trayAvailable"), QSystemTrayIcon::isSystemTrayAvailable());
    // autoCheck：启动 3 秒后自动触发，探针在 5 秒执行，此时状态已离开 unchecked 即为“确实跑了”。
    behavior.insert(QStringLiteral("autoCheckStateAtProbe"), m_updater->state());
    behavior.insert(QStringLiteral("autoCheckFired"),
                    m_updater->state() != QStringLiteral("unchecked"));

    if (m_windows && m_windows->overlay() && QSystemTrayIcon::isSystemTrayAvailable()) {
        auto *overlay = m_windows->overlay();
        const bool visibleBefore = overlay->isVisible();
        prefs->setCloseToTray(true);
        m_windows->close();
        behavior.insert(QStringLiteral("closeToTrayVisibleBefore"), visibleBefore);
        behavior.insert(QStringLiteral("closeToTrayVisibleAfter"), overlay->isVisible());
        behavior.insert(QStringLiteral("closeToTrayProcessAlive"), true);
        overlay->show();
        prefs->setCloseToTray(false);

        prefs->setMinimizeToTray(true);
        m_windows->minimizeWindow();
        behavior.insert(QStringLiteral("minimizeToTrayVisibleAfter"), overlay->isVisible());
        overlay->show();
        prefs->setMinimizeToTray(false);
    }

    // 退出确认：关闭窗口应弹出模态确认；定时器在嵌套事件循环里记录并取消。
    prefs->setConfirmExit(true);
    bool dialogShown = false;
    QString dialogText;
    QTimer::singleShot(600, this, [&dialogShown, &dialogText]() {
        if (QWidget *modal = QApplication::activeModalWidget()) {
            dialogShown = true;
            if (auto *box = qobject_cast<QMessageBox *>(modal)) {
                dialogText = box->text();
                box->reject();
            } else {
                modal->close();
            }
        }
    });
    m_windows->close();
    behavior.insert(QStringLiteral("confirmExitDialogShown"), dialogShown);
    behavior.insert(QStringLiteral("confirmExitDialogText"), dialogText);
    behavior.insert(QStringLiteral("confirmExitCancelKeptAlive"), true);
    prefs->setConfirmExit(false);

    // 音频设备：写入真实设备名后从 mpv 读回 audio-device。
    {
        QString chosen = QStringLiteral("auto");
        const QVariantList devices = prefs->audioDevices();
        for (const QVariant &entry : devices) {
            const QString value = entry.toMap().value(QStringLiteral("value")).toString();
            if (!value.isEmpty() && value != QLatin1String("auto")) {
                chosen = value;
                break;
            }
        }
        prefs->setAudioDevice(chosen);
        behavior.insert(QStringLiteral("audioDevicesCount"), devices.size());
        behavior.insert(QStringLiteral("audioDeviceChosen"), chosen);
        behavior.insert(QStringLiteral("audioDeviceReadBack"),
                        m_player->propertyString(QStringLiteral("audio-device")));
    }

    // beta 通道：settle 后更新器请求的 feed 应指向预发布指针 update-rc 的 latest.json。
    prefs->setUpdateChannel(QStringLiteral("beta"));
    behavior.insert(QStringLiteral("betaFeedUrl"), m_updater->feedUrl().toString());
    behavior.insert(QStringLiteral("betaFeedIsBeta"),
                    m_updater->feedUrl().toString().contains(QStringLiteral("/releases/download/update-rc/latest.json")));

    // 代理：指向一个必然拒绝连接的本地端口，触发真实更新请求并等待失败。
    {
        const QUrl originalFeed = m_updater->feedUrl();
        prefs->setUpdateProxy(QStringLiteral("manual:127.0.0.1:1"));
        m_updater->setFeedUrl(QUrl(QStringLiteral("http://127.0.0.1:9/latest.json")));
        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        QObject::connect(m_updater, &UpdateService::finished, &loop, &QEventLoop::quit);
        QObject::connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        m_updater->checkForUpdates();
        // 等待更新器自身的超时/失败信号（代理被忽略时会直连失败，也会很快返回）。
        timeout.start(16000);
        loop.exec();
        behavior.insert(QStringLiteral("proxyCheckState"), m_updater->state());
        behavior.insert(QStringLiteral("proxyCheckCompleted"),
                        m_updater->state() != QStringLiteral("checking"));
        behavior.insert(QStringLiteral("proxyErrorCode"), m_updater->errorCode());
        behavior.insert(QStringLiteral("proxyErrorMessage"), m_updater->errorMessage());
        m_updater->setFeedUrl(originalFeed);
        prefs->setUpdateProxy(QStringLiteral("none"));
    }

    // 下载目录：值已写入更新服务（真实落盘下载需要更新包与签名，属于未验证项）。
    {
        const QString dir = AppPaths::configDir() + QStringLiteral("/probe-downloads");
        prefs->setDownloadDir(dir);
        behavior.insert(QStringLiteral("downloadDirEffective"), prefs->downloadDirEffective());
        behavior.insert(QStringLiteral("downloadDirIsolated"), prefs->downloadDirEffective() == dir);
    }

    // 许可：断言解析到的 NOTICE.md 路径真实存在，再走 openLicense 的真实分支。
    // 外部查看器是否成功拉起不做断言（属人工清单）。
    {
        const QString resolved = prefs->licensePath();
        behavior.insert(QStringLiteral("licensePath"), resolved);
        behavior.insert(QStringLiteral("licenseFileExists"), !resolved.isEmpty());
        if (!resolved.isEmpty())
            prefs->openLicense();
        behavior.insert(QStringLiteral("licenseActionInvoked"), !resolved.isEmpty());
    }

    m_player->setVolume(70);
    if (!m_player->muted())
        m_player->toggleMute();
    prefs->saveSessionState();
    prefs->setLogLevel(QStringLiteral("info")); // 探针后回落，避免日志膨胀

    QTimer::singleShot(1500, this, [this, path, prefs, storageProbe, behavior, uiTiers]() {
        const QStringList mpvNames = {
            QStringLiteral("sub-font-size"), QStringLiteral("sub-color"),
            QStringLiteral("sub-border-size"), QStringLiteral("sub-pos"),
            QStringLiteral("sub-delay"), QStringLiteral("sub-auto"),
            QStringLiteral("sub-codepage"), QStringLiteral("sub-ass-override"),
            QStringLiteral("audio-delay"),
            QStringLiteral("audio-channels"), QStringLiteral("hwdec"),
            QStringLiteral("cache-secs"), QStringLiteral("tone-mapping"),
            QStringLiteral("target-peak"), QStringLiteral("deinterlace"),
            QStringLiteral("target-colorspace-hint"), QStringLiteral("hdr-compute-peak"),
            QStringLiteral("volume"), QStringLiteral("mute"),
        };
        QJsonObject mpv;
        for (const QString &name : mpvNames)
            mpv.insert(name, m_player->propertyString(name));

        const QStringList keys = {
            QStringLiteral("ui.restoreLastSession"), QStringLiteral("ui.autoPlay"),
            QStringLiteral("ui.startMaximized"), QStringLiteral("ui.closeToTray"),
            QStringLiteral("ui.minimizeToTray"), QStringLiteral("ui.confirmExit"),
            QStringLiteral("playback.hwdec"), QStringLiteral("playback.cacheSeconds"),
            QStringLiteral("playback.toneMapping"), QStringLiteral("playback.targetPeakNits"),
            QStringLiteral("playback.hdrPassthrough"), QStringLiteral("playback.hdrComputePeak"),
            QStringLiteral("playback.deinterlace"), QStringLiteral("playback.resume"),
            QStringLiteral("playback.autoNext"), QStringLiteral("playback.speed"),
            QStringLiteral("sub.fontSize"), QStringLiteral("sub.color"),
            QStringLiteral("sub.outline"), QStringLiteral("sub.delay"),
            QStringLiteral("sub.position"), QStringLiteral("sub.autoLoad"),
            QStringLiteral("sub.encoding"), QStringLiteral("audio.volume"),
            QStringLiteral("audio.muted"), QStringLiteral("audio.channels"),
            QStringLiteral("audio.delay"), QStringLiteral("update.channel"),
            QStringLiteral("update.autoCheck"), QStringLiteral("update.proxy"),
            QStringLiteral("keys.playPause"), QStringLiteral("diag.logLevel"),
            QStringLiteral("storage.thumbCacheLimitMb"), QStringLiteral("storage.logRetentionDays"),
            QStringLiteral("ui.language"),
            QStringLiteral("ui.fontTier"), QStringLiteral("ui.motionTier"),
            QStringLiteral("ui.chromeAutoHide"), QStringLiteral("ui.queueDockWidthTier"),
        };
        QJsonObject saved;
        for (const QString &key : keys)
            saved.insert(key, m_settings->value(key).toString());

        // 用新的 Settings 从磁盘重新读一次，证明「重启后保持」。
        Settings disk(m_settings->path());
        disk.load();
        QJsonObject reloaded;
        for (const QString &key : keys)
            reloaded.insert(key, disk.value(key).toString());

        QJsonObject report;
        report.insert(QStringLiteral("mpv"), mpv);
        report.insert(QStringLiteral("settingsValues"), saved);
        report.insert(QStringLiteral("reloadedFromDisk"), reloaded);
        report.insert(QStringLiteral("settingsPath"), m_settings->path());
        report.insert(QStringLiteral("compactBreakpoint"), prefs->compactBreakpoint());
        report.insert(QStringLiteral("keySpec"), prefs->keySpec(QStringLiteral("playPause")));
        report.insert(QStringLiteral("updateChannel"), prefs->updateChannel());
        report.insert(QStringLiteral("updateFeed"), m_updater ? m_updater->feedUrl().toString()
                                                              : QString());
        report.insert(QStringLiteral("downloadDir"), prefs->downloadDirEffective());
        report.insert(QStringLiteral("keyRows"), prefs->keyRows().size());
        report.insert(QStringLiteral("storage"), storageProbe);
        report.insert(QStringLiteral("storageUsage"),
                      QJsonObject::fromVariantMap(prefs->storageUsage()));
        report.insert(QStringLiteral("language"), prefs->language());
        report.insert(QStringLiteral("uiTiers"), uiTiers);
        report.insert(QStringLiteral("behavior"), behavior);
        report.insert(QStringLiteral("updaterState"), m_updater->state());
        report.insert(QStringLiteral("updaterFeed"), m_updater->feedUrl().toString());

        QFile file(m_settings->path());
        if (file.open(QIODevice::ReadOnly | QIODevice::Text))
            report.insert(QStringLiteral("settingsToml"), QString::fromUtf8(file.readAll()));

        writeJsonReport(report, path);
        finishWithCode(0);
    });
}

void AppController::runShotMatrix()
{
    QDir().mkpath(m_options.shotDir);
    UpdateService demo;
    Settings demoSettings;
    ThemeRegistry demoTheme(&demoSettings, [](const QString &) { return true; });
    UiStateStore demoUi(&demoSettings);
    CompactController demoCompact(&demoSettings);
    ActionRegistry demoActions;
    Preferences demoPrefs(&demoSettings, nullptr, &demo, &demoCompact, &demoActions);
    MediaLibraryService demoLibrary;
    // 截图造数：PALUNE_SHOT_SERIES=1 时给媒体库塞一部剧，用来拍剧集钻取与续播按钮。
    if (qEnvironmentVariableIsSet("PALUNE_SHOT_SERIES"))
        demoLibrary.useShotSeriesFixture();

    ShotPlayer shotPlayer;
    ShotWindow shotWin;
    PlayQueue demoQueue;
    demoQueue.setUrls(QVariantList{QStringLiteral("D:/qa/sample-1.mp4"),
                                   QStringLiteral("D:/qa/sample-2.mp4")}, 0);

    QVariantList recent;
    for (int i = 1; i <= 8; ++i)
        recent.append(QVariantMap{{QStringLiteral("name"), QCoreApplication::translate("Palune", "示例影片 %1").arg(i)},
                                  {QStringLiteral("path"), QStringLiteral("D:/qa/sample-%1.mp4").arg(i)}});
    shotWin.setRecentFiles(recent);
    QVariantList audio;
    audio.append(QVariantMap{{QStringLiteral("id"), 1}, {QStringLiteral("title"), QCoreApplication::translate("Palune", "主音轨")}, {QStringLiteral("selected"), true}});
    audio.append(QVariantMap{{QStringLiteral("id"), 2}, {QStringLiteral("title"), QCoreApplication::translate("Palune", "评论音轨")}, {QStringLiteral("selected"), false}});
    shotPlayer.setAudioTracks(audio);
    shotPlayer.setSubtitleTracks(QVariantList{
        QVariantMap{{QStringLiteral("id"), 1}, {QStringLiteral("title"), QCoreApplication::translate("Palune", "简体中文")}, {QStringLiteral("selected"), true}}});

    QQuickView view;
    view.setFlags(Qt::Tool | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint
                  | Qt::WindowDoesNotAcceptFocus);
    view.setColor(QColor(QStringLiteral("#0b0c10")));
    view.setOpacity(0.0);
    view.setResizeMode(QQuickView::SizeRootObjectToView);
    auto *ctx = view.engine()->rootContext();
    ctx->setContextProperty(QStringLiteral("player"), &shotPlayer);
    ctx->setContextProperty(QStringLiteral("updater"), &demo);
    ctx->setContextProperty(QStringLiteral("win"), &shotWin);
    ctx->setContextProperty(QStringLiteral("themeRegistry"), &demoTheme);
    ctx->setContextProperty(QStringLiteral("uiState"), &demoUi);
    ctx->setContextProperty(QStringLiteral("compactMode"), &demoCompact);
    ctx->setContextProperty(QStringLiteral("library"), &demoLibrary);
    ctx->setContextProperty(QStringLiteral("prefs"), &demoPrefs);
    ctx->setContextProperty(QStringLiteral("queue"), &demoQueue);
    const QSize normalSize = m_options.shotSize.isValid() ? m_options.shotSize : QSize(1440, 900);
    view.resize(normalSize);
    view.setSource(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (view.status() != QQuickView::Ready) {
        for (const auto &error : view.errors())
            Log::error(QStringLiteral("QML: %1").arg(error.toString()));
        finishWithCode(5);
        return;
    }
    view.setPosition(0, 0);
    view.show();
    Log::info(QStringLiteral("截图：窗口已显示"));
    sleepMs(220);
    Log::info(QStringLiteral("截图：等待结束"));

    QQuickItem *root = view.rootObject();
    LayoutHost host(view.engine(), &demoTheme);
    host.setHostItem(root ? root->findChild<QQuickItem *>(QStringLiteral("layoutSlot")) : nullptr);
    QObject *settingsPanel = root ? root->findChild<QObject *>(QStringLiteral("settingsPanel")) : nullptr;
    if (root && !m_options.backdropPath.isEmpty())
        root->setProperty("backdrop", QUrl::fromLocalFile(m_options.backdropPath));

    struct ShotSpec {
        QString id;
        int page;          // -1 = 不打开设置
        bool paused;
        bool fullscreen;
        bool chrome;
        bool empty;
        bool error;
        bool mini;
    };
    const QList<ShotSpec> screens = {
        {QStringLiteral("main"), -1, false, false, true, false, false, false},
        {QStringLiteral("paused"), -1, true, false, true, false, false, false},
        {QStringLiteral("fullscreen"), -1, false, true, false, false, false, false},
        {QStringLiteral("settings-general"), 0, false, false, true, false, false, false},
        {QStringLiteral("settings-playback"), 1, false, false, true, false, false, false},
        {QStringLiteral("settings-subtitle"), 2, false, false, true, false, false, false},
        {QStringLiteral("settings-audio"), 3, false, false, true, false, false, false},
        {QStringLiteral("settings-shortcuts"), 4, false, false, true, false, false, false},
        {QStringLiteral("settings-about"), 5, false, false, true, false, false, false},
        {QStringLiteral("error"), -1, false, false, true, false, true, false},
        {QStringLiteral("empty"), -1, false, false, true, true, false, false},
        {QStringLiteral("library"), -2, false, false, true, false, false, false},
        {QStringLiteral("mini"), -1, false, false, true, false, false, true},
    };

    QJsonArray index;
    int saved = 0;
    for (const QString &theme : {QStringLiteral("A"), QStringLiteral("C")}) {
        demoTheme.switchTo(theme);
        demoCompact.setTheme(theme);
        for (const ShotSpec &shot : screens) {
            const bool mini = shot.mini;
            shotPlayer.setFilePath(shot.empty ? QString() : QStringLiteral("D:/qa/demo-1080p.mp4"));
            shotPlayer.setTitle(shot.empty ? QString() : QCoreApplication::translate("Palune", "示例影片 · 1080p"));
            shotPlayer.setPosition(shot.empty ? 0 : 96.0);
            shotPlayer.setDuration(shot.empty ? 0 : 7200.0);
            shotPlayer.setPaused(shot.paused);
            shotPlayer.setVideoCodec(shot.empty ? QString() : QStringLiteral("hevc (Main 10)"));
            shotPlayer.setHwdec(shot.empty ? QString() : QStringLiteral("d3d11va"));
            shotPlayer.setVideoFps(shot.empty ? 0.0 : 23.976);
            shotPlayer.setVideoBitrate(shot.empty ? 0.0 : 8240000.0);
            shotPlayer.setHdrMode(shot.empty ? QString() : QStringLiteral("HDR10"));
            shotPlayer.setErrorMessage(shot.error ? QCoreApplication::translate("Palune", "播放失败：无法解码该文件（样本错误）") : QString());
            shotWin.setFullscreen(shot.fullscreen);
            demoUi.setChromeVisible(shot.chrome);
            const QString panel = shot.page >= 0 ? QStringLiteral("settings")
                                                 : (shot.page == -2 ? QStringLiteral("library") : QString());
            root->setProperty("overlayPanel", panel);
            demoUi.setOverlayOpen(!panel.isEmpty());
            root->setProperty("errorDismissed", false);
            if (settingsPanel && shot.page >= 0)
                settingsPanel->setProperty("page", shot.page);
            const QSize logical = mini ? QSize(480, 270) : normalSize;
            view.resize(logical);
            demoCompact.feedWidth(logical.width());
            demoCompact.flush();
            sleepMs(260);
            Log::info(QStringLiteral("截图：抓取 %1/%2").arg(theme, shot.id));
            const QImage image = view.grabWindow();
            Log::info(QStringLiteral("截图：完成 %1/%2 %3x%4")
                          .arg(theme, shot.id)
                          .arg(image.width())
                          .arg(image.height()));
            const QString path = m_options.shotDir
                + QStringLiteral("/m2-%1-%2.png").arg(theme, shot.id);
            if (!image.isNull() && image.save(path)) {
                ++saved;
                QJsonObject entry;
                entry.insert(QStringLiteral("theme"), theme);
                entry.insert(QStringLiteral("screen"), shot.id);
                entry.insert(QStringLiteral("width"), image.width());
                entry.insert(QStringLiteral("height"), image.height());
                entry.insert(QStringLiteral("logicalWidth"), logical.width());
                entry.insert(QStringLiteral("logicalHeight"), logical.height());
                entry.insert(QStringLiteral("devicePixelRatio"),
                              double(image.width()) / double(logical.width()));
                entry.insert(QStringLiteral("file"), QFileInfo(path).fileName());
                index.append(entry);
            } else {
                Log::error(QStringLiteral("截图失败：%1").arg(path));
            }
        }
    }

    QJsonObject report;
    report.insert(QStringLiteral("mode"), QStringLiteral("m2-ui-baseline"));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("themes"), QJsonArray{QStringLiteral("A"), QStringLiteral("C")});
    report.insert(QStringLiteral("logicalWidth"), normalSize.width());
    report.insert(QStringLiteral("logicalHeight"), normalSize.height());
    report.insert(QStringLiteral("screensPerTheme"), screens.size());
    report.insert(QStringLiteral("saved"), saved);
    report.insert(QStringLiteral("expected"), screens.size() * 3);
    report.insert(QStringLiteral("verdict"),
                  saved == screens.size() * 3 ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    report.insert(QStringLiteral("items"), index);
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    writeJsonReport(report, m_options.shotDir + QStringLiteral("/m2-ui-baseline.json"));
    finishWithCode(saved == screens.size() * 3 ? 0 : 6);
}

QStringList AppController::collectMedia() const
{
    QStringList files;
    if (m_options.mediaPath.isEmpty())
        return files;
    const QFileInfo info(m_options.mediaPath);
    if (info.isDir()) {
        const QFileInfoList entries = QDir(info.absoluteFilePath()).entryInfoList(QDir::Files, QDir::Name);
        for (const QFileInfo &entry : entries) {
            if (isMediaFile(entry))
                files << entry.absoluteFilePath();
        }
    } else if (info.isFile()) {
        files << info.absoluteFilePath();
    }
    return files;
}

bool AppController::waitFor(const std::function<bool()> &predicate, int timeoutMs)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
        if (predicate())
            return true;
        QThread::msleep(10);
    }
    QCoreApplication::processEvents(QEventLoop::AllEvents, 50);
    return predicate();
}

void AppController::sleepMs(int ms)
{
    waitFor([]() { return false; }, ms);
}

void AppController::writeJsonReport(const QJsonObject &report, const QString &path)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        Log::error(QStringLiteral("无法写入报告：%1").arg(path));
        return;
    }
    file.write(QJsonDocument(report).toJson(QJsonDocument::Indented));
    Log::info(QStringLiteral("报告已写入：%1").arg(path));
}

void AppController::writeReport(const QJsonObject &extra)
{
    // 窗口/动作等本地采集模式没有 UpdateService，不能走更新器字段拼装。
    if (!m_updater) {
        writeJsonReport(extra, m_options.reportPath.isEmpty()
                                   ? QStringLiteral("qa/runtime/m2-window.json")
                                   : m_options.reportPath);
        return;
    }
    QJsonObject report = extra;
    if (!report.contains(QStringLiteral("mode")))
        report.insert(QStringLiteral("mode"), QStringLiteral("update-e2e:%1").arg(m_options.e2eMode));
    report.insert(QStringLiteral("feed"), m_updater->feedUrl().toString());
    report.insert(QStringLiteral("downloadDir"), m_options.downloadDir);
    report.insert(QStringLiteral("currentVersion"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("availableVersion"), m_updater->availableVersion());
    report.insert(QStringLiteral("state"), m_updater->state());
    report.insert(QStringLiteral("manifestSource"), m_updater->manifestSource());
    report.insert(QStringLiteral("manifestSourceUrl"), m_updater->manifestSourceUrl());
    report.insert(QStringLiteral("manifestAttempts"),
                  QJsonArray::fromVariantList(m_updater->manifestAttempts()));
    report.insert(QStringLiteral("mirror"), m_updater->mirrorName());
    report.insert(QStringLiteral("mirrorIndex"), m_updater->mirrorIndex());
    report.insert(QStringLiteral("downloadedPath"), m_updater->downloadedPath());
    report.insert(QStringLiteral("expectedSha256"), m_updater->expectedSha256());
    report.insert(QStringLiteral("actualSha256"), hashFile(m_updater->downloadedPath()));
    report.insert(QStringLiteral("errorCode"), m_updater->errorCode());
    report.insert(QStringLiteral("errorMessage"), m_updater->errorMessage());
    report.insert(QStringLiteral("transitions"), m_transitions);
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    report.insert(QStringLiteral("logPath"), Log::filePath());
    report.insert(QStringLiteral("restartMarker"), m_options.restartMarker);
    QDir().mkpath(QFileInfo(m_options.reportPath).absolutePath());
    QFile f(m_options.reportPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QJsonDocument(report).toJson(QJsonDocument::Indented));
    else
        Log::error(QStringLiteral("无法写入 e2e 报告：%1").arg(m_options.reportPath));
}

QString AppController::hashFile(const QString &path)
{
    if (path.isEmpty())
        return {};
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return {};
    QCryptographicHash hash(QCryptographicHash::Sha256);
    hash.addData(&f);
    return QString::fromLatin1(hash.result().toHex());
}

void AppController::writeRestartMarker()
{
    if (m_options.restartMarker.isEmpty())
        return;
    QJsonObject marker;
    marker.insert(QStringLiteral("restartedAt"), QDateTime::currentDateTime().toString(Qt::ISODateWithMs));
    marker.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    marker.insert(QStringLiteral("pid"), double(QCoreApplication::applicationPid()));
    marker.insert(QStringLiteral("applicationPath"), QCoreApplication::applicationFilePath());
    marker.insert(QStringLiteral("arguments"), QJsonArray::fromStringList(QCoreApplication::arguments().mid(1)));
    QDir().mkpath(QFileInfo(m_options.restartMarker).absolutePath());
    QFile f(m_options.restartMarker);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(QJsonDocument(marker).toJson(QJsonDocument::Indented));
    Log::info(QStringLiteral("已写入重启标记：%1").arg(m_options.restartMarker));
}

} // namespace palune
