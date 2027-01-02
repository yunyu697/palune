#pragma once

#include <QColor>
#include <QObject>
#include <QRect>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>
#include <QUrl>

class QTimer;
class QQuickItem;

#include "window/OverlayWindow.h"

#include "ui/PlayQueue.h"
#include "subtitle/SubtitleFinder.h"
#include "subtitle/SubtitleMemory.h"
#include "media/Bookmarks.h"
#include "mpv/SkipWindow.h"
#include "window/DropPaths.h"

namespace palune {

class MpvClient;
class MpvRenderItem;
class SeekThumbService;
class AbClipExporter;
class UpdateService;
class Settings;
class ThemeRegistry;
class LayoutHost;
class UiStateStore;
class CompactController;
class MediaLibraryService;
class ActionRegistry;
class SettingsWindow;
class Preferences;
class PlayQueue;
class QueueFolderWatcher;
class PlayerState;

// 双窗几何同步结果（M0 判据用）。
struct ApplyResult {
    qint64 syncMicros = 0; // 视频窗提交到 UI 窗提交的时差
    int dx = 0, dy = 0, dw = 0, dh = 0; // 两窗矩形差
    bool overlayAbove = false;
};

class WindowController : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool fullscreen READ isFullscreen NOTIFY fullscreenChanged)
    Q_PROPERTY(bool maximized READ isMaximized NOTIFY maximizedChanged)
    Q_PROPERTY(bool alwaysOnTop READ isAlwaysOnTop NOTIFY alwaysOnTopChanged)
    // 迷你模式：同一对原生窗（mpv 只有一个渲染目标，开第二个窗就得分两路 vo），
    // 换成迷你壳层 + 小窗几何 + 临时置顶，退出时把主窗几何原样放回去。
    Q_PROPERTY(bool miniMode READ isMiniMode NOTIFY miniModeChanged)
    Q_PROPERTY(int windowRadius READ windowRadius NOTIFY windowRadiusChanged)
    Q_PROPERTY(QString windowTitle READ windowTitle NOTIFY windowTitleChanged)
    Q_PROPERTY(bool ready READ ready CONSTANT)
    // 走查钩子：把启动覆盖层冻住，截图才拍得到「首帧前用户看到什么」（默认关）。
    Q_PROPERTY(bool holdStartupCover READ holdStartupCover CONSTANT)
    // 走查钩子：迷你信息条平时只在「刚进迷你 / 鼠标进窗」亮，抓图时鼠标不在窗内，
    // 不钉住就永远拍到没有信息的那一版（PALUNE_SHOT_MINI_INFO=1 常亮）。
    Q_PROPERTY(bool shotMiniInfoPeek READ shotMiniInfoPeek CONSTANT)
    // 走查钩子：把「鼠标在迷你窗内」钉成 true（PALUNE_SHOT_MINI_HOVER=1）。
    // 与上面那条不同——它不绕过悬停规则，只替换「鼠标在不在」这个输入，hideTimer 仍走真实路径，
    // 所以能拍到「悬停时信息带不淡出」那一版（CLI 没有鼠标注入，真指针进不了窗）。
    // 现在统一走 shotPin()：PALUNE_SHOT_PIN=mini-hover 与上面那条环境变量等价。
    Q_PROPERTY(bool shotMiniHoverPeek READ shotMiniHoverPeek CONSTANT)
    // 续播提示：打开文件时若真的从上次位置继续，给一条带「从头播放」出口的提示。
    // position <= 0 表示当前没有提示；文案在 C++ 里按 mm:ss 拼好，QML 只负责显示。
    Q_PROPERTY(double resumeNoticePosition READ resumeNoticePosition NOTIFY resumeNoticeChanged)
    Q_PROPERTY(QString resumeNoticeText READ resumeNoticeText NOTIFY resumeNoticeChanged)
    Q_PROPERTY(QVariantList recentFiles READ recentFiles NOTIFY recentFilesChanged)
    // 3.7 播放历史：主界面「最近播放」与设置页共用同一份开关与排除目录。
    // 只暴露一个 bool + 一个目录列表，判定本身在 Settings::historyAllowed（唯一入口）。
    Q_PROPERTY(bool historySaving READ historySaving WRITE setHistorySaving
                   NOTIFY historyChanged)
    Q_PROPERTY(QStringList historyExcludes READ historyExcludes NOTIFY historyChanged)
    // 当前这部片的书签（[{seconds, label, time}]，按时间升序）。mpv 没有书签能力，
    // 数据在 configDir/bookmarks.json，换片时重算。
    Q_PROPERTY(QVariantList bookmarks READ bookmarks NOTIFY bookmarksChanged)
    // 媒体库总开关：三套布局的入口、右键菜单、设置页签都绑这一个属性，
    // 门控只写一处——三处各写一套条件就是「A 主题修好、C 主题被盖住」的来源。
    Q_PROPERTY(bool libraryEnabled READ libraryEnabled WRITE setLibraryEnabled
                   NOTIFY libraryEnabledChanged)
    Q_PROPERTY(PlayQueue *playQueue READ playQueue CONSTANT)
    // 字幕搜索（本地 + 在线）：QML 直接调 subtitleFinder.search(...) / pick(...)。
    Q_PROPERTY(SubtitleFinder *subtitleFinder READ subtitleFinder CONSTANT)
    Q_PROPERTY(QString version READ version CONSTANT)
    // Qt 运行时版本（qVersion()）：别把应用版本当 Qt 版本显示，关于页曾经显示成 "Qt 1.0.0-RC7"。
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    // 当前平台是否有系统媒体控制（Windows SMTC）。设置页据此决定是否显示该行。
    Q_PROPERTY(bool systemMediaControlsSupported READ systemMediaControlsSupported CONSTANT)
    Q_PROPERTY(QString configDir READ configDir CONSTANT)
    Q_PROPERTY(QString crashDir READ crashDir CONSTANT)
    Q_PROPERTY(QString logFile READ logFile CONSTANT)

    // 2.2 窗口边界：设置独立窗打开时主窗压暗一档。
    // QML 只负责自己画的那部分（顶栏、控制条、面板）；视频是原生子窗，QML 压不住，
    // 那一块由 applyBackdropDim 走 mpv brightness，两处合起来才是「整窗压暗」。
    Q_PROPERTY(bool backdropDimmed READ backdropDimmed NOTIFY backdropDimmedChanged)

    // 调整提示（OSD，2.10）：QML 只读这两个属性画浮层，触发点全在动作分发里（不散落到 QML）。
    // osd 的键：kind（readout/action）、icon、value、unit、ratio、text。
    // osdSerial 每来一条 +1：同一个值连发（音量已经 100 再按 +5）也要能重新亮起并重计时。
    Q_PROPERTY(QVariantMap osd READ osd NOTIFY osdChanged)
    Q_PROPERTY(int osdSerial READ osdSerial NOTIFY osdChanged)

public:
    QVariantMap osd() const { return m_osd; }
    int osdSerial() const { return m_osdSerial; }
    // 手动收起（停留计时到点，或窗口失焦时调）。
    Q_INVOKABLE void hideOsd();

    WindowController(MpvClient *player,
                     UpdateService *updater,
                     Settings *settings,
                     MediaLibraryService *library,
                     QObject *parent = nullptr);
    ~WindowController() override;

    bool start(int width, int height);
    bool ready() const { return m_ready; }


    OverlayWindow *overlay() const { return m_overlay; }
    // 探针口径（T-129）：frameSwapped 是场景图真正提交完成的事件，与纹理渲染分开计数；
    // 首帧上屏耗时只认这个计数在松手后的变化，不拿「纹理已画」冒充「用户已看见」。
    quint64 presentedFrameCount() const { return m_presentedFrameCount; }
    qint64 lastPresentedEpochMs() const { return m_lastPresentedEpochMs; }

    // 舞台底色：无画面时跟界面明暗，有画面时黑场。切外观、开关文件都要重算。
    void updateStageColor();
    // 当前舞台底色（取值规则只有这一处）：有画面 → 黑场；无画面 → 界面底色。
    // 抓图垫底与真实窗口共用它，取证件才能拍出「浅色主题下整个窗口是浅的」。
    QColor stageColor() const;

    bool isFullscreen() const { return m_fullscreen; }
    bool isMaximized() const { return m_maximized; }
    bool backdropDimmed() const { return m_backdropDimmed; }
    bool isAlwaysOnTop() const { return m_alwaysOnTop; }
    // 当前主题的窗口圆角（逻辑像素），QML 壳层与原生窗口 Region 共用同一值。
    int windowRadius() const { return m_cornerRadius; }
    QString windowTitle() const { return m_windowTitle; }
    QVariantList recentFiles() const;
    QVariantList bookmarks() const;
    bool libraryEnabled() const;
    bool holdStartupCover() const { return qEnvironmentVariableIsSet("PALUNE_SHOT_HOLD_COVER"); }
    bool shotMiniInfoPeek() const
    {
        return qEnvironmentVariableIsSet("PALUNE_SHOT_MINI_INFO") || shotPin(QStringLiteral("mini-info"));
    }
    bool shotMiniHoverPeek() const
    {
        return qEnvironmentVariableIsSet("PALUNE_SHOT_MINI_HOVER") || shotPin(QStringLiteral("mini-hover"));
    }
    // 走查钩子（统一入口）：PALUNE_SHOT_PIN=<token>[,<token>…] 把某个「只能靠鼠标进入」的输入钉住。
    // 它只替换输入本身（鼠标在不在），不绕过由该输入驱动的规则，所以拍出来的仍是真规则的结果。
    // 注：别用它代替动作——「钉住 hovered」不能当「把面板打开」用，那是两件事。
    Q_INVOKABLE bool shotPin(const QString &token) const;
    // 队列多选/拖拽的走查钩子（4.6.1 / T-28）：这两态只能靠鼠标进，截图通道拍不到。
    // 返回逗号分隔的下标；未设置时返回空串。它只钉输入（选中了哪几行、插入线在哪），
    // 不代替动作本身——真正按下删除/松手换序仍要人点。
    Q_INVOKABLE QString shotQueueSelect() const
    {
        return qEnvironmentVariable("PALUNE_SHOT_QUEUE_SELECT");
    }
    Q_INVOKABLE QString shotQueueDrag() const
    {
        return qEnvironmentVariable("PALUNE_SHOT_QUEUE_DRAG");
    }
    // 4.2.0：光标是否落在窗口上下两条「界面带」里（顶栏/三键那条 + 底条那条）。
    // 四条 hover 判定（底热区、顶热区、底条本体、按钮）互相抢独占 hover，任何一条
    // 在某个子控件上失效都会让控制条「隐藏 → 光标落回热区 → 再亮」。这里退化成
    // 纯几何判断：只问「光标在不在窗口的这两条带内」，与谁抢到 hover 无关。
    // 参数单位与 QML 一致（逻辑像素）；窗口外一律 false。
    Q_INVOKABLE bool cursorInChromeBand(int topBand, int bottomBand) const;
    // T-106：热区拆成两条带以后，各自的隐藏计时器要问「光标还在不在我这一条」。
    // 两个函数只是给上面那个几何判断喂单边参数（另一边传 0 就等于不限），
    // 输入替换（PALUNE_SHOT_PIN=pointer-away / PALUNE_SHOT_CURSOR）仍走同一份实现，
    // 不另抄一遍——两份输入解析就是「一处钉得住、另一处照旧」的老裂缝。
    Q_INVOKABLE bool cursorInTopBand(int band) const { return cursorInChromeBand(band, 0); }
    Q_INVOKABLE bool cursorInBottomBand(int band) const { return cursorInChromeBand(0, band); }
    double resumeNoticePosition() const { return m_resumeNoticePos; }
    QString resumeNoticeText() const { return m_resumeNoticeText; }
    // 设置页开关直接写这里；落盘与后台停止都在 MediaLibraryService 内部完成。
    void setLibraryEnabled(bool enabled);
    PlayQueue *playQueue() const { return m_queue; }
    SubtitleFinder *subtitleFinder() const { return m_subtitles; }
    QString version() const;
    QString qtVersion() const;
    bool systemMediaControlsSupported() const;
    QString configDir() const;
    QString crashDir() const;
    QString logFile() const;

    ThemeRegistry *themeRegistry() const { return m_themeRegistry; }
    LayoutHost *layoutHost() const { return m_layoutHost; }
    UiStateStore *uiState() const { return m_uiState; }
    CompactController *compactMode() const { return m_compactMode; }
    ActionRegistry *actions() const { return m_actions; }
    Settings *settings() const { return m_settings; }
    Preferences *preferences() const { return m_preferences; }
    MediaLibraryService *library() const { return m_library; }

    // 布局统一动作入口（布局只发动作名，不直接调用播放器）。
    // QML 不填默认参数，按参数个数区分两个重载。
    Q_INVOKABLE void action(const QString &name);
    Q_INVOKABLE void action(const QString &name, const QVariant &value);
    // 探针用：锁屏/窗口未 exposed 时系统不回 present，主动走一次离屏抓帧逼场景图
    // 产出当前帧（同一 D3D11 渲染管线），这样首帧耗时才有可观测载体。
    Q_INVOKABLE void forceRenderProbe();
    // 调节进度的 OSD 图标（T-112）：往更早的时间走用 seek-back.svg，其余（往右 / 原地）用 seek-forward.svg。
    // 判的是「从哪儿到哪儿」而不是动作名：拖进度条松手时目标可能比原位置小，一律画前进箭头就错了。
    // 纯函数，单测直接钉；写在这里是因为 WindowController.cpp 只编进 Palune 可执行文件，不进 palune_core，单测链不到。
    static QString seekOsdIcon(double from, double to)
    {
        // 0.2s 死区：拖回原处 ±0.2s 内不算「往回」，免得手指一抖图标来回换。
        return to < from - 0.2 ? QStringLiteral("seek-back.svg")
                               : QStringLiteral("seek-forward.svg");
    }
    // 取证/自动化入口（4.9.0 T-80）：按动作 ID 确定性取焦点，并让焦点环按「键盘态」画出来。
    // PALUNE_SHOT_FOCUS 走这条——锁屏会话里没有真键盘事件，只能从写入端造这一帧。
    void focusAction(const QString &actionId);
    // 面板首次打开的耗时（点击 → Loader.onLoaded），由 QML 回写；供 --panel-timing 取证。
    Q_INVOKABLE void panelOpenMeasured(const QString &panel, int elapsedMs);
    QVariantMap panelOpenTimings() const { return m_panelOpenMs; }
    // 「设为默认播放器」：写 ProgID/RegisteredApplications 后打开系统默认应用设置，
    // 不伪造 UserChoice，最终由用户确认。
    Q_INVOKABLE void useAsDefaultPlayer();
    // 启动底色（startupCover）淡出完成。走查抓图必须等这一下，否则会拍到半透明黑幕，
    // 整张证据图蒙灰、被误读成配色问题（实测 1800ms 抓，最亮像素只有 95/255）。
    Q_INVOKABLE void markStartupFaded();
    Q_INVOKABLE void startupRevealStarted();
    // 进程启动至今的毫秒数（main() 里 mark 过）。慢启动提示要在 QML 里判断
    // 「已经等够 1.5s 了」，而 QML 自己的一次性长定时器实测不触发，只能用进程时钟。
    Q_INVOKABLE qint64 startupElapsedMs() const;
    Q_INVOKABLE void dismissResumeNotice();
    bool startupFaded() const { return m_startupFaded; }
    // 截图正在等帧（片子还没加载完）。抓图通道退出前要问这一句：等帧还挂着就退，
    // 这一次截图直接丢掉，走查会把它记成「产品不出图」。
    bool hasPendingCapture() const { return m_capturePending; }
    // 关联格式勾选：返回 {suffix, category, selected, handler} 列表；空 category 表示全部。
    Q_INVOKABLE QVariantList associationFormatRows(const QString &category = QString());
    // 只对传入的格式写「打开方式」关联；取消勾选的会撤销已写键。
    Q_INVOKABLE void setAssociationFormats(const QStringList &formats);
    Q_INVOKABLE QString defaultHandlerFor(const QString &suffix) const;
    Q_INVOKABLE void openFolderDialog();
    Q_INVOKABLE void openRecentFile(const QString &path);
    // 命令面板（4.5.0）：设置项索引来自设置页现算的那一份（SettingRow 是唯一真身），
    // 面板只消费、不另存清单。key = "页|标签"，由设置页负责解析回具体行。
    Q_INVOKABLE QVariantList settingEntries();
    Q_INVOKABLE void openSettingAt(const QString &key);
    // 清空播放历史：最近文件 + 观看历史（WatchHistory）+ resume 位置一次清干净，
    // 返回清掉的条数（两份数据里较大的那个）供回执文案用。
    // 只清一份就会出现「设置里清了、主界面还留着」这种裂缝——3.7 之前正是如此。
    Q_INVOKABLE int clearRecentFiles();
    // 只清播放封面缓存，不动历史记录本身（清完条目回落类型图标）。
    Q_INVOKABLE int clearCoverCache();
    // 播放历史开关：关掉后不再写最近文件、不再记观看进度（连带 resume 也不写）。
    bool historySaving() const;
    void setHistorySaving(bool saving);
    QStringList historyExcludes() const;
    // 选一个目录加进排除列表（递归：其下所有文件都不记录）。
    Q_INVOKABLE void addHistoryExclude();
    Q_INVOKABLE void removeHistoryExclude(const QString &dir);
    // 单条移除：只改最近列表，不删播放进度。
    Q_INVOKABLE void removeRecentFile(const QString &path);
    // 上一章/下一章：按当前播放位置找到章节后跳转。
    void jumpChapter(int delta);
    // 书签：在当前位置加一条（重复位置不加）、跳到第 N 条、删第 N 条。
    // 序号一律指 bookmarks() 的顺序（按时间升序），QML 直接拿 model.index。
    Q_INVOKABLE void addBookmark();
    Q_INVOKABLE void jumpBookmark(int index);
    Q_INVOKABLE void removeBookmark(int index);
    // 打开书签菜单（走 TrackMenu 的 bookmarks 形态），入口在右键菜单与快捷键 B。
    Q_INVOKABLE void showBookmarkMenu();
    // 播放中直接加载外挂字幕，不再要求用户跳到设置页。
    Q_INVOKABLE void openSubtitleFile();
    // 拖放统一入口：区分媒体 / 字幕 / 网络地址，目录递归展开，多文件全部入队。
    Q_INVOKABLE void handleDrop(const QVariantList &urls);
    // 粘贴路径或地址：一行一个，支持资源管理器「复制为路径」（带引号）、file:// 与网络地址。
    // 只有一条网络地址时直接替换队列并播放，其余按拖放语义处理。
    Q_INVOKABLE void openPathOrUrl(const QString &text);
    // 剪贴板 → openPathOrUrl；主窗口 Ctrl+V 走这里。
    Q_INVOKABLE void pasteFromClipboard();
    // 打开网络地址：http/https/rtsp/rtmp 等直接交给 mpv。
    Q_INVOKABLE void openUrl(const QString &url);
    // 队列相关：追加文件、保存/载入 .json 队列。
    Q_INVOKABLE void appendFilesDialog();
    Q_INVOKABLE void saveQueueDialog();
    Q_INVOKABLE void loadQueueDialog();
    // 监控播放文件夹：选目录（选中即加入监控清单，返回该路径，取消返回空串）、
    // 清空监控、手动对齐一次（返回 {enabled, added, removed, folders}）。
    Q_INVOKABLE QString pickQueueWatchFolder();
    Q_INVOKABLE QVariantMap syncQueueFolders();
    Q_INVOKABLE int queueWatchFolderCount() const;
    // 媒体库条目点击：接受本地绝对路径或已编码的 URL。
    Q_INVOKABLE void openPath(const QString &path);
    // 剧集连播（B3）：把整部剧的集按顺序放进队列并从 index 开始播。
    // 走这条路等于用户明确点了「继续第 N 集」，所以演完一集自动接下一集，
    // 不依赖「自动播放下一集」这个全局偏好（它默认关，单文件播放不该被改行为）。
    Q_INVOKABLE void openSequence(const QVariantList &paths, int index);
    // 从媒体库播一整部剧：同样的序列语义，但带上剧名，让队列能标「来自媒体库」，
    // 并在同剧换集时只挪当前项、保住用户对队列做的编辑（4.6.1 / T-28）。
    Q_INVOKABLE void openSeries(const QVariantList &paths, int index, const QString &title);
    // 无边框窗口的原生拖拽 / 边缘缩放 / 最大化：交给系统处理，保证与 Snap、多屏 DPI 一致。
    Q_INVOKABLE void startSystemMove();
    // 非控件区拖窗阈值：用系统 startDragDistance，不在 QML 里写死像素（T-102）。
    Q_INVOKABLE int startDragDistance() const;
    Q_INVOKABLE void startSystemResize(int edges);
    Q_INVOKABLE void toggleMaximize();
    Q_INVOKABLE void minimizeWindow();
    // 「始终置顶」：只抬覆盖窗，视频窗仍锁在覆盖窗下方，否则透明区会漏出桌面。
    Q_INVOKABLE void toggleAlwaysOnTop();
    // 迷你模式：进小窗 / 回正常窗。mpv 只有一个 vo 目标窗，真开第二个窗就得
    // 另起一路渲染并处理音频/字幕同步，收益不抵风险；这里换壳 + 独立几何记忆，
    // 播放不重开、字幕与音轨不动，退出时主窗几何原样恢复。
    Q_INVOKABLE void toggleMiniMode();
    bool isMiniMode() const { return m_miniMode; }
    // 布局 B 等需要给侧栏让位时，由布局下发视频区在窗口内的逻辑像素内缩。
    // 布局切换时新布局会在 onCompleted 里重新下发，A/C 下发 0 即恢复满窗。
    Q_INVOKABLE void setVideoInsets(double left, double top, double right, double bottom);
    // 把窗口钉到指定逻辑尺寸（截图取证用）：必须走 applyGeometry，只 resize 覆盖窗
    // 会与视频窗脱节，且会被原生窗约束拉回去（实测截图尺寸会变成 660x500 一类的怪值）。
    Q_INVOKABLE void setWindowSize(int width, int height);
    // 轨道可读名：QML 的轨道菜单 / 设置页都调它，保证同一字幕在三处只有一种叫法。
    Q_INVOKABLE QString trackLabel(const QVariantMap &track) const;
    // 进度条缩略图（T-113）：传整秒桶，命中缓存直接回 URL（file://），没命中排后台并回空串；
    // 生成好以后发 seekThumbReady(url, 桶)。开关与档位由 Preferences 决定，QML 不重复判。
    Q_INVOKABLE QString seekThumb(int bucketSeconds);

    ApplyResult applyGeometry(const QRect &rect);
    ApplyResult toggleFullscreenForTest();
    ApplyResult setFullscreenForTest(bool on);
    ApplyResult restoreForTest(bool minimize);

    // 设置是独立顶层窗口，不进入主窗 QML 层，避免被主窗 Region 裁剪或被视频子窗压住。
    void openSettingsWindow();
    void closeSettingsWindow();
    // 惰性创建设置窗口（不显示）；空闲预热与首次打开共用，避免重复编译 QML。
    void ensureSettingsWindow();
    SettingsWindow *settingsWindow() const { return m_settingsWindow; }

    qintptr overlayHandle() const;
    qintptr videoHandle() const;
    qint64 lastSyncMicros() const { return m_lastSyncMicros; }
    QRect normalGeometry() const { return m_normalGeometry; }
    bool isMinimized() const { return m_minimized; }

public slots:
    void setFullscreen(bool on);
    void toggleFullscreen();
    void minimize();
    void close();
    // 托盘「退出」必须绕过「关闭到托盘」。
    Q_INVOKABLE void quitApplication();
    void moveBy(double dx, double dy);
    void openFileDialog();
    void openFile(const QUrl &url);
    void restore();
    void activate();

signals:
    void fullscreenChanged();
    void maximizedChanged();
    void alwaysOnTopChanged();
    void miniModeChanged();
    void windowRadiusChanged();
    void windowTitleChanged();
    void recentFilesChanged();
    void historyChanged();
    void bookmarksChanged();
    void libraryEnabledChanged();
    void uiActionRequested(const QString &name, const QVariant &value);
    // 首帧覆盖层可淡出的时机：视频已加载/渲染或启动超时后发一次（只发一次）。
    void firstFrameReady();
    void resumeNoticeChanged();
    void backdropDimmedChanged();
    void osdChanged();
    // 从「最小化/隐藏」回到可用窗口（任务栏、托盘、Alt+Tab 都算）。
    // QML 侧据此点亮 chrome：恢复后光标通常在任务栏那侧，没有 hover 事件，
    // 只等鼠标进来会出现「窗口回来了但控制条一直不出现」的观感。
    void restoredFromMinimize();
    // 进度条缩略图已生成（T-113）：url 是缓存 jpg 的 file:// 地址，bucket 是整秒桶号。
    void seekThumbReady(const QString &url, int bucketSeconds);

private:
    // holdMs = 0 时按形态取默认停留：读数型 900（连续调节会被下一次调用续期）、动作型 1200。
    void showOsd(const QString &kind, const QString &icon, const QString &value,
                 const QString &unit, double ratio, const QString &text = QString(),
                 int holdMs = 0);
    // 三个「读当前值」的封装：触发点只写一行，比值口径（音量/倍速/进度）只在这里算一次。
    void showVolumeOsd();
    void showSpeedOsd();
    void showSeekOsd(const QString &icon, double targetPosition = -1.0);
    // 连拍（4.6.1 / T-34）：一次按出 5 张、间隔 700ms，再按一次提前收工。
    // 单拍解决「这一帧好看」，连拍解决「这一秒里哪一帧好看」——手动连点做不到稳定间隔。
    void startBurstShots();
    void takeBurstShot();
    // 用户截图：首帧还没渲染出来时 mpv 没有「当前帧」，截出来只会失败。
    // 这类失败不是坏的截图能力，所以按 150ms 一拍重试，最多等 3 秒再如实报错。
    void captureUserScreenshot(int attempt);
    void finishBurstShots();
    // 用户截图目录：走查时可被 PALUNE_SHOT_SCREENSHOT_DIR 顶掉，避免取证往家目录扔 PNG。
    QString userScreenshotDir() const;
    // A-B 片段导出（4.6.1 / T-34）：value 非空 = 走查直接落盘，空 = 弹保存框。
    void exportAbSegment(const QString &targetPath);
    // 导出器按需创建：多数会话从不导出，没必要一启动就多一个线程与 libmpv 实例。
    AbClipExporter *m_abExporter = nullptr;
    // 进度条缩略图后台（T-113）：同样按需创建，第一次 hover 进度条才起线程。
    SeekThumbService *m_seekThumbs = nullptr;
    QString m_abExportName;
    QTimer *m_burstTimer = nullptr;
    int m_burstLeft = 0;
    QStringList m_burstPaths;
    QVariantMap m_osd;
    int m_osdSerial = 0;
    QTimer *m_osdTimer = nullptr;
    bool loadQml();
    // 设置独立窗开/关时切换「主窗压暗」：QML 那侧跟着 backdropDimmed 画暗幕，
    // 视频那侧改 mpv brightness（原生子窗 QML 压不住）。恢复时回用户设定值，不做增量。
    void applyBackdropDim(bool dimmed);
    bool m_backdropDimmed = false;
    bool m_startupFaded = false;
    bool m_capturePending = false;
    bool m_revealReported = false;
    // 布局重建后按 UiStateStore 记录的动作 ID 恢复焦点（跨主题等价控件）。
    void restoreFocus();

    void updateTitle();
    // 用户拖拽/缩放原生窗口后，把视频窗同步到覆盖窗几何。
    void syncVideoToOverlay();
    // 锁死双窗分层：视频窗必须紧贴覆盖窗正下方；被系统重排后立即插回。
    void enforceLayering();
    // 给两窗应用与主题一致的圆角 Region（Windows 无边框窗默认没有圆角）。
    void applyWindowRegion();
    void showWindows();
    // 设置窗 QML 预热：必须等首屏可交互之后再跑，否则阻塞 GUI 线程把 interactive 顶到 3s+。
    void prewarmSettingsWindow();
    // 预热只在用户闲下来（≥1200ms 无输入）时动手：编译阻塞落在第一下点击上比不预热更难受。
    void tryPrewarmWhenIdle();
    qint64 m_lastInputAt = 0;
    int m_idlePrewarmTries = 0;
    bool eventFilter(QObject *watched, QEvent *event) override;
    // 焦点是否落在文本输入上：Ctrl+V 粘贴路径只在「没在输入」时接管。
    bool focusIsTextInput() const;
    void saveWindowState();
    // 走查用：把「两窗此刻的真实状态」压成一行 JSON 写进日志。
    // 最小化/恢复、拖窗这类缺陷都发生在原生窗口层，单看 QML 截图分不清
    // 「窗口没画」和「窗口被藏了/搬错了」，必须把可见性、原生矩形、内缩、chrome 分数一起留证。
    void dumpWindowState(const QString &tag);
    void rememberFile(const QString &path);
    // 3.7 缩略图：播放到稳定画面后抓一帧，缩到卡片封面尺寸存 configDir/thumbs/<sha1>.jpg。
    // 只在「这部片还没有图」时抓一次；失败就保持无图（QML 回落类型色块），
    // 不做重试——缩略图是锦上添花，不能为它反复打断播放。
    void tryCaptureThumbnail();
    void processCapturedThumbnail(const QString &sourcePath, const QString &shotPath);
    QString thumbnailPathFor(const QString &path) const;
    void playSibling(int delta);
    void saveResumePosition();
    void playQueueIndex(int index);
    void beginQueuePlayback(const QString &path);
    // 拖入的第二档（只入队、不打断当前播放）：handleDrop 决定走哪一档，
    // 这里只管「追加 + 说清楚加了几个」。
    void appendDropped(const DropExpansion &expansion, const QStringList &media,
                       const QVariantList &queueUrls);
    void setAspectAndNotify(const QString &mode);
    // 循环档位落到 mpv 的唯一入口：只有「单个文件」或「队列只剩一项」才开 loop-file。
    void applyLoopToPlayer();
    // 跳片头/片尾：判定在 mpv/SkipWindow.h，这里只负责 seek 与提示文案。
    void skipTo(SkipKind kind);
    // 打开文件后按 video-params 的 DAR 贴合窗口高度（宽度不变）。
    void scheduleFitToVideo();
    void tryFitToVideo();
    // 上次给这部片用过的字幕，在 fileLoaded 之后挂回去（mpv 开新文件会清掉外挂字幕）。
    void attachRememberedSubtitle();
    // 把「当前片源 → 这条字幕」记下来并落盘。
    void rememberSubtitle(const QString &subtitlePath);
    // 书签归属的媒体键：优先用持久化路径（远端地址已脱敏），否则用播放器当前地址。
    QString currentMediaKey() const;

    MpvClient *m_player = nullptr;
    // 播放状态的唯一界面出口（T-32 第二面）：QML 读 `playerState`，不直接读内核属性。
    PlayerState *m_playerState = nullptr;
    UpdateService *m_updater = nullptr;
    Settings *m_settings = nullptr;
    MediaLibraryService *m_library = nullptr;
    ThemeRegistry *m_themeRegistry = nullptr;
    LayoutHost *m_layoutHost = nullptr;
    UiStateStore *m_uiState = nullptr;
    CompactController *m_compactMode = nullptr;
    ActionRegistry *m_actions = nullptr;
    Preferences *m_preferences = nullptr;
    PlayQueue *m_queue = nullptr;
    // 监控播放文件夹（queue.watchFolders）：新文件入队、失效条目移除。
    QueueFolderWatcher *m_queueWatcher = nullptr;
    SubtitleFinder *m_subtitles = nullptr;
    // 「这部片上次用过的字幕」记忆（configDir/subtitle-bindings.json）。
    SubtitleMemory m_subtitleMemory;
    // 「这部片的时间点书签」（configDir/bookmarks.json）。
    Bookmarks m_bookmarks;
    QString m_pendingRememberedSubtitle;
    bool m_playingFromQueue = false;
    // 当前播放是不是一串剧集（openSequence 进入）：结束一集即接下一集。
    bool m_playingSequence = false;
    // 直播断流重连：进过直播态才重连，最多两次，换源即清零。
    bool m_liveSource = false;
    int m_liveRetryAttempts = 0;

    OverlayWindow *m_overlay = nullptr;
    // 单窗渲染管线的视频渲染项（挂在 QML 的 videoHost 宿主上，所有权交给场景图）。
    QQuickItem *m_renderItem = nullptr;
    SettingsWindow *m_settingsWindow = nullptr;
    bool m_ready = false;
    // 首帧只打点一次（frameSwapped 每帧都会来）。
    bool m_firstFrameReported = false;
    quint64 m_presentedFrameCount = 0;
    qint64 m_lastPresentedEpochMs = 0;
    QVariantMap m_panelOpenMs;
    // 「贴合视频比例」的延迟重试状态（mpv 的 video-params 在文件加载后才可用）。
    bool m_fitVideoPending = false;
    int m_fitVideoTries = 0;
    // 尺寸被显式钉住（--ui-size / setWindowSize 动作）。贴合比例是异步重试，
    // 与钉尺寸谁先到不确定：不挡住它，同一条命令两次会拍出不同高度的图。
    bool m_sizePinned = false;
    // 首帧覆盖层是否已允许淡出（只触发一次）。
    bool m_startupCoverDone = false;
    // 系统窗框不再画边框线（见 SystemChrome.h「关键约束二」），这里不保留主题边框色。
    double m_pendingResume = -1.0;
    double m_resumeNoticePos = -1.0;
    QString m_resumeNoticeText;
    qint64 m_lastResumeSaveMs = 0;
    // 缩略图：已经尝试过抓帧的媒体键（同一部片只试一次，含失败）。
    QString m_thumbTriedKey;
    qint64 m_lastRemoteReportMs = 0;
    bool m_fullscreen = false;
    // 当前媒体的「可持久化路径」：远端 URL 已脱敏，播放器实际拿到的地址可能带 token。
    QString m_currentPersistPath;
    bool m_minimized = false;
    bool m_maximized = false;
    bool m_alwaysOnTop = false;
    // 迷你模式：进之前的几何/置顶状态要原样存着；迷你几何单独记一份。
    bool m_miniMode = false;
    bool m_preMiniAlwaysOnTop = false;
    QRect m_preMiniGeometry;
    // 迷你态贴角吸附（4.6.1 / T-35）：系统拖动期间没有「松手」事件，用停手去抖判定。
    QTimer *m_miniSnapTimer = nullptr;
    void scheduleMiniSnap();
    void applyMiniSnap();
    bool m_syncing = false;
    bool m_forceQuit = false;
    int m_cornerRadius = 14;
    // 视频区相对覆盖窗的内缩（逻辑像素）；0 表示视频铺满整窗（A/C 与全屏）。
    double m_insetLeft = 0.0;
    double m_insetTop = 0.0;
    double m_insetRight = 0.0;
    double m_insetBottom = 0.0;
    // 迷你模式下内缩一律按 0 生效：B 的检查器在迷你窗里是隐藏的，
    // 若继续让视频窗按 344px 内缩，420 宽的迷你窗会只剩一条竖条画面。
    // 请求值仍保留，退出迷你后 applyGeometry 重新用真实值。
    double insetLeft() const { return m_miniMode ? 0.0 : m_insetLeft; }
    double insetTop() const { return m_miniMode ? 0.0 : m_insetTop; }
    double insetRight() const { return m_miniMode ? 0.0 : m_insetRight; }
    double insetBottom() const { return m_miniMode ? 0.0 : m_insetBottom; }
    // 析构期标志：QML 的 Component.onDestruction 会在覆盖窗销毁途中回调 setVideoInsets，
    // 此时覆盖窗/视频窗已进入 Qt 的拆解流程，再对齐几何会踩到半销毁对象（实测 SIGABRT）。
    // 析构一开始置位，任何来自 QML 的回调直接丢弃。
    bool m_tearingDown = false;
    QRect m_normalGeometry;
    QRect m_restoreGeometry;
    QString m_windowTitle = QStringLiteral("Palune");
    qint64 m_lastSyncMicros = 0;
    // 双窗分层巡检（兜底系统消息覆盖不到的路径，如无激活变更的置顶遮挡、
    // 休眠唤醒后的合成层重建）。仅在窗口可见且未最小化时运行。
    QTimer *m_layerWatchdog = nullptr;
    // 系统移动/缩放循环期间置位（WM_ENTERSIZEMOVE..WM_EXITSIZEMOVE）。
    // 循环里两窗的位移由原生 WM_WINDOWPOSCHANGING 同步搬，不再走 Qt 的几何信号，
    // 否则一次循环会拖出十几次重复计算，还会和原生那次互相踩。
    bool m_inSizeMove = false;
    // 原生子类是否已挂上（同一窗口只挂一次，取消时用同一个 id）。
    bool m_overlaySubclassed = false;
    // 把覆盖窗的原生矩形（物理像素）直接推给视频窗：位移期间唯一的口径。

    // 最小化/恢复的唯一状态入口：两窗可见性、几何、层序、补帧都在这里收口。
    void applyMinimizedState(bool minimized);
#if defined(Q_OS_WIN)
    // 覆盖窗的原生子类：位移/缩放循环里把视频窗同步搬走（4.3.3）。
    static LRESULT CALLBACK overlayNativeProc(HWND hwnd, UINT msg, WPARAM wParam,
                                              LPARAM lParam, UINT_PTR id, DWORD_PTR ref);
#endif
};

} // namespace palune
