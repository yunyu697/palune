#pragma once

#include <QJsonArray>
#include <QJsonObject>
#include <QElapsedTimer>
#include <QObject>
#include <QSize>
#include <QString>

#include <functional>

class QSystemTrayIcon;

namespace palune {

class Settings;
class MediaLibraryService;
class MpvClient;
class SystemMediaControls;
class UpdateService;
class WindowController;

class AppController : public QObject
{
    Q_OBJECT
public:
    struct Options {
        QString openPath;
        bool selftest = false;
        QString videoPath;
        QString reportPath;
        QString shotDir;
        QString updateUrl;
        QString downloadDir;
        QString e2eMode;          // downloadonly | full
        bool updateCheckOnly = false;
        bool restarted = false;
        QString restartMarker;
        bool hiddenDesktop = false;

        // M1 证据采集
        bool m1Smoke = false;        // --m1-smoke
        bool m1Perf = false;         // --m1-perf
        bool m1ThemeSwitch = false;  // --m1-theme-switch
        bool m1Soak = false;         // --m1-soak：长时播放 RSS 漂移
        QString mediaPath;           // --media：目录或单文件
        int switchCount = 10;
        int soakMinutes = 60;

        // M2 证据采集
        bool m2StateSwitch = false;  // --m2-stateswitch：50 次跨主题状态保持
        bool m2Compact = false;      // --m2-compact：断点/滞回/防抖
        bool m2ConfigCheck = false;  // --m2-config-check：配置回退（子进程场景用）
        bool m2Actions = false;      // --m2-actions：47 动作绑定/焦点/键盘用例
        bool m2UiPerf = false;       // --m2-ui-perf：控制层显隐时延与 4K60 帧时间
        bool m2Window = false;       // --m2-window：窗口行为 20 项清单
        bool resumeProbe = false;    // --resume-probe：打开文件后续播并报告位置
        bool shotMatrix = false;     // --shot-matrix：3 主题 × 12 界面截图
        int stateSwitchCount = 50;
        QSize shotSize;              // --shot-size：非迷你界面逻辑尺寸（默认 1440x900）
        QString backdropPath;        // --shot-backdrop：截图静态背景
        // 真实窗口自动化（实机截图/缺陷复核用）：在正常启动后切换主题、打开面板并抓取真实窗口内容。
        QString uiTheme;             // --ui-theme：A | B | C
        QString uiPanel;             // --ui-panel：settings | library
        QString uiCapture;           // --ui-capture：真实窗口 QQuickWindow::grabWindow 落盘路径
        QString uiScreenCapture;     // --ui-screen-capture：整屏 QScreen::grabWindow(0) 落盘路径（看 DWM 圆角/边框/层级）
        QString uiActions;           // --ui-actions：逗号分隔的窗口动作序列（toggleMaximize/toggleFullscreen 等）
        QSize uiSize;                // --ui-size：抓图前把真实窗口固定为 宽x高（缺省沿用上次记忆的尺寸，会导致截图忽大忽小）
        bool panelTiming = false;    // --panel-timing：测设置/媒体库/队列首次打开耗时
        bool libraryGateProbe = false; // --library-gate-probe：面板开着时关库 → 面板收起、焦点回窗（MAINPATH §2.5 第 4 条）
        QString seekPreviewShot;     // --seek-preview-shot：离屏渲染进度条拖动气泡并落盘
        // --seek-scrub-probe：离屏跑一遍「拖动→松手→播放器到位」，逐帧记下进度条
        // 显示的比例与时间，验证松手不弹回旧位置（T-103）。
        QString seekScrubProbe;
        // --seek-latency-probe：真实窗口里打开 --video，量点击落点后
        // 命令→PLAYBACK_RESTART→时间戳/首帧的端到端耗时（4K 定位性能基线）。
        QString seekLatencyProbe;
        // --queue-dock-probe：在真实壳层上跑一遍「开关关→钉右缘→点开→移开→钉右缘→关」，
        // 逐步记下面板在不在、开关在哪一档，验证 T-105 的显隐规则。
        QString queueDockProbe;
        // --chrome-band-probe：逐条钉住顶带/底带热区，量「指针在哪条带只亮哪条」，
        // 并量右缘热区是否让开了这两条带（T-106 的独立唤醒与优先级）。
        QString chromeBandProbe;
        bool qmlCheck = false;       // --qml-check：加载 qrc 里全部 QML，有编译错误即失败
        bool p0Probe = false;        // --p0-probe：用真实 libmpv 验证章节/比例/字幕样式/截图
        // --media-controls-probe（旧名 --smtc-probe 仍可用）：验证系统媒体控制整条链。
        // Windows=SMTC、macOS=Now Playing、Linux=MPRIS2，同一份断言。
        bool mediaControlsProbe = false;
        // 播放质量逐秒采样：解码器/HDR/像素格式/掉帧/音画偏差/RSS。
        bool pqProbe = false;        // --pq-probe
        int pqSeconds = 20;          // --pq-seconds
        QString pqShotDir;           // --pq-shot：探针结束时截图到该目录
        bool pqShotSubtitles = false; // --pq-shot-subtitles：截图包含字幕
    };

    AppController(const Options &options, Settings *settings, QObject *parent = nullptr);
    ~AppController() override;

    void start();

    // 第二实例转发来的打开请求：本地路径或网络 URL。窗口未就绪时忽略（主实例会先完成启动）。
    void openExternal(const QString &payload);

private:
    void startNormal();
    void runShots();
    void finishWithCode(int code);
    // 抓图通道退出前等「截图还在等帧」落定（waitedMs 记已等毫秒，上限 20s）。
    void quitWhenCapturesSettle(int waitedMs);
    void runUpdateCheckOnly();
    void runUpdateE2E();
    void writeRestartMarker();
    void writeReport(const QJsonObject &report);
    void writeJsonReport(const QJsonObject &report, const QString &path);
    static QString hashFile(const QString &path);

    void runM1Smoke();
    void runM1Perf();
    // --panel-timing：依次首次打开设置/媒体库/队列，记录点击到 Loader.onLoaded 的耗时。
    void runPanelTiming();
    // --library-gate-probe：开库→开面板→关库，断言面板收起、开关落盘、焦点回播放器
    // （MAINPATH-1.0 §2.5 第 4 条，以前只能真人点）。
    void runLibraryGateProbe();
    // --seek-preview-shot：离屏渲染 SeekBar 的拖动预览气泡，验证位置与清晰度。
    void runSeekPreviewShot();
    // --seek-scrub-probe：离屏驱动 SeekBar 走一遍松手→到位，逐帧落 JSON 读数。
    void runSeekScrubProbe();
    // --seek-latency-probe：真实窗口里量点击定位的端到端耗时，落 JSON。
    void runSeekLatencyProbe();
    // --queue-dock-probe：真实壳层上跑「开关关→钉右缘→点开→移开→钉右缘→关」，落 JSON 读数。
    void runQueueDockProbe();
    // --chrome-band-probe：钉顶带/底带热区各一遍，断言「只亮对应对」，并量右缘热区让开的区段。
    void runChromeBandProbe();
    void runM1ThemeSwitch();
    void runM1Soak();
    void runM2StateSwitch();
    void runM2Compact();
    void runM2ConfigCheck();
    void runM2Actions();
    void runM2UiPerf();
    void runM2Window();
    void runShotMatrix();
    // 启动期自检：逐个加载 qrc 里的 QML 文件，把“写错属性名导致整个窗口起不来”
    // 这类问题挡在出包之前（安装器与 CI 都会调用）。
    void runQmlCheck();
    // P0 行为探针：真实 libmpv 下读取 chapter-list、写 video-aspect-override、
    // 写字幕样式属性、调 screenshot-to-file，逐项回读并落证据 JSON。
    void runP0Probe();
    // 播放质量探针：逐秒采样解码/HDR/像素格式/掉帧/音画偏差/RSS。
    void runPqProbe();
    // S1–S6 设置项端到端探针：走真实 Preferences → mpv → settings.toml，输出证据 JSON。
    void runPreferencesProbe(const QString &path);
    // 系统媒体控制（Windows SMTC / macOS Now Playing / Linux MPRIS2）：
    // 建立会话、跟随播放状态、把系统按钮转成动作。
    void setupSystemMediaControls();
    void syncSystemMedia();
    // --media-controls-probe：会话建立、元数据/状态/时间轴回读（本进程视角 + 系统侧视角）、
    // 按钮路径真打到播放器、关开关后会话消失、重新打开后恢复。
    void runMediaControlsProbe();
    QStringList collectMedia() const;
    bool waitFor(const std::function<bool()> &predicate, int timeoutMs);
    void sleepMs(int ms);

    Options m_options;
    Settings *m_settings = nullptr;
    MediaLibraryService *m_library = nullptr;
    MpvClient *m_player = nullptr;
    UpdateService *m_updater = nullptr;
    SystemMediaControls *m_systemMedia = nullptr;
    WindowController *m_windows = nullptr;
    QSystemTrayIcon *m_tray = nullptr;
    QJsonArray m_transitions;
    QString m_reportedState;
    bool m_reportWritten = false;
    QString m_lastPlaybackError;
    double m_windowReadyMs = -1.0;
    // 系统媒体控制的时间轴推送节流（系统浮层不需要 4Hz 的进度）。
    QElapsedTimer m_smcPositionClock;
};

} // namespace palune
