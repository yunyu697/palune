#include "window/WindowController.h"

#include "window/DropPaths.h"
#include "window/PipSnap.h"
#include "window/TaskbarThumbs.h"
#include "window/WindowFit.h"
#include "ui/SpeedStep.h"
#include "ui/AbExport.h"

#include "core/AppPaths.h"
#include "core/StartupClock.h"
#include "app/FileAssociations.h"
#include "diag/CrashBreadcrumb.h"
#include "diag/Log.h"
#include "media/MediaLibraryService.h"
#include "media/MediaSuffixes.h"
#include "mpv/LiveDetection.h"
#include "mpv/LiveRetry.h"
#include "mpv/LoopMode.h"
#include "mpv/MpvClient.h"
#include "mpv/AbClipExporter.h"
#include "mpv/SeekThumbService.h"
#include "mpv/SkipWindow.h"
#include "player/PlayerState.h"
#include "settings/Preferences.h"
#include "settings/Settings.h"
#include "system/SystemMediaControls.h"
#include "theme/LayoutHost.h"
#include "theme/ThemeRegistry.h"
#include "ui/ActionRegistry.h"
#include "ui/CompactController.h"
#include "ui/PlayQueue.h"
#include "subtitle/SubtitleFinder.h"
#include "ui/QueueFolderWatcher.h"
#include "ui/TrackCycler.h"
#include "ui/UiStateStore.h"
#include "update/UpdateService.h"
#include "window/SettingsWindow.h"
#include "window/SystemChrome.h"
#include "window/MpvRenderItem.h"
#include "window/MpvD3D11Item.h"
#include "window/SurfaceShape.h"
#include <QCoreApplication>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QThread>

#include <QCoreApplication>
#include <QClipboard>
#include <QColor>
#include <QEventLoop>
#include <QDir>
#include <functional>
#include <algorithm>
#include <QDateTime>
#include <QElapsedTimer>
#include <QFileDialog>
#include <QFile>
#include <QFileInfo>
#include <QAbstractNativeEventFilter>
#include <QGuiApplication>
#include <QCursor>
#include <QCryptographicHash>
#include <QImage>
#include <QQuickItem>
#include <QKeyEvent>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QSet>
#include <QTextEdit>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QScreen>
#include <QStandardPaths>
#include <QStyleHints>
#include <QSystemTrayIcon>
#include <QMessageBox>
#include <QTimer>
#include <QUrl>
#include <QWindow>

#if defined(Q_OS_WIN)
#include <windows.h>
#include <commctrl.h>
#endif

namespace palune {

namespace {
const QStringList &kMediaSuffixes = mediaSuffixes();

#if defined(Q_OS_WIN)
// 宽窗截图取证：本机主屏只有 640×480 时，Windows 用 WM_GETMINMAXINFO 把可跟踪尺寸
// 钉死在「屏幕 + 边框」，Qt 的 setMaximumSize(QWIDGETSIZE_MAX) 管不到这一层，
// 于是 --ui-size 1600x900 永远只出 660×500（640+20 / 480+20），宽窗形态根本拍不到，
// 「宽窗下底条有没有让位」只能靠想象。
// 这里只在截图模式（PALUNE_SHOT_UNCLAMP=1，由 --ui-capture 置位）装一个原生过滤器，
// 把这批窗口的 ptMaxTrackSize 放宽；正常启动不装，产品行为一点不变。
class ShotMinMaxFilter : public QAbstractNativeEventFilter
{
public:
    QSet<quintptr> handles;

    bool nativeEventFilter(const QByteArray &eventType, void *message, qintptr *result) override
    {
        if (eventType != QByteArrayLiteral("windows_generic_MSG"))
            return false;
        auto *msg = static_cast<MSG *>(message);
        if (!msg || msg->message != WM_GETMINMAXINFO)
            return false;
        if (!handles.contains(reinterpret_cast<quintptr>(msg->hwnd)))
            return false;
        auto *info = reinterpret_cast<MINMAXINFO *>(msg->lParam);
        if (!info)
            return false;
        constexpr LONG kRoom = 16384;
        info->ptMaxTrackSize.x = kRoom;
        info->ptMaxTrackSize.y = kRoom;
        info->ptMaxSize.x = kRoom;
        info->ptMaxSize.y = kRoom;
        info->ptMaxPosition.x = -kRoom / 2;
        info->ptMaxPosition.y = -kRoom / 2;
        if (result)
            *result = 0;
        return true;
    }
};
#endif

// 设置窗打开时主窗的压暗量（mpv brightness 单位，-100..100）。
// -22 与设计稿的「压暗 8–12%」对齐：再深就变成「主窗不可用」，再浅就看不出前后关系。
constexpr int kBackdropDimOffset = -22;

bool isMediaFile(const QFileInfo &info)
{
    return info.isFile() && kMediaSuffixes.contains(info.suffix().toLower());
}

bool isSubtitleFile(const QFileInfo &info)
{
    static const QStringList suffixes = {
        QStringLiteral("srt"), QStringLiteral("ass"), QStringLiteral("ssa"),
        QStringLiteral("vtt"), QStringLiteral("sub"), QStringLiteral("idx"),
        QStringLiteral("sup")
    };
    return info.isFile() && suffixes.contains(info.suffix().toLower());
}

// 第二字幕要避开主字幕正在用的那条：同一 sid 挂两次等于没开双字幕。
int primarySubtitleTrackId(const QVariantList &tracks)
{
    for (const QVariant &value : tracks) {
        const QVariantMap track = value.toMap();
        if (track.value(QStringLiteral("selected")).toBool())
            return track.value(QStringLiteral("id")).toInt();
    }
    return -1;
}

// toast 里的时间口径：与进度条一致（超一小时才带小时位），不引毫秒。
QString clockText(double seconds)
{
    const int total = qMax(0, int(seconds));
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    const QString tail = QStringLiteral("%1:%2").arg(m, 2, 10, QLatin1Char('0'))
                             .arg(s, 2, 10, QLatin1Char('0'));
    return h > 0 ? QStringLiteral("%1:%2").arg(h).arg(tail) : tail;
}

} // namespace

WindowController::WindowController(MpvClient *player,
                                   UpdateService *updater,
                                   Settings *settings,
                                   MediaLibraryService *library,
                                   QObject *parent)
    : QObject(parent)
    , m_player(player)
    , m_updater(updater)
    , m_settings(settings)
    , m_library(library)
{
    // 用户输入时刻：设置窗 QML 预热会在 GUI 线程上阻塞 1–2s，什么时候预热得看用户是否
    // 正在操作（见 tryPrewarmWhenIdle）。这里只记录时间戳，不拦任何事件。
    m_lastInputAt = QDateTime::currentMSecsSinceEpoch();
    if (QCoreApplication *coreApp = QCoreApplication::instance())
        coreApp->installEventFilter(this);
    m_themeRegistry = new ThemeRegistry(m_settings, {}, this);
    m_cornerRadius = ThemeRegistry::windowRadius(m_themeRegistry->currentTheme());
    m_uiState = new UiStateStore(m_settings, this);
    m_compactMode = new CompactController(m_settings, this);
    m_actions = new ActionRegistry(this);
    m_actions->setInvoker([this](const QString &id, const QVariant &value) { action(id, value); });
    // 播放状态收敛层：只在构造时订阅一次内核信号，QML 侧统一读 playerState。
    m_playerState = new PlayerState(m_player, this);
    m_preferences = new Preferences(m_settings, m_player, m_updater, m_compactMode, m_actions, this);
    // 播放队列独立于「最近打开」：自动持久化到 configDir/queue.json。
    m_queue = new PlayQueue(this);
    m_queue->setPersistPath(QDir(AppPaths::configDir()).filePath(QStringLiteral("queue.json")));
    // 队列落盘前把服务器 URL 的 api_key 换成占位符；旧 queue.json 在 load 时重写。
    m_queue->setPathNormalizer([this](const QString &path) {
        return m_library ? m_library->canonicalPersistUrl(path) : path;
    });
    connect(m_queue, &PlayQueue::playRequested, this, &WindowController::playQueueIndex);
    // 循环档位：「整个队列」时 loop-file 必须关掉（否则同一个文件无限循环，队列走不动），
    // 「单个文件」或队列只有一项时 loop-file 要打开。队列增删与设置变更都可能改变结论，
    // 所以两条信号都回到同一个计算入口，而不是各自写一遍。
    connect(m_queue, &PlayQueue::changed, this, [this]() { applyLoopToPlayer(); });
    connect(m_preferences, &Preferences::preferencesChanged, this, [this]() { applyLoopToPlayer(); });
    m_queue->load(m_queue->persistPath());
    applyLoopToPlayer();
    // 字幕记忆：「这部片上次用过的字幕」。在线下载的字幕落在缓存目录，不在片源同目录，
    // mpv 的 sidetrack 捡不到，只能靠这条记录挂回来。只记指向关系，不往片库写文件。
    m_subtitleMemory.setFilePath(
        QDir(AppPaths::configDir()).filePath(QStringLiteral("subtitle-bindings.json")));
    m_subtitleMemory.load();
    // 书签：与字幕记忆同一份 configDir，但单独一个文件——书签是随片走的用户数据，
    // 条目会一直长，混进设置文件会让「改音量」变成「重写一份长文件」。
    m_bookmarks.setFilePath(
        QDir(AppPaths::configDir()).filePath(QStringLiteral("bookmarks.json")));
    m_bookmarks.load();
    // 字幕查找：本地目录永远能用，在线源要 prefs 里的 API Key。命中后统一走 addSubtitleFile，
    // 和「加载字幕文件…」是同一条挂载路径，避免两条路出现两种行为。
    m_subtitles = new SubtitleFinder(this);
    m_subtitles->setPreferences(m_preferences);
    connect(m_subtitles, &SubtitleFinder::fileReady, this, [this](const QString &path) {
        if (m_player)
            m_player->addSubtitleFile(path);
        // 用户既然选了这一条，下次同一部片就默认还是它。
        rememberSubtitle(path);
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("已加载字幕：%1").arg(QFileInfo(path).fileName()));
    });
    connect(m_subtitles, &SubtitleFinder::failed, this, [this](const QString &message) {
        emit uiActionRequested(QStringLiteral("notice"), message);
    });
    // 监控播放文件夹：幂等对齐（补新文件 / 删失效条目），只认本地路径与监控目录内的条目。
    m_queueWatcher = new QueueFolderWatcher(m_queue, m_preferences, this);
    // 本地媒体库：根目录与索引来自 settings.toml / configDir/library/index.json。
    // 这里只注入设置，真正的 load()（读索引 + 调度扫描）延后到首窗显示之后，
    // 避免大索引在启动关键路径上抢 I/O。
    if (m_library)
        m_library->setSettings(m_settings);
    // 库开关的唯一数据源在 MediaLibraryService；QML 只认 window 的这个属性。
    if (m_library) {
        connect(m_library, &MediaLibraryService::enabledChanged, this,
                &WindowController::libraryEnabledChanged);
        // 走查钩子：抓「媒体库关闭/开启」两种形态的本机证据。只影响带隔离配置目录的 QA 运行。
        // 直接落配置再同步内存：setEnabled 对「值没变」是空转，单靠它压不住上一张图写下的 false。
        const QString shotLibraryState = qEnvironmentVariable("PALUNE_SHOT_LIBRARY_STATE");
        if (shotLibraryState == QLatin1String("off") || shotLibraryState == QLatin1String("on")) {
            const bool on = shotLibraryState == QLatin1String("on");
            if (m_settings) {
                m_settings->setValue(QStringLiteral("library.enabled"), on);
                m_settings->save();
            }
            m_library->setEnabled(on);
        }
        // 走查钩子：空态「继续上次」这一行只在有最近记录时出现，隔离配置目录里天然是空的。
        // 用 <路径>[;<秒>] 形式种一条，取证才拍得到这一行；只影响带隔离配置目录的 QA 运行。
        const QString shotRecent = qEnvironmentVariable("PALUNE_SHOT_SEED_RECENT");
        if (!shotRecent.isEmpty() && m_settings) {
            const QStringList parts = shotRecent.split(QLatin1Char(';'));
            const QString seedPath = parts.value(0).trimmed();
            if (!seedPath.isEmpty()) {
                m_settings->addRecentFile(seedPath);
                const double seedResume = parts.value(1).trimmed().toDouble();
                if (seedResume > 0.0)
                    m_settings->setResumePosition(seedPath, seedResume);
                m_settings->save();
            }
        }
        // 走查钩子：让「启动时显示媒体库」在隔离配置里打开，取证才能拍到开机即海报墙。
        if (qEnvironmentVariableIsSet("PALUNE_SHOT_STARTUP_LIBRARY") && m_preferences)
            m_preferences->setStartupShowLibrary(true);
    }
    // 历史版本可能已经把带 api_key 的服务器 URL 写进最近列表；启动时统一脱敏。
    if (m_library && m_settings) {
        const QStringList recent = m_settings->recentFiles();
        QStringList cleaned;
        for (const QString &path : recent) {
            const QString canonical = m_library->canonicalPersistUrl(path);
            if (!canonical.isEmpty() && !cleaned.contains(canonical))
                cleaned.append(canonical);
        }
        if (cleaned != recent) {
            m_settings->clearRecentFiles();
            for (int i = cleaned.size() - 1; i >= 0; --i)
                m_settings->addRecentFile(cleaned.at(i));
            QString error;
            if (!m_settings->save(&error))
                Log::warn(QStringLiteral("最近文件脱敏保存失败：%1").arg(error));
        }
    }
    m_compactMode->setTheme(m_themeRegistry->currentTheme());
    connect(m_themeRegistry, &ThemeRegistry::currentThemeChanged, this, [this]() {
        m_compactMode->setTheme(m_themeRegistry->currentTheme());
        const int radius = ThemeRegistry::windowRadius(m_themeRegistry->currentTheme());
        if (radius != m_cornerRadius) {
            m_cornerRadius = radius;
            emit windowRadiusChanged();
        }
        applyWindowRegion();
        if (m_overlay)
            m_compactMode->feedWidth(m_overlay->width());
    });

    // 播放位置记忆：每秒落盘一次，强杀后按文件恢复；fileLoaded 后再 seek 避免加载中被丢弃。
    if (m_player) {
        // media-title 是异步读到的：文件打开时 title 可能还空，等 mpv 回报后再刷一次标题，
        // 否则任务栏/Alt-Tab 会一直停在「Palune」。
        connect(m_player, &MpvClient::titleChanged, this, &WindowController::updateTitle);
        connect(m_player, &MpvClient::fileLoaded, this, [this]() {
            if (m_pendingResume > 3.0 && m_player) {
                m_player->seek(m_pendingResume);
                Log::info(QStringLiteral("续播到 %1s").arg(m_pendingResume, 0, 'f', 1));
                // 真的从上次位置接着放了：给一条可撤销的提示，避免用户以为播放器「跳片」。
                m_resumeNoticePos = m_pendingResume;
                m_resumeNoticeText = clockText(m_pendingResume);
                emit resumeNoticeChanged();
            }
            m_pendingResume = -1.0;
            // 「启动时自动播放」关闭时，文件加载完成后停在暂停态。
            if (m_preferences && !m_preferences->autoPlay() && m_player && !m_player->paused())
                m_player->setPaused(true);
            // 缩略图后台内核提前载片：等主播放先开出首帧，再把文件交给后台，首次悬停少等一次载片。
            const QString thumbPath = m_player ? m_player->filePath() : QString();
            if (m_preferences && m_preferences->seekThumb() && !thumbPath.isEmpty()
                && !thumbPath.contains(QStringLiteral("://"))) {
                QTimer::singleShot(800, this, [this, thumbPath]() {
                    if (!m_player || m_player->filePath() != thumbPath
                        || !m_preferences || !m_preferences->seekThumb())
                        return;
                    if (!m_seekThumbs) {
                        m_seekThumbs = new SeekThumbService(this);
                        connect(m_seekThumbs, &SeekThumbService::thumbReady, this,
                                [this](const QString &url, int bucket) { emit seekThumbReady(url, bucket); });
                    }
                    m_seekThumbs->prepare(thumbPath);
                });
            }
        });
        // 直播源进入直播态后记一笔：断了才重连，普通远程点播出错不自动重试。
        connect(m_player, &MpvClient::liveChanged, this, [this]() {
            if (m_player && m_player->live()) {
                m_liveSource = true;
                m_liveRetryAttempts = 0;
                // 直播没有「上次看到哪」这回事：残留的续播提示会把直播画面挡住。
                dismissResumeNotice();
            }
        });
        connect(m_player, &MpvClient::endFile, this, [this](const QString &reason) {
            // 判定抽在 LiveRetry.h：什么时候重连、第几次放弃由单测钉死，
            // 这里只负责发提示与重开地址（2026-12-20 前这段判断只有拔网线才验得到）。
            if (!m_player)
                return;
            const QString endedPath = m_player->filePath();
            const auto decision = liveRetryDecision(m_liveSource, isRemoteSource(endedPath),
                                                    reason == QLatin1String("eof"),
                                                    m_liveRetryAttempts);
            if (decision.action == LiveRetryAction::None)
                return;
            if (decision.action == LiveRetryAction::GiveUp) {
                m_liveSource = false;
                emit uiActionRequested(QStringLiteral("notice"),
                                       QStringLiteral("直播已断开，自动重连两次没有成功；可以重新打开这个地址"));
                return;
            }
            m_liveRetryAttempts = decision.attempt;
            emit uiActionRequested(QStringLiteral("notice"),
                                   QStringLiteral("直播中断，正在重连（%1/2）").arg(m_liveRetryAttempts));
            // 等两秒再重开：直播服务端多数是瞬时断流，立刻重连往往还在同一个故障窗口里。
            QTimer::singleShot(2000, this, [this, endedPath]() {
                if (!m_player || m_player->filePath() != endedPath)
                    return;
                Log::info(QStringLiteral("直播断流，自动重连：%1").arg(endedPath));
                m_player->openFile(endedPath);
            });
        });
        // 「自动播放下一集」开启时，优先走播放队列；没有队列才回退到同目录顺序。
        connect(m_player, &MpvClient::endFile, this, [this](const QString &reason) {
            if (reason != QLatin1String("eof"))
                return;
            // 演到 EOF：这一集在本地就算看完了。不等时长阈值——短片、片尾花絮
            // 也有「看完」这回事，钻取层的下一集推荐要立刻生效。
            if (m_library && !m_currentPersistPath.isEmpty())
                m_library->markWatched(m_currentPersistPath);
            // 队列循环（「整个队列」档）：与自动下一集独立——循环是用户明确打开的行为，
            // 不该被「自动播放下一集」这个默认关闭的开关挡住。末项回到首项。
            if (m_preferences && m_preferences->loopMode() == QLatin1String("all")
                && m_queue && m_queue->count() > 1) {
                const int next = m_queue->currentIndex() + 1;
                m_queue->setCurrentIndex(next < m_queue->count() ? next : 0);
                return;
            }
            // 剧集连播：用户点的是「继续第 N 集」，看完一集就该接下一集，
            // 不必再去设置里打开「自动播放下一集」（那条是给散装文件用的）。
            const bool sequence = m_playingSequence;
            if (!sequence && (!m_preferences || !m_preferences->autoNext()))
                return;
            if (m_queue && m_queue->count() > 1) {
                const int next = m_queue->currentIndex() + 1;
                if (next < m_queue->count()) {
                    m_queue->setCurrentIndex(next);
                    return;
                }
                if (sequence) {
                    // 已经是最后一集：收尾，别回头去播上一集。
                    m_playingSequence = false;
                    return;
                }
            }
            playSibling(1);
        });
        connect(m_player, &MpvClient::positionChanged, this, [this]() {
            const double pos = m_player ? m_player->position() : 0.0;
            if (pos <= 3.0)
                return;
            const qint64 now = QDateTime::currentMSecsSinceEpoch();
            if (now - m_lastResumeSaveMs < 1000)
                return;
            m_lastResumeSaveMs = now;
            saveResumePosition();
            // 缩略图：跟着这条 1s 节流走，位置够 5s 且没有图时才真的动手。
            tryCaptureThumbnail();
            // 媒体服务器条目：每 10 秒把播放位置回写给服务器。
            if (m_library && m_player->filePath().contains(QStringLiteral("://"))
                && now - m_lastRemoteReportMs >= 10000) {
                m_lastRemoteReportMs = now;
                m_library->reportRemoteProgress(m_player->filePath(), pos);
            }
        });
        connect(m_player, &MpvClient::thumbnailCaptured, this,
                &WindowController::processCapturedThumbnail);
    }
}

namespace {

// 注册表里的 UserChoice ProgID 对用户没有意义：AppX 是一长串包标识
// （AppXqj98qxeaynz6dv4459ayz6bnqx…），第三方播放器是「exe 名.后缀」（mpc-be64.mp4）。
// 设置页只显示可读名，原始值留给 tooltip 与日志。
QString friendlyHandlerName(const QString &progId)
{
    if (progId.isEmpty())
        return QString();
    if (progId.startsWith(QLatin1String("AppX"), Qt::CaseInsensitive))
        return QCoreApplication::translate("Palune", "系统默认应用");
    const int dot = progId.indexOf(QLatin1Char('.'));
    const QString app = dot > 0 ? progId.left(dot) : progId;
    if (app.compare(QLatin1String("Palune"), Qt::CaseInsensitive) == 0)
        return QStringLiteral("Palune");
    return app;
}

} // namespace

QVariantList WindowController::associationFormatRows(const QString &category)
{
    // 视频容器与音频格式分开列，QML 端按 category 分组渲染。
    static const QStringList videoFormats = {
        QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("mov"),
        QStringLiteral("webm"), QStringLiteral("avi"), QStringLiteral("ts"),
        QStringLiteral("m2ts"), QStringLiteral("flv"), QStringLiteral("wmv"),
        QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("ogv")
    };
    const QStringList selected = m_preferences ? m_preferences->associationFormats() : QStringList();
    QVariantList rows;
    for (const QString &suffix : mediaSuffixes()) {
        const QString kind = videoFormats.contains(suffix) ? QStringLiteral("video")
                                                           : QStringLiteral("audio");
        if (!category.isEmpty() && category != kind)
            continue;
        QVariantMap row;
        row.insert(QStringLiteral("suffix"), suffix);
        row.insert(QStringLiteral("category"), kind);
        row.insert(QStringLiteral("selected"), selected.contains(suffix));
        row.insert(QStringLiteral("handler"), currentDefaultHandler(suffix));
        row.insert(QStringLiteral("handlerLabel"), friendlyHandlerName(row.value(QStringLiteral("handler")).toString()));
        rows << row;
    }
    return rows;
}

void WindowController::setAssociationFormats(const QStringList &formats)
{
    if (!m_preferences)
        return;
    m_preferences->setAssociationFormats(formats);
    const FileAssociationResult result =
        applyFileAssociations(QCoreApplication::applicationFilePath(),
                              m_preferences->associationFormats());
    emit uiActionRequested(QStringLiteral("notice"),
                           result.ok() ? QStringLiteral("文件关联已更新（仅「打开方式」，未改默认）")
                                       : QStringLiteral("文件关联写入失败，请检查权限"));
}

QString WindowController::defaultHandlerFor(const QString &suffix) const
{
    return currentDefaultHandler(suffix);
}

void WindowController::markStartupFaded()
{
    if (m_startupFaded)
        return;
    m_startupFaded = true;

}

qint64 WindowController::startupElapsedMs() const
{
    return StartupClock::elapsedMs();
}

void WindowController::startupRevealStarted()
{
    if (m_revealReported)
        return;
    m_revealReported = true;
    // 冷启动判据的终点：遮罩开始淡出，用户马上能看到界面（阈值 1200ms，见 MAINPATH §3 A1）。
    StartupClock::checkpoint(QStringLiteral("interactive"));
    // 首屏可点之后才能开始编设置窗 QML；但**不能立刻编**：编译会在 GUI 线程阻塞 1–2s，
    // 正好落在用户第一下点击上。改成「等用户闲下来（≥1200ms 无输入）再预热」。
    m_idlePrewarmTries = 0;
    // 首屏已经露出来了：推迟的轨表/视频信息界面更新可以放了（再等 300ms 让动画走完）。
    if (m_player)
        m_player->releaseUiQuietWindow(300);
    QTimer::singleShot(600, this, [this]() { tryPrewarmWhenIdle(); });
}

void WindowController::prewarmSettingsWindow()
{
    if (m_settingsWindow || !m_ready)
        return;
    ensureSettingsWindow();
    StartupClock::checkpoint(QStringLiteral("settingsPrewarmed"));
    Log::info(QStringLiteral("设置窗口已空闲预热（不显示）"));
}

// 设置窗 QML 编译在 GUI 线程上要 1–2s（实测 1410–2204ms，200% DPI）。预热本身是好事，
// 时机选错就变成「首屏刚出来就卡一下」，比不预热更难受。判据：最近 1200ms 内没有鼠标 /
// 键盘 / 滚轮输入才动手；用户一直在操作就 300ms 后再看，最多试 40 次（12s）。
void WindowController::tryPrewarmWhenIdle()
{
    if (m_settingsWindow || !m_ready)
        return;
    const qint64 idleMs = QDateTime::currentMSecsSinceEpoch() - m_lastInputAt;
    // 正在播放时不预热：设置窗构造会在 GUI 线程阻塞 1s 以上，正好撞上播放启动，
    // 丢帧与画面卡顿都是这么来的（m1-perf 打开文件后 2s 正好落进预热）。
    const bool playing = m_player && !m_player->filePath().isEmpty() && !m_player->paused();
    if ((idleMs < 1200 || playing) && m_idlePrewarmTries < 40) {
        ++m_idlePrewarmTries;
        QTimer::singleShot(300, this, [this]() { tryPrewarmWhenIdle(); });
        return;
    }
    if (playing)
        return;
    prewarmSettingsWindow();
}

bool WindowController::eventFilter(QObject *watched, QEvent *event)
{
    switch (event->type()) {
    case QEvent::MouseButtonPress:
    case QEvent::KeyPress:
    case QEvent::Wheel:
    case QEvent::TouchBegin:
        m_lastInputAt = QDateTime::currentMSecsSinceEpoch();
        break;
    default:
        break;
    }
    // 焦点环的输入来源（4.9.0 T-80）：指针按下就撤环，按键才允许画。
    // 只在这一个入口写，而不是每个 MouseArea 里各写一次——漏一处就有一枚键一直亮着，
    // 而那正是「点过的按钮永久挂一个 2px 强调环」的成因。
    if (m_uiState) {
        if (event->type() == QEvent::MouseButtonPress)
            m_uiState->setFocusRingArmed(false);
        else if (event->type() == QEvent::KeyPress)
            m_uiState->setFocusRingArmed(true);
    }
    if (event->type() == QEvent::ShortcutOverride || event->type() == QEvent::KeyPress) {
        // 主窗口 Ctrl+V 直接「粘贴路径就播」：从资源管理器复制文件/文件夹后不用先点「打开」。
        // 前提是焦点不在任何文本输入上——否则会把用户正在输入框里粘的字吃掉。
        auto *keyEvent = static_cast<QKeyEvent *>(event);
        if (keyEvent->matches(QKeySequence::Paste) && !focusIsTextInput()) {
            if (event->type() == QEvent::ShortcutOverride)
                event->accept();
            else
                pasteFromClipboard();
            return true;
        }
    }
    return QObject::eventFilter(watched, event);
}

bool WindowController::focusIsTextInput() const
{
    QObject *focus = QGuiApplication::focusObject();
    if (!focus)
        return false;
    // QLineEdit / QTextEdit / QML TextInput / TextField 都在这两类里：
    // 前者按 QObject 类型判，后者靠 QML 输入元素暴露的 inputMethod 属性识别。
    if (qobject_cast<QLineEdit *>(focus) || qobject_cast<QTextEdit *>(focus)
        || qobject_cast<QPlainTextEdit *>(focus))
        return true;
    if (focus->inherits("QQuickTextInput") || focus->inherits("QQuickTextField")
        || focus->inherits("QQuickTextEdit") || focus->inherits("QQuickTextArea"))
        return true;
    return false;
}

void WindowController::dismissResumeNotice()
{
    if (m_resumeNoticePos < 0.0 && m_resumeNoticeText.isEmpty())
        return;
    m_resumeNoticePos = -1.0;
    m_resumeNoticeText.clear();
    emit resumeNoticeChanged();
}

void WindowController::useAsDefaultPlayer()
{
#if defined(Q_OS_WIN)
    // 只注册自己的 ProgID / RegisteredApplications / Capabilities，
    // 不伪造 UserChoice 哈希；默认由用户在系统「默认应用」里自己确认。
    const FileAssociationResult result =
        registerFileAssociations(QCoreApplication::applicationFilePath());
    if (!result.ok()) {
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("未能写入默认应用注册信息，请检查权限"));
        return;
    }
    // Win11 支持 registeredAppUser 深链，直接定位到 Palune；旧系统退回默认应用首页。
    HINSTANCE opened = ShellExecuteW(nullptr, L"open",
                                     L"ms-settings:defaultapps?registeredAppUser=Palune",
                                     nullptr, nullptr, SW_SHOWNORMAL);
    if (reinterpret_cast<qintptr>(opened) <= 32) {
        ShellExecuteW(nullptr, L"open", L"ms-settings:defaultapps", nullptr, nullptr,
                      SW_SHOWNORMAL);
    }
    emit uiActionRequested(QStringLiteral("notice"),
                           QStringLiteral("已打开系统「默认应用」，请选择 Palune"));
#else
    emit uiActionRequested(QStringLiteral("notice"),
                           QStringLiteral("当前平台不支持设置默认播放器"));
#endif
}

void WindowController::panelOpenMeasured(const QString &panel, int elapsedMs)
{
    m_panelOpenMs.insert(panel, elapsedMs);
    Log::info(QStringLiteral("面板首次打开耗时：%1 = %2ms").arg(panel).arg(elapsedMs));
}

void WindowController::saveResumePosition(){
    if (!m_player || !m_settings)
        return;
    QString path = m_currentPersistPath;
    if (path.isEmpty()) {
        const QString current = m_player->filePath();
        path = m_library ? m_library->canonicalPersistUrl(current) : current;
    }
    if (path.isEmpty())
        return;
    // 3.7：开关关掉、或这部片在排除目录里，resume 与观看历史都不许落盘。
    // 这里以前无条件写：所以「关掉保存」只是不记最近列表，进度照记。
    if (!m_settings->historyAllowed(path))
        return;
    m_settings->setResumePosition(path, m_player->position());
    m_settings->save();
    // 观看历史与续播位置同步写：位置能回答「接着看哪儿」，只有历史能回答「看完没看完」。
    // 纯本地用法没有服务器回报，下一集的推荐全靠这一份。
    if (m_library)
        m_library->recordWatchProgress(path, m_player->position(), m_player->duration());
}

WindowController::~WindowController()
{
    // 先进析构期：后面 delete m_overlay 会触发 QML 的销毁回调，任何回调都不许再碰窗口。
    m_tearingDown = true;
    // 退出时给远端条目补停止事件，服务器才能落下最终播放位置。
    if (m_library && m_player && !m_player->filePath().isEmpty()
        && m_player->filePath().contains(QStringLiteral("://"))) {
        m_library->reportRemoteProgress(m_player->filePath(), m_player->position(), true);
    }
    if (m_library)
        m_library->flushWatchHistory();
#if defined(Q_OS_WIN)
    // 先摘掉原生子类：窗口销毁过程中还会走一批 WM_ 消息，此时的 this 已经半废，
    // 让回调继续跑就是在拆解路上搬几何（与 m_tearingDown 同一类事故）。
    if (m_overlay && m_overlaySubclassed) {
        if (HWND overlayHwnd = reinterpret_cast<HWND>(m_overlay->winId()))
            RemoveWindowSubclass(overlayHwnd, &WindowController::overlayNativeProc, 7);
        m_overlaySubclassed = false;
    }
#endif
    delete m_settingsWindow;
    m_settingsWindow = nullptr;
    delete m_overlay;
    m_overlay = nullptr;
}

QColor WindowController::stageColor() const
{
    // 与 qml/tokens/Tokens.qml 的 stageVideo / stageIdle 同值（门禁管不到原生窗口，
    // 只能靠这条注释与 DESIGN-SYSTEM「舞台底色」一节对齐）。
    const bool hasVideo = m_player && !m_player->filePath().isEmpty();
    if (hasVideo)
        return QColor(QStringLiteral("#0b0c10"));
    const bool dark = !m_preferences || m_preferences->darkAppearance();
    return QColor(dark ? QStringLiteral("#0b0c10") : QStringLiteral("#eceef2"));
}

void WindowController::updateStageColor()
{
    // 单窗之后舞台底色由 QML 自绘（VideoHost.stageColor ← root.hasFile ? stageVideo : stageIdle），
    // 原生侧没有第二块底色要刷；这里只让界面重画一次，明暗切换立刻反映。
    if (m_player)
        m_player->setStageBackground(stageColor().name());
    if (m_overlay)
        m_overlay->update();
}

bool WindowController::start(int width, int height)
{
    QElapsedTimer step;
    step.start();
    // 设计稿 §5.2：Capsule 的设计基准是 1100×680（1180×700 是 A/B 的基准）。
    // 只影响「首次启动/没有保存几何」的情况，用户已保存的几何优先级更高。
    if (m_themeRegistry && m_themeRegistry->currentTheme() == QLatin1String("C")) {
        width = 1100;
        height = 680;
    }
    // 单窗模型（T-74）：画面画在覆盖窗的场景图里，不再有独立的视频顶层窗。
    m_overlay = new OverlayWindow();
    updateStageColor();

    if (!loadQml()) {
        Log::error(QStringLiteral("QML 加载失败，无法启动窗口"));
        return false;
    }
    Log::debug(QStringLiteral("启动计时：QML 加载完成 %1ms").arg(step.elapsed()));
    StartupClock::checkpoint(QStringLiteral("qmlLoaded"));

    QScreen *screen = QGuiApplication::primaryScreen();
    const QRect available = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 720);
    QRect r(available.center() - QPoint(width / 2, height / 2), QSize(width, height));
    // 恢复上次窗口几何；越界（比如外接屏拔掉）时回退到主屏居中。
    if (m_settings && m_settings->hasWindowGeometry()) {
        const QRect saved = m_settings->windowGeometry();
        // 只判 intersects 是不够的：屏幕从 2560 宽换成 1366、或者外接屏拔掉后，
        // 旧几何往往还剩几十像素搭在新屏幕上，intersects 依然为真，窗口就被恢复成
        // 「右半截在屏幕外」。要求至少 60% 面积落在可用区内才认这份几何。
        if (saved.width() >= 480 && saved.height() >= 320
            && visibleAreaRatio(saved, available) >= 0.6)
            r = saved;
    }
    // 尺寸与位置都收敛进可用区：高缩放下（200%）上次保存的 1920×1080 逻辑几何可能比
    // 当前可用区还大；这时按可用区截断，而不是把窗口开出一个屏幕外的大窗。
    r = clampRectInto(r, available);
    m_normalGeometry = r;

    // 先按目标逻辑几何摆好再显示：QQuickView 的默认尺寸是 320×320，
    // 若先 show 再 resize，会先闪一帧小尺寸窗口（首帧前瞬态闪烁）。
    // 这里先把逻辑几何交给 Qt，show() 时就直接以正确尺寸创建原生窗；随后
    // applyGeometry 再用物理像素精确对齐（含 200% DPI 换算）。
    if (m_overlay)
        m_overlay->setGeometry(r);

    m_overlay->show();
#if defined(Q_OS_WIN)
    // 位移/缩放循环里的两窗同步（4.3.3）：必须在覆盖窗第一次上屏前挂上，
    // 否则启动后第一次拖动会走到「Qt 信号晚一拍」的老路上。
    if (m_overlay && !m_overlaySubclassed) {
        if (HWND overlayHwnd = reinterpret_cast<HWND>(m_overlay->winId())) {
            SetWindowSubclass(overlayHwnd, &WindowController::overlayNativeProc, 7,
                              reinterpret_cast<DWORD_PTR>(this));
            m_overlaySubclassed = true;
        }
    }
#endif
    // 形状（4.9.0-beta8 / T-84）：必须等 OverlayWindow::showEvent 把 WS_THICKFRAME 补上之后再下发。
    // DWM 只替带系统框样式的窗口画圆角，在此之前下发只会落进 Region 兜底——
    // 而 Region 一旦装上就没人再撤，屏幕上就是"beta8 装了却还是硬边"。
    applyWindowRegion();
    Log::debug(QStringLiteral("启动计时：覆盖窗口显示 %1ms").arg(step.elapsed()));
    StartupClock::checkpoint(QStringLiteral("windowsShown"));
    // 首帧真正呈现（GPU 交换完成）时打点，用来区分「窗口创建」与「画面可见」。
    connect(m_overlay, &QQuickWindow::frameSwapped, this, [this]() {
        ++m_presentedFrameCount;
        m_lastPresentedEpochMs = QDateTime::currentMSecsSinceEpoch();
        if (m_firstFrameReported)
            return;
        m_firstFrameReported = true;
        StartupClock::checkpoint(QStringLiteral("firstFrame"));
    });
    connect(m_overlay, &QWindow::widthChanged, this, [this]() {
        if (m_compactMode && m_overlay)
            m_compactMode->feedWidth(m_overlay->width());
    });
    // 几何一变就要重落一次窗口形状（圆角/让位直角）：单窗之后这是唯一还需要跟几何走的东西。
    // 画面不必跟随——它就在这个窗口里，是同一帧。
    connect(m_overlay, &QWindow::widthChanged, this, &WindowController::syncVideoToOverlay);
    connect(m_overlay, &QWindow::heightChanged, this, &WindowController::syncVideoToOverlay);
    // 失焦再获焦：单窗之后不存在「上一个窗口的像素残留在视频区」这条路径，
    // 但暂停态画面本身不产新帧，合成层恢复后要主动重画一次。
    connect(m_overlay, &QWindow::activeChanged, this, [this]() {
        if (!m_overlay || !m_overlay->isActive())
            return;
        m_overlay->requestRepaint();
        if (m_player && m_player->paused())
            m_player->refreshFrame();
    });
    connect(m_overlay, &QWindow::visibilityChanged, this, [this]() {
        if (!m_overlay)
            return;
        // 4.3.3：这条信号是「窗口真实可见性」的唯一真相，无论最小化是界面按钮、
        // 任务栏、Win+↓ 还是关闭到托盘触发的，都从这里收口。
        // 以前只有 restoreForTest(false) 会清 m_minimized，用户从任务栏把窗口叫回来时
        // 没有任何代码接手，于是视频窗永久隐藏、内缩与层序同步永久早退。
        const bool gone = !m_overlay->isVisible() || m_overlay->visibility() == QWindow::Minimized;
        if (gone) {
            applyMinimizedState(true);
            return;
        }
        if (m_minimized)
            applyMinimizedState(false);
        if (m_player && m_player->paused())
            m_player->refreshFrame();
    });
    m_compactMode->feedWidth(m_overlay->width());
    // 双窗分层看护。覆盖窗是透明的，视频由下方的独立顶层窗提供；任何一次
    // 系统重排（遮挡恢复、Alt+Tab、贴边/最大化、跨屏、DPI、休眠唤醒）都可能有
    // 其它窗口被插到两窗之间，此时透明区域就会漏出桌面或上一个窗口的内容，
    // 只剩一层 QML UI 浮在上面。这里在原生消息之外再加一层低频巡检兜底，
    // 并且每次修正后补一帧重绘，不依赖「动一下鼠标就恢复」这种副作用。
    if (!m_layerWatchdog) {
        m_layerWatchdog = new QTimer(this);
        m_layerWatchdog->setInterval(400);
        m_layerWatchdog->setTimerType(Qt::CoarseTimer);
        connect(m_layerWatchdog, &QTimer::timeout, this, [this]() { enforceLayering(); });
        m_layerWatchdog->start();
    }
    connect(m_overlay, &OverlayWindow::nativeStateChanged, this, [this]() { enforceLayering(); });
    // 迷你窗贴角吸附：位置变化时重启去抖，停手后由 applyMiniSnap 贴边。
    // 只在迷你态生效——主窗有自己的 Aero Snap（WS_THICKFRAME 命中），
    // 再叠一层吸附会和系统的贴边手势打架。
    if (!m_miniSnapTimer) {
        m_miniSnapTimer = new QTimer(this);
        m_miniSnapTimer->setSingleShot(true);
        m_miniSnapTimer->setInterval(::Palune::PipSnap::kSettleMs);
        connect(m_miniSnapTimer, &QTimer::timeout, this, [this]() { applyMiniSnap(); });
    }
    connect(m_overlay, &QWindow::xChanged, this, [this]() { scheduleMiniSnap(); });
    connect(m_overlay, &QWindow::yChanged, this, [this]() { scheduleMiniSnap(); });
    // 任务栏缩略图三键（上一集 / 播放暂停 / 下一集）：窗口真正出现在任务栏里之后才挂得上，
    // 所以放在 show 之后的下一轮，并给任务栏一点时间。挂不上（系统过旧 / 任务栏不在）
    // 只是没有这三颗按钮，界面不提示、不留空壳。
    QTimer::singleShot(600, this, [this]() {
        if (!m_overlay || !m_overlay->setupTaskbarThumbs())
            return;
        if (m_player) {
            m_overlay->setTaskbarPlaying(!m_player->paused());
            connect(m_player, &MpvClient::pausedChanged, m_overlay, [this]() {
                if (m_overlay && m_player)
                    m_overlay->setTaskbarPlaying(!m_player->paused());
            });
        }
        connect(m_overlay, &OverlayWindow::taskbarThumbClicked, this, [this](int id) {
            // 与键盘 P / Space / N 走同一个命令入口：任务栏不是第二条播放路径。
            QString name;
            switch (id) {
            case TaskbarThumbs::PrevEpisode:
                name = QStringLiteral("prevEpisode");
                break;
            case TaskbarThumbs::PlayPause:
                name = QStringLiteral("playPause");
                break;
            case TaskbarThumbs::NextEpisode:
                name = QStringLiteral("nextEpisode");
                break;
            default:
                return;
            }
            Log::info(QStringLiteral("任务栏缩略图按钮 → %1").arg(name));
            action(name);
        });
    });
    connect(m_overlay, &QWindow::screenChanged, this, [this]() {
        syncVideoToOverlay();
        if (m_player && m_player->paused() && !m_player->filePath().isEmpty())
            m_player->refreshFrame();
    });
    // 先按恢复几何摆好两窗，再最大化；顺序反过来会被 applyGeometry 的 SetWindowPos
    // 覆盖回普通尺寸（实测「设置 startMaximized 后启动仍是小窗」）。
    applyGeometry(r);
    applyWindowRegion();
    if (m_settings && (m_settings->windowMaximized() || (m_preferences && m_preferences->startMaximized()))) {
        // 同步内部状态，否则启动即最大化时再点「最大化」会变成“再次最大化”，无法还原。
        m_restoreGeometry = r;
        m_maximized = true;
        m_overlay->showMaximized();
    }
    m_overlay->requestActivate();
    syncVideoToOverlay();
    // 启动并行：首窗已经可见后，才在下一轮事件循环里实例化布局、读取媒体库索引。
    // 两件事都不再占用「窗口出现」的关键路径；主题切换仍由 LayoutHost::rebuild 同步完成。
    QTimer::singleShot(0, this, [this, step]() {
        if (m_layoutHost && m_overlay) {
            QQuickItem *slot = m_overlay->rootObject()
                ? m_overlay->rootObject()->findChild<QQuickItem *>(QStringLiteral("layoutSlot"))
                : nullptr;
            if (!slot) {
                Log::error(QStringLiteral("QML 中缺少 layoutSlot，布局无法挂载"));
            } else {
                m_layoutHost->setHostItem(slot);
                StartupClock::checkpoint(QStringLiteral("layoutBuilt"));
                if (m_layoutHost->layoutContainsVideoHost())
                    Log::error(QStringLiteral("分层违规：VideoHost 出现在布局树内"));
            }
        }
        if (m_library) {
            m_library->load();
            Log::debug(QStringLiteral("启动计时：媒体库索引加载完成 %1ms").arg(step.elapsed()));
        }
        // 按用户勾选的格式写「打开方式」关联；不写默认值，也不碰 UserChoice。
        if (m_preferences) {
            const FileAssociationResult assoc =
                applyFileAssociations(QCoreApplication::applicationFilePath(),
                                      m_preferences->associationFormats());
            if (!assoc.ok()) {
                Log::warn(QStringLiteral("文件关联应用失败：%1")
                              .arg(assoc.errors.join(QStringLiteral("; "))));
            }
        }
        // 设置窗口首开要编译 1500+ 行 QML（实测 1410–2204ms，且**在 GUI 线程上阻塞**）。
        // 原来固定在启动后 800ms 预热，正好撞上首屏淡出那一刻：日志里 interactive 被
        // 顶到 3.2s，用户第一下点击也是卡的。预热时机交给 startupRevealStarted →
        // tryPrewarmWhenIdle（等用户闲下来）。这里只留兜底：覆盖层因为别的原因一直没淡出
        // （极端情况）时也要预热；原先兜底 2.5s 在有文件启动时会抢在首帧之前，反而把
        // firstFrame 拖到 2.8s，所以挪到 8s。
        QTimer::singleShot(8000, this, [this]() { tryPrewarmWhenIdle(); });
    });
    // 走查钩子：字幕样式取证。形如 "字号;描边;位置"（"34;3.0;20"），
    // 第四段可选，写 sub-ass-override 的四态之一（"20;1.0;8;force"）。
    // A6 要证明「改样式 → 画面变了」，就得有同一帧、两种样式的对照图；
    // 只影响带隔离配置目录的 QA 运行，不传这个变量就完全不动。
    if (m_preferences) {
        const QString shotSubStyle = qEnvironmentVariable("PALUNE_SHOT_SUB_STYLE");
        if (!shotSubStyle.isEmpty()) {
            const QStringList parts = shotSubStyle.split(QLatin1Char(';'));
            if (!parts.value(0).trimmed().isEmpty())
                m_preferences->setSubtitleFontSize(parts.value(0).trimmed().toInt());
            if (!parts.value(1).trimmed().isEmpty())
                m_preferences->setSubtitleOutline(parts.value(1).trimmed().toDouble());
            if (!parts.value(2).trimmed().isEmpty())
                m_preferences->setSubtitlePosition(parts.value(2).trimmed().toInt());
            if (!parts.value(3).trimmed().isEmpty())
                m_preferences->setSubtitleAssOverride(parts.value(3).trimmed());
        }
    }
    // 播放器属性（硬解/缓存/字幕/音频/通道）在 mpv 建好之后统一作用一次。
    if (m_preferences)
        m_preferences->applyAll();

    // 设置窗是独立顶层窗口：不再随主窗移动/缩放（只在切换主题时换自身尺寸与圆角）。
    if (m_themeRegistry) {
        connect(m_themeRegistry, &ThemeRegistry::currentThemeChanged, this, [this]() {
            if (m_settingsWindow && m_settingsWindow->isOpen() && m_overlay)
                m_settingsWindow->refreshForTheme(m_overlay->geometry());
        });
    }

    if (m_player && m_player->available())
        // wid = 0：不建原生输出窗，画面交给渲染上下文画进场景图（T-74）。
        m_player->setVideoWindow(0);
    if (m_player && m_player->available()) {
        // mpv 实例是在 setVideoWindow 里才 create/initialize 的，上面那次 applyAll
        // 早于它，player 相关属性全部落空（A6 字幕样式一直没真生效的根因）。
        // 这里在 mpv 就绪后补一次，保证启动期设置真正下发。
        if (m_preferences)
            m_preferences->applyAll();
        // 走查探针：把启动期真正落到 mpv 的属性读回来，避免「日志写了值就当已生效」。
        if (m_player && qEnvironmentVariableIsSet("PALUNE_SETTINGS_PROBE")) {
            QStringList probe;
            for (const char *key : {"hwdec", "cache", "sub-font-size", "sub-pos", "sub-ass-override",
                                    "audio-channels", "volume", "speed"}) {
                probe << QString::fromLatin1(key) + QLatin1Char('=')
                             + m_player->propertyString(QString::fromLatin1(key));
            }
            Log::info(QStringLiteral("启动属性探针：%1").arg(probe.join(QStringLiteral(" | "))));
        }
        StartupClock::checkpoint(QStringLiteral("mpvReady"));
    }

    // 视频渲染项：挂在 QML 声明的 videoHost 宿主上，跟随宿主尺寸。
    // 由 C++ 创建而不是 QML 实例化 —— QML 里出现外部 C++ 类型会让 qmllint 判 missing-property
    // （没有 .qmltypes 就解析不出成员），静态门禁会因此变红；挂宿主这条路两件事都不欠。
    if (m_overlay) {
        QQuickItem *host = nullptr;
        if (QQuickItem *root = m_overlay->rootObject())
            host = root->findChild<QQuickItem *>(QStringLiteral("videoHost"));
        if (host) {
            auto *item = 
#if defined(Q_OS_WIN)
                new MpvD3D11Item();
#else
                new MpvRenderItem();
#endif
            item->setPlayerObject(m_player);
            item->setParentItem(host);
            item->setSize(host->size());
            auto fit = [host, item]() { item->setSize(host->size()); };
            QObject::connect(host, &QQuickItem::widthChanged, item, fit);
            QObject::connect(host, &QQuickItem::heightChanged, item, fit);
            m_renderItem = item;
            Log::info(QStringLiteral("视频渲染项已挂上：%1x%2")
                          .arg(host->width()).arg(host->height()));
        } else {
            Log::error(QStringLiteral("找不到 videoHost 宿主：视频渲染项无法挂载"));
        }
    }

    // 渲染管线就绪闸（T-74）：mpv 打开第一个文件之前必须已经有渲染上下文，
    // 否则视频输出拿不到输出面（mpv 报 "No render context set" 并直接放弃这个文件）。
    // 窗口已经 show，渲染线程会建上下文；万一还没建，就抓一帧把它推起来。
    if (m_player && m_overlay) {
        QElapsedTimer pipeline;
        pipeline.start();
        while (!m_player->hasRenderContext() && pipeline.elapsed() < 1500) {
            m_overlay->grabWindow();
            QCoreApplication::processEvents(QEventLoop::ExcludeUserInputEvents);
            QThread::msleep(10);
        }
        if (m_player->hasRenderContext())
            Log::info(QStringLiteral("渲染管线就绪：%1ms").arg(pipeline.elapsed()));
        else
            Log::error(QStringLiteral("渲染管线未就绪：%1ms 内未建立 mpv 渲染上下文").arg(pipeline.elapsed()));
    }

    // 取证钩子（PALUNE_GRAB_FRAME=<png 路径>）：按 PALUNE_GRAB_DELAY_MS 等待后抓一帧场景图。
    // 单窗管线下画面就在场景图里，所以这张图是「用户真看到的画面」的证据；
    // 锁屏/窗口未 exposed 时也能拿到（grabWindow 走离屏渲染）。
    const QString grabPath = qEnvironmentVariable("PALUNE_GRAB_FRAME");
    if (!grabPath.isEmpty() && m_overlay) {
        int grabDelay = qEnvironmentVariableIntValue("PALUNE_GRAB_DELAY_MS");
        if (grabDelay <= 0)
            grabDelay = 3000;
        Log::info(QStringLiteral("抓帧已排期：%1ms 后写 %2").arg(grabDelay).arg(grabPath));
        QTimer::singleShot(grabDelay, this, [this, grabPath]() {
            if (!m_overlay)
                return;
            Log::info(QStringLiteral("抓帧开始：grabWindow"));
            const QImage shot = m_overlay->grabWindow();
            if (shot.isNull()) {
                Log::error(QStringLiteral("抓帧失败：grabWindow 返回空图"));
                return;
            }
            const bool ok = shot.save(grabPath, "PNG");
            Log::info(QStringLiteral("抓帧完成：%1（%2x%3，%4）")
                          .arg(grabPath)
                          .arg(shot.width())
                          .arg(shot.height())
                          .arg(ok ? QStringLiteral("已保存") : QStringLiteral("保存失败")));
        });
    }

    connect(m_overlay, &OverlayWindow::closed, this, &WindowController::close);
    if (m_player) {
        connect(m_player, &MpvClient::titleChanged, this, &WindowController::updateTitle);
        connect(m_player, &MpvClient::filePathChanged, this, &WindowController::updateTitle);
        connect(m_player, &MpvClient::filePathChanged, this, [this]() {
            // 打开文件 → 舞台切成黑场；关掉文件 → 切回界面底色（QML 侧同一口径）。
            updateStageColor();
        });
    }

    // 明暗一换，舞台底色跟着换（无画面时）；有画面时它是黑场，不参与明暗。
    if (m_preferences)
        connect(m_preferences, &Preferences::appearanceChanged, this,
                &WindowController::updateStageColor);

    // 首帧覆盖层：视频加载后短延迟，或启动 1.5s 超时后，通知 QML 淡出。
    // 目的：首帧前透明叠加层不会透出下层窗口（瞬态闪烁）。只触发一次。
    if (m_player) {
        connect(m_player, &MpvClient::fileLoaded, this,
                &WindowController::attachRememberedSubtitle);
        connect(m_player, &MpvClient::fileLoaded, this, [this]() {
            if (m_startupCoverDone)
                return;
            QTimer::singleShot(120, this, [this]() {
                if (m_startupCoverDone)
                    return;
                m_startupCoverDone = true;
                emit firstFrameReady();
            });
        });
    }
    QTimer::singleShot(1500, this, [this]() {
        if (m_startupCoverDone)
            return;
        m_startupCoverDone = true;
        emit firstFrameReady();
    });

    m_ready = true;
    CrashBreadcrumb::record(QStringLiteral("主窗口已创建"));
    Log::info(QStringLiteral("主窗口已创建：%1x%2").arg(width).arg(height));
    return true;
}

bool WindowController::loadQml()
{
    if (!m_overlay)
        return false;
    auto *ctx = m_overlay->engine()->rootContext();
    ctx->setContextProperty(QStringLiteral("player"), m_player);
    ctx->setContextProperty(QStringLiteral("updater"), m_updater);
    ctx->setContextProperty(QStringLiteral("win"), this);
    ctx->setContextProperty(QStringLiteral("themeRegistry"), m_themeRegistry);
    ctx->setContextProperty(QStringLiteral("uiState"), m_uiState);
    ctx->setContextProperty(QStringLiteral("compactMode"), m_compactMode);
    ctx->setContextProperty(QStringLiteral("actions"), m_actions);
    ctx->setContextProperty(QStringLiteral("library"), m_library);
    ctx->setContextProperty(QStringLiteral("prefs"), m_preferences);
    ctx->setContextProperty(QStringLiteral("queue"), m_queue);
    // 名字必须是 playerState，不能叫 state：QML Item 自带 `state` 属性，
    // context property 会被组件的同名属性遮蔽，读出来永远是空字符串。
    ctx->setContextProperty(QStringLiteral("playerState"), m_playerState);

    m_overlay->setSource(QUrl(QStringLiteral("qrc:/qml/Main.qml")));
    if (m_overlay->status() != QQuickView::Ready) {
        for (const auto &error : m_overlay->errors())
            Log::error(QStringLiteral("QML: %1").arg(error.toString()));
        return false;
    }

    // VideoHost 在布局树外：它由 Main.qml 的 shell 层持有，LayoutHost 只接管布局槽位。
    QQuickItem *slot = m_overlay->rootObject()
        ? m_overlay->rootObject()->findChild<QQuickItem *>(QStringLiteral("layoutSlot"))
        : nullptr;
    if (!slot) {
        Log::error(QStringLiteral("QML 中缺少 layoutSlot，布局无法挂载"));
        return false;
    }
    m_layoutHost = new LayoutHost(m_overlay->engine(), m_themeRegistry, this);
    connect(m_layoutHost, &LayoutHost::layoutBuilt, this,
            [this](const QString &theme, double ms) {
                Log::info(QStringLiteral("布局构建完成：%1（%2ms）")
                              .arg(theme, QString::number(ms, 'f', 2)));
                restoreFocus();
            });
    // 布局不在这里同步构建：延后到窗口可见后的下一轮事件循环（见 start()），
    // 让「窗口出现」不被布局实例化耗时拖住；主题切换仍走 LayoutHost::rebuild。
    return true;
}

void WindowController::focusAction(const QString &actionId)
{
    if (!m_uiState || actionId.isEmpty())
        return;
    m_uiState->setFocusActionId(actionId);
    restoreFocus();
}

void WindowController::restoreFocus()
{
    if (!m_overlay || !m_uiState)
        return;
    QQuickItem *root = m_overlay->rootObject();
    if (!root)
        return;
    const QString actionId = m_uiState->focusActionId();
    if (actionId.isEmpty())
        return;
    // 布局重建后旧控件已销毁，新布局里同 actionId 的控件等价；按 ID 找回并确定性设置焦点。
    // QML 侧 Component.onCompleted + Qt.callLater 依赖事件循环与窗口激活状态，不够可靠。
    // 注意：QQmlComponent 创建的布局根没有 QObject 父对象，findChildren 找不到，
    // 必须沿 QQuickItem 的 childItems() 树递归。
    std::function<QQuickItem *(QQuickItem *)> findVisible =
        [&](QQuickItem *item) -> QQuickItem * {
            if (item->property("actionId").toString() == actionId && item->isVisible())
                return item;
            for (QQuickItem *child : item->childItems()) {
                if (QQuickItem *found = findVisible(child))
                    return found;
            }
            return nullptr;
        };
    QQuickItem *target = findVisible(root);
    if (!target) {
        Log::warn(QStringLiteral("焦点恢复失败：布局中找不到可见的动作 %1").arg(actionId));
        return;
    }
    target->forceActiveFocus(Qt::OtherFocusReason);
    Log::info(QStringLiteral("焦点恢复：%1（focus=%2，activeFocus=%3）")
                  .arg(actionId)
                  .arg(target->hasFocus() ? "true" : "false",
                       target->hasActiveFocus() ? "true" : "false"));
}

void WindowController::saveWindowState()
{
    if (!m_settings || !m_overlay)
        return;
    if (m_miniMode) {
        // 迷你几何单独存一份：用户在迷你窗里退出程序，下次进迷你还是这个尺寸/位置；
        // 主窗几何保持进迷你之前那一份，不能被 420×236 覆盖掉。
        const QRect mini = m_overlay->geometry();
        m_settings->setValue(QStringLiteral("ui.miniX"), mini.x());
        m_settings->setValue(QStringLiteral("ui.miniY"), mini.y());
        m_settings->setValue(QStringLiteral("ui.miniW"), mini.width());
        m_settings->setValue(QStringLiteral("ui.miniH"), mini.height());
    } else if (!m_fullscreen) {
        m_settings->setWindowGeometry(m_overlay->geometry());
    }
    m_settings->setWindowMaximized(m_overlay->visibility() == QWindow::Maximized);
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("窗口状态保存失败：%1").arg(error));
    else
        CrashBreadcrumb::record(QStringLiteral("窗口状态已保存"));
}

void WindowController::dumpWindowState(const QString &tag)
{
    auto rectOf = [](QWindow *w) -> QString {
        if (!w)
            return QStringLiteral("null");
        const QRect g = w->geometry();
        return QStringLiteral("%1x%2@%3,%4").arg(g.width()).arg(g.height()).arg(g.x()).arg(g.y());
    };
    // 单窗模型：没有第二个窗口的可见性与层序可对账，日志只留覆盖窗与内缩。
    // T-106 起两条带各报一份：只写聚合值的话，「顶栏灭、底条还亮」这种正是本轮要证明的
    // 状态在日志里写成 chromeVisible=1，看不出是谁亮着。
    Log::info(QStringLiteral("窗口状态[%1]：覆盖窗 vis=%2 geometry=%3 visibility=%4 | "
                            "m_minimized=%5 内缩(右=%6) | chromeVisible=%7 chromeReveal=%8 "
                            "| top(vis=%9 reveal=%10) bottom(vis=%11 reveal=%12)")
                  .arg(tag)
                  .arg(m_overlay && m_overlay->isVisible() ? 1 : 0)
                  .arg(rectOf(m_overlay))
                  .arg(m_overlay ? int(m_overlay->visibility()) : -1)
                  .arg(m_minimized ? 1 : 0)
                  .arg(insetRight())
                  .arg(m_uiState && m_uiState->chromeVisible() ? 1 : 0)
                  .arg(m_uiState ? m_uiState->chromeReveal() : -1.0)
                  .arg(m_uiState && m_uiState->chromeTopVisible() ? 1 : 0)
                  .arg(m_uiState ? m_uiState->chromeTopReveal() : -1.0)
                  .arg(m_uiState && m_uiState->chromeBottomVisible() ? 1 : 0)
                  .arg(m_uiState ? m_uiState->chromeBottomReveal() : -1.0));
}

void WindowController::rememberFile(const QString &path)
{
    if (!m_settings || path.isEmpty())
        return;
    // 3.7：总开关与排除目录在采集点统一拦截。最近文件与观看历史是两份落盘数据，
    // 各判各的必然出现「关掉了还在记」；判定只在 Settings::historyAllowed 里写一次。
    if (!m_settings->historyAllowed(path))
        return;
    m_settings->addRecentFile(path);
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("最近文件保存失败：%1").arg(error));
    emit recentFilesChanged();
}

bool WindowController::libraryEnabled() const
{
    return m_library && m_library->enabled();
}

void WindowController::setLibraryEnabled(bool enabled)
{
    if (!m_library)
        return;
    m_library->setEnabled(enabled);
    // 关闭时若库面板正开着，先收回播放器，不留一个点不动的面板。
    if (!enabled && m_library->enabled() == false)
        emit uiActionRequested(QStringLiteral("closeLibrary"), QVariant());
    emit libraryEnabledChanged();
}

QVariantList WindowController::recentFiles() const
{
    QVariantList list;
    if (!m_settings)
        return list;
    for (const QString &path : m_settings->recentFiles()) {
        QString name = QFileInfo(path).fileName();
        const int queryAt = name.indexOf(QLatin1Char('?'));
        if (queryAt > 0)
            name = name.left(queryAt);
        if (name.isEmpty())
            name = QStringLiteral("服务器媒体");
        // 最近页签的类型筛选需要 audio/video：仅靠 QML 默认值会把 mp3/flac 当成视频。
        static const QStringList kAudioSuffixes = {
            QStringLiteral("mp3"),  QStringLiteral("flac"), QStringLiteral("wav"),
            QStringLiteral("aac"),  QStringLiteral("m4a"),  QStringLiteral("ogg"),
            QStringLiteral("opus"), QStringLiteral("wma"),  QStringLiteral("ape"),
            QStringLiteral("alac"),
        };
        static const QStringList kVideoSuffixes = {
            QStringLiteral("mp4"),  QStringLiteral("mkv"),  QStringLiteral("avi"),
            QStringLiteral("mov"),  QStringLiteral("webm"), QStringLiteral("m4v"),
            QStringLiteral("wmv"),  QStringLiteral("flv"),  QStringLiteral("ts"),
            QStringLiteral("m2ts"), QStringLiteral("mts"),  QStringLiteral("mpg"),
            QStringLiteral("mpeg"), QStringLiteral("vob"),  QStringLiteral("rmvb"),
            QStringLiteral("rm"),   QStringLiteral("3gp"),  QStringLiteral("ogv"),
        };
        const int dot = name.lastIndexOf(QLatin1Char('.'));
        const QString suffix = dot > 0 ? name.mid(dot + 1).toLower() : QString();
        const bool audio = kAudioSuffixes.contains(suffix);
        // 「最近打开」只收播放器能播的东西。抓图 / 字幕 / 文档混进来时会落到 else 分支被标成
        // video（旧逻辑默认 video），实机表现是最近列表里躺着一串 png 还能点。
        if (!audio && !kVideoSuffixes.contains(suffix))
            continue;
        const QString type = audio ? QStringLiteral("audio") : QStringLiteral("video");
        // 列表的「大小/修改日期」列：本地文件给真实值，服务器地址给占位说明。
        QString sizeText = QStringLiteral("—");
        QString modifiedText = QStringLiteral("—");
        if (path.contains(QStringLiteral("://"))) {
            modifiedText = QStringLiteral("服务器");
        } else {
            const QFileInfo info(path);
            const qint64 bytes = info.size();
            if (bytes > 0) {
                if (bytes >= 1024LL * 1024 * 1024)
                    sizeText = QStringLiteral("%1 GB").arg(bytes / (1024.0 * 1024 * 1024), 0, 'f', 1);
                else if (bytes >= 1024LL * 1024)
                    sizeText = QStringLiteral("%1 MB").arg(bytes / (1024.0 * 1024), 0, 'f', 1);
                else
                    sizeText = QStringLiteral("%1 KB").arg(qMax<qint64>(1, bytes / 1024));
            }
            const QDateTime modified = info.lastModified();
            if (modified.isValid())
                modifiedText = modified.toString(QStringLiteral("yyyy-MM-dd"));
        }
        QString resumeText;
        if (!path.contains(QStringLiteral("://"))) {
            const double resume = m_settings->resumePosition(path);
            if (resume > 3.0) {
                const int total = static_cast<int>(resume);
                resumeText = total >= 3600
                    ? QStringLiteral("看到 %1:%2:%3")
                          .arg(total / 3600)
                          .arg((total % 3600) / 60, 2, 10, QLatin1Char('0'))
                          .arg(total % 60, 2, 10, QLatin1Char('0'))
                    : QStringLiteral("看到 %1:%2")
                          .arg(total / 60)
                          .arg(total % 60, 2, 10, QLatin1Char('0'));
            }
        }
        // 3.7：主界面「最近播放」要的是「封面 + 进度条 + 能不能续播」，
        // 媒体库最近页要的是 resumeText（「看到 1:02」）。两套字段都给，谁需要谁取。
        // 进度与封面只对本地文件算：服务器条目的时长在库服务里，取不到就留空，
        // 不留一个 0% 的假进度条。
        QString positionText;
        QString durationText;
        double progress = 0.0;
        bool finished = false;
        QString coverPath;
        if (!path.contains(QStringLiteral("://"))) {
            const double resume = m_settings->resumePosition(path);
            const double total = m_library ? m_library->localKnownDuration(path) : 0.0;
            if (resume > 1.0)
                positionText = clockText(resume);
            if (total > 1.0)
                durationText = clockText(total);
            if (total > 0.0)
                progress = qBound(0.0, resume / total, 1.0);
            finished = m_library && m_library->watched(path);
            if (finished)
                progress = 1.0;
            coverPath = thumbnailPathFor(path);
        }
        list << QVariantMap{{QStringLiteral("path"), path},
                            {QStringLiteral("name"), name},
                            {QStringLiteral("type"), type},
                            {QStringLiteral("sizeText"), sizeText},
                            {QStringLiteral("modifiedText"), modifiedText},
                            {QStringLiteral("resumeText"), resumeText},
                            {QStringLiteral("positionText"), positionText},
                            {QStringLiteral("durationText"), durationText},
                            {QStringLiteral("progress"), progress},
                            {QStringLiteral("finished"), finished},
                            {QStringLiteral("coverPath"), coverPath}};
    }
    return list;
}

QString WindowController::version() const
{
    return QStringLiteral(PALUNE_VERSION);
}

QString WindowController::qtVersion() const
{
    return QString::fromLatin1(qVersion());
}

// 设置页据此决定要不要显示「系统媒体控制」一行：没有实现的平台不摆一个按不动的开关。
bool WindowController::systemMediaControlsSupported() const
{
    return SystemMediaControls::available();
}

QString WindowController::configDir() const
{
    return AppPaths::configDir();
}

QString WindowController::crashDir() const
{
    return AppPaths::crashDir();
}

QString WindowController::logFile() const
{
    return AppPaths::logFile();
}

void WindowController::updateTitle()
{
    // 无标题（刚启动/刚点开、mpv 还没读到 media-title）时不要留下 "Palune — " 的空尾巴，
    // 否则任务栏和 Alt-Tab 里会出现一个只有破折号的标题。
    const QString mediaTitle = m_player ? m_player->title() : QString();
    const QString title = mediaTitle.isEmpty() ? QStringLiteral("Palune")
                                               : QStringLiteral("Palune — %1").arg(mediaTitle);
#ifdef Q_OS_WIN
    if (m_overlay) {
        SetWindowTextW(reinterpret_cast<HWND>(m_overlay->winId()),
                       reinterpret_cast<LPCWSTR>(title.utf16()));
    }
#endif
    m_windowTitle = title;
    emit windowTitleChanged();
}

ApplyResult WindowController::applyGeometry(const QRect &rect)
{
    ApplyResult result;
    QElapsedTimer timer;
    timer.start();
#ifdef Q_OS_WIN
    // 单窗模型（T-74）：只有一个顶层窗口，几何落一次就够。
    // SetWindowPos 收的是**物理像素**，而 Qt 的 QRect 是**逻辑像素**；4K@200% 下若直接
    // 传逻辑值，窗口只有一半大小，QML 会按完整布局渲染并被裁掉。
    HWND overlayHwnd = m_overlay ? reinterpret_cast<HWND>(m_overlay->winId()) : nullptr;
    const qreal dpr = m_overlay ? m_overlay->devicePixelRatio() : 1.0;
    const QRect native(qRound(rect.x() * dpr), qRound(rect.y() * dpr),
                       qRound(rect.width() * dpr), qRound(rect.height() * dpr));
    if (overlayHwnd) {
        SetWindowPos(overlayHwnd, nullptr, native.x(), native.y(), native.width(),
                     native.height(), SWP_NOZORDER | SWP_NOACTIVATE);
    }
    // 「界面在画面之上」现在是布局事实（画面铺在最底层），不再是需要对账的层序。
    result.overlayAbove = true;
    applyWindowRegion();
#else
    if (m_overlay)
        m_overlay->setGeometry(rect);
#endif
    result.syncMicros = timer.nsecsElapsed() / 1000;
    m_lastSyncMicros = result.syncMicros;

    // 用原生窗口矩形做对比：SetWindowPos 之后 Qt 的 geometry() 缓存尚未同步，
    // 直接读会得到陈旧值，产生假偏移。
#ifdef Q_OS_WIN
    auto nativeRect = [](qintptr handle) {
        RECT rc{};
        GetWindowRect(reinterpret_cast<HWND>(handle), &rc);
        return QRect(QPoint(rc.left, rc.top), QSize(rc.right - rc.left, rc.bottom - rc.top));
    };
    // 单窗模型：对账对象从「两窗之间」换成「窗口实际落点 vs 请求落点」，
    // 这样 syncMicros/dx/dy 这组读数仍然有效（偏差应为 0）。
    if (overlayHwnd) {
        const QRect o = nativeRect(reinterpret_cast<qintptr>(overlayHwnd));
        const QRect want(qRound(rect.x() * dpr), qRound(rect.y() * dpr),
                         qRound(rect.width() * dpr), qRound(rect.height() * dpr));
        result.dx = qAbs(o.x() - want.x());
        result.dy = qAbs(o.y() - want.y());
        result.dw = qAbs(o.width() - want.width());
        result.dh = qAbs(o.height() - want.height());
    }
#endif

    return result;
}

ApplyResult WindowController::setFullscreenForTest(bool on)
{
    if (on) {
        if (!m_fullscreen)
            m_normalGeometry = m_overlay->geometry();
        m_fullscreen = true;
        QScreen *screen = m_overlay ? m_overlay->screen() : nullptr;
        const QRect target = screen ? screen->geometry() : QGuiApplication::primaryScreen()->geometry();
        ApplyResult r = applyGeometry(target);
        emit fullscreenChanged();
        return r;
    }
    m_fullscreen = false;
    ApplyResult r = applyGeometry(m_normalGeometry);
    emit fullscreenChanged();
    return r;
}

ApplyResult WindowController::toggleFullscreenForTest()
{
    return setFullscreenForTest(!m_fullscreen);
}

ApplyResult WindowController::restoreForTest(bool minimizeWindow)
{
    if (minimizeWindow) {
        // 状态先行：先把视频窗收起来，再让覆盖窗最小化，屏幕上不会出现
        // 「覆盖窗已经没了、画面还悬在桌面上」的那一帧。顺序反过来就会闪一下。
        applyMinimizedState(true);
        if (m_overlay)
            m_overlay->showMinimized();
        return {};
    }
    if (m_overlay)
        m_overlay->showNormal();
    // applyMinimizedState(false) 负责把视频窗叫回来、对齐、补帧；
    // 之后一次 applyGeometry 保证内缩（队列列/检查器）也按当前值重算。
    applyMinimizedState(false);
    const QRect target = m_overlay ? m_overlay->geometry() : m_normalGeometry;
    ApplyResult r = applyGeometry(target);
    activate();
    return r;
}

void WindowController::setFullscreen(bool on)
{
    setFullscreenForTest(on);
}

void WindowController::toggleFullscreen()
{
    setFullscreen(!m_fullscreen);
}

void WindowController::minimize()
{
    restoreForTest(true);
}

void WindowController::restore()
{
    restoreForTest(false);
}

void WindowController::activate()
{
    if (m_overlay) {
        m_overlay->raise();
        m_overlay->requestActivate();
    }
}

void WindowController::close()
{
    // 关闭按钮：开启「关闭到托盘」时只隐藏；否则走真正的退出流程（含确认）。
    if (!m_forceQuit && m_preferences && m_preferences->closeToTray()
        && QSystemTrayIcon::isSystemTrayAvailable()) {
        applyMinimizedState(true);
        if (m_overlay)
            m_overlay->hide();
        CrashBreadcrumb::record(QStringLiteral("关闭到托盘"));
        Log::info(QStringLiteral("关闭到托盘：窗口已隐藏"));
        return;
    }
    quitApplication();
}

void WindowController::quitApplication()
{
    // 所有「退出」入口（Ctrl+Q、右键菜单、托盘、关闭按钮且未开启托盘）都走这里。
    // m_forceQuit 只用来绕过「关闭到托盘」，不再绕过「退出前确认」。
    if (!m_forceQuit && m_preferences && m_preferences->confirmExit()) {
        const auto reply = QMessageBox::question(nullptr, QStringLiteral("退出 Palune"),
                                                 QStringLiteral("确定要退出 Palune 吗？"));
        if (reply != QMessageBox::Yes)
            return;
    }
    m_forceQuit = true;
    if (m_preferences)
        m_preferences->saveSessionState();
    saveResumePosition();
    if (m_library)
        m_library->flushWatchHistory();
    saveWindowState();
    CrashBreadcrumb::record(QStringLiteral("用户退出应用"));
    QCoreApplication::quit();
}

void WindowController::moveBy(double dx, double dy)
{
    if (!m_overlay || m_fullscreen)
        return;
    const QRect o = m_overlay->geometry();
    applyGeometry(QRect(o.topLeft() + QPoint(qRound(dx), qRound(dy)), o.size()));
}

void WindowController::startSystemMove()
{
    // 无边框窗口自己算位移会丢 Snap、抖动且跨 DPI 会漂移；交给系统移动循环。
    if (m_overlay && !m_fullscreen)
        m_overlay->startSystemMove();
}

int WindowController::startDragDistance() const
{
    return QGuiApplication::styleHints()->startDragDistance();
}

void WindowController::startSystemResize(int edges)
{
    if (m_overlay && !m_fullscreen)
        m_overlay->startSystemResize(Qt::Edges(static_cast<Qt::Edge>(edges)));
}

void WindowController::toggleMaximize()
{
    if (!m_overlay || m_fullscreen)
        return;
    if (m_maximized) {
        m_maximized = false;
        applyGeometry(m_restoreGeometry.isEmpty() ? m_normalGeometry : m_restoreGeometry);
    } else {
        m_restoreGeometry = m_overlay->geometry();
        m_maximized = true;
        QScreen *screen = m_overlay->screen();
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        applyGeometry(screen ? screen->availableGeometry() : m_restoreGeometry);
    }
    emit maximizedChanged();
}

void WindowController::minimizeWindow()
{
    if (!m_overlay)
        return;
    applyMinimizedState(true);
    if (m_preferences && m_preferences->minimizeToTray()
        && QSystemTrayIcon::isSystemTrayAvailable()) {
        m_overlay->hide();
        Log::info(QStringLiteral("最小化到托盘：窗口已隐藏"));
        return;
    }
    m_overlay->showMinimized();
}

void WindowController::toggleAlwaysOnTop()
{
    if (!m_overlay)
        return;
    m_alwaysOnTop = !m_alwaysOnTop;
    // 只改覆盖窗：视频窗必须继续锁在覆盖窗正下方，否则透明区域会露出桌面。
    m_overlay->setFlag(Qt::WindowStaysOnTopHint, m_alwaysOnTop);
    if (m_overlay->isVisible())
        m_overlay->show();
    enforceLayering();
    emit alwaysOnTopChanged();
    Log::info(QStringLiteral("窗口置顶：%1").arg(m_alwaysOnTop ? QStringLiteral("开")
                                                             : QStringLiteral("关")));
    emit uiActionRequested(QStringLiteral("notice"),
                           m_alwaysOnTop ? QStringLiteral("窗口已置顶")
                                         : QStringLiteral("已取消置顶"));
}

void WindowController::syncVideoToOverlay()
{
    if (m_syncing || !m_overlay || m_minimized || m_inSizeMove)
        return;
    m_syncing = true;
    // 单窗之后没有第二个窗口要搬：这条路径只剩「窗口形状跟着几何走」这一件事。
    // 名字保留是为了让调用点（激活/恢复/几何变化）不必同时改，等 T-75 收口。
    applyWindowRegion();
    m_syncing = false;
}


void WindowController::applyMinimizedState(bool minimized)
{
    if (minimized == m_minimized)
        return;
    m_minimized = minimized;
    if (minimized) {
        Log::info(QStringLiteral("窗口已最小化/隐藏"));
        return;
    }
    // 恢复：形状补一次、重绘补一次。单窗之后没有第二个窗口要叫醒。
    syncVideoToOverlay();
    enforceLayering();
    if (m_overlay)
        m_overlay->requestRepaint();
    if (m_player && m_player->paused() && !m_player->filePath().isEmpty())
        m_player->refreshFrame();
    emit restoredFromMinimize();
    Log::info(QStringLiteral("窗口已从最小化恢复"));
}

#if defined(Q_OS_WIN)
LRESULT CALLBACK WindowController::overlayNativeProc(HWND hwnd, UINT msg, WPARAM wParam,
                                                    LPARAM lParam, UINT_PTR id, DWORD_PTR ref)
{
    Q_UNUSED(id)
    auto *self = reinterpret_cast<WindowController *>(ref);
    if (!self)
        return DefSubclassProc(hwnd, msg, wParam, lParam);
    switch (msg) {
    case WM_WINDOWPOSCHANGING:
        // 单窗模型下这里无事可做：画面与界面在同一个窗口里，系统搬一次就全搬了。
        // （旧模型要在这条消息里手工再搬一次第二个窗口，晚一拍就是撕裂的根。）
        break;
    case WM_ENTERSIZEMOVE:
        self->m_inSizeMove = true;
        // 进入循环先钉一次层序：拖拽期间其它窗口可能被插到两窗之间。
        self->enforceLayering();
        break;
    case WM_EXITSIZEMOVE:
        self->m_inSizeMove = false;
        // 出循环补一次完整对齐 + 重绘：循环期间 Qt 的几何信号被压掉了，
        // 若循环是缩放结束的，画面尺寸还停在旧值。
        QTimer::singleShot(0, self, [self]() {
            if (self->m_tearingDown)
                return;
            self->syncVideoToOverlay();
            self->enforceLayering();
            if (self->m_overlay)
                self->m_overlay->requestRepaint();
            if (self->m_player && self->m_player->paused() && !self->m_player->filePath().isEmpty())
                self->m_player->refreshFrame();
        });
        break;
    default:
        break;
    }
    return DefSubclassProc(hwnd, msg, wParam, lParam);
}
#endif

void WindowController::enforceLayering()
{
    // 单窗模型下没有第二层要维持：「界面对画面在上」是布局事实，不是层序。
    // 保留空实现是因为激活/恢复/置顶等路径还在调它，等 T-75 收口这些调用点后删除。
    if (m_player && m_overlay && m_player->paused() && !m_player->filePath().isEmpty())
        m_overlay->requestRepaint();
}

void WindowController::setVideoInsets(double left, double top, double right, double bottom)
{
    // 析构期丢弃：B 布局的 Component.onDestruction 会回调这里，而此刻覆盖窗正在
    // 被 Qt 拆解，syncVideoToOverlay() 再摸几何就是访问半销毁对象（实测 SIGABRT）。
    if (m_tearingDown)
        return;
    m_insetLeft = qMax(0.0, left);
    m_insetTop = qMax(0.0, top);
    m_insetRight = qMax(0.0, right);
    m_insetBottom = qMax(0.0, bottom);
    // T-123：队列开合时这个值每帧都在变，单窗模型下窗口形状只跟 fullscreen/maximized 走，
    // 与内缩无关；不能再每帧调 applyWindowRegion（DWM/Region 一路都是重活）。视频画面由
    // VideoHost 的 anchors.rightMargin 直接跟 QML 进度缩放，不需要 C++ 再搬第二个窗。
    // 内缩是"画面让位"的唯一开关（A·C 队列侧栏），留一行可复核的日志：
    // 现场只凭截图分不清"画面被压窄"和"侧栏压在画面上"，这行能直接给数值。
    Log::info(QStringLiteral("视频内缩：左 %1 上 %2 右 %3 下 %4")
                  .arg(m_insetLeft).arg(m_insetTop).arg(m_insetRight).arg(m_insetBottom));
}

bool WindowController::cursorInChromeBand(int topBand, int bottomBand) const
{
    if (!m_overlay)
        return false;
    // 走查钩子（T-65，4.8.1）：PALUNE_SHOT_PIN=pointer-away 表示「指针不在窗内」。
    // 这一项输入必须和 QML 侧两条热区用同一个 token，否则会出现「热区说不在、
    // 几何复核说在」的裂缝——那正是 4.1.2 那轮控制条闪烁的成因形状。
    if (shotPin(QStringLiteral("pointer-away")))
        return false;
    const QRect wr = m_overlay->geometry();
    if (wr.isEmpty())
        return false;
    QPoint lp = QCursor::pos() - wr.topLeft();
    // 走查钩子：PALUNE_SHOT_CURSOR=x,y 把「光标在哪」替换成给定点（窗口坐标）。
    // 只替换输入，不绕过规则——隐藏计时器的几何复核照常真跑，拍出来的是真规则的结果。
    // 用它才能在不抢前台、不动用户鼠标的前提下验证「光标停在底条上不隐藏」。
    if (const QString fake = qEnvironmentVariable("PALUNE_SHOT_CURSOR"); !fake.isEmpty()) {
        const QStringList parts = fake.split(QLatin1Char(','), Qt::SkipEmptyParts);
        if (parts.size() == 2)
            lp = QPoint(parts.at(0).trimmed().toInt(), parts.at(1).trimmed().toInt());
    }
    if (lp.x() < 0 || lp.x() >= wr.width() || lp.y() < 0 || lp.y() >= wr.height())
        return false;
    return lp.y() < topBand || lp.y() >= wr.height() - bottomBand;
}

bool WindowController::shotPin(const QString &token) const
{
    // 一次读环境：PALUNE_SHOT_PIN 用逗号分隔多个 token，空 token 按未命中处理。
    // 大小写不敏感 + 逐项 trim，免掉 `a, b` 这种带空格的写法悄悄失效（这种钩子失效不会报错，
    // 只会让你拍到一张"规则没生效"的图，然后去查错地方）。
    if (token.isEmpty())
        return false;
    const QString raw = qEnvironmentVariable("PALUNE_SHOT_PIN");
    if (raw.isEmpty())
        return false;
    const QStringList tokens = raw.split(QLatin1Char(','), Qt::SkipEmptyParts);
    for (const QString &item : tokens) {
        if (item.trimmed().compare(token.trimmed(), Qt::CaseInsensitive) == 0)
            return true;
    }
    return false;
}

void WindowController::setWindowSize(int width, int height)
{
    if (!m_overlay || width <= 0 || height <= 0)
        return;
    // Qt Quick 会把窗口最大尺寸钉在屏幕尺寸上：无头机（屏幕 640x480）里抓 1440x900
    // 只会得到 660x500，宽屏档位永远拍不到。抓图既然显式指定了尺寸，就先把上限放宽。
    m_overlay->setMaximumSize(QSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX));
#if defined(Q_OS_WIN)
    // 光放宽 Qt 的 maximumSize 不够：Windows 那一层还有 WM_GETMINMAXINFO（见 ShotMinMaxFilter）。
    if (qEnvironmentVariableIsSet("PALUNE_SHOT_UNCLAMP")) {
        static ShotMinMaxFilter *shotMinMax = nullptr;
        if (!shotMinMax) {
            shotMinMax = new ShotMinMaxFilter;
            QCoreApplication::instance()->installNativeEventFilter(shotMinMax);
        }
        shotMinMax->handles.insert(reinterpret_cast<quintptr>(m_overlay->winId()));
    }
#endif
    const QRect current = m_overlay->geometry();
    applyGeometry(QRect(current.topLeft(), QSize(width, height)));
    // 钉住的尺寸必须终局：贴合视频比例是 150ms 一次的异步重试，谁先跑完不确定，
    // 放过它就会出现「同一条命令、同一台机器，两次证据一张 1440x900 一张 1440x809」。
    m_sizePinned = true;
    m_fitVideoPending = false;
    Log::info(QStringLiteral("钉窗口尺寸：请求 %1x%2 → 实际 %3x%4")
                  .arg(width).arg(height).arg(m_overlay->width()).arg(m_overlay->height()));
}

QString WindowController::trackLabel(const QVariantMap &track) const
{
    return trackcycle::labelFor(track);
}

void WindowController::applyWindowRegion()
{
#if defined(Q_OS_WIN)
    // 窗口形状只有一个声明点：这里只说「主窗要什么形状、视频窗要什么形状」，
    // 机制（DWM 圆角还是原生 Region、要不要先关 DWM、Region 怎么拼）由
    // surface::applySurfaceShape 决定。改窗角只改 SurfaceShape.h。
    //
    // 4.9.0（T-75）：让位态不再把右两角压成直角。
    // 那条「左圆右直」是两窗模型留下的补丁：视频窗是独立的第二个窗口，让位时它右侧
    // 与队列列拼在一起，只要视频窗右角是圆的，桌面就从那个角里透出来（4.3.5 批注图两处亮缺口）。
    // 现在画面与面板是**同一个窗口**的同一帧，右缘就是窗口边缘，圆角由 DWM 统一画，
    // 不存在"从两个窗口的缝里透出桌面"这回事；继续压直角只会让开面板时窗口右侧变方
    // （4.9.0-beta1 实测反馈）。
    const qreal dpr = m_overlay ? m_overlay->devicePixelRatio() : 1.0;
    const int logical = (m_fullscreen || m_maximized) ? 0 : m_cornerRadius;

    if (m_overlay)
        // 单窗模型：四角恒同值，圆角全交给 DWM（T-75 去掉了「左圆右直」）。
    applySurfaceShape(m_overlay->winId(), dpr, SurfaceShape{logical});
#else
    Q_UNUSED(m_cornerRadius)
#endif
}

void WindowController::openFileDialog()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        nullptr, QStringLiteral("打开媒体文件"), QString(),
        QStringLiteral("媒体文件 (*.mp4 *.mkv *.mov *.webm *.avi *.ts *.m2ts *.flv *.mpg *.mpeg *.m4a *.mp3 *.flac *.wav);;所有文件 (*)"));
    if (files.isEmpty())
        return;
    QVariantList urls;
    for (const QString &file : files)
        urls.append(QUrl::fromLocalFile(file));
    m_queue->setUrls(urls, 0);
    beginQueuePlayback(files.first());
}

void WindowController::openFolderDialog()
{
    const QString dir = QFileDialog::getExistingDirectory(nullptr, QStringLiteral("打开媒体文件夹"));
    if (dir.isEmpty())
        return;
    QDir folder(dir);
    QFileInfoList entries = folder.entryInfoList(QDir::Files, QDir::Name);
    QStringList media;
    for (const QFileInfo &entry : entries) {
        if (isMediaFile(entry))
            media << entry.absoluteFilePath();
    }
    if (media.isEmpty()) {
        Log::warn(QStringLiteral("文件夹中没有可播放的媒体：%1").arg(dir));
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("文件夹中没有可播放的媒体文件"));
        return;
    }
    CrashBreadcrumb::record(QStringLiteral("打开文件夹：%1（%2 个媒体）").arg(dir).arg(media.size()));
    QVariantList urls;
    for (const QString &file : media)
        urls.append(QUrl::fromLocalFile(file));
    m_queue->setUrls(urls, 0);
    beginQueuePlayback(media.first());
    // 主链路 A3：「打开文件夹」到底是入队还是直接播，界面上要有一句话交代。
    emit uiActionRequested(QStringLiteral("notice"),
                           QStringLiteral("已加入 %1 项，正在播放第一个").arg(media.size()));
}

void WindowController::openRecentFile(const QString &path)
{
    if (!path.isEmpty())
        openPath(path);
}

int WindowController::clearRecentFiles()
{
    if (!m_settings)
        return 0;
    // 3.7：一次清三份数据。以前只清 files.recent，设置页那条「清除观看历史」清的是
    // WatchHistory，两份互不相干，用户看到的就是「清完了主界面还留着」。
    const int recentCount = m_settings->recentFiles().size();
    m_settings->clearRecentFiles();
    // resume.<sha1> 也要清：留着位置记忆，下次打开同一部片会自己跳回原位，
    // 那跟「已清空」矛盾。
    m_settings->clearResumePositions();
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("播放历史清空保存失败：%1").arg(error));
    int watchCount = 0;
    if (m_library)
        watchCount = m_library->clearWatchHistory();
    // 第四份：播放封面。历史清空后再留一目录缩略图，等于「删了记录留着画面」。
    m_settings->clearCoverCache();
    emit recentFilesChanged();
    emit historyChanged();
    Log::info(QStringLiteral("播放历史：已清空（最近 %1 条 / 观看 %2 条）")
                  .arg(recentCount)
                  .arg(watchCount));
    return qMax(recentCount, watchCount);
}

int WindowController::clearCoverCache()
{
    if (!m_settings)
        return 0;
    const int removed = m_settings->clearCoverCache();
    // 封面没了，列表里的 coverPath 会全部变空，必须让界面重算一次。
    emit recentFilesChanged();
    return removed;
}

QString WindowController::thumbnailPathFor(const QString &path) const
{
    if (path.isEmpty() || path.contains(QStringLiteral("://")))
        return QString();
    const QString normalized = QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath());
    const QString id = QString::fromLatin1(
        QCryptographicHash::hash(normalized.toUtf8(), QCryptographicHash::Sha1).toHex());
    const QString file =
        QDir(AppPaths::configDir()).absoluteFilePath(QStringLiteral("thumbs/%1.jpg").arg(id));
    if (!QFileInfo::exists(file))
        return QString();
    // QML 的 Image.source 要 URL：直接给盘符路径在 Windows 上会被当成相对地址。
    return QUrl::fromLocalFile(file).toString();
}

QString WindowController::seekThumb(int bucketSeconds)
{
    if (!m_player || !m_preferences)
        return QString();
    if (!m_preferences->seekThumb())
        return QString();
    const QString path = m_player->filePath();
    if (path.isEmpty())
        return QString();
    // 后台实例按需起：从不 hover 进度条的会话不会多一个线程与一个内核实例。
    if (!m_seekThumbs) {
        m_seekThumbs = new SeekThumbService(this);
        connect(m_seekThumbs, &SeekThumbService::thumbReady, this,
                [this](const QString &url, int bucket) { emit seekThumbReady(url, bucket); });
    }
    return m_seekThumbs->thumbFor(path, double(bucketSeconds), m_preferences->seekThumbSize(),
                                  m_player->duration());
}

void WindowController::tryCaptureThumbnail()
{
    if (!m_player || !m_settings)
        return;
    const QString path = m_player->filePath();
    if (path.isEmpty() || path.contains(QStringLiteral("://")))
        return;
    // 不记录历史的片子也不留缩略图：排除目录的意思是「这儿的东西别进我的历史」。
    if (!m_settings->historyAllowed(path))
        return;
    const QString normalized = QDir::fromNativeSeparators(QFileInfo(path).absoluteFilePath());
    if (m_thumbTriedKey == normalized)
        return;
    if (!thumbnailPathFor(path).isEmpty()) {
        m_thumbTriedKey = normalized;
        return;
    }
    // 太短的片子等不到稳定画面，抓出来多是黑场：宁可不给图也别给一块黑砖。
    const double duration = m_player->duration();
    if (duration > 0.0 && duration < 8.0)
        return;
    if (m_player->position() < 5.0)
        return;
    // 拖动预览期间不抓：screenshot-to-file 是同步内核命令，实测能把 GUI 线程按住 294–645ms
    // （日志「mpv 轮询阻塞」），正在拖的预览会跟着一顿。刚 seek 完的落点帧同理，等它稳下来再抓；
    // 这里不置 m_thumbTriedKey，下一次 positionChanged 还会再来问。
    if (m_player->scrubbing() || m_player->msSinceLastSeek() < 1200)
        return;
    // 一次播放只试一次：失败了就保持无图（QML 回落色块），不重试、不打断播放。
    m_thumbTriedKey = normalized;
    // 异步截图：mpv_command_async 不再把 GUI 线程按住 300–600ms；完成后由
    // processCapturedThumbnail 解码缩放写盘。
    const QDir config(AppPaths::configDir());
    const QString tempDir = config.absoluteFilePath(QStringLiteral("thumbs-tmp"));
    m_player->captureThumbnailAsync(tempDir);
}

void WindowController::processCapturedThumbnail(const QString &sourcePath, const QString &shot)
{
    if (!m_settings || shot.isEmpty())
        return;
    const QString normalized = QDir::fromNativeSeparators(QFileInfo(sourcePath).absoluteFilePath());
    const QString id = QString::fromLatin1(
        QCryptographicHash::hash(normalized.toUtf8(), QCryptographicHash::Sha1).toHex());
    QImage frame(shot);
    QFile::remove(shot);
    if (frame.isNull())
        return;
    // 封面按 2 倍屏出图：首条封面 96×54 逻辑像素，320 宽够用且一张十几 KB。
    const QImage scaled =
        frame.width() > 320 ? frame.scaledToWidth(320, Qt::SmoothTransformation) : frame;
    const QDir config(AppPaths::configDir());
    const QDir thumbs(config.absoluteFilePath(QStringLiteral("thumbs")));
    if (!thumbs.exists() && !QDir().mkpath(thumbs.absolutePath()))
        return;
    const QString file = thumbs.absoluteFilePath(id + QStringLiteral(".jpg"));
    if (!scaled.save(file, "JPG", 82)) {
        Log::warn(QStringLiteral("缩略图写入失败：%1").arg(file));
        return;
    }
    Log::info(QStringLiteral("缩略图已生成：%1").arg(file));
    m_settings->pruneCoverCache();
}

bool WindowController::historySaving() const
{
    return m_settings ? m_settings->historyEnabled() : true;
}

void WindowController::setHistorySaving(bool saving)
{
    if (!m_settings || m_settings->historyEnabled() == saving)
        return;
    m_settings->setHistoryEnabled(saving);
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("播放历史开关保存失败：%1").arg(error));
    // 关掉开关不清旧账：已记下的记录仍在，用户想清要按「清除」。
    // 反过来「关掉即清空」会让用户误以为丢数据，且无法反悔。
    emit historyChanged();
    emit recentFilesChanged();
}

QStringList WindowController::historyExcludes() const
{
    return m_settings ? m_settings->historyExcludes() : QStringList();
}

void WindowController::addHistoryExclude()
{
    if (!m_settings)
        return;
    const QString dir = QFileDialog::getExistingDirectory(
        nullptr, QStringLiteral("选择不记录播放历史的文件夹"));
    if (dir.isEmpty())
        return;
    const QString normalized = QDir::fromNativeSeparators(QDir(dir).absolutePath());
    QStringList dirs = m_settings->historyExcludes();
    for (const QString &existing : dirs) {
        if (existing.compare(normalized, Qt::CaseInsensitive) == 0)
            return;
    }
    dirs << normalized;
    m_settings->setHistoryExcludes(dirs);
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("排除目录保存失败：%1").arg(error));
    // 加进来的目录里已经在历史里的条目一并撤掉：用户加它的意思就是「这儿的不该被记」。
    int pruned = 0;
    QStringList keep;
    for (const QString &path : m_settings->recentFiles()) {
        if (m_settings->historyAllowed(path))
            keep << path;
        else
            ++pruned;
    }
    if (pruned > 0) {
        m_settings->clearRecentFiles();
        for (int i = keep.size() - 1; i >= 0; --i)
            m_settings->addRecentFile(keep.at(i));
        m_settings->save(&error);
    }
    emit historyChanged();
    emit recentFilesChanged();
    Log::info(QStringLiteral("播放历史：排除 %1（连带撤掉 %2 条记录）").arg(normalized).arg(pruned));
}

void WindowController::removeHistoryExclude(const QString &dir)
{
    if (!m_settings || dir.isEmpty())
        return;
    QStringList dirs = m_settings->historyExcludes();
    const int removed = dirs.removeAll(dir);
    if (removed <= 0)
        return;
    m_settings->setHistoryExcludes(dirs);
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("排除目录保存失败：%1").arg(error));
    emit historyChanged();
}

void WindowController::removeRecentFile(const QString &path)
{
    if (!m_settings || path.isEmpty())
        return;
    m_settings->removeRecentFile(path);
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("最近文件保存失败：%1").arg(error));
    emit recentFilesChanged();
}

QString WindowController::pickQueueWatchFolder()
{
    const QString dir = QFileDialog::getExistingDirectory(
        nullptr, QStringLiteral("选择要监控的播放文件夹"));
    if (dir.isEmpty())
        return QString();
    if (!m_preferences)
        return dir;
    // 已存在时 addQueueWatchFolder 返回 false，但用户要的结果是"这个目录被监控"，
    // 不是"新增了一行"，所以这里不看返回值。
    m_preferences->addQueueWatchFolder(dir);
    if (m_queueWatcher && m_preferences && m_preferences->queueWatchEnabled())
        m_queueWatcher->syncNow();
    emit uiActionRequested(QStringLiteral("notice"),
                           QStringLiteral("已监控：%1").arg(QDir::toNativeSeparators(dir)));
    return dir;
}

QVariantMap WindowController::syncQueueFolders()
{
    if (!m_queueWatcher)
        return QVariantMap();
    const QVariantMap result = m_queueWatcher->syncNow();
    const int added = result.value(QStringLiteral("added")).toInt();
    const int removed = result.value(QStringLiteral("removed")).toInt();
    emit uiActionRequested(QStringLiteral("notice"),
                           added == 0 && removed == 0
                               ? QStringLiteral("监控目录已是最新")
                               : QStringLiteral("队列已同步：新增 %1、移除 %2").arg(added).arg(removed));
    return result;
}

int WindowController::queueWatchFolderCount() const
{
    return m_preferences ? int(m_preferences->queueWatchFolders().size()) : 0;
}

void WindowController::jumpChapter(int delta)
{
    if (!m_player || delta == 0)
        return;
    const QVariantList chapters = m_player->chapters();
    if (chapters.isEmpty())
        return;
    // 与 QML 章节菜单共用同一归属口径（MpvClient::kChapterTolerance）。
    const int current = m_player->chapterIndexAt(m_player->position());
    int target = -1;
    if (delta < 0) {
        // 首章起点之前没有「上一章」，保持原位而不是倒回第 1 章。
        if (current < 0)
            return;
        target = current > 0 ? current - 1 : 0;
    } else {
        // 末章之后没有「下一章」，避免反复重跳最后一章。
        if (current >= chapters.size() - 1)
            return;
        target = current < 0 ? 0 : current + 1;
    }
    m_player->setChapter(target);
}

QString WindowController::currentMediaKey() const
{
    // 书签的键必须跨会话稳定：远端地址实际播放时带 token，不能拿它当键
    // （同一条目下次拼出的 token 不同，书签就全丢了）。
    if (!m_currentPersistPath.isEmpty())
        return m_currentPersistPath;
    if (m_player && !m_player->filePath().isEmpty())
        return m_player->filePath();
    return QString();
}

QVariantList WindowController::bookmarks() const
{
    QVariantList rows;
    const QString media = currentMediaKey();
    if (media.isEmpty() || !m_player)
        return rows;
    // 时间码在这里拼好：QML 那边只有 formatTime 的显示格式，两处各写一遍必然漂移。
    for (const Bookmarks::Item &item : m_bookmarks.items(media)) {
        QVariantMap row;
        row.insert(QStringLiteral("seconds"), item.seconds);
        row.insert(QStringLiteral("label"), item.label);
        row.insert(QStringLiteral("time"), clockText(item.seconds));
        rows.append(row);
    }
    return rows;
}

void WindowController::addBookmark()
{
    const QString media = currentMediaKey();
    if (media.isEmpty() || !m_player) {
        emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("先打开一个文件再加书签"));
        return;
    }
    if (m_player->live()) {
        emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("直播流不记书签"));
        return;
    }
    const double seconds = m_player->position();
    if (seconds < 0) {
        emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("画面还没起来，稍等一下"));
        return;
    }
    // 标签默认留空，菜单里显示时间码即可；将来要加「给书签起名」只有这一处要动。
    if (!m_bookmarks.add(media, seconds)) {
        emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("这一处已经有书签了"));
        return;
    }
    QString error;
    if (!m_bookmarks.save(&error))
        Log::warn(QStringLiteral("书签写入失败：%1").arg(error));
    emit bookmarksChanged();
    emit uiActionRequested(QStringLiteral("notice"),
                           QStringLiteral("已加书签 %1").arg(clockText(seconds)));
}

void WindowController::jumpBookmark(int index)
{
    const QString media = currentMediaKey();
    if (media.isEmpty() || !m_player)
        return;
    const QList<Bookmarks::Item> items = m_bookmarks.items(media);
    if (index < 0 || index >= items.size())
        return;
    m_player->seek(items.at(index).seconds);
}

void WindowController::removeBookmark(int index)
{
    const QString media = currentMediaKey();
    if (media.isEmpty())
        return;
    if (!m_bookmarks.remove(media, index))
        return;
    QString error;
    if (!m_bookmarks.save(&error))
        Log::warn(QStringLiteral("书签写入失败：%1").arg(error));
    emit bookmarksChanged();
}

void WindowController::showBookmarkMenu()
{
    emit uiActionRequested(QStringLiteral("showTrackMenu"), QStringLiteral("bookmarks"));
}

void WindowController::openSubtitleFile()
{
    const QString file = QFileDialog::getOpenFileName(
        nullptr, QStringLiteral("加载字幕文件"), QString(),
        QStringLiteral("字幕文件 (*.srt *.ass *.ssa *.vtt *.sub);;所有文件 (*)"));
    if (file.isEmpty() || !m_player)
        return;
    m_player->addSubtitleFile(file);
    rememberSubtitle(file);
    emit uiActionRequested(QStringLiteral("notice"),
                           QStringLiteral("已加载字幕：%1").arg(QFileInfo(file).fileName()));
}

void WindowController::rememberSubtitle(const QString &subtitlePath)
{
    const QString media = m_player && !m_player->filePath().isEmpty() ? m_player->filePath()
                                                                    : m_currentPersistPath;
    if (media.isEmpty() || subtitlePath.isEmpty())
        return;
    if (!m_subtitleMemory.bind(media, subtitlePath))
        return;
    QString error;
    if (!m_subtitleMemory.save(&error))
        Log::warn(QStringLiteral("字幕记忆写入失败：%1").arg(error));
}

void WindowController::attachRememberedSubtitle()
{
    if (m_pendingRememberedSubtitle.isEmpty())
        return;
    const QString subtitle = m_pendingRememberedSubtitle;
    m_pendingRememberedSubtitle.clear();
    if (!m_player || !QFileInfo::exists(subtitle))
        return;
    m_player->addSubtitleFile(subtitle);
    // 不说一句用户会以为是 mpv 自己捡到的；说清是「上次用的那条」。
    emit uiActionRequested(
        QStringLiteral("notice"),
        QStringLiteral("已自动加载上次的字幕：%1").arg(QFileInfo(subtitle).fileName()));
    Log::info(QStringLiteral("自动挂载记忆字幕：%1").arg(subtitle));
}

void WindowController::handleDrop(const QVariantList &urls)
{
    const DropExpansion expansion = expandDropUrls(urls);
    for (const QString &subtitle : expansion.subtitles)
        m_player->addSubtitleFile(subtitle);
    const QStringList media = expansion.media;
    if (media.isEmpty()) {
        if (!expansion.subtitles.isEmpty()) {
            emit uiActionRequested(
                QStringLiteral("notice"),
                QStringLiteral("已加载外挂字幕：%1 条").arg(expansion.subtitles.size()));
        } else if (expansion.directories > 0) {
            // 目录里没有媒体是最常见的一次「拖错了」：说清是哪个目录，别让用户以为程序没反应。
            const QString name = QFileInfo(urls.isEmpty() ? QString()
                                                          : urls.first().toString()).fileName();
            emit uiActionRequested(
                QStringLiteral("notice"),
                name.isEmpty()
                    ? QStringLiteral("这个文件夹里没有可播放的媒体文件")
                    : QStringLiteral("「%1」里没有可播放的媒体文件").arg(name));
        } else {
            emit uiActionRequested(QStringLiteral("notice"),
                                   QStringLiteral("拖入的内容里没有可播放的媒体"));
        }
        return;
    }
    const bool idle = !m_player || m_player->filePath().isEmpty();
    QVariantList queueUrls;
    for (const QString &path : media)
        queueUrls.append(path);

    // 拖入语义（4.6.1 / T-27）：默认档由设置项定，拖动时按住 Shift 取反。
    // Shift 在拖放期间仍按着，直接问键盘比在 QML 侧找修饰键可靠——
    // Quick 的 DropEvent 没有 modifiers，绕一圈只会多一个「某些平台读不到」的分支。
    const bool shiftHeld = QGuiApplication::queryKeyboardModifiers().testFlag(Qt::ShiftModifier);
    const bool appendOnly = dropAppendOnly(m_preferences ? m_preferences->dropAction()
                                                        : QStringLiteral("play"),
                                           shiftHeld);

    if (appendOnly && !idle)
        return appendDropped(expansion, media, queueUrls);

    // 「拖进来就播」：队列就地换成这一批，第一项开始播。播放中拖入时先换队列再切片，
    // 否则新一批会接在旧片单后面，"拖进来播"变成"排在十几集之后播"。
    if (m_queue) {
        m_queue->setUrls(queueUrls, 0);
        // 队列来源回到 manual：拖来的片单不是某部剧的集数序列，不能被上一条只读标记锁住。
        m_queue->setSource(QStringLiteral("manual"));
    }
    beginQueuePlayback(media.first());
    if (media.size() > 1)
        emit uiActionRequested(
            QStringLiteral("notice"),
            QStringLiteral("已播放：%1（队列 %2 项）").arg(QFileInfo(media.first()).fileName())
                .arg(media.size()));
    return;
}

void WindowController::appendDropped(const DropExpansion &expansion, const QStringList &media,
                                     const QVariantList &queueUrls)
{
    Q_UNUSED(media)
    // 播放中只追加，不打断当前播放（这是「只入队」那一档的全部内容）。
    const int before = m_queue->count();
    const int first = m_queue->append(queueUrls);
    if (first < 0) {
        emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("这些文件已经在队列里"));
        return;
    }
    const int added = m_queue->count() - before;
    QString notice = QStringLiteral("已加入队列：%1 个文件").arg(added);
    if (expansion.directories > 0) {
        // 目录数只统计「真正收了文件的那些文件夹」，否则 Season 01/Season 02 两个目录
        // 会连同 media2、Show 两层中间目录一起报成 4 个，看着像多捡了东西。
        QSet<QString> folders;
        const QVariantList items = m_queue->items();
        for (int i = first; i < items.size(); ++i) {
            const QString path =
                items.at(i).toMap().value(QStringLiteral("path")).toString();
            if (!path.isEmpty() && !isRemoteUrl(path))
                folders.insert(QFileInfo(path).absolutePath());
        }
        if (!folders.isEmpty())
            notice += QStringLiteral("（来自 %1 个文件夹）").arg(folders.size());
    }
    if (expansion.skipped > 0)
        notice += QStringLiteral("，另有 %1 个超出上限未收").arg(expansion.skipped);
    emit uiActionRequested(QStringLiteral("notice"), notice);
}

void WindowController::openPathOrUrl(const QString &text)
{
    const QStringList parts = splitPastedPaths(text);
    if (parts.isEmpty()) {
        emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("剪贴板里没有可用的路径"));
        return;
    }
    // 单条网络地址：用户的意图是「打开这个」，替换队列并立刻播放。
    // 本地路径/目录则按拖放语义：空闲就播，正在播就追加——可预期，也不会打断在看的东西。
    if (parts.size() == 1 && isRemoteUrl(parts.front())) {
        m_queue->setUrls(QVariantList{parts.front()}, 0);
        beginQueuePlayback(parts.front());
        return;
    }
    QVariantList urls;
    int missing = 0;
    for (const QString &part : parts) {
        if (isRemoteUrl(part)) {
            urls.append(part);
            continue;
        }
        const QString local = QUrl(part).isLocalFile() ? QUrl(part).toLocalFile() : part;
        if (QFileInfo::exists(local))
            urls.append(local);
        else
            ++missing;
    }
    if (urls.isEmpty()) {
        emit uiActionRequested(
            QStringLiteral("notice"),
            missing > 0 ? QStringLiteral("路径不存在：%1").arg(parts.front())
                        : QStringLiteral("没有可识别的路径"));
        return;
    }
    handleDrop(urls);
    if (missing > 0)
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("%1 条路径不存在，已跳过").arg(missing));
}

void WindowController::pasteFromClipboard()
{
    const QString text = QGuiApplication::clipboard()->text();
    if (text.trimmed().isEmpty()) {
        // 「剪贴板是空的」和「剪贴板被别的进程占着读不到」在用户看来是一回事，
        // 都表现为按了 Ctrl+V 没反应，所以提示里两种原因一起说。
        Log::warn(QStringLiteral("Ctrl+V：剪贴板没有可用文本（或正被其它程序占用）"));
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("剪贴板里没有可用路径（或正被其它程序占用）"));
        return;
    }
    Log::info(QStringLiteral("Ctrl+V：粘贴 %1 字符").arg(text.size()));
    openPathOrUrl(text);
}

void WindowController::openUrl(const QString &url)
{
    const QString trimmed = url.trimmed();
    if (trimmed.isEmpty())
        return;
    // 命令行的第二实例转发与「打开路径或地址」对话框都走这里：
    // 现在既接受网络地址，也接受本地文件/目录（粘贴或手输的落地路径）。
    openPathOrUrl(trimmed);
}

void WindowController::appendFilesDialog()
{
    const QStringList files = QFileDialog::getOpenFileNames(
        nullptr, QStringLiteral("添加到播放队列"), QString(),
        QStringLiteral("媒体文件 (*.mp4 *.mkv *.mov *.webm *.avi *.ts *.m2ts *.flv *.mpg *.mpeg *.m4a *.mp3 *.flac *.wav);;所有文件 (*)"));
    if (files.isEmpty())
        return;
    QVariantList urls;
    for (const QString &file : files)
        urls.append(file);
    const int first = m_queue->append(urls);
    const bool idle = !m_player || m_player->filePath().isEmpty();
    if (idle && first >= 0)
        m_queue->setCurrentIndex(first);
    else
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("已加入队列：%1 个文件").arg(files.size()));
}

void WindowController::saveQueueDialog()
{
    if (m_queue->empty()) {
        emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("播放队列为空，无需保存"));
        return;
    }
    const QString path = QFileDialog::getSaveFileName(
        nullptr, QStringLiteral("保存播放队列"),
        QDir(AppPaths::configDir()).filePath(QStringLiteral("queue-export.m3u8")),
        QStringLiteral("播放列表 (*.m3u8 *.m3u);;Palune 队列文件 (*.json)"));
    if (path.isEmpty())
        return;
    QString error;
    if (m_queue->saveAny(path, &error)) {
        emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("队列已保存"));
    } else {
        emit uiActionRequested(
            QStringLiteral("notice"),
            QStringLiteral("保存队列失败：%1")
                .arg(error.isEmpty() ? QStringLiteral("无法写入文件") : error));
    }
}

void WindowController::loadQueueDialog()
{
    const QString path = QFileDialog::getOpenFileName(
        nullptr, QStringLiteral("载入播放队列"), QString(),
        QStringLiteral("播放列表 (*.m3u8 *.m3u);;Palune 队列文件 (*.json);;所有文件 (*)"));
    if (path.isEmpty())
        return;
    QString error;
    if (m_queue->loadAny(path, &error)) {
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("队列已载入：%1 个文件").arg(m_queue->count()));
    } else {
        emit uiActionRequested(
            QStringLiteral("notice"),
            QStringLiteral("载入队列失败：%1")
                .arg(error.isEmpty() ? QStringLiteral("文件不是有效的队列") : error));
    }
}

void WindowController::playQueueIndex(int index)
{
    if (!m_queue || index < 0 || index >= m_queue->count())
        return;
    const QString path = m_queue->items()
                             .at(index)
                             .toMap()
                             .value(QStringLiteral("path"))
                             .toString();
    if (!path.isEmpty())
        beginQueuePlayback(path);
}

void WindowController::beginQueuePlayback(const QString &path)
{
    if (path.isEmpty())
        return;
    m_playingFromQueue = true;
    openFile(path.contains(QStringLiteral("://")) ? QUrl(path) : QUrl::fromLocalFile(path));
    m_playingFromQueue = false;
}

void WindowController::setAspectAndNotify(const QString &mode)
{
    if (!m_player)
        return;
    m_player->setAspectRatio(mode);
    const QString label = mode == QLatin1String("fill") ? QStringLiteral("填充")
        : (mode == QLatin1String("auto") ? QStringLiteral("自动") : mode);
    emit uiActionRequested(QStringLiteral("notice"),
                           QStringLiteral("画面比例：%1").arg(label));
}

void WindowController::scheduleFitToVideo()
{
    if (!m_preferences || !m_preferences->fitWindowToVideo())
        return;
    m_fitVideoPending = true;
    m_fitVideoTries = 0;
    // mpv 的 video-params 在文件真正加载后才可读，延迟重试（最多约 1.2s）。
    QTimer::singleShot(150, this, &WindowController::tryFitToVideo);
}

void WindowController::tryFitToVideo()
{
    if (!m_fitVideoPending)
        return;
    if (!m_preferences || !m_preferences->fitWindowToVideo() || !m_overlay) {
        m_fitVideoPending = false;
        return;
    }
    // 尺寸被显式钉住时不再贴合：钉尺寸就是「这张图要多高由我说了算」，
    // 让异步的贴合比例改写它，等于把证据尺寸交给调度顺序。
    if (m_sizePinned) {
        m_fitVideoPending = false;
        return;
    }
    // 最大化/全屏/最小化时不动窗口。
    if (m_maximized || m_fullscreen || m_minimized) {
        m_fitVideoPending = false;
        return;
    }

    int videoW = 0;
    int videoH = 0;
    if (m_player) {
        // 用缓存值：加载瞬间对 mpv 做同步属性读会把 GUI 线程压在核心锁上（实测 0.4–1.7s）。
        videoW = m_player->videoWidth();
        videoH = m_player->videoHeight();
    }
    if (videoW <= 0 || videoH <= 0) {
        if (++m_fitVideoTries < 8)
            QTimer::singleShot(150, this, &WindowController::tryFitToVideo);
        else
            m_fitVideoPending = false;
        return;
    }

    const QRect geo = m_overlay->geometry();
    QScreen *screen = m_overlay->screen();
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    const QRect available = screen ? screen->availableGeometry() : geo;
    const int newHeight = fitWindowHeight(geo.width(), videoW, videoH, available, geo.y());
    if (newHeight <= 0) {
        m_fitVideoPending = false;
        return;
    }
    if (newHeight == geo.height()) {
        // 可能是还没有读到新文件的 video-params（仍停留在上一个文件的比例），
        // 继续短重试几次，等参数刷新后能真正生效；比例刚好一致时重试也无害。
        if (++m_fitVideoTries < 12)
            QTimer::singleShot(150, this, &WindowController::tryFitToVideo);
        else
            m_fitVideoPending = false;
        return;
    }
    m_fitVideoPending = false;

    QRect target = geo;
    target.setHeight(newHeight);
    // 顶边不动时若底边越界，整体上移，保证窗口完整留在可用区域内（水平位置与宽度不变）。
    if (target.bottom() > available.bottom())
        target.moveTop(available.bottom() - newHeight + 1);
    if (target.top() < available.top())
        target.moveTop(available.top());
    m_normalGeometry = target;
    applyGeometry(target);
    Log::info(QStringLiteral("贴合视频比例：源宽高比 %1:%2，窗口高度调整为 %3")
                  .arg(videoW).arg(videoH).arg(target.height()));
}

namespace {
// 秒 → mm:ss / h:mm:ss。OSD 的「当前 / 总长」与续播提示共用同一套写法。
QString osdClockText(double seconds)
{
    if (!(seconds > 0.0))
        return QStringLiteral("00:00");
    const int total = int(seconds + 0.5);
    const int h = total / 3600;
    const int m = (total % 3600) / 60;
    const int s = total % 60;
    if (h > 0) {
        return QStringLiteral("%1:%2:%3").arg(h).arg(m, 2, 10, QLatin1Char('0'))
            .arg(s, 2, 10, QLatin1Char('0'));
    }
    return QStringLiteral("%1:%2").arg(m, 2, 10, QLatin1Char('0')).arg(s, 2, 10, QLatin1Char('0'));
}

// OSD 图标：调用点只写裸文件名（seek-forward.svg 这类）。QML 的 Image 拿到裸名会按组件
// 所在目录相对解析成 qrc:/qml/components/xxx.svg → 静默 404、图标位整块留白（3.0.0 实机证出）。
// 统一在唯一出口补 qrc 前缀，调用点不必各自记住资源路径。
QString osdIconSource(const QString &icon)
{
    if (icon.isEmpty())
        return QString();
    if (icon.startsWith(QLatin1String("qrc:/")) || icon.startsWith(QLatin1String("file:"))
        || icon.startsWith(QLatin1Char('/')))
        return icon;
    return QStringLiteral("qrc:/resources/icons/") + icon;
}
} // namespace

void WindowController::showOsd(const QString &kind, const QString &icon, const QString &value,
                               const QString &unit, double ratio, const QString &text,
                               int holdMs)
{
    QVariantMap next;
    next.insert(QStringLiteral("kind"), kind);
    next.insert(QStringLiteral("icon"), osdIconSource(icon));
    next.insert(QStringLiteral("value"), value);
    next.insert(QStringLiteral("unit"), unit);
    next.insert(QStringLiteral("ratio"), qBound(0.0, ratio, 1.0));
    next.insert(QStringLiteral("text"), text);
    m_osd = next;
    // serial 是「这是新的一条」的凭据：同一个值连发（已 100% 再按 +5）也要重新亮起并重计时，
    // 否则 QML 那边内容没变，就分不清「没响应」还是「已经到底了」。
    ++m_osdSerial;
    emit osdChanged();

    if (!m_osdTimer) {
        m_osdTimer = new QTimer(this);
        m_osdTimer->setSingleShot(true);
        connect(m_osdTimer, &QTimer::timeout, this, &WindowController::hideOsd);
    }
    m_osdTimer->start(holdMs > 0 ? holdMs
                                 : (kind == QLatin1String("action") ? 1200 : 900));
}

void WindowController::hideOsd()
{
    if (m_osdTimer)
        m_osdTimer->stop();
    if (m_osd.isEmpty())
        return;
    m_osd.clear();
    emit osdChanged();
}

void WindowController::showVolumeOsd()
{
    if (!m_player)
        return;
    if (m_player->muted()) {
        // 静音不是「调到多少」，是「现在听不见」——动作型给一句话，轨与数值都不出现。
        showOsd(QStringLiteral("action"), QStringLiteral("volume-mute.svg"), QString(),
                QString(), 0.0, QStringLiteral("已静音"));
        return;
    }
    const double volume = qBound(0.0, m_player->volume(), 100.0);
    showOsd(QStringLiteral("readout"), QStringLiteral("volume.svg"),
            QString::number(qRound(volume)), QStringLiteral("%"), volume / 100.0);
}

void WindowController::showSpeedOsd()
{
    if (!m_player)
        return;
    const double speed = qBound(::Palune::Speed::kMin, m_player->speed(), ::Palune::Speed::kMax);
    // 倍速的比值映射到 0.10–4.00 这一段，1.0 落在 23%——轨只是「在档位里的大致位置」，
    // 真正的读数是右边的数字，别让轨假装自己是线性刻度。
    showOsd(QStringLiteral("readout"), QStringLiteral("speed.svg"),
            QString::number(speed, 'g', 3), QStringLiteral("×"),
            (speed - ::Palune::Speed::kMin) / (::Palune::Speed::kMax - ::Palune::Speed::kMin));
}

QString WindowController::userScreenshotDir() const
{
    const QString override = qEnvironmentVariable("PALUNE_SHOT_SCREENSHOT_DIR");
    if (!override.isEmpty())
        return override;
    return m_preferences ? m_preferences->screenshotDir() : QString();
}

void WindowController::startBurstShots()
{
    if (!m_player)
        return;
    // 连拍中再按一次 = 提前收工：用户看到想要的帧就想停，这里不该逼他等满 5 张。
    if (m_burstLeft > 0) {
        finishBurstShots();
        return;
    }
    if (!m_burstTimer) {
        m_burstTimer = new QTimer(this);
        connect(m_burstTimer, &QTimer::timeout, this, &WindowController::takeBurstShot);
    }
    m_burstPaths.clear();
    m_burstLeft = 5;
    m_burstTimer->setInterval(700);
    takeBurstShot(); // 第一张立刻拍，别让用户先等 700ms 才看到反应
    if (m_burstLeft > 0)
        m_burstTimer->start();
}

void WindowController::forceRenderProbe()
{
    if (m_overlay)
        (void)m_overlay->grabWindow();
}

void WindowController::captureUserScreenshot(int attempt)
{
    if (!m_player) {
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("截图失败：播放器还没准备好"));
        return;
    }
    // 文件还没加载完（实测软件光栅器下 FILE_LOADED 能晚到 13 秒）时 mpv 手里没有当前帧，
    // 这时调截图必然失败——不是截图坏了，是还没有画面。按 150ms 一拍等，最多等 15 秒；
    // 期间不去动界面，也不阻塞 GUI 线程，更不会把一串失败写进日志。
    const bool fileOpen = !m_player->filePath().isEmpty();
    const bool frameReady = fileOpen && m_player->position() > 0.0;
    if (fileOpen && !frameReady && attempt < 100) {
        m_capturePending = true;
        QTimer::singleShot(150, this, [this, attempt]() { captureUserScreenshot(attempt + 1); });
        return;
    }
    m_capturePending = false;
    // 用户截图期望「所见即所得」：带字幕与 OSD，而不是纯画面。
    const QString saved = m_player->screenshotToDir(userScreenshotDir(), true);
    if (!saved.isEmpty()) {
        // 文件名是「片内时间码」，正文只报文件名就够定位；整条路径留给日志与「打开截图目录」。
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("截图已保存：%1").arg(QFileInfo(saved).fileName()));
        CrashBreadcrumb::record(QStringLiteral("截图：%1").arg(saved));
        return;
    }
    QString reason = m_player->lastScreenshotError();
    if (reason.isEmpty())
        reason = fileOpen ? QStringLiteral("取不到当前画面帧") : QStringLiteral("当前没有正在播放的画面");
    // 提示要分清「目录写不进去」和「取不到帧」：以前统一写「请检查保存目录」，
    // 把管线/时机问题翻译成了用户的目录问题，照提示去改目录永远改不好。
    emit uiActionRequested(QStringLiteral("notice"),
                           QStringLiteral("截图失败：%1").arg(reason));
    CrashBreadcrumb::record(QStringLiteral("截图失败：%1（等了 %2 拍）").arg(reason).arg(attempt));
}

void WindowController::takeBurstShot()
{
    const QString saved = m_player ? m_player->screenshotToDir(userScreenshotDir(), true) : QString();
    if (saved.isEmpty() && m_burstPaths.isEmpty()) {
        if (m_burstTimer)
            m_burstTimer->stop();
        m_burstLeft = 0;
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("连拍未开始：当前没有正在播放的画面"));
        return;
    }
    if (!saved.isEmpty())
        m_burstPaths << saved;
    if (--m_burstLeft <= 0)
        finishBurstShots();
}

void WindowController::finishBurstShots()
{
    if (m_burstTimer)
        m_burstTimer->stop();
    m_burstLeft = 0;
    const int count = m_burstPaths.size();
    if (count > 0) {
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("已连拍 %1 张，首张：%2")
                                   .arg(count)
                                   .arg(QFileInfo(m_burstPaths.first()).fileName()));
    }
    CrashBreadcrumb::record(QStringLiteral("连拍：%1 张").arg(count));
    m_burstPaths.clear();
}

// A-B 片段导出（4.6.1 / T-34）。真正的编码在 AbClipExporter 里另起一个 libmpv 实例做，
// 这一层只管三件事：判区间、问路径、把结果翻成一句人能读的话。
// 不用 dump-cache：实测它在 v0.42 上忽略起止（不同区间产出同样字节数），导出就成了「整段缓存」。
void WindowController::exportAbSegment(const QString &targetPath)
{
    if (!m_player)
        return;
    const double a = m_player->abLoopA();
    const double b = m_player->abLoopB();
    if (!Palune::AbExport::validRange(a, b)) {
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("导出前先设好 A、B 两点，区间至少半秒"));
        return;
    }
    if (!m_abExporter) {
        m_abExporter = new AbClipExporter(this);
        connect(m_abExporter, &AbClipExporter::finished, this,
                [this](bool ok, const QString &message, qint64 bytes) {
                    if (!ok) {
                        Log::warn(QStringLiteral("A-B 片段导出未成立：%1").arg(message));
                        emit uiActionRequested(QStringLiteral("notice"),
                                               QStringLiteral("导出失败：%1").arg(message));
                        return;
                    }
                    const QString size = bytes >= 1024 * 1024
                                             ? QStringLiteral("%1 MB").arg(double(bytes) / (1024.0 * 1024.0), 0, 'f', 1)
                                             : QStringLiteral("%1 KB").arg(double(bytes) / 1024.0, 0, 'f', 0);
                    emit uiActionRequested(QStringLiteral("notice"),
                                           QStringLiteral("已导出片段（%1）").arg(size));
                    CrashBreadcrumb::record(QStringLiteral("A-B 导出：%1 %2").arg(m_abExportName, size));
                });
    }
    if (m_abExporter->busy()) {
        emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("上一段还在导出"));
        return;
    }
    const QString source = m_player->filePath();
    if (source.isEmpty()) {
        emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("当前没有正在播放的文件"));
        return;
    }
    const QString title = m_player->title().isEmpty() ? QFileInfo(source).fileName()
                                                      : m_player->title();
    QString path = targetPath.trimmed();
    if (path.isEmpty()) {
        QString dir = QStandardPaths::writableLocation(QStandardPaths::MoviesLocation);
        if (dir.isEmpty())
            dir = userScreenshotDir();
        path = QFileDialog::getSaveFileName(nullptr, QStringLiteral("导出 A-B 片段"),
                                           QDir(dir).filePath(Palune::AbExport::defaultFileName(title, a, b)),
                                           QStringLiteral("Matroska 视频 (*.mkv)"));
        if (path.isEmpty())
            return;
    }
    if (QFileInfo(path).suffix().isEmpty())
        path += QStringLiteral(".mkv");
    const QFileInfo info(path);
    if (!info.absoluteDir().exists())
        QDir().mkpath(info.absolutePath());

    m_abExportName = info.fileName();
    emit uiActionRequested(QStringLiteral("notice"),
                           QStringLiteral("正在导出 %1 片段…").arg(Palune::AbExport::stamp(b - a)));
    m_abExporter->start(source, a, b, path);
}

void WindowController::showSeekOsd(const QString &icon, double targetPosition)
{
    if (!m_player)
        return;
    const double duration = m_player->duration();
    // seek 是异步的：seek() 之后立刻读 position() 还是旧值（实测按 Home 会先报「0:13」）。
    // 触发点已经把目标位置算出来了，这里优先用它，读当前值只作兜底。
    const double raw = targetPosition >= 0.0 ? targetPosition
                                             : qMax(0.0, m_player->position());
    // 读数必须按总长夹取：轨的比例可以夹，文字不夹就会打出「01:08 / 00:08」
    //（8 秒样例上按 +60 秒那次实测）。
    const double position = duration > 0.0 ? qBound(0.0, raw, duration) : raw;
    const QString unit = duration > 0.0 ? QStringLiteral("/ ") + osdClockText(duration)
                                        : QString();
    // 方向图标落选的凭据：没有这一行，走查只能靠肉眼看那 900ms 的 OSD。
    Log::info(QStringLiteral("seek OSD：%1 @ %2").arg(icon, osdClockText(position)));
    showOsd(QStringLiteral("readout"), icon, osdClockText(position), unit,
            duration > 0.0 ? position / duration : 0.0);
}

void WindowController::action(const QString &name)
{
    action(name, QVariant());
}

void WindowController::action(const QString &name, const QVariant &value)
{
    // 关掉的模块不能被快捷键/菜单/命令行唤起：给一句明确的话，而不是静默不动。
    if (name == QLatin1String("openLibrary") && !libraryEnabled()) {
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("媒体库未启用：可在 设置 → 通用 中打开"));
        return;
    }
    // 布局里的旧动作 ID（seekBy/seekForward/volumeSet…）继续走 C++；
    // 只有纯 UI 动作（设置、媒体库、提示）交给 QML shell。
    static const QStringList kLegacyIds = {
        QStringLiteral("seekTo"), QStringLiteral("seekBy"), QStringLiteral("seekForward"),
        // 拖动预览（T-111）：进度条按下拖动时逐点发的内部入口，只有 SeekBar 派发。
        QStringLiteral("seekScrubBegin"), QStringLiteral("seekScrubTo"), QStringLiteral("seekScrubEnd"),
        QStringLiteral("seekPress"),
        QStringLiteral("seekPrewarm"),
        QStringLiteral("seekBack"), QStringLiteral("volumeSet"), QStringLiteral("volumeBy"),
        QStringLiteral("speedSet"), QStringLiteral("speedCycle"), QStringLiteral("audioSet"),
        QStringLiteral("subtitleSet"), QStringLiteral("setTheme"),
        // 带参数的定点设置：QML 只下发「设成什么」，取值与后端交互仍在 C++。
        QStringLiteral("setAspectRatio"), QStringLiteral("setChapter"),
        QStringLiteral("openSettings"), QStringLiteral("closeSettings"),
        // 截图自动化：钉窗口尺寸必须留在 C++，QML 壳层没有这个能力。
        QStringLiteral("setWindowSize"),
        // 粘贴/自动化：文本路径展开（递归、自然序）只在 C++ 里有。
        QStringLiteral("openPath"), QStringLiteral("pastePath"),
        // 字幕搜索弹层：自动化与布局都只发这一个动作。
        QStringLiteral("searchSubtitles"),
        // 字幕搜索结果选中：自动化点不了弹层里的行，给一条等价的动作。
        QStringLiteral("pickSubtitleResult"),
        // 库开关派发：等同设置页那个开关。以前只有 QML 侧按钮能改，
        // MAINPATH §2.5 第 4 条（面板开着时关库）因此只能真人点，进不了自动化。
        QStringLiteral("setLibraryEnabled"),
        // 走查：最小化/恢复必须走系统那条路（任务栏），以及把两窗真实状态落日志。
        // 这三条不进 QML——QML 壳层没有原生窗口可见性/矩形的读写能力。
        QStringLiteral("taskbarMinimize"), QStringLiteral("taskbarRestore"),
        QStringLiteral("dumpWindowState"),
        // 界面最小化按钮的同一条路（QML 直接调 win.minimizeWindow()，不走动作表）。
        // 自动化要复现「按钮最小化 → 任务栏恢复」这一串，就得让动作名也能落到同一个函数。
        QStringLiteral("minimizeWindow"),
        QStringLiteral("dragProbe"),
    };
    if (!m_actions->has(name) && !kLegacyIds.contains(name)) {
        emit uiActionRequested(name, value);
        return;
    }
    if (name == QLatin1String("openFile")) {
        openFileDialog();
    } else if (name == QLatin1String("openFolder")) {
        openFolderDialog();
    } else if (name == QLatin1String("playPause")) {
        if (m_player)
            m_player->togglePause();
        CrashBreadcrumb::record(QStringLiteral("播放/暂停"));
    } else if (name == QLatin1String("stop")) {
        if (m_player)
            m_player->stop();
    } else if (name == QLatin1String("seekTo")) {
        if (m_player) {
            // 拖动预览期间 m_player->position() 已经跟着指针走了，判方向要拿按下前那一刻（锚点）。
            const bool scrubbing = m_player->scrubbing();
            const double anchor = scrubbing ? m_player->scrubAnchor() : m_player->position();
            const double target = qMax(0.0, qMin(value.toDouble(), m_player->duration()));
            // 松手必须精确落点：拖动预览只落关键帧（跟手），seek() 随即发一条 absolute+exact
            // 并放开拖动期临时暂停，精确帧解出来就续播；不能把关键帧当落点。
            m_player->seek(target);
            m_player->endScrub();
            showSeekOsd(seekOsdIcon(anchor, target), target);
        }
    } else if (name == QLatin1String("seekPress")) {
        if (m_player)
            m_player->pressSeek(value.toDouble());
    } else if (name == QLatin1String("seekPrewarm")) {
        if (m_player)
            m_player->prewarmSeek(value.toDouble());
    } else if (name == QLatin1String("seekScrubBegin")) {
        if (m_player)
            m_player->beginScrub();
    } else if (name == QLatin1String("seekScrubTo")) {
        if (m_player)
            m_player->scrubTo(value.toDouble());
    } else if (name == QLatin1String("seekScrubEnd")) {
        if (m_player)
            m_player->endScrub();
    } else if (name == QLatin1String("seekBy") || name == QLatin1String("seekForward")
               || name == QLatin1String("seekBack")) {
        if (m_player) {
            double delta = value.toDouble();
            if (name == QLatin1String("seekForward"))
                delta = 10;
            else if (name == QLatin1String("seekBack"))
                delta = -10;
            const double target = qMax(0.0, m_player->position() + delta);
            m_player->seek(target);
            showSeekOsd(delta >= 0 ? QStringLiteral("seek-forward.svg")
                                   : QStringLiteral("seek-back.svg"), target);
        }
    } else if (name == QLatin1String("seekForward10") || name == QLatin1String("seekForward60")
               || name == QLatin1String("seekForward1")) {
        const double delta = name == QLatin1String("seekForward1") ? 1
            : (name == QLatin1String("seekForward10") ? 10 : 60);
        if (m_player) {
            const double target = qMax(0.0, m_player->position() + delta);
            m_player->seek(target);
            showSeekOsd(QStringLiteral("seek-forward.svg"), target);
        }
    } else if (name == QLatin1String("seekBack10") || name == QLatin1String("seekBack60")
               || name == QLatin1String("seekBack1")) {
        const double delta = name == QLatin1String("seekBack1") ? 1
            : (name == QLatin1String("seekBack10") ? 10 : 60);
        if (m_player) {
            const double target = qMax(0.0, m_player->position() - delta);
            m_player->seek(target);
            showSeekOsd(QStringLiteral("seek-back.svg"), target);
        }
    } else if (name == QLatin1String("seekToStart")) {
        if (m_player) {
            m_player->seek(0.0);
            showSeekOsd(QStringLiteral("seek-back.svg"), 0.0);
        }
        if (m_resumeNoticePos >= 0.0)
            dismissResumeNotice();
    } else if (name == QLatin1String("seekToEnd")) {
        if (m_player && m_player->duration() > 0.0) {
            const double target = qMax(0.0, m_player->duration() - 0.5);
            m_player->seek(target);
            showSeekOsd(QStringLiteral("seek-forward.svg"), target);
        }
    } else if (name == QLatin1String("toggleLoop")) {
        if (!m_preferences)
            return;
        // 一键三段：关 → 单个文件 → 整个队列 → 关。带参数时直接设档（设置页与菜单用）。
        const QString requested = value.toString();
        const QString next = requested.isEmpty() ? nextLoopMode(m_preferences->loopMode())
                                                 : normalizeLoopMode(requested);
        m_preferences->setLoopMode(next);
        // 设置页与快捷键共用同一套说法，避免「设置里写队列循环、提示里写列表循环」。
        const QString text = next == QLatin1String("one") ? QStringLiteral("循环：单个文件")
            : (next == QLatin1String("all") ? QStringLiteral("循环：整个队列")
                                            : QStringLiteral("循环：关"));
        emit uiActionRequested(QStringLiteral("notice"), text);
    } else if (name == QLatin1String("showToneMenu")) {
        // 与音轨/字幕/章节共用一个弹层，只换页：一套数据两个入口。
        emit uiActionRequested(QStringLiteral("showTrackMenu"), QStringLiteral("tone"));
    } else if (name == QLatin1String("toggleEqBypass")) {
        if (!m_preferences)
            return;
        // 旁通不落盘（Preferences 里写明理由）：按键只改这一次会话的听感，
        // 所以每次切换都给一句反馈，否则用户分不清「关了」还是「按键没生效」。
        const bool next = !m_preferences->audioEqBypass();
        m_preferences->setAudioEqBypass(next);
        emit uiActionRequested(QStringLiteral("notice"),
                               next ? QStringLiteral("均衡旁通：开（试听原声）")
                                    : QStringLiteral("均衡旁通：关"));
    } else if (name == QLatin1String("skipIntro")) {
        skipTo(SkipKind::Intro);
    } else if (name == QLatin1String("skipOutro")) {
        skipTo(SkipKind::Outro);
    } else if (name == QLatin1String("frameStepForward")) {
        if (m_player)
            m_player->frameStep(true);
    } else if (name == QLatin1String("frameStepBack")) {
        if (m_player)
            m_player->frameStep(false);
    } else if (name == QLatin1String("abLoopCycle")) {
        // 一键三段：设起点 → 设终点 → 取消。空转也要说话，否则用户以为按键没反应。
        if (!m_player)
            return;
        if (m_player->filePath().isEmpty()) {
            emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("先打开一个文件再设 A-B 循环"));
            return;
        }
        const double a = m_player->abLoopA();
        const double b = m_player->abLoopB();
        const double pos = m_player->position();
        if (a < 0.0) {
            m_player->setAbLoopPointA(pos);
            emit uiActionRequested(
                QStringLiteral("notice"),
                QStringLiteral("A-B 循环起点 %1，再按一次设终点").arg(clockText(pos)));
        } else if (b < 0.0) {
            if (m_player->setAbLoopPointB(pos)) {
                emit uiActionRequested(
                    QStringLiteral("notice"),
                    QStringLiteral("A-B 循环 %1 – %2").arg(clockText(a), clockText(pos)));
            } else {
                emit uiActionRequested(
                    QStringLiteral("notice"),
                    QStringLiteral("终点要在起点 %1 之后").arg(clockText(a)));
            }
        } else {
            m_player->clearAbLoop();
            emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("已取消 A-B 循环"));
        }
    } else if (name == QLatin1String("abLoopClear")) {
        if (m_player && m_player->abLoopA() >= 0.0) {
            m_player->clearAbLoop();
            emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("已取消 A-B 循环"));
        } else {
            emit uiActionRequested(QStringLiteral("notice"), QStringLiteral("当前没有 A-B 循环"));
        }
    } else if (name == QLatin1String("exportAbSegment")) {
        // value 有值 = 走查直接落盘（不弹保存框），空值 = 正常点按走保存对话框。
        exportAbSegment(value.toString());
    } else if (name == QLatin1String("openScreenshotFolder")) {
        if (m_preferences)
            m_preferences->revealScreenshotDir();
    } else if (name == QLatin1String("nextEpisode")) {
        if (m_queue && m_queue->count() > 1) {
            const int next = m_queue->currentIndex() + 1;
            if (next < m_queue->count()) {
                m_queue->setCurrentIndex(next);
                return;
            }
        }
        playSibling(1);
    } else if (name == QLatin1String("prevEpisode")) {
        if (m_queue && m_queue->count() > 1) {
            const int prev = m_queue->currentIndex() - 1;
            if (prev >= 0) {
                m_queue->setCurrentIndex(prev);
                return;
            }
        }
        playSibling(-1);
    } else if (name == QLatin1String("volumeSet")) {
        if (m_player) {
            m_player->setVolume(qBound(0.0, value.toDouble(), 100.0));
            showVolumeOsd();
        }
    } else if (name == QLatin1String("volumeBy")) {
        if (m_player) {
            m_player->setVolume(qBound(0.0, m_player->volume() + value.toDouble(), 100.0));
            showVolumeOsd();
        }
    } else if (name == QLatin1String("volumeUp")) {
        if (m_player) {
            m_player->setVolume(qBound(0.0, m_player->volume() + 5.0, 100.0));
            showVolumeOsd();
        }
    } else if (name == QLatin1String("volumeDown")) {
        if (m_player) {
            m_player->setVolume(qBound(0.0, m_player->volume() - 5.0, 100.0));
            showVolumeOsd();
        }
    } else if (name == QLatin1String("toggleMute")) {
        if (m_player) {
            m_player->toggleMute();
            showVolumeOsd();
        }
    } else if (name == QLatin1String("speedSet")) {
        if (m_player) {
            m_player->setSpeed(value.toDouble());
            showSpeedOsd();
        }
    } else if (name == QLatin1String("speedUp")) {
        if (m_player) {
            m_player->setSpeed(::Palune::Speed::step(m_player->speed(), +1));
            showSpeedOsd();
        }
    } else if (name == QLatin1String("speedDown")) {
        if (m_player) {
            m_player->setSpeed(::Palune::Speed::step(m_player->speed(), -1));
            showSpeedOsd();
        }
    } else if (name == QLatin1String("speedReset")) {
        if (m_player) {
            m_player->setSpeed(1.0);
            showSpeedOsd();
        }
    } else if (name == QLatin1String("speedCycle")) {
        if (m_player) {
            static const double speeds[] = {0.5, 1.0, 1.25, 1.5, 2.0, 3.0};
            int index = 1;
            for (int i = 0; i < 6; ++i) {
                if (qFuzzyCompare(m_player->speed() + 1.0, speeds[i] + 1.0)) {
                    index = (i + 1) % 6;
                    break;
                }
            }
            m_player->setSpeed(speeds[index]);
            showSpeedOsd();
        }
    } else if (name == QLatin1String("audioSet")) {
        if (m_player)
            m_player->setAudioTrack(value.toInt());
    } else if (name == QLatin1String("subtitleSet")) {
        if (m_player)
            m_player->setSubtitleTrack(value.toInt());
    } else if (name == QLatin1String("cycleAudio")) {
        if (!m_player)
            return;
        const auto result = trackcycle::cycleAudio(m_player->audioTracks());
        if (result.changed)
            m_player->setAudioTrack(result.trackId);
        if (!result.notice.isEmpty())
            emit uiActionRequested(QStringLiteral("notice"), result.notice);
    } else if (name == QLatin1String("secondarySubtitleSet")) {
        if (m_player)
            m_player->setSecondarySubtitleTrack(value.toInt());
    } else if (name == QLatin1String("cycleSecondarySubtitle")) {
        if (!m_player)
            return;
        const auto result = trackcycle::cycleSecondarySubtitle(
            m_player->subtitleTracks(), m_player->secondarySubtitleId(), primarySubtitleTrackId(m_player->subtitleTracks()));
        if (result.changed)
            m_player->setSecondarySubtitleTrack(result.trackId);
        if (!result.notice.isEmpty())
            emit uiActionRequested(QStringLiteral("notice"), result.notice);
    } else if (name == QLatin1String("toggleSecondarySubtitle")) {
        if (!m_player)
            return;
        const auto result = trackcycle::toggleSecondarySubtitle(
            m_player->subtitleTracks(), m_player->secondarySubtitleId(), primarySubtitleTrackId(m_player->subtitleTracks()));
        if (result.changed)
            m_player->setSecondarySubtitleTrack(result.trackId);
        if (!result.notice.isEmpty())
            emit uiActionRequested(QStringLiteral("notice"), result.notice);
    } else if (name == QLatin1String("cycleSubtitle")) {
        if (!m_player)
            return;
        const auto result = trackcycle::cycleSubtitle(m_player->subtitleTracks());
        if (result.changed)
            m_player->setSubtitleTrack(result.trackId);
        if (!result.notice.isEmpty())
            emit uiActionRequested(QStringLiteral("notice"), result.notice);
    } else if (name == QLatin1String("toggleSubtitle")) {
        if (!m_player)
            return;
        const auto result = trackcycle::toggleSubtitle(m_player->subtitleTracks());
        if (result.changed)
            m_player->setSubtitleTrack(result.trackId);
        if (!result.notice.isEmpty())
            emit uiActionRequested(QStringLiteral("notice"), result.notice);
    } else if (name == QLatin1String("subtitleDelayUp")) {
        if (m_player) {
            m_player->addSubtitleDelay(0.1);
            // 字幕延迟原先没有任何反馈：按十次也看不出跑了没有。这里只报结果值，不做轨。
            showOsd(QStringLiteral("action"), QStringLiteral("subtitle.svg"), QString(), QString(),
                    0.0, QStringLiteral("字幕延迟 +0.1s"));
        }
    } else if (name == QLatin1String("subtitleDelayDown")) {
        if (m_player) {
            m_player->addSubtitleDelay(-0.1);
            showOsd(QStringLiteral("action"), QStringLiteral("subtitle.svg"), QString(), QString(),
                    0.0, QStringLiteral("字幕延迟 -0.1s"));
        }
    } else if (name == QLatin1String("cycleAspect")) {
        static const QStringList order = {QStringLiteral("auto"), QStringLiteral("16:9"),
                                          QStringLiteral("4:3"), QStringLiteral("21:9"),
                                          QStringLiteral("1:1"), QStringLiteral("fill")};
        const QString current = m_player ? m_player->aspectRatio() : QStringLiteral("auto");
        const int index = order.indexOf(current);
        setAspectAndNotify(order.at((index + 1) % order.size()));
    } else if (name == QLatin1String("rotateVideo")) {
        // 顺时针 90°；value 可带角度（-90 逆时针），快捷键下发空值按顺时针走。
        if (m_player)
            m_player->rotateVideo(value.isNull() ? 90 : value.toInt());
    } else if (name == QLatin1String("toggleMirror")) {
        if (m_player)
            m_player->toggleVideoMirror();
    } else if (name == QLatin1String("resetOrientation")) {
        if (m_player)
            m_player->resetVideoOrientation();
    } else if (name == QLatin1String("setAspectRatio")) {
        const QString mode = value.toString();
        static const QStringList allowed = {QStringLiteral("auto"), QStringLiteral("16:9"),
                                            QStringLiteral("4:3"), QStringLiteral("21:9"),
                                            QStringLiteral("1:1"), QStringLiteral("fill")};
        if (allowed.contains(mode))
            setAspectAndNotify(mode);
    } else if (name == QLatin1String("setChapter")) {
        if (m_player) {
            // 进度条按到章节刻度那一刻可能已经进过拖动预览（按住不放）：先放开内核再跳章。
            m_player->endScrub();
            m_player->setChapter(value.toInt());
        }
    } else if (name == QLatin1String("screenshot")) {
        captureUserScreenshot(0);
    } else if (name == QLatin1String("burstShot")) {
        startBurstShots();
    } else if (name == QLatin1String("openUrl")) {
        emit uiActionRequested(QStringLiteral("openUrlDialog"), QVariant());
    } else if (name == QLatin1String("openPath")) {
        openPathOrUrl(value.toString());
    } else if (name == QLatin1String("pastePath")) {
        pasteFromClipboard();
    } else if (name == QLatin1String("addToQueue")) {
        appendFilesDialog();
    } else if (name == QLatin1String("clearQueue")) {
        if (m_queue)
            m_queue->clear();
    } else if (name == QLatin1String("saveQueue")) {
        saveQueueDialog();
    } else if (name == QLatin1String("loadQueue")) {
        loadQueueDialog();
    } else if (name == QLatin1String("toggleFullscreen")) {
        toggleFullscreen();
    } else if (name == QLatin1String("toggleMaximize")) {
        toggleMaximize();
    } else if (name == QLatin1String("minimizeWindow")) {
        minimizeWindow();
    } else if (name == QLatin1String("taskbarMinimize")) {
        // 走查钩子：模拟「用任务栏/系统手势最小化」，而不是点界面上的最小化按钮。
        // 两条路在 4.3.2 及以前是不同代码路径：界面按钮会 hide() 视频窗并置 m_minimized，
        // 系统手势只让覆盖窗最小化、视频窗留在桌面上。缺陷往往只出现在后一条路上。
        if (m_overlay) {
#if defined(Q_OS_WIN)
            ShowWindow(reinterpret_cast<HWND>(m_overlay->winId()), SW_MINIMIZE);
#endif
            Log::info(QStringLiteral("走查：系统最小化覆盖窗（任务栏路径）"));
        }
    } else if (name == QLatin1String("taskbarRestore")) {
        // 走查钩子：模拟「点任务栏按钮把窗口叫回来」，等价 SW_RESTORE。
        // 这条路径**不经过** WindowController::restoreForTest，4.3.2 正是死在这里。
        if (m_overlay) {
#if defined(Q_OS_WIN)
            HWND hwnd = reinterpret_cast<HWND>(m_overlay->winId());
            ShowWindow(hwnd, SW_RESTORE);
            SetForegroundWindow(hwnd);
#endif
            Log::info(QStringLiteral("走查：系统恢复覆盖窗（任务栏路径）"));
        }
    } else if (name == QLatin1String("dumpWindowState")) {
        dumpWindowState(QStringLiteral("走查"));
    } else if (name == QLatin1String("dragProbe")) {
        // 走查：用 SetWindowPos 逐步位移覆盖窗，**每一步位移返回后立即**读视频窗矩形。
        // 系统拖拽是同一个模型：一次位移消息落地之后才轮到合成，若此时视频窗还停在上一格，
        // 屏幕上就是「播放器那一半挪了、画面那一半没挪」的撕裂与缺口。
        // 这里量的是「位移返回瞬间两窗的最大错位」，与合成器无关，可以稳定复现。
#if defined(Q_OS_WIN)
        // 单窗模型：没有第二个窗口可以比对错位，「画面跟不跟手」这条读数在新模型里
        // 恒为 0（同一个窗口）。真拖拽的验收改由 tools/qa/measure_drag_single_window.ps1 取证。
        Log::info(QStringLiteral("拖窗跟手：单窗模型，无第二窗可比对（读数恒为 0）"));
#endif
    } else if (name == QLatin1String("toggleAlwaysOnTop")) {
        toggleAlwaysOnTop();
    } else if (name == QLatin1String("toggleMiniMode")) {
        toggleMiniMode();
    } else if (name == QLatin1String("windowScaleUp") || name == QLatin1String("windowScaleDown")) {
        if (m_overlay) {
            const double factor = name == QLatin1String("windowScaleUp") ? 1.25 : 0.8;
            QRect r = m_overlay->geometry();
            QSize size(qBound(480, int(r.width() * factor), 7680),
                       qBound(270, int(r.height() * factor), 4320));
            r.setSize(size);
            r.moveCenter(m_overlay->geometry().center());
            applyGeometry(r);
        }
    } else if (name == QLatin1String("toggleChrome")) {
        if (m_uiState)
            m_uiState->setChromeVisible(!m_uiState->chromeVisible());
    } else if (name == QLatin1String("themeA") || name == QLatin1String("themeC")) {
        m_themeRegistry->switchTo(name.right(1));
        CrashBreadcrumb::record(QStringLiteral("切换主题为 %1").arg(m_themeRegistry->currentTheme()));
    } else if (name == QLatin1String("cycleTheme")) {
        m_themeRegistry->cycleTheme();
        CrashBreadcrumb::record(QStringLiteral("切换主题为 %1").arg(m_themeRegistry->currentTheme()));
    } else if (name == QLatin1String("setTheme")) {
        m_themeRegistry->switchTo(value.toString());
        CrashBreadcrumb::record(QStringLiteral("切换主题为 %1").arg(m_themeRegistry->currentTheme()));
    } else if (name == QLatin1String("setWindowSize")) {
        // 截图自动化专用：布局/恢复几何都会在启动后重排一次窗口，
        // 所以"钉尺寸"必须能作为动作排在 openRecent 之后执行，
        // 否则 --ui-size 会被随后的一次几何同步盖回旧尺寸（实测恒为 660x500）。
        const QStringList parts = value.toString().split(QLatin1Char('x'));
        if (parts.size() == 2)
            setWindowSize(parts.at(0).toInt(), parts.at(1).toInt());
    } else if (name == QLatin1String("openSettings")) {
        openSettingsWindow();
    } else if (name == QLatin1String("closeSettings")) {
        closeSettingsWindow();
    } else if (name == QLatin1String("setLibraryEnabled")) {
        // 派发入口：true/1/on 开启，其余按关闭处理（与设置页开关同一函数，
        // 关的时候会顺手发 closeLibrary 把面板收回去）。
        bool enabled = false;
        if (value.metaType().id() == QMetaType::Bool) {
            enabled = value.toBool();
        } else {
            const QString text = value.toString().trimmed().toLower();
            enabled = text == QLatin1String("1") || text == QLatin1String("true")
                || text == QLatin1String("on");
        }
        setLibraryEnabled(enabled);
    } else if (name == QLatin1String("openRecent")) {
        // 带 path 的最近条目直接播放；不带 path 时打开队列面板里的「最近打开」区。
        const QString path = value.toString();
        if (!path.isEmpty())
            openRecentFile(path);
        else
            emit uiActionRequested(QStringLiteral("openQueue"), QVariant());
    } else if (name == QLatin1String("showChapterMenu")) {
        emit uiActionRequested(QStringLiteral("showTrackMenu"), QStringLiteral("chapters"));
    } else if (name == QLatin1String("addBookmark")) {
        addBookmark();
    } else if (name == QLatin1String("showBookmarks")) {
        showBookmarkMenu();
    } else if (name == QLatin1String("jumpBookmark")) {
        jumpBookmark(value.toInt());
    } else if (name == QLatin1String("removeBookmark")) {
        removeBookmark(value.toInt());
    } else if (name == QLatin1String("showAudioMenu")) {
        emit uiActionRequested(QStringLiteral("showTrackMenu"), QStringLiteral("audio"));
    } else if (name == QLatin1String("showSubtitleMenu")) {
        emit uiActionRequested(QStringLiteral("showTrackMenu"), QStringLiteral("subtitle"));
    } else if (name == QLatin1String("searchSubtitles")) {
        emit uiActionRequested(QStringLiteral("searchSubtitles"), QVariant());
    } else if (name == QLatin1String("pickSubtitleResult")) {
        // 自动化专用：选中搜索结果的第 N 条（本地直接挂载，在线先下载）。
        if (m_subtitles)
            m_subtitles->pick(value.toInt());
    } else if (name == QLatin1String("chapterPrev")) {
        jumpChapter(-1);
    } else if (name == QLatin1String("chapterNext")) {
        jumpChapter(1);
    } else if (name == QLatin1String("exit")) {
        quitApplication();
    } else {
        // 其余 UI 动作（设置、媒体库）交给 QML shell。
        emit uiActionRequested(name, value);
    }
}

void WindowController::ensureSettingsWindow()
{
    if (m_settingsWindow)
        return;
    m_settingsWindow = new SettingsWindow(this, m_themeRegistry, m_player, m_updater,
                                          m_settings, m_compactMode, m_overlay);
    // 仅交给 QObject 树管理生命周期；窗口层级由独立的顶层窗口决定，不做瞬态从属。
    static_cast<QObject *>(m_settingsWindow)->setParent(this);
}

void WindowController::openSettingsWindow()
{
    if (!m_overlay)
        return;
    ensureSettingsWindow();
    m_settingsWindow->open(m_overlay->geometry());
    applyBackdropDim(true);
    // 自动化与手工排查：直接落到指定设置页（例如 PALUNE_SETTINGS_PAGE=6 打开媒体库页）。
    const QString pageText = qEnvironmentVariable("PALUNE_SETTINGS_PAGE");
    if (!pageText.isEmpty()) {
        bool ok = false;
        const int page = pageText.toInt(&ok);
        if (ok)
            m_settingsWindow->setPage(page);
    }
}

QVariantList WindowController::settingEntries()
{
    // 命令面板的运行期来源：面板要搜设置项时向这里要，索引由设置页现算。
    // 没创建过设置窗就先建——建一次很便宜（约几十毫秒），比“第一次搜设置项搜不到”好。
    ensureSettingsWindow();
    return m_settingsWindow ? m_settingsWindow->settingEntries() : QVariantList{};
}

void WindowController::openSettingAt(const QString &key)
{
    if (!m_overlay || key.isEmpty())
        return;
    ensureSettingsWindow();
    // 先开窗再定位：切页与滚动都由设置页自己在 show 之后完成，
    // 反序会让滚动算在未布局的内容区上，滚到 0。
    m_settingsWindow->open(m_overlay->geometry());
    applyBackdropDim(true);
    const bool located = m_settingsWindow->activateSetting(key);
    // 定位失败要留痕：用户点了「进入设置项」却没跳过去，日志里必须有这一行，
    // 否则只能靠肉眼判断「是没跳」还是「跳了但滚不到」。
    // 读数取设置窗根项的 page / contentScrollY（切页同步生效，滚动在 90ms 后由设置页自己完成），
    // 用读数而不是只打「已定位」：后者只证明找到了行，不证明真的跳过去。
    QQuickItem *settingsRoot = m_settingsWindow->rootObject();
    const int jumpedPage = settingsRoot ? settingsRoot->property("page").toInt() : -1;
    const QString settingsKey = key;
    QTimer::singleShot(260, this, [this, settingsKey, jumpedPage]() {
        if (!m_settingsWindow || !m_settingsWindow->rootObject())
            return;
        Log::info(QStringLiteral("命令面板：定位设置项 %1 → 页 %2 / 滚动 %3")
                      .arg(settingsKey)
                      .arg(jumpedPage)
                      .arg(m_settingsWindow->rootObject()->property("contentScrollY").toDouble()));
    });
    Log::info(QStringLiteral("命令面板：定位设置项 %1 → %2（索引 %3 条）")
                  .arg(key, located ? QStringLiteral("已定位") : QStringLiteral("未命中"))
                  .arg(m_settingsWindow->settingEntries().size()));
}

void WindowController::closeSettingsWindow()
{
    if (!m_settingsWindow)
        return;
    m_settingsWindow->hide();
    applyBackdropDim(false);
    if (m_overlay)
        m_overlay->requestActivate();
}

void WindowController::applyBackdropDim(bool dimmed)
{
    if (m_backdropDimmed == dimmed)
        return;
    m_backdropDimmed = dimmed;
    // 视频那侧：用户设的 brightness 减一档（-22 ≈ 8–12% 观感压暗）。
    // 恢复时直接回用户值而不是「加回去」：期间用户可能在设置里改过亮度，
    // 加回去会把新值再叠一次偏移，越调越偏。
    if (m_player && m_preferences)
        m_player->setBrightness(m_preferences->videoBrightness() + (dimmed ? kBackdropDimOffset : 0));
    emit backdropDimmedChanged();
}

void WindowController::applyLoopToPlayer()
{
    if (!m_player || !m_preferences)
        return;
    const QString mode = m_preferences->loopMode();
    // 「整个队列」在队列只有一项时等价于单文件循环：这种情况下必须开 loop-file，
    // 否则唯一那个文件播完就停在结尾，用户会觉得「设了循环却没循环」。
    const bool singleFile = loopFileEnabled(mode)
        || (mode == QLatin1String("all") && (!m_queue || m_queue->count() <= 1));
    m_player->setLoopFile(singleFile);
}

void WindowController::skipTo(SkipKind kind)
{
    if (!m_player || !m_preferences)
        return;
    const bool intro = kind == SkipKind::Intro;
    const int seconds = intro ? m_preferences->introSkipSeconds()
                              : m_preferences->outroSkipSeconds();
    const auto decision = computeSkip(kind, m_player->position(), m_player->duration(), seconds);
    if (decision.ok) {
        m_player->seek(decision.target);
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("%1：%2")
                                   .arg(intro ? QStringLiteral("已跳过片头")
                                              : QStringLiteral("已跳到片尾"))
                                   .arg(clockText(decision.target)));
        return;
    }
    // 失败也要说话：循环里「按了没反应」是最难排查的一种，宁可唠叨一句原因。
    QString reason;
    if (decision.reason == QLatin1String("unknown-duration")) {
        reason = QStringLiteral("还没有总时长（直播或未加载完），跳不了");
    } else if (decision.reason == QLatin1String("unset")) {
        reason = QStringLiteral("设置 → 播放 里还没填%1秒数").arg(intro ? QStringLiteral("片头")
                                                                      : QStringLiteral("片尾"));
    } else if (decision.reason == QLatin1String("passed")) {
        reason = QStringLiteral("已经在%1之后了").arg(intro ? QStringLiteral("片头")
                                                          : QStringLiteral("片尾"));
    } else {
        reason = QStringLiteral("%1秒数设置不合理（目标点落在片头/片尾之外）")
                     .arg(intro ? QStringLiteral("片头") : QStringLiteral("片尾"));
    }
    emit uiActionRequested(QStringLiteral("notice"), reason);
}

void WindowController::scheduleMiniSnap()
{
    // 只在迷你态排队：主窗拖动走系统 Aero Snap，这里再加一层会和贴边手势互相拉扯。
    if (!m_miniMode || !m_miniSnapTimer || m_syncing)
        return;
    m_miniSnapTimer->start();
}

void WindowController::applyMiniSnap()
{
    if (!m_miniMode || !m_overlay)
        return;
    const QRect current = m_overlay->geometry();
    QScreen *screen = m_overlay->screen();
    if (!screen)
        screen = QGuiApplication::primaryScreen();
    if (!screen)
        return;
    const QRect snapped = ::Palune::PipSnap::snap(current, screen->availableGeometry());
    if (snapped == current)
        return;
    // applyGeometry 会再触发 x/yChanged：这里先停掉计时器，贴完就不再排队，
    // 否则每次吸附都会多跑一轮「位置没变」的空转。
    if (m_miniSnapTimer)
        m_miniSnapTimer->stop();
    applyGeometry(snapped);
    Log::debug(QStringLiteral("迷你窗贴边：%1,%2 → %3,%4")
                   .arg(current.x()).arg(current.y()).arg(snapped.x()).arg(snapped.y()));
}

void WindowController::toggleMiniMode()
{
    if (!m_overlay)
        return;

    if (!m_miniMode) {
        // 进迷你：先退出全屏（全屏几何不能当主窗几何用），记住主窗几何与置顶状态。
        if (m_fullscreen)
            setFullscreen(false);
        m_preMiniGeometry = m_overlay->geometry();
        m_preMiniAlwaysOnTop = m_alwaysOnTop;

        QRect target;
        if (m_settings) {
            const int x = m_settings->value(QStringLiteral("ui.miniX"), -1000000).toInt();
            const int y = m_settings->value(QStringLiteral("ui.miniY"), -1000000).toInt();
            const int w = m_settings->value(QStringLiteral("ui.miniW"), 0).toInt();
            const int h = m_settings->value(QStringLiteral("ui.miniH"), 0).toInt();
            if (x > -1000000 && y > -1000000 && w >= 240 && h >= 135)
                target = QRect(x, y, w, h);
        }
        QScreen *screen = m_overlay->screen();
        if (!screen)
            screen = QGuiApplication::primaryScreen();
        const QRect available = screen ? screen->availableGeometry() : QRect(0, 0, 1280, 720);
        if (target.isNull()) {
            // 默认 420×236（16:9 的小窗），贴屏幕右下角留 24px——与主窗位置无关，
            // 免得主窗贴边时迷你窗一半落在屏幕外。
            const int w = qMin(420, available.width());
            const int h = qMin(236, available.height());
            target = QRect(available.right() - w - 24, available.bottom() - h - 24, w, h);
        }
        // 屏幕拔掉/分辨率变化后旧坐标可能整个落在画面外：夹回可用区域。
        if (!available.contains(target.center()))
            target.moveCenter(available.center());
        target.setWidth(qBound(240, target.width(), available.width()));
        target.setHeight(qBound(135, target.height(), available.height()));

        m_miniMode = true;
        // 迷你窗必须置顶（否则「边看边干别的」这个用法不成立），退出时再还原。
        if (!m_alwaysOnTop) {
            m_alwaysOnTop = true;
            m_overlay->setFlag(Qt::WindowStaysOnTopHint, true);
            if (m_overlay->isVisible())
                m_overlay->show();
            emit alwaysOnTopChanged();
        }
        applyGeometry(target);
        enforceLayering();
        emit miniModeChanged();
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("迷你模式：Esc 或再按一次退出"));
        Log::info(QStringLiteral("进入迷你模式：%1×%2").arg(target.width()).arg(target.height()));
        return;
    }

    // 退出迷你：还原主窗几何与置顶状态，迷你几何留在 settings 里下次继续用。
    m_miniMode = false;
    if (m_miniSnapTimer)
        m_miniSnapTimer->stop();
    if (m_settings && m_overlay) {
        const QRect mini = m_overlay->geometry();
        m_settings->setValue(QStringLiteral("ui.miniX"), mini.x());
        m_settings->setValue(QStringLiteral("ui.miniY"), mini.y());
        m_settings->setValue(QStringLiteral("ui.miniW"), mini.width());
        m_settings->setValue(QStringLiteral("ui.miniH"), mini.height());
    }
    if (m_alwaysOnTop != m_preMiniAlwaysOnTop) {
        m_alwaysOnTop = m_preMiniAlwaysOnTop;
        m_overlay->setFlag(Qt::WindowStaysOnTopHint, m_alwaysOnTop);
        if (m_overlay->isVisible())
            m_overlay->show();
        emit alwaysOnTopChanged();
    }
    if (!m_preMiniGeometry.isNull())
        applyGeometry(m_preMiniGeometry);
    enforceLayering();
    emit miniModeChanged();
    Log::info(QStringLiteral("退出迷你模式"));
}

void WindowController::playSibling(int delta)
{
    if (!m_player)
        return;
    const QFileInfo current(m_player->filePath());
    if (!current.exists())
        return;
    const QDir dir(current.absolutePath());
    QFileInfoList entries = dir.entryInfoList(QDir::Files, QDir::Name);
    QStringList media;
    for (const QFileInfo &entry : entries) {
        if (isMediaFile(entry))
            media << entry.absoluteFilePath();
    }
    const int index = media.indexOf(current.absoluteFilePath());
    if (index < 0 || media.size() < 2)
        return;
    const int next = (index + delta + media.size()) % media.size();
    QVariantList urls;
    for (const QString &file : media)
        urls.append(file);
    // 同目录切换同步成队列，后续 N/P 与「自动下一集」都按这份队列走。
    m_queue->setUrls(urls, next);
    beginQueuePlayback(media.at(next));
}

void WindowController::openPath(const QString &path)
{
    if (path.isEmpty())
        return;
    openFile(path.contains(QStringLiteral("://")) ? QUrl(path) : QUrl::fromLocalFile(path));
}

void WindowController::openSequence(const QVariantList &paths, int index)
{
    QStringList list;
    list.reserve(paths.size());
    for (const QVariant &raw : paths) {
        const QString path = raw.toString();
        if (!path.isEmpty())
            list.append(path);
    }
    if (list.isEmpty())
        return;
    const int at = qBound(0, index, list.size() - 1);
    // 队列里放脱敏路径（和单条打开一致），播放器再还原成可播地址。
    QVariantList persist;
    persist.reserve(list.size());
    for (const QString &path : list)
        persist.append(m_library ? m_library->canonicalPersistUrl(path) : path);
    if (m_queue)
        m_queue->setUrls(persist, at);
    m_playingSequence = true;
    // openFile 里看到「不是从队列来的」会把队列重置成单条，这里先按住，
    // 让它保留整部剧的顺序；播完再把标志还原（后续换集由队列驱动）。
    const bool wasFromQueue = m_playingFromQueue;
    m_playingFromQueue = true;
    openPath(list.at(at));
    m_playingFromQueue = wasFromQueue;
}

void WindowController::openSeries(const QVariantList &paths, int index, const QString &title)
{
    QStringList list;
    list.reserve(paths.size());
    for (const QVariant &raw : paths) {
        const QString path = raw.toString();
        if (!path.isEmpty())
            list.append(path);
    }
    if (list.isEmpty())
        return;
    const int at = qBound(0, index, list.size() - 1);
    // 4.6.1（T-28）：媒体库队列不再锁编辑，于是「同剧再点另一集」必须走「只挪当前项」，
    // 不能整队重建——否则用户刚拖过的顺序、加进来的花絮，换个集就全被冲掉，
    // 「可编辑」就成了只在当前这一集里成立的空话。
    if (m_queue && m_queue->source() == QStringLiteral("library") && m_queue->sourceTitle() == title) {
        const QVariantList items = m_queue->items();
        for (int i = 0; i < items.size(); ++i) {
            if (items.at(i).toMap().value(QStringLiteral("path")).toString() == list.at(at)) {
                m_playingSequence = true;
                m_queue->setCurrentIndex(i);
                beginQueuePlayback(list.at(at));
                return;
            }
        }
    }
    // 队列里放脱敏路径（和单条打开一致），播放器再还原成可播地址。
    QVariantList persist;
    persist.reserve(list.size());
    for (const QString &path : list)
        persist.append(m_library ? m_library->canonicalPersistUrl(path) : path);
    if (m_queue) {
        m_queue->setUrls(persist, at);
        m_queue->setSource(QStringLiteral("library"), title);
    }
    m_playingSequence = true;
    const bool wasFromQueue = m_playingFromQueue;
    m_playingFromQueue = true;
    openPath(list.at(at));
    m_playingFromQueue = wasFromQueue;
}

void WindowController::openFile(const QUrl &url)
{
    QString path;
    if (url.isLocalFile())
        path = url.toLocalFile();
    else
        path = url.toString();
    if (path.isEmpty())
        return;
    // 队列/最近/续播只保存脱敏路径；播放器拿还原后的地址。
    const QString persistPath = m_library ? m_library->canonicalPersistUrl(path) : path;
    const QString playablePath = m_library ? m_library->resolvePlaybackUrl(path) : path;
    if (playablePath.isEmpty()) {
        emit uiActionRequested(QStringLiteral("notice"),
                               QStringLiteral("请先在设置中连接媒体服务器"));
        Log::warn(QStringLiteral("服务器媒体地址无法还原：%1").arg(persistPath));
        return;
    }
    // 切文件前先记住当前文件的进度。
    saveResumePosition();
    // 远端条目切换时补一条停止事件，服务器据此落最终位置。
    {
        const QString previous = m_player->filePath();
        if (m_library && !previous.isEmpty() && previous.contains(QStringLiteral("://")))
            m_library->reportRemoteProgress(previous, m_player->position(), true);
    }
    dismissResumeNotice();
    // 换源即退出直播态：重连次数归零，避免把上一路直播的失败算到新地址头上。
    m_liveSource = false;
    m_liveRetryAttempts = 0;
    m_pendingResume = m_settings ? m_settings->resumePosition(persistPath) : -1.0;
    if (m_library && persistPath.contains(QStringLiteral("://"))) {
        const double remote = m_library->remoteResumePosition(playablePath);
        if (remote > 3.0)
            m_pendingResume = remote;
    }
    if (m_preferences && !m_preferences->resumePlayback())
        m_pendingResume = -1.0;
    // 已经看完的条目再点开：从片头开始，不要把人扔到片尾。
    if (m_library && m_library->watched(persistPath))
        m_pendingResume = -1.0;
    if (m_pendingResume <= 3.0)
        m_pendingResume = -1.0;
    // 上次给这部片用过的字幕：这里只查，真正挂要等 fileLoaded——mpv 开新文件会把外挂字幕清掉。
    m_pendingRememberedSubtitle.clear();
    if (m_preferences && m_preferences->autoLoadSubtitles())
        m_pendingRememberedSubtitle = m_subtitleMemory.lookup(playablePath);
    if (!m_player->openFile(playablePath)) {
        Log::error(QStringLiteral("打开文件失败：%1").arg(persistPath));
        return;
    }
    m_currentPersistPath = persistPath;
    // 书签列表跟着片源走：换片必须重发一次，否则菜单里还是上一部片的书签。
    emit bookmarksChanged();
    Log::info(QStringLiteral("开始播放：%1").arg(persistPath));
    if (!m_playingFromQueue) {
        // 单条打开（拖入、最近、命令行）：退出剧集连播态，别把上一部剧的顺序
        // 当成这一条文件的后续。
        m_playingSequence = false;
        if (m_queue) {
            m_queue->setUrls(QVariantList{persistPath}, 0);
            // 单条打开：队列回到手动态。否则上一部剧留下的「只读」会粘在这条新片单上，
            // 表现为「只开了一个文件，队列却拖不动」。
            m_queue->setSource(QStringLiteral("manual"));
        }
    }
    rememberFile(persistPath);
    CrashBreadcrumb::record(QStringLiteral("打开媒体：%1").arg(persistPath));
    updateTitle();
    // 新文件按视频比例贴合窗口（非最大化/全屏时生效；设置可关）。
    scheduleFitToVideo();
}

qintptr WindowController::overlayHandle() const
{
    return m_overlay ? m_overlay->winId() : 0;
}

qintptr WindowController::videoHandle() const
{
    // 单窗之后没有独立视频窗：拿 0 的调用方必须走「单窗」分支，不能假装有个句柄。
    return 0;
}

} // namespace palune
