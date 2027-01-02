#pragma once

#include <QElapsedTimer>
#include <QLibrary>
#include <QObject>
#include <QTimer>
#include <atomic>
#include <cstdint>
#include <mutex>

struct mpv_handle;
struct mpv_render_context;
struct mpv_event;
struct mpv_event_property;
struct mpv_node;

namespace palune {

// libmpv 适配层（M0 最小实现）。
// 硬约束：libmpv 必须是动态库（运行时加载 libmpv-2.dll / libmpv.so.2），
// 禁止静态链接 libmpv/FFmpeg。加载失败时明确报错，不静默降级。
class MpvClient : public QObject
{
    Q_OBJECT
    Q_PROPERTY(double position READ position NOTIFY positionChanged)
    Q_PROPERTY(double duration READ duration NOTIFY durationChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY pausedChanged)
    Q_PROPERTY(bool fastSeekMode READ fastSeekMode NOTIFY fastSeekModeChanged)
    // 网络/大文件等缓存中：mpv 的 paused-for-cache + cache-buffering-state，界面据此给「正在缓冲」。
    Q_PROPERTY(bool cacheBuffering READ cacheBuffering NOTIFY bufferingChanged)
    Q_PROPERTY(int bufferingPercent READ bufferingPercent NOTIFY bufferingChanged)
    // 直播流：网络源且 mpv 报不出时长（或明确 seekable=no）。界面据此收起定位、显示「直播中」。
    Q_PROPERTY(bool live READ live NOTIFY liveChanged)
    Q_PROPERTY(double volume READ volume NOTIFY volumeChanged)
    Q_PROPERTY(bool muted READ muted NOTIFY mutedChanged)
    Q_PROPERTY(QString title READ title NOTIFY titleChanged)
    Q_PROPERTY(QString filePath READ filePath NOTIFY filePathChanged)
    Q_PROPERTY(bool available READ available CONSTANT)
    Q_PROPERTY(QString loadError READ loadError CONSTANT)
    Q_PROPERTY(double speed READ speed NOTIFY speedChanged)
    Q_PROPERTY(QVariantList audioTracks READ audioTracks NOTIFY tracksChanged)
    Q_PROPERTY(QVariantList subtitleTracks READ subtitleTracks NOTIFY tracksChanged)
    // 双字幕：第二条字幕轨（-1 = 未启用）与它在画面上的高度（距底部百分比）。
    Q_PROPERTY(int secondarySubtitleId READ secondarySubtitleId NOTIFY secondarySubtitleChanged)
    Q_PROPERTY(int secondarySubtitlePos READ secondarySubtitlePos NOTIFY secondarySubtitleChanged)
    Q_PROPERTY(QVariantList chapters READ chapters NOTIFY chaptersChanged)
    Q_PROPERTY(int currentChapter READ currentChapter NOTIFY positionChanged)
    Q_PROPERTY(QString backendVersion READ mpvVersion CONSTANT)
    Q_PROPERTY(QString aspectRatio READ aspectRatio WRITE setAspectRatio NOTIFY aspectRatioChanged)
    Q_PROPERTY(int startFileCount READ startFileCount NOTIFY playbackEventsChanged)
    Q_PROPERTY(int endFileCount READ endFileCount NOTIFY playbackEventsChanged)
    Q_PROPERTY(QString errorMessage READ errorMessage NOTIFY errorMessageChanged)
    // 技术信息条（设计稿 §4：字段映射 mpv 属性，无文件时统一为空，由 QML 显示 —）。
    Q_PROPERTY(QString videoCodec READ videoCodec NOTIFY videoInfoChanged)
    Q_PROPERTY(double videoFps READ videoFps NOTIFY videoInfoChanged)
    Q_PROPERTY(double videoBitrate READ videoBitrate NOTIFY videoInfoChanged)
    Q_PROPERTY(QString hwdec READ hwdec NOTIFY videoInfoChanged)
    Q_PROPERTY(QString hdrMode READ hdrMode NOTIFY videoInfoChanged)
    // A-B 循环：-1 表示该端点未设。只有两点都设了才会真正循环（mpv 语义）。
    Q_PROPERTY(double abLoopA READ abLoopA NOTIFY abLoopChanged)
    Q_PROPERTY(double abLoopB READ abLoopB NOTIFY abLoopChanged)
    // 画面方向：旋转只允许四档（0/90/180/270），镜像为左右翻转。
    // 两者都是「看片时的临时视角」，换片自动复位（见 MpvClient.cpp 的 START_FILE 分支）。
    Q_PROPERTY(int videoRotation READ videoRotation NOTIFY videoOrientationChanged)
    Q_PROPERTY(bool videoMirrored READ videoMirrored NOTIFY videoOrientationChanged)
    // 纯镜像标量属性：声明源是 specs/mpv-props.tsv 里 mode=simple 的行，由
    // tools/gen/gen_mpv_props.py 生成。加一个画面调参属性 = 表里加一行，不用再改
    // .h / .cpp 三处。带业务副作用的属性不在这里（TSV 的 manual 行是它们的账）。
    // 表里必须写清「比较方式」：double 走 qFuzzyCompare，整数/布尔走精确比较。
#include "generated/MpvProps.inc"
#define PALUNE_PROP_QL(Enum, Cap, name, type, fmt, mpvProp, cmp) \
    Q_PROPERTY(type name READ name WRITE set##Cap NOTIFY name##Changed)
    PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_QL)
#undef PALUNE_PROP_QL

public:
    explicit MpvClient(QObject *parent = nullptr);
    ~MpvClient() override;

    bool initialize();
    bool available() const { return m_available; }
    QString loadError() const { return m_loadError; }
    // wid = 0 表示「不建原生输出窗」：mpv 走 libmpv 的 VO，由调用方用
    // mpv_render_context 把画面画进自己的帧缓冲（T-74 单窗渲染管线）。
    bool setVideoWindow(qintptr wid);

    // ── 单窗渲染管线（T-74）─────────────────────────────────────────────
    // 三个入口都必须在「目标 GL 上下文当前」的线程调用：QQuickFramebufferObject 的
    // 渲染线程满足这个条件，GUI 线程不满足。
    bool ensureRenderContext(void *(*getProcAddress)(void *, const char *), QString *error);
    bool hasRenderContext() const { return m_render != nullptr; }
    bool initialized() const { return m_initialized; }
    // 把当前帧画进调用方**已经绑定**的那个帧缓冲：fbo 传它的 id，w/h 是物理像素。
    void renderFrame(int fbo, int width, int height);
#if defined(Q_OS_WIN)
    // Windows 单窗零拷贝：mpv 用调用方（Qt RHI）的 ID3D11Device 建 D3D11 渲染上下文，
    // 每帧直接把画面渲染进调用方提供的 ID3D11Texture2D（d3d11va 零拷贝，不经过 CPU）。
    bool ensureD3D11RenderContext(void *device, QString *error);
    void renderD3D11Frame(void *texture, int width, int height);
#endif
    // 无片时的舞台底色：渲染管线下没有「视频窗调色板」可刷，改成 mpv 的背景色。
    void setStageBackground(const QString &color);

    // 生成属性的读写入口（getter 就地返回缓存值，写回走 setter）
#define PALUNE_PROP_ACCESSOR(Enum, Cap, name, type, fmt, mpvProp, cmp) \
    type name() const { return m_##name; } \
    void set##Cap(type value);
    PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_ACCESSOR)
#undef PALUNE_PROP_ACCESSOR

    Q_INVOKABLE bool openFile(const QString &path);
    bool openTestPattern();
    Q_INVOKABLE QString mpvVersion();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void setPaused(bool paused);
    Q_INVOKABLE void seek(double seconds);
    // 悬停/拖动预热（T-130）：影子内核在后台精确 seek 到目标帧，不改当前播放；
    // 松手时若目标已就绪就切到影子内核继续播。
    Q_INVOKABLE void prewarmSeek(double seconds);
    // 单击进度条「按住期」解码（T-127）：按下就朝落点发一次 absolute+exact，同时把内核临时按住
    // 不漏声；松手 seek() 若落点相同只负责放声，不再重发一条精确 seek。拖动会取消它转预览。
    Q_INVOKABLE void pressSeek(double seconds);
    // 进度条拖动预览（4.9.0-beta22 / T-111）：拖动期间把画面带到指针所在的那一刻，松手仍由 seek() 落点。
    //   beginScrub() 记下按下前的位置，并把内核临时按住（不在每个预览点吐一截声音）；
    //   scrubTo()    发一次精确 seek，等 PLAYBACK_RESTART 回来再发下一个，同一时刻只排一个
    //                （连发会把上一个打回去重解，快拖时反而一帧都不出）；
    //   endScrub()   放掉临时按住，恢复按下前的播放态。
    // m_paused 只表达用户意图：拖动期的临时按住走 pause 属性但不写 m_paused，界面暂停键不跟着闪。
    Q_INVOKABLE void beginScrub();
    Q_INVOKABLE void scrubTo(double seconds);
    Q_INVOKABLE void endScrub();
    bool scrubbing() const { return m_scrubActive; }
    // 按下前的那一刻（OSD 图标判方向、松手 skip 重复 seek 用）。
    double scrubAnchor() const { return m_scrubAnchor; }
    // 拖动预览最近一次精确落到/正在落的目标（没发过返回 -1）。
    double scrubLandedTarget() const { return m_scrubLastExactTarget; }
    // 距上一次 seek（含拖动预览）过去多少毫秒；从没 seek 过返回一个极大值。
    qint64 msSinceLastSeek() const;
    // 定位耗时探针（--seek-latency-probe）用的观测值：最近一次 seek 命令发出到内核
    // 回 PLAYBACK_RESTART 的毫秒数，以及累计完成次数/渲染帧数（渲染线程原子递增）。
    qint64 lastPlaybackRestartMs() const { return m_lastPlaybackRestartMs; }
    int playbackRestartCount() const { return m_playbackRestartCount; }
    quint64 renderedFrameCount() const { return m_renderedFrameCount.load(); }
    quint64 renderedNewFrameCount() const { return m_renderedNewFrameCount.load(); }
    int audioPtsChangeCount() const { return m_audioPtsChangeCount; }
    qint64 lastAudioPtsChangeEpochMs() const { return m_lastAudioPtsChangeEpochMs; }
    // 定位耗时（T-124 / T-127）：保留预览关键帧字段供旧报告兼容，实际完成看 lastSeekExactMs。
    qint64 lastSeekKeyframeMs() const { return m_lastSeekKeyframeMs; }
    qint64 lastSeekExactMs() const { return m_lastSeekExactMs; }
    int seekCompletedCount() const { return m_seekCompletedCount; }
    bool fastSeekMode() const { return m_fastSeekMode; }
    // 暂停态下强制重绘当前帧（同位置 seek），用于失焦/最小化恢复时清除合成残留。
    Q_INVOKABLE void refreshFrame();
    Q_INVOKABLE void setVolume(double volume);
    Q_INVOKABLE void toggleMute();
    Q_INVOKABLE void stop();
    Q_INVOKABLE void setSpeed(double speed);
    // M2 快捷键：逐帧步进与字幕延迟。
Q_INVOKABLE void frameStep(bool forward);
    // A-B 循环三段式：先设起点，再设终点，最后清除。
    Q_INVOKABLE void setAbLoopPointA(double seconds);
    Q_INVOKABLE bool setAbLoopPointB(double seconds);
    Q_INVOKABLE void clearAbLoop();
    Q_INVOKABLE void addSubtitleDelay(double delta);
    // 掉帧 / 错时帧 / 音频时钟：属性读取会在 mpv 忙时阻塞 GUI 线程，改成「读之前刷一次」。
    void refreshRuntimeStats();
    Q_INVOKABLE void setAudioTrack(int id);
    // 返回 false 表示 mpv 拒绝了本次设置（自动选择会据此做有限次重试）。
    Q_INVOKABLE bool setSubtitleTrack(int id); // -1 = 关闭字幕
    // 双字幕：第二条字幕轨，-1 = 关闭。与主字幕互不影响（mpv 的 secondary-sid）。
    Q_INVOKABLE bool setSecondarySubtitleTrack(int id);
    // 第二字幕在画面上的高度：距底部百分比（越大越靠上），默认避开主字幕。
    Q_INVOKABLE void setSecondarySubtitlePos(int percentFromBottom);
    // 第二字幕独立延迟（秒，正值为推迟）：第二条轨常常是另一套译文，
    // 与主字幕不同步时只能单独校时，不能拿 sub-delay 一起推。
    Q_INVOKABLE void setSecondarySubtitleDelay(double seconds);
    // 诊断/自动化：读取 mpv 属性字符串（不存在返回空串）。
    Q_INVOKABLE QString propertyString(const QString &name) const;
    // 设置项（Preferences 调用）：均为 mpv 属性写入，可在播放中即时生效。
    void setSubtitleStyle(int fontSize, const QString &color, double outline,
                          int positionPercent, const QString &fontFamily = QString(),
                          const QString &fontWeight = QString(), const QString &background = QString(),
                          double shadowOffset = 0.0, double lineSpacing = 0.0,
                          const QString &assOverride = QStringLiteral("no"),
                          const QString &assColorCompat = QStringLiteral("basic"));
    void setSubtitleDelayAbsolute(double seconds);
    void setSubtitleAutoLoad(bool enabled);
    void setSubtitleEncoding(const QString &encoding);
    Q_INVOKABLE void addSubtitleFile(const QString &path);
    // 章节：索引按 chapter-list 顺序，跳转按章节起始时间做精确 seek。
    Q_INVOKABLE void setChapter(int index);
    // 章节归属容差（秒）：位置在章节起点前该阈值内仍算作该章，
    // 播放器的位置更新与界面/跳章共用同一口径，避免边界抖动时前后章不一致。
    static constexpr double kChapterTolerance = 0.5;
    // 纯函数版本：首章起点之前返回 -1，没有章节也返回 -1。
    static int chapterIndexAt(const QVariantList &chapters, double position);
    Q_INVOKABLE int chapterIndexAt(double position) const;
    // 画面比例：auto / 16:9 / 4:3 / 21:9 / 1:1 / fill（fill 为拉伸铺满）。
    Q_INVOKABLE void setAspectRatio(const QString &mode);
    // 画面方向：delta 为 90 的倍数（-90 = 逆时针），结果归一到 0/90/180/270。
    Q_INVOKABLE void rotateVideo(int deltaDegrees);
    Q_INVOKABLE void toggleVideoMirror();
    Q_INVOKABLE void resetVideoOrientation();
    int videoRotation() const { return m_videoRotation; }
    bool videoMirrored() const { return m_videoMirror; }
    // 截图：保存到指定目录，返回实际写出的绝对路径（失败返回空）。
    // withSubtitles=true 时把字幕与 OSD 一起截进去（默认为纯画面）。
    Q_INVOKABLE QString screenshotToDir(const QString &dir, bool withSubtitles = false);
    // 缩略图专用：异步截图，不阻塞 GUI 线程；完成后发 thumbnailCaptured(sourcePath, shotPath)。
    Q_INVOKABLE void captureThumbnailAsync(const QString &dir);
    // 截图标志的纯函数形式，便于回归测试断言（"subtitles" / "video"）。
    static QString screenshotFlag(bool withSubtitles);
    // 上一次截图失败的原因（成功时清空）。界面据此区分「目录不可写」与「取不到画面帧」，
    // 不要把所有失败都翻译成「请检查保存目录」。
    QString lastScreenshotError() const { return m_lastShotError; }
    // 无 default 标记的内嵌字幕 mpv 不会自动选中：返回应自动选中的字幕轨 id。
    // 已有选中轨时返回 0（不干预）；没有可选项也返回 0。
    static int autoSelectSubtitleId(const QVariantList &tracks);
    void setAudioDelay(double seconds);
    // 音频增益（dB），映射 mpv volume-gain，范围 [-20, 20]。
    void setAudioGain(double db);
    // 声道映射：auto / mono / stereo / 2.1 / 3.0 / 4.0 / quad / 5.0 / 5.1 / 5.1(side) /
    // 6.1 / 7.0 / 7.1 / 7.1(wide)，映射 mpv audio-channels。
    // 白名单都是实测可写项（mpv 0.42）：Atmos 高度布局 5.1.2 / 5.1.4 / 7.1.2 / 7.1.4 /
    // 9.1.6 写进去 rc=-9，本版 mpv 不认，所以列都不列。
    // 白名单之外一律回落 auto（写错布局名 mpv 会整条忽略，界面却显示已选中）。
    void setAudioChannels(const QString &channels);
    // 下混归一化：多声道压到少数声道时按功率归一（mpv audio-normalize-downmix），
    // 避免 5.1 压成立体声后电平翻倍削波；上混时不影响。
    void setAudioNormalizeDownmix(bool enabled);
    // 音频直通（SPDIF/HDMI）：开启后 AC3/E-AC3/DTS/DTS-HD/TrueHD 比特流原样交给
    // 功放/回音壁解码；关闭写 "no"，由 mpv 自己解。对模拟输出无效果。
    void setAudioSpdif(bool enabled);
    // 均衡器：off / vocal / bass / cinema / bright / custom。
    //   - 五档预设是固定曲线（一键换音色）；
    //   - custom 读 eqBands（十段增益，见 kEqBandCenters），逐段滑杆调。
    // 未知 id 等同 off。eqBands 只在 custom 下参与拼链，其余档忽略。
    void setAudioFilters(bool normalize, bool nightMode, const QString &eqPreset = QString(),
                         const QString &eqBands = QString());
    // 纯函数形式，便于回归测试断言链内容（不含 lavfi 包装）。
    // 顺序固定：均衡（音色）→ 归一化（拉平响度）→ 压缩（削峰）。
    static QString audioFilterChain(bool normalize, bool nightMode, const QString &eqPreset = QString(),
                                    const QString &eqBands = QString());
    // 均衡对应的 libavfilter 条目串（逗号分隔，不含 lavfi 包装）；off 返回空。
    static QString equalizerChain(const QString &preset, const QString &eqBands = QString());
    // 十段中心频率（Hz），与设置页滑杆一一对应：31 62 125 250 500 1k 2k 4k 8k 16k。
    static const QVector<int> &eqBandCenters();
    void setAudioDevice(const QString &device);
    QVariantList audioDevices() const;
    void setHwdecMode(const QString &mode);
    void setCacheSeconds(int seconds);
    void setToneMapping(bool enabled, int targetPeakNits);
    // HDR 直通：把 HDR 原始信号交给显示链（mpv target-colorspace-hint），
    // 不支持的显示器上 mpv 自己仍会走色调映射，所以这里只写开关、不做能力判断。
    void setHdrPassthrough(bool enabled);
    // 峰值自动计算：按画面实时亮度算峰值（mpv hdr-compute-peak），替代固定 target-peak。
    void setHdrComputePeak(bool enabled);
    void setDeinterlace(const QString &mode);
    // 视频缩放算法，映射 mpv scale（gpu-next 运行时可改）；auto 交给 mpv 默认。
    void setScaleAlgorithm(const QString &algorithm);
    // 画面裁切：四边各按视频宽高的百分比（0…40）裁掉，换成 mpv video-crop 的像素矩形。
    // 全 0 = 不裁（写空串清除）。裁切是 per-file 的，换片要在 FILE_LOADED 后重放。
    void setVideoCrop(int leftPercent, int topPercent, int rightPercent, int bottomPercent);
    // 纯函数形式：把百分比换算成 mpv 认的 "WxH+X+Y"；全 0 或尺寸未知返回空串。
    static QString videoCropSpec(int videoWidth, int videoHeight,
                                 int leftPercent, int topPercent,
                                 int rightPercent, int bottomPercent);
    // 去色带（mpv deband）：0 = 关，1/2/3 = 轻/中/强，对应迭代次数与阈值的三档固定组合。
    void setDebandStrength(int strength);
    // 画质微调：亮度/对比度/饱和度/伽马，范围 -100…100，0 为原样（mpv 同名属性）。
    void setColorAdjust(int brightness, int contrast, int saturation, int gamma);
    // 只改亮度，不动另外三项（2.2 窗口边界：设置窗打开时压暗主窗）。
    // 单独开一个入口是因为 setColorAdjust 要四项齐给，调用方还得回读对比度/饱和度/伽马，
    // 任何一项读错都会把用户的画面调色抹掉。
    void setBrightness(int brightness);
    // 输出目标色域（mpv target-prim）与传输曲线（mpv target-trc）；auto 交给 mpv 自己判断。
    void setTargetColor(const QString &prim, const QString &trc);
    // ICC：profilePath 为空 = 不手动指定；autoProfile = mpv icc-profile-auto
    // （是否读系统/显示器配置文件）。两者分开是因为 mpv 就是两个属性。
    void setIcc(const QString &profilePath, bool autoProfile);
    // 锐化：0 关 / 1 轻 / 2 中 / 3 强，落 mpv float 属性 sharpen。
    void setSharpen(int level);
    // 长时压测用：循环播放避免样本先于压测时长结束（产品默认关闭）。
    void setLoopFile(bool enabled);

    double position() const { return m_refinePinActive ? m_refinePinTarget : m_position; }
    double duration() const { return m_duration; }
    bool paused() const { return m_paused; }
    bool cacheBuffering() const { return m_cacheBuffering; }
    int bufferingPercent() const { return m_bufferingPercent; }
    bool live() const { return m_live; }
    double volume() const { return m_volume; }
    bool muted() const { return m_muted; }
    QString title() const { return m_title; }
    QString filePath() const { return m_filePath; }
    double speed() const { return m_speed; }
    double subtitleDelay() const { return m_subtitleDelay; }
    QVariantList audioTracks() const { return m_audioTracks; }
    QVariantList subtitleTracks() const { return m_subtitleTracks; }
    int secondarySubtitleId() const { return m_secondarySubtitleId; }
    int secondarySubtitlePos() const { return m_secondarySubtitlePos; }
    double secondarySubtitleDelay() const { return m_secondarySubtitleDelay; }
    QVariantList chapters() const { return m_chapters; }
    int currentChapter() const { return chapterIndexAt(m_position); }
    QString aspectRatio() const { return m_aspectRatio; }
    int startFileCount() const { return m_startFileCount; }
    int endFileCount() const { return m_endFileCount; }
    QString errorMessage() const { return m_errorMessage; }
    QString videoCodec() const { return m_videoCodec; }
    double videoFps() const { return m_videoFps; }
    double videoBitrate() const { return m_videoBitrate; }
    QString hwdec() const { return m_hwdec; }
QString hdrMode() const { return m_hdrMode; }
    double abLoopA() const { return m_abLoopA; }
    double abLoopB() const { return m_abLoopB; }
    double audioPts() const { return m_audioPts; }

    // 首屏露出后调用：把界面静默窗口收到 now+extraMs，推迟的轨表/视频信息更新随之发出。
    void releaseUiQuietWindow(int extraMs = 300);

    // M0 证据采集
    bool sampleVideoLuminance(double *mean, int *width, int *height, QString *error);
    qint64 frameDropCount() const { return m_frameDropCount; }
    int videoWidth() const { return m_videoWidth; }
    int videoHeight() const { return m_videoHeight; }
    qint64 mistimedFrameCount() const { return m_mistimedFrameCount; }
    int videoReconfigCount() const { return m_videoReconfigCount; }
    bool eofReached() const { return m_eofReached; }
    QString backendDescription() const;

signals:

    // 生成属性的通知信号
#define PALUNE_PROP_SIGNAL(Enum, Cap, name, type, fmt, mpvProp, cmp) \
    void name##Changed();
    PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_SIGNAL)
#undef PALUNE_PROP_SIGNAL
    void positionChanged();
    void durationChanged();
    void pausedChanged();
    void fastSeekModeChanged();
    void bufferingChanged();
    void liveChanged();
    void volumeChanged();
    void mutedChanged();
    void titleChanged();
    void filePathChanged();
    void speedChanged();
    void tracksChanged();
    void secondarySubtitleChanged();
    void chaptersChanged();
    void aspectRatioChanged();
    void videoOrientationChanged();
    void playbackEventsChanged();
    void fileLoaded();
    void endFile(const QString &reason);
    void errorOccurred(const QString &message);
    void errorMessageChanged();
void videoInfoChanged();
    void abLoopChanged();
    // mpv 有新帧可画（由 mpv 的渲染线程回调转投到 GUI 线程）：QML 侧的渲染项据此重绘。
    void renderFrameReady();
    void thumbnailCaptured(const QString &sourcePath, const QString &shotPath);

private slots:
    void poll();

private:
    bool loadLibrary();
    bool resolveSymbols();
    void applyOptions(qintptr wid);
    void applyCoreOptions(mpv_handle *mpv, qintptr wid, bool shadow);
    void handleEvents();
    void updatePollInterval();
    // mpv 属性一律走 observe 事件推送：核心锁被解码/视频输出占住时，GUI 线程上的
    // mpv_get_property 会一直等到锁放出来（实测单次 388ms、整段 1.7s）。
    enum ObservedProperty : uint64_t {
        ObsTimePos = 1,
        ObsDuration,
        ObsPause,
        ObsVolume,
        ObsMute,
        ObsEofReached,
        ObsSpeed,
        ObsTitle,
        ObsCacheBuffering,
        ObsBufferingPercent,
        ObsSeekable,
        ObsPartiallySeekable,
        ObsCoreIdle,
        // mpv 0.35 之后没有 TRACKS_CHANGED / TRACK_SWITCHED 事件了，改为观察这两个属性。
        ObsTrackList,
        ObsVideoParams,
        ObsAudioPts,
        // 生成的纯镜像标量：id 由 specs/mpv-props.tsv 派发（100 起），与手写项
        // 是同一个枚举类型，所以 observe() 与 switch 不需要任何 cast。
        PALUNE_MPV_SIMPLE_IDS
    };
    void setupPropertyObservers();
    void setupPropertyObserversFor(mpv_handle *mpv);
    void handlePropertyChange(uint64_t id, mpv_event_property *prop);
    // ── 影子内核（T-130 / 方案 1：双解码器预解码）──────────────────────────
    // 只在 Windows D3D11 零拷贝管线下启用；失败时静默回落单内核，不影响原有播放路径。
    bool shadowAvailable() const { return m_shadowMpv != nullptr && m_shadowRender != nullptr; }
    bool createShadowCoreD3D11(void *device);
    void destroyShadowCore();
    void loadFileOnShadow(const QString &absolute);
    void syncShadowSettings();
    void syncShadowTrackState();
    void handleShadowEvents();
    void handleShadowEvent(mpv_event *event);
    void handleShadowPropertyChange(mpv_event *event);
    void requestShadowPrewarm(double target, bool forceRetarget, bool autoPlay = false);
    void issueShadowPrewarm();
    void onShadowPrewarmReady();
    void onShadowPrewarmFailed(const QString &reason);
    bool shadowReadyAt(double target) const;
    void startShadowPreroll(double target);
    void stopShadowPreroll();
    void switchToShadowAndResume();
    void fallbackSeekOnActive(double target);
    void cancelShadowState();
    // 轨表与视频信息走 mpv_get_property_async：请求入队、结果在 GET_PROPERTY_REPLY 事件里，
    // GUI 线程永远不会因为等 mpv 核心锁而卡住。
    void parseTrackList(const mpv_node *node);
    void parseChapterList(const mpv_node *node);
    void applyVideoInfo();
    // 打开文件那 1–2 秒里，任何一次 QML 刷新都会顶到 mpv 正在建视频输出的窗口上
    // （实测 tracksChanged 一次 1.1s）。这类信号先记下来，等安静窗口过了再统一发一次。
    void scheduleUiSignal(bool tracks);
    void updateProperties();
    // 拖动预览（T-111）：发一次精确 seek 并把看门狗挂上；PLAYBACK_RESTART 回来（onScrubSeekSettled）
    // 再发最近一个待预览目标，同一时刻只让一个 seek 在飞。
    void issueScrubSeek();
    void onScrubSeekSettled();
    // 直播状态由「源是不是网络地址」「seekable」「duration」三者共同决定，任何一项变了都要重算。
    void updateLiveState();
    // 解码器 / 帧率 / 码率 / HDR 等信息不是每 5ms 都需要，按低频采样。
    void updateVideoInfo();
    void clearVideoInfo();
    void refreshTrackList();
    void refreshChapterList();
    // 取当前画面帧的原始像素（mpv screenshot-raw video）。返回 false 时 error 给出原因。
    // 这条通道不经过视频输出，vo=libmpv（渲染 API 单窗）下也能拿到帧。
    bool grabRawFrame(QByteArray *data, int *w, int *h, int *stride, QByteArray *pixFormat,
                      QString *error) const;
    // 统一的属性写入入口：失败只告警，不影响播放。
    bool setStringProperty(const char *name, const char *value);
    template <typename T>
    bool resolve(T &fn, const char *name);

    struct Api;
    struct RenderApi;
    bool ensureRenderApiLoaded(QString *error);
    // mpv 渲染上下文的更新回调（在 mpv 的渲染线程上跑，必须转投 GUI 线程）。
    static void renderUpdateThunk(void *ctx);
    static void shadowRenderUpdateThunk(void *ctx);
    static void wakeupThunk(void *ctx);
    Api *m_api = nullptr;
    RenderApi *m_renderApi = nullptr;
    mpv_render_context *m_render = nullptr;
    QLibrary *m_library = nullptr;
    mpv_handle *m_mpv = nullptr;
    QTimer m_timer;

    bool m_available = false;
    QString m_loadError;
    QString m_lastShotError;
    double m_position = 0;
    double m_duration = 0;

    // 生成属性的缓存值：由 mpv 观察事件写回，界面读的是这里
#define PALUNE_PROP_MEMBER(Enum, Cap, name, type, fmt, mpvProp, cmp) \
    type m_##name = type();
    PALUNE_MPV_SIMPLE_PROPS(PALUNE_PROP_MEMBER)
#undef PALUNE_PROP_MEMBER
    double m_volume = 100;
    bool m_paused = false;
    bool m_cacheBuffering = false;
    int m_bufferingPercent = 0;
    // 直播判定：mpv 观察到的 seekable（-1 表示还没收到），加上源是不是网络地址。
    bool m_live = false;
    int m_seekableHint = -1;
    // HLS 直播的常见形态是「可在这个窗口里拖动」：seekable=1 但 partially-seekable=1，
    // 单看 seekable 会把整个直播判成点播（2026-12-20 实测 scte35 直播窗 10 分钟）。
    int m_partiallySeekableHint = -1;
    // core-idle=true 表示 mpv 手上没有可播的东西：空态/加载失败时不能停在「直播」。
    bool m_coreIdle = true;
    // 直播时移窗口（DVR）的信号：播放中 duration 还在长。
    // 起始值在第一次拿到 duration 时记，位置走过 3 秒后开始比较，避免起播抖动误判。
    double m_liveDurationBaseline = -1.0;
    bool m_durationGrowing = false;
    bool m_muted = false;
    bool m_eofReached = false;
    QString m_title;
    QString m_filePath;
    qint64 m_frameDropCount = 0;
    qint64 m_mistimedFrameCount = 0;
    // 视频显示尺寸（video-params/dw,dh）：随 videoInfoChanged 一起更新，
    // 窗口贴合比例直接读这两个数，不再在加载瞬间做同步属性读。
    int m_videoWidth = 0;
    int m_videoHeight = 0;
    int m_videoReconfigCount = 0;
    bool m_initialized = false;
    // 单窗渲染管线（wid==0）标志：applyOptions 里定，setHwdecMode 等运行时开关按它换口径。
    bool m_singleWindowPipeline = false;
    bool m_pendingFile = false;
    double m_speed = 1.0;
    double m_subtitleDelay = 0.0;
    double m_audioPts = 0.0;
    QVariantList m_audioTracks;
    QVariantList m_subtitleTracks;
    // 双字幕：位置默认 18%（主字幕在 8% 附近，18% 刚好叠在它上方一行）。
    int m_secondarySubtitleId = -1;
    int m_secondarySubtitlePos = 18;
    double m_secondarySubtitleDelay = 0.0;
    QVariantList m_chapters;
    qint64 m_chapterCount = -1;
    QString m_aspectRatio = QStringLiteral("auto");
    int m_videoRotation = 0;
    bool m_videoMirror = false;
    // 裁切四边百分比与去色带强度：per-file 选项，换片要在 FILE_LOADED 后按记忆重放。
    int m_cropLeft = 0;
    int m_cropTop = 0;
    int m_cropRight = 0;
    int m_cropBottom = 0;
    int m_debandStrength = 0;
    // ICC 与锐化：vo 重建/换片都可能把它们清掉，这里留一份记忆供重放。
    QString m_iccProfile;
    bool m_iccAuto = true;
    int m_sharpenLevel = 0;
    qint64 m_trackCount = -1;
    // 切换音轨/字幕（或自动选中）后，轨道数不变但 selected 标记会变：
    // 在这段时间内强制重读轨表，避免缓存停在旧状态（曾导致自动选中被误判未生效）。
    qint64 m_trackRefreshUntilMs = 0;
    // 内嵌字幕自动选中：跟随「自动载入字幕」设置，每个文件最多尝试 3 次。
    bool m_autoLoadSubtitles = true;
    bool m_subtitleAutoSelectDone = false;
    int m_subtitleAutoSelectAttempts = 0;
    // 用户关闭字幕后的守护窗口：排队中的异步 sid 写入可能后到，窗口内轨表若仍有选中项就补写 no。
    qint64 m_noSubtitleUntilMs = 0;
    int m_noSubtitleRetries = 0;
    int m_startFileCount = 0;
    int m_endFileCount = 0;
    QString m_errorMessage;
    QString m_videoCodec;
    QString m_hwdec;
    QString m_hdrMode;
    double m_abLoopA = -1.0;
    double m_abLoopB = -1.0;
    QString m_pendingThumbSource;
    QString m_pendingThumbPath;
    double m_videoFps = 0.0;
    double m_videoBitrate = 0.0;
    qint64 m_lastVideoInfoMs = 0;
    // 未回齐的异步视频信息请求数（>0 表示已有一批在飞，不再重复发）。
    int m_videoInfoPending = 0;
    QStringList m_videoInfoRaw;
    // 界面信号静默窗口与合并发送（见 scheduleUiSignal）。
    qint64 m_uiQuietUntilMs = 0;
    bool m_tracksEmitPending = false;
    bool m_videoInfoEmitPending = false;
    // 响度处理：af 是 mpv 的 per-file 选项，换文件会被清掉，所以状态存在这里、
    // START_FILE / FILE_LOADED 各重写一次；m_afWritten 记住实写值，避免每次换片重复写。
    void writeAudioFilterChain();
    bool m_audioNormalize = false;
    bool m_audioNightMode = false;
    QString m_audioEq;          // 均衡预设 id，空 = 关
    QString m_audioEqBands;     // 十段增益（custom 用），"0,0,..." 形如 10 个数
    QString m_afWritten;
    QTimer *m_uiEmitTimer = nullptr;
    // ── 进度条拖动预览（T-111）──────────────────────────────────────────────
    // 状态分三层：m_scrubActive 会话开关；m_scrubSeeking 一次预览 seek 在飞；m_scrubPendingTarget
    // 指针最新位置（在飞期间只记不发）。看门狗是兜底：PLAYBACK_RESTART 没来（片尾/出错）也要能收场。
    QTimer *m_scrubWatchdog = nullptr;
    bool m_scrubActive = false;
    bool m_scrubSeeking = false;
    // 拖动开始那一刻由我们把 pause 写成了 1（否则原本就暂停着，不用动）。
    bool m_scrubPausedByUs = false;
    bool m_scrubMutedByUs = false;
    // 自己写 pause=1 产生的属性回执数：ObsPause 见到它要吞掉，不能改写 m_paused。
    int m_scrubPauseEcho = 0;
    double m_scrubAnchor = 0.0;
    double m_scrubPendingTarget = -1.0;
    double m_scrubLastExactTarget = -1.0;
    QElapsedTimer m_lastSeekTimer;
    qint64 m_lastPlaybackRestartMs = -1;
    int m_playbackRestartCount = 0;
    std::atomic<quint64> m_renderedFrameCount{0};
    std::atomic<quint64> m_renderedNewFrameCount{0};
    // ── 单击/松手定位（T-124 / T-127）────────────────────────────────────────
    // 落点只发一次 absolute+exact，并在发完后立刻把拖动期间的临时暂停交还给 mpv，
    // 不做「关键帧先亮一下、按住等精确帧」的两段式。播放在位由 time-pos 越过目标判定。
    QTimer *m_seekWatchdog = nullptr;
    bool m_seekActive = false;
    bool m_seekSawTarget = false;
    bool m_pressSeekActive = false;
    bool m_pressSeekOnShadow = false;
    double m_pressSeekTarget = -1.0;
    double m_seekTarget = -1.0;
    QElapsedTimer m_seekSequenceTimer;
    qint64 m_lastSeekKeyframeMs = -1;
    qint64 m_lastSeekExactMs = -1;
    int m_seekCompletedCount = 0;
    bool m_fastSeekMode = true;
    std::atomic<bool> m_fastFrameWait{false};
    double m_fastPendingPos = -1.0;
    bool m_fastHasPendingPos = false;
    bool m_refiningExact = false;
    bool m_refinePinActive = false;
    double m_refinePinTarget = -1.0;
    int m_audioPtsChangeCount = 0;
    qint64 m_lastAudioPtsChangeEpochMs = 0;
    bool m_seekUsedExact = false;
    // 内部步骤：取消/接管拖动预览、收束单次精确定位、内核事件回调。
    void cancelFinalSeekForScrub();
    void finishFinalSeek();
    void armKeyframeFallback(double target);
    void beginExactRefine();
    void onFinalSeekRestart();
    // ── 影子内核状态（T-130）──────────────────────────────────────────────
    // 渲染上下文可能在 GUI 线程切换（主/影子互换），渲染线程绘制时必须加锁取当前 active。
    std::mutex m_renderMutex;
    mpv_handle *m_shadowMpv = nullptr;
    mpv_render_context *m_shadowRender = nullptr;
    // 影子内核的渲染更新必须由我们自己驱动，否则 vo=libmpv 会卡在
    // 「等待首帧被取走」直到 200ms 超时才完成 seek。用一张 64x64 离屏纹理
    // 把影子帧取走，不显示到界面。
    std::atomic<bool> m_shadowFramePending{false};
    void *m_shadowDummyTexture = nullptr;
    void *m_shadowDevice = nullptr;
    int m_shadowDummyWidth = 0;
    int m_shadowDummyHeight = 0;
    std::atomic<bool> m_shadowInitScheduled{false};
    bool m_shadowLoaded = false;
    double m_shadowPos = 0.0;
    double m_shadowDuration = 0.0;
    bool m_shadowEof = false;
    bool m_shadowPrewarmActive = false;
    bool m_shadowReady = false;
    double m_shadowPrewarmTarget = -1.0;
    double m_shadowReadyTarget = -1.0;
    double m_shadowWantedTarget = -1.0;
    // 按下/拖动期的预定位：影子一边精确解到目标，一边静音起播（audio/AO 与渲染先热起来），
    // 松手切过去只做交接，不再从「暂停态」冷启动。悬停预定位仍停在目标帧等按下。
    bool m_shadowPrewarmAuto = false;
    bool m_shadowWantedAutoPlay = false;
    bool m_shadowSwitchPending = false;
    double m_shadowSwitchTarget = -1.0;
    bool m_shadowSwitchPlay = false;
    // 按下后影子已就绪：静音预滚一小段，让音频输出与渲染先跑起来，松手切过去即动。
    bool m_shadowPrerolling = false;
    bool m_shadowPrerollBlocked = false;
    double m_shadowPrerollTarget = -1.0;
    QTimer *m_shadowPrerollTimer = nullptr;
    QElapsedTimer m_shadowPrewarmTimer;
    QTimer *m_shadowWatchdog = nullptr;
    // 用户显式添加的外挂字幕：影子内核加载文件后按同顺序重放，轨道号才对得上。
    QStringList m_externalSubtitleFiles;
};

} // namespace palune
