#pragma once

#include <QObject>
#include <QHash>
#include <QString>
#include <QJsonArray>
#include <QVariantList>
#include <QVariantMap>

namespace palune {

class Settings;
class MpvClient;
class CompactController;
class ActionRegistry;
class UpdateService;

// 设置项的唯一入口（S1–S6 整组补齐）。
// 约定：
// - 每个属性对应 settings.toml 的一个键；读取时带默认值，写入后立即原子落盘；
// - 「生效时机」写在属性注释上：即时 = 立刻作用到 mpv/窗口；重启 = 下次启动读取；
// - 所有属性共用 preferencesChanged 信号，QML 绑定在任一项变化后整体重算。
class Preferences : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int compactBreakpoint READ compactBreakpoint WRITE setCompactBreakpoint
                   NOTIFY preferencesChanged)
    Q_PROPERTY(bool restoreLastSession READ restoreLastSession WRITE setRestoreLastSession
                   NOTIFY preferencesChanged)
    Q_PROPERTY(bool autoPlay READ autoPlay WRITE setAutoPlay NOTIFY preferencesChanged)
    Q_PROPERTY(bool startupShowLibrary READ startupShowLibrary WRITE setStartupShowLibrary NOTIFY preferencesChanged)
    Q_PROPERTY(bool startMaximized READ startMaximized WRITE setStartMaximized
                   NOTIFY preferencesChanged)
    Q_PROPERTY(bool closeToTray READ closeToTray WRITE setCloseToTray NOTIFY preferencesChanged)
    Q_PROPERTY(bool minimizeToTray READ minimizeToTray WRITE setMinimizeToTray
                   NOTIFY preferencesChanged)
    Q_PROPERTY(bool confirmExit READ confirmExit WRITE setConfirmExit NOTIFY preferencesChanged)
    Q_PROPERTY(QString logLevel READ logLevel WRITE setLogLevel NOTIFY preferencesChanged)

    Q_PROPERTY(QString hwdecMode READ hwdecMode WRITE setHwdecMode NOTIFY preferencesChanged)
    Q_PROPERTY(int cacheSeconds READ cacheSeconds WRITE setCacheSeconds NOTIFY preferencesChanged)
    Q_PROPERTY(bool toneMapping READ toneMapping WRITE setToneMapping NOTIFY preferencesChanged)
    Q_PROPERTY(int targetPeakNits READ targetPeakNits WRITE setTargetPeakNits
                   NOTIFY preferencesChanged)
    Q_PROPERTY(bool hdrPassthrough READ hdrPassthrough WRITE setHdrPassthrough
                   NOTIFY preferencesChanged)
    Q_PROPERTY(bool hdrComputePeak READ hdrComputePeak WRITE setHdrComputePeak
                   NOTIFY preferencesChanged)
    Q_PROPERTY(QString deinterlace READ deinterlace WRITE setDeinterlace NOTIFY preferencesChanged)
    Q_PROPERTY(QString scaleAlgorithm READ scaleAlgorithm WRITE setScaleAlgorithm
                   NOTIFY preferencesChanged)
    // 画面裁切：四边各按视频宽高的百分比裁掉（0…40），全 0 = 不裁。
    // 裁切是 mpv 的 per-file 选项，换片后由 MpvClient 按这组记忆重放。
    Q_PROPERTY(int cropLeft READ cropLeft WRITE setCropLeft NOTIFY preferencesChanged)
    Q_PROPERTY(int cropTop READ cropTop WRITE setCropTop NOTIFY preferencesChanged)
    Q_PROPERTY(int cropRight READ cropRight WRITE setCropRight NOTIFY preferencesChanged)
    Q_PROPERTY(int cropBottom READ cropBottom WRITE setCropBottom NOTIFY preferencesChanged)
    // 去色带强度：0 关 / 1 轻 / 2 中 / 3 强（mpv deband 的迭代次数与阈值三档固定组合）。
    Q_PROPERTY(int debandStrength READ debandStrength WRITE setDebandStrength
                   NOTIFY preferencesChanged)
    // 画质微调：亮度 / 对比度 / 饱和度 / 伽马，范围 -100…100，0 为原样（mpv 同名属性）。
    Q_PROPERTY(int videoBrightness READ videoBrightness WRITE setVideoBrightness
                   NOTIFY preferencesChanged)
    Q_PROPERTY(int videoContrast READ videoContrast WRITE setVideoContrast
                   NOTIFY preferencesChanged)
    Q_PROPERTY(int videoSaturation READ videoSaturation WRITE setVideoSaturation
                   NOTIFY preferencesChanged)
    Q_PROPERTY(int videoGamma READ videoGamma WRITE setVideoGamma NOTIFY preferencesChanged)
    // 输出目标色域（target-prim）与传输曲线（target-trc）：auto 交给 mpv 判断。
    Q_PROPERTY(QString targetPrim READ targetPrim WRITE setTargetPrim NOTIFY preferencesChanged)
    Q_PROPERTY(QString targetTrc READ targetTrc WRITE setTargetTrc NOTIFY preferencesChanged)
    // ICC 配置：路径为空 = 用显示器自带 profile（不指定文件）。
    // mpv 侧拆成两个属性：icc-profile（路径）+ icc-profile-auto（是否读系统配置文件），
    // 这里保持同一个形态，免得界面要理解 mpv 的两层语义。
    Q_PROPERTY(QString iccProfile READ iccProfile WRITE setIccProfile NOTIFY preferencesChanged)
    Q_PROPERTY(bool iccAuto READ iccAuto WRITE setIccAuto NOTIFY preferencesChanged)
    // 锐化档位：0 关 / 1 轻 / 2 中 / 3 强，落 mpv sharpen（0 / 0.3 / 0.6 / 1.0）。
    Q_PROPERTY(int sharpenLevel READ sharpenLevel WRITE setSharpenLevel
                   NOTIFY preferencesChanged)
    Q_PROPERTY(bool resumePlayback READ resumePlayback WRITE setResumePlayback
                   NOTIFY preferencesChanged)
    Q_PROPERTY(bool autoNext READ autoNext WRITE setAutoNext NOTIFY preferencesChanged)
    // 循环档位：off / one / all（见 mpv/LoopMode.h）。one 写 mpv loop-file，
    // all 由 WindowController 在 end-file 时回到队列首项。即时生效并落盘。
    Q_PROPERTY(QString loopMode READ loopMode WRITE setLoopMode NOTIFY preferencesChanged)
    // 拖入语义（4.6.1）：play = 拖进来就播（队列就地替换）；append = 只入队、不打断当前播放。
    // 拖动时按住 Shift 取相反的一档——这是两边都顺手的最小约定，不另设第二种修饰键。
    Q_PROPERTY(QString dropAction READ dropAction WRITE setDropAction NOTIFY preferencesChanged)
    // 跳片头 / 片尾的秒数：0 = 不做（手动入口会给「没设时长」的提示）。即时生效。
    Q_PROPERTY(int introSkipSeconds READ introSkipSeconds WRITE setIntroSkipSeconds
                   NOTIFY preferencesChanged)
    Q_PROPERTY(int outroSkipSeconds READ outroSkipSeconds WRITE setOutroSkipSeconds
                   NOTIFY preferencesChanged)
    // 打开文件时按视频宽高比贴合窗口高度（宽度不变）；默认开。
    Q_PROPERTY(bool fitWindowToVideo READ fitWindowToVideo WRITE setFitWindowToVideo
                   NOTIFY preferencesChanged)

    Q_PROPERTY(int subtitleFontSize READ subtitleFontSize WRITE setSubtitleFontSize
                   NOTIFY preferencesChanged)
    Q_PROPERTY(QString subtitleColor READ subtitleColor WRITE setSubtitleColor
                   NOTIFY preferencesChanged)
    Q_PROPERTY(double subtitleOutline READ subtitleOutline WRITE setSubtitleOutline
                   NOTIFY preferencesChanged)
    Q_PROPERTY(double subtitleDelay READ subtitleDelay WRITE setSubtitleDelay
                   NOTIFY preferencesChanged)
    Q_PROPERTY(int subtitlePosition READ subtitlePosition WRITE setSubtitlePosition
                   NOTIFY preferencesChanged)
    // 双字幕：第二条字幕距底部的百分比（越大越靠上），设置页可调，播放中即时生效。
    Q_PROPERTY(int secondarySubtitlePos READ secondarySubtitlePos WRITE setSecondarySubtitlePos
                   NOTIFY preferencesChanged)
    // 双字幕：第二字幕独立延迟（秒）。第二条轨常是另一套译文/听障轨，与主字幕常常不同步，
    // 只能单独校时（mpv 的 secondary-sub-delay），不能拿主字幕的 delay 一起推。
    Q_PROPERTY(double secondarySubtitleDelay READ secondarySubtitleDelay
                   WRITE setSecondarySubtitleDelay NOTIFY preferencesChanged)
    Q_PROPERTY(bool autoLoadSubtitles READ autoLoadSubtitles WRITE setAutoLoadSubtitles
                   NOTIFY preferencesChanged)
    Q_PROPERTY(QString subtitleEncoding READ subtitleEncoding WRITE setSubtitleEncoding
                   NOTIFY preferencesChanged)
    // 在线字幕源（OpenSubtitles）的 API Key。为空时只搜本地字幕，界面明说「没配 key」，
    // 不用匿名接口——匿名只放行英文查询，中文一律 403，装作能用更糟。
    Q_PROPERTY(QString openSubtitleApiKey READ openSubtitleApiKey WRITE setOpenSubtitleApiKey
                   NOTIFY preferencesChanged)
    Q_PROPERTY(QString subtitleFontFamily READ subtitleFontFamily WRITE setSubtitleFontFamily
                   NOTIFY preferencesChanged)
    Q_PROPERTY(QString subtitleWeight READ subtitleWeight WRITE setSubtitleWeight
                   NOTIFY preferencesChanged)
    Q_PROPERTY(QString subtitleBackground READ subtitleBackground WRITE setSubtitleBackground
                   NOTIFY preferencesChanged)
    Q_PROPERTY(double subtitleShadow READ subtitleShadow WRITE setSubtitleShadow
                   NOTIFY preferencesChanged)
    Q_PROPERTY(double subtitleSpacing READ subtitleSpacing WRITE setSubtitleSpacing
                   NOTIFY preferencesChanged)
    // ASS/SSA 内嵌样式与上面这套「字幕样式」谁说了算（对应 mpv 的 sub-ass-override）。
    // no=跟随文件（默认）；force=字号/颜色/描边统一成设置里的值，位置仍按文件的排版；
    // strip=连位置一起丢掉，只留文字。纯文本字幕（srt 等）没有样式，三态都一样按设置渲染。
    // mpv 还有个 yes 档，实测对带样式表的 ASS 与 no 完全一致，不单独暴露，见 Preferences.cpp。
    Q_PROPERTY(QString subtitleAssOverride READ subtitleAssOverride
                   WRITE setSubtitleAssOverride NOTIFY preferencesChanged)
    // libass 的 VSFilter 颜色近似档（mpv 0.42 的 sub-ass-vsfilter-color-compat，实测四档）：
    //   no / basic（默认，按 1080p 换算）/ full（按渲染分辨率完整换算）/ force-601
    // 老版本的 blur-compat 上游已移除（mpv 0.38 起），不暴露。
    Q_PROPERTY(QString subtitleAssColorCompat READ subtitleAssColorCompat
                   WRITE setSubtitleAssColorCompat NOTIFY preferencesChanged)

    // 截图保存目录：默认 图片/Palune，可改；播放器截图落到这里。
    Q_PROPERTY(QString screenshotDir READ screenshotDir WRITE setScreenshotDir
                   NOTIFY preferencesChanged)

    Q_PROPERTY(QString audioDevice READ audioDevice WRITE setAudioDevice NOTIFY preferencesChanged)
    Q_PROPERTY(QString audioChannels READ audioChannels WRITE setAudioChannels
                   NOTIFY preferencesChanged)
    Q_PROPERTY(double audioDelay READ audioDelay WRITE setAudioDelay NOTIFY preferencesChanged)
    Q_PROPERTY(double audioGain READ audioGain WRITE setAudioGain NOTIFY preferencesChanged)
    // 音频直通（SPDIF/HDMI）：交给功放/回音壁解码 AC3/E-AC3/DTS 系。
    Q_PROPERTY(bool audioSpdif READ audioSpdif WRITE setAudioSpdif NOTIFY preferencesChanged)
    // 下混归一化：多声道压到少数声道时按功率归一，避免简单相加后削波；上混不受影响。
    Q_PROPERTY(bool audioNormalizeDownmix READ audioNormalizeDownmix
                   WRITE setAudioNormalizeDownmix NOTIFY preferencesChanged)
    // 响度处理：音量归一化（dynaudnorm）与夜间模式（acompressor），共用一条 af 链。
    Q_PROPERTY(bool audioNormalize READ audioNormalize WRITE setAudioNormalize
                   NOTIFY preferencesChanged)
    Q_PROPERTY(bool audioNightMode READ audioNightMode WRITE setAudioNightMode
                   NOTIFY preferencesChanged)
    // 均衡器：off / vocal / bass / cinema / bright / custom（固定曲线，见 MpvClient::equalizerChain）。
    Q_PROPERTY(QString audioEq READ audioEq WRITE setAudioEq NOTIFY preferencesChanged)
    // 十段增益（custom 用）：十个逗号分隔的 dB 值，顺序 = 31/62/125/250/500/1k/2k/4k/8k/16k。
    // 归一化在 setter 做（补段、夹 ±12、一位小数），配置里不会出现脏值。
    Q_PROPERTY(QString audioEqBands READ audioEqBands WRITE setAudioEqBands
                   NOTIFY preferencesChanged)
    // 十段中心频率（Hz），QML 标签直接用这份表，不在界面里另抄一遍。
    Q_PROPERTY(QVariantList audioEqBandCenters READ audioEqBandCenters CONSTANT)
    // 用户自存的命名曲线：[{ name, bands }]，bands 与 audioEqBands 同格式（十段逗号分隔）。
    // 只是「记下来的十段值」，不参与拼链：应用一条曲线＝把它的 bands 写进 audioEqBands。
    Q_PROPERTY(QVariantList audioEqCurves READ audioEqCurves NOTIFY preferencesChanged)
    // 旁通试听：拼链时按「不使用」处理，十段值与当前档位一个都不动。属临时态，**不落盘**——
    // 旁通是「听一下原声」的动作，不是一种配置；重启后必须回到用户存下的音色。
    Q_PROPERTY(bool audioEqBypass READ audioEqBypass NOTIFY preferencesChanged)
    // 系统媒体控制（Windows SMTC）：媒体键与系统音量浮层是否接管本进程。默认开。
    Q_PROPERTY(bool systemMediaControls READ systemMediaControls WRITE setSystemMediaControls
                   NOTIFY preferencesChanged)
    // 用户勾选的关联格式（小写扩展名，不含点）；只对勾选项写注册表。
    Q_PROPERTY(QStringList associationFormats READ associationFormats
                   WRITE setAssociationFormats NOTIFY preferencesChanged)

    Q_PROPERTY(QString updateChannel READ updateChannel WRITE setUpdateChannel
                   NOTIFY preferencesChanged)
    Q_PROPERTY(bool autoCheckUpdates READ autoCheckUpdates WRITE setAutoCheckUpdates
                   NOTIFY preferencesChanged)
    Q_PROPERTY(QString updateProxy READ updateProxy WRITE setUpdateProxy NOTIFY preferencesChanged)
    Q_PROPERTY(QString downloadDir READ downloadDir WRITE setDownloadDir NOTIFY preferencesChanged)

    // 存储整组（P0）：容量上限与日志保留天数，写入即落盘。
    Q_PROPERTY(int thumbCacheLimitMb READ thumbCacheLimitMb WRITE setThumbCacheLimitMb
                   NOTIFY preferencesChanged)
    Q_PROPERTY(int logRetentionDays READ logRetentionDays WRITE setLogRetentionDays
                   NOTIFY preferencesChanged)
    Q_PROPERTY(QString storageNotice READ storageNotice NOTIFY preferencesChanged)

    // 曲线导入/导出的结果一行（2.8.0）：只在音频页就地显示，不弹窗、不留历史。
    Q_PROPERTY(QString audioEqNotice READ audioEqNotice NOTIFY preferencesChanged)
    // 曲线的两条上限给界面用（名字截断长度、条数上限）：界面不另抄一份数字。
    Q_PROPERTY(int audioEqCurveLimit READ audioEqCurveLimit CONSTANT)
    Q_PROPERTY(int audioEqCurveNameLimit READ audioEqCurveNameLimit CONSTANT)

    // 界面语言（P0）：system / zh_CN / en_US，默认跟随系统，重启生效。
    Q_PROPERTY(QString language READ language WRITE setLanguage NOTIFY preferencesChanged)

    // 播放队列的形态（4.3.0 起只管队列，媒体库是覆盖式大面板不受它影响）：
    //   auto   = 跟随皮肤身份：经典（浮）→ 卡片；沉浸 → 通高列；
    //   float  = 卡片：四周留 8 的浮起卡片（圆角 + 描边）；
    //   squeeze= 通高列：贴死右缘（直角 + 左缘一条分隔线）。
    // 两档**都让位**：队列打开时顶栏与控制条右侧一律收窄，队列不再压着播放控制。
    // 档位只决定材料，不决定"要不要让位"——那是 4.3.0 修掉的并列双底问题的根。
    Q_PROPERTY(QString panelDock READ panelDock WRITE setPanelDock NOTIFY preferencesChanged)

    // 界面明暗（1.7 外观）：auto=跟随系统深浅色 / light / dark，即时生效。
    // 只换界面配色；压在画面上的控制条、窗控与悬浮播放键保持深底板（tokens.floatPlate），
    // 否则白底素材上这些控件会糊成一片——那是「画面」的问题，不是「界面」的问题。
    Q_PROPERTY(QString appearance READ appearance WRITE setAppearance NOTIFY appearanceChanged)
    // 解析结果：auto 档按系统深浅色解析。令牌层只认这一个 bool，
    // 免得每个面板各自判断系统主题、同一次切换里前后错位。
    Q_PROPERTY(bool darkAppearance READ darkAppearance NOTIFY appearanceChanged)

    // ---------- 界面自定义（2.1） ----------
    // 四项都只存「档名」，像素值由令牌层换算（qml/tokens/Tokens.qml 顶部一组）：
    // 改数值不需要迁移已存的配置，也不必让每个组件各自乘系数。
    // 字号档：small / standard / large（0.92 / 1.0 / 1.10 倍字号与配套行高）。
    Q_PROPERTY(QString fontTier READ fontTier WRITE setFontTier NOTIFY preferencesChanged)
    // 动效档：full / reduced / off（1.0 / 0.55 / 0；循环两档留下限，避免满核空转）。
    Q_PROPERTY(QString motionTier READ motionTier WRITE setMotionTier NOTIFY preferencesChanged)
    // 系统「减少动态效果」（Windows：设置 → 辅助功能 → 视觉效果 → 动画效果）。
    // 开了就一律按 dur-0 走：这是无障碍要求，优先于用户在本应用里选的档位；
    // 只读——不由本应用写回，因为它是系统级偏好，改它得去系统设置。
    Q_PROPERTY(bool systemReduceMotion READ systemReduceMotion CONSTANT)
    // 控制条自动隐藏：2.5s / 5s / 10s / never（never = 常显，计时器不跑）。即时生效。
    Q_PROPERTY(QString chromeAutoHide READ chromeAutoHide WRITE setChromeAutoHide
                   NOTIFY preferencesChanged)
    // 播放队列列宽档：narrow / standard / wide（300 / 360 / 420）。
    Q_PROPERTY(QString queueDockWidthTier READ queueDockWidthTier
                   WRITE setQueueDockWidthTier NOTIFY preferencesChanged)

    // ---------- 界面自定义（2.2） ----------
    // 强调色只存一个种子（#rrggbb，空 = 皮肤默认琥珀）：亮/暗两套强调色都由令牌层算，
    // 浅色压深、深色提亮，对比度不足时自动收敛到 4.5:1。存计算结果就把明暗切换锁死了。
    Q_PROPERTY(QString accentSeed READ accentSeed WRITE setAccentSeed NOTIFY preferencesChanged)
    // 控制条底板样式：solid / tinted / glass（glass = 半透明 + 顶边受光，非真模糊）。
    Q_PROPERTY(QString chromeStyle READ chromeStyle WRITE setChromeStyle NOTIFY preferencesChanged)
    // 控制条底板不透明度（0–1，实际值受令牌层下限约束：深 0.75 / 浅 0.55）。
    Q_PROPERTY(double chromeOpacity READ chromeOpacity WRITE setChromeOpacity
                   NOTIFY preferencesChanged)
    // 进度条悬停预览：鼠标停在轨道上先浮出目标时间，按下才定位（默认开）。
    Q_PROPERTY(bool seekPreview READ seekPreview WRITE setSeekPreview NOTIFY preferencesChanged)
    // 进度条缩略图（4.9.0 / T-113）：悬停/拖动时在时间气泡处显示该时刻画面（默认开）。
    // 2.2.3 曾写「不给画面缩略图」——那时只有主内核取不到像素；现在由独立后台实例截帧。
    Q_PROPERTY(bool seekThumb READ seekThumb WRITE setSeekThumb NOTIFY preferencesChanged)
    // 缩略图尺寸：small / medium / large（160 / 240 / 360 逻辑宽，按 2 倍像素出图）。
    Q_PROPERTY(QString seekThumbSize READ seekThumbSize WRITE setSeekThumbSize
                   NOTIFY preferencesChanged)

    // ---------- 调整提示（OSD，2.10） ----------
    // 调节类动作（音量/倍速/跳转/换轨/循环…）的即时反馈。关掉只是不显示，动作照旧生效。
    Q_PROPERTY(bool osdEnabled READ osdEnabled WRITE setOsdEnabled NOTIFY preferencesChanged)
    // 位置：top / center / bottom。默认 top——中心是画面主体（人脸、动作、字幕），压在那里必然挡内容。
    Q_PROPERTY(QString osdPosition READ osdPosition WRITE setOsdPosition NOTIFY preferencesChanged)
    // 尺寸：narrow / standard / wide（240 / 320 / 440）。只改浮层宽度（细轨能拉多长），
    // 字号与轨粗不随档位变——同一个读数在三档里忽大忽小会让「调到多少」更难读。
    Q_PROPERTY(QString osdSize READ osdSize WRITE setOsdSize NOTIFY preferencesChanged)
    // 边距：tight / standard / loose（贴边 / 标准 / 宽松）。只改 OSD 到画面边缘（顶部、正中无影响）
    // 或到控制条上缘（底部档）的距离——顶部档要压字幕时选贴边，字幕贴得极近时选宽松。
    Q_PROPERTY(QString osdMargin READ osdMargin WRITE setOsdMargin NOTIFY preferencesChanged)

    // ---------- 鼠标（2.10） ----------
    // 画面区左键单击：playPause / none。取 none 就不会误触暂停（部分用户只用控制条）。
    Q_PROPERTY(QString clickAction READ clickAction WRITE setClickAction NOTIFY preferencesChanged)
    // 画面区左键双击：fullscreen / playPause / none。
    Q_PROPERTY(QString doubleClickAction READ doubleClickAction WRITE setDoubleClickAction
                   NOTIFY preferencesChanged)
    // 滚轮：volume / seek（seek = 滚轮跳转，步长固定 10s，与 Ctrl+滚轮的旧行为一致）。
    Q_PROPERTY(QString wheelAction READ wheelAction WRITE setWheelAction NOTIFY preferencesChanged)
    // 滚轮调音量的每次步长（1 / 2 / 5 个百分点）。
    Q_PROPERTY(int wheelVolumeStep READ wheelVolumeStep WRITE setWheelVolumeStep
                   NOTIFY preferencesChanged)
    // 滚轮方向：false = 标准（上滚=增大），true = 反向（上滚=减小）。只改画面区的滚轮，
    // 不动系统设置，也不影响 Ctrl+滚轮的跳转方向。
    Q_PROPERTY(bool wheelInverted READ wheelInverted WRITE setWheelInverted
                   NOTIFY preferencesChanged)
    // 滚轮跳转步长（秒，3 / 5 / 10）：滚轮选「进度」时每一格跳多少秒。
    Q_PROPERTY(int wheelSeekStepSec READ wheelSeekStepSec WRITE setWheelSeekStepSec
                   NOTIFY preferencesChanged)
    // 控制条唤出延迟（毫秒，0 / 150 / 300）：鼠标进热区后等这么久再点亮控制条与右上三键。
    // 0 = 立刻。给延迟是为了「鼠标穿过底边/顶边去别处」时不闪一下控制条。
    Q_PROPERTY(int chromeRevealDelayMs READ chromeRevealDelayMs WRITE setChromeRevealDelayMs
                   NOTIFY preferencesChanged)
    // 鼠标侧键（后退键）：prevEpisode / none。前进键固定为 nextEpisode，不单独配。
    Q_PROPERTY(QString sideButtonAction READ sideButtonAction WRITE setSideButtonAction
                   NOTIFY preferencesChanged)
    // 画面区右键菜单：开 / 关（关掉后右键不再弹菜单，避免全屏时误触）。
    Q_PROPERTY(bool contextMenuOnRightClick READ contextMenuOnRightClick
                   WRITE setContextMenuOnRightClick NOTIFY preferencesChanged)
    // 系统双击间隔（毫秒）：单击动作要延后这么久才执行，否则双击必然先触发两次单击。
    // 只读，直接取 QGuiApplication::styleHints()，不在本层写死 400。
    Q_PROPERTY(int doubleClickIntervalMs READ doubleClickIntervalMs CONSTANT)

    // 播放队列「固定」：固定后点面板以外的地方不再自动收起（跨会话记住）。
    Q_PROPERTY(bool queuePinned READ queuePinned WRITE setQueuePinned NOTIFY preferencesChanged)
    // 监控播放文件夹：开启后按 queueWatchFolders 扫描，新文件自动入队、失效条目自动移除。
    Q_PROPERTY(bool queueWatchEnabled READ queueWatchEnabled WRITE setQueueWatchEnabled
                   NOTIFY preferencesChanged)
    Q_PROPERTY(QStringList queueWatchFolders READ queueWatchFolders WRITE setQueueWatchFolders
                   NOTIFY preferencesChanged)

public:
    Preferences(Settings *settings, MpvClient *player, UpdateService *updater,
                CompactController *compact, ActionRegistry *actions,
                QObject *parent = nullptr);

    // 启动时（mpv 已初始化、窗口已建好）把当前配置一次性作用到播放器。
    void applyAll();
    // 关闭时把易变状态（音量/静音/速度）写回配置。
    void saveSessionState();

    int compactBreakpoint() const { return m_compactBreakpoint; }
    void setCompactBreakpoint(int value);
    bool restoreLastSession() const { return m_restoreLastSession; }
    void setRestoreLastSession(bool value);
    bool autoPlay() const { return m_autoPlay; }
    void setAutoPlay(bool value);
    bool startupShowLibrary() const { return m_startupShowLibrary; }
    void setStartupShowLibrary(bool value);
    bool startMaximized() const { return m_startMaximized; }
    void setStartMaximized(bool value);
    bool closeToTray() const { return m_closeToTray; }
    void setCloseToTray(bool value);
    bool minimizeToTray() const { return m_minimizeToTray; }
    void setMinimizeToTray(bool value);
    bool confirmExit() const { return m_confirmExit; }
    void setConfirmExit(bool value);
    QString logLevel() const { return m_logLevel; }
    void setLogLevel(const QString &value);

    QString hwdecMode() const { return m_hwdecMode; }
    void setHwdecMode(const QString &value);
    int cacheSeconds() const { return m_cacheSeconds; }
    void setCacheSeconds(int value);
    bool toneMapping() const { return m_toneMapping; }
    void setToneMapping(bool value);
    int targetPeakNits() const { return m_targetPeakNits; }
    void setTargetPeakNits(int value);
    bool hdrPassthrough() const { return m_hdrPassthrough; }
    void setHdrPassthrough(bool value);
    bool hdrComputePeak() const { return m_hdrComputePeak; }
    void setHdrComputePeak(bool value);
    QString deinterlace() const { return m_deinterlace; }
    void setDeinterlace(const QString &value);
    QString scaleAlgorithm() const { return m_scaleAlgorithm; }
    void setScaleAlgorithm(const QString &value);
    int cropLeft() const { return m_cropLeft; }
    void setCropLeft(int value);
    int cropTop() const { return m_cropTop; }
    void setCropTop(int value);
    int cropRight() const { return m_cropRight; }
    void setCropRight(int value);
    int cropBottom() const { return m_cropBottom; }
    void setCropBottom(int value);
    int debandStrength() const { return m_debandStrength; }
    void setDebandStrength(int value);
    int videoBrightness() const { return m_videoBrightness; }
    void setVideoBrightness(int value);
    int videoContrast() const { return m_videoContrast; }
    void setVideoContrast(int value);
    int videoSaturation() const { return m_videoSaturation; }
    void setVideoSaturation(int value);
    int videoGamma() const { return m_videoGamma; }
    void setVideoGamma(int value);
    QString targetPrim() const { return m_targetPrim; }
    void setTargetPrim(const QString &value);
    QString targetTrc() const { return m_targetTrc; }
    void setTargetTrc(const QString &value);
    QString iccProfile() const { return m_iccProfile; }
    void setIccProfile(const QString &value);
    bool iccAuto() const { return m_iccAuto; }
    void setIccAuto(bool value);
    int sharpenLevel() const { return m_sharpenLevel; }
    void setSharpenLevel(int value);
    bool resumePlayback() const { return m_resumePlayback; }
    void setResumePlayback(bool value);
    bool autoNext() const { return m_autoNext; }
    void setAutoNext(bool value);
    QString loopMode() const { return m_loopMode; }
    void setLoopMode(const QString &value);
    QString dropAction() const { return m_dropAction; }
    void setDropAction(const QString &value);
    int introSkipSeconds() const { return m_introSkipSeconds; }
    void setIntroSkipSeconds(int value);
    int outroSkipSeconds() const { return m_outroSkipSeconds; }
    void setOutroSkipSeconds(int value);
    bool fitWindowToVideo() const { return m_fitWindowToVideo; }
    void setFitWindowToVideo(bool value);

    int subtitleFontSize() const { return m_subtitleFontSize; }
    void setSubtitleFontSize(int value);
    QString subtitleColor() const { return m_subtitleColor; }
    void setSubtitleColor(const QString &value);
    double subtitleOutline() const { return m_subtitleOutline; }
    void setSubtitleOutline(double value);
    double subtitleDelay() const { return m_subtitleDelay; }
    void setSubtitleDelay(double value);
    int subtitlePosition() const { return m_subtitlePosition; }
    void setSubtitlePosition(int value);
    int secondarySubtitlePos() const { return m_secondarySubtitlePos; }
    void setSecondarySubtitlePos(int value);
    double secondarySubtitleDelay() const { return m_secondarySubtitleDelay; }
    void setSecondarySubtitleDelay(double value);
    QString subtitleAssColorCompat() const { return m_subtitleAssColorCompat; }
    void setSubtitleAssColorCompat(const QString &value);
    bool autoLoadSubtitles() const { return m_autoLoadSubtitles; }
    void setAutoLoadSubtitles(bool value);
    QString subtitleEncoding() const { return m_subtitleEncoding; }
    void setSubtitleEncoding(const QString &value);
    QString openSubtitleApiKey() const { return m_openSubtitleApiKey; }
    void setOpenSubtitleApiKey(const QString &value);
    QString subtitleFontFamily() const { return m_subtitleFontFamily; }
    void setSubtitleFontFamily(const QString &value);
    QString subtitleWeight() const { return m_subtitleWeight; }
    void setSubtitleWeight(const QString &value);
    QString subtitleBackground() const { return m_subtitleBackground; }
    void setSubtitleBackground(const QString &value);
    double subtitleShadow() const { return m_subtitleShadow; }
    void setSubtitleShadow(double value);
    double subtitleSpacing() const { return m_subtitleSpacing; }
    void setSubtitleSpacing(double value);
    QString subtitleAssOverride() const { return m_subtitleAssOverride; }
    void setSubtitleAssOverride(const QString &value);
    QString screenshotDir() const { return m_screenshotDir; }
    void setScreenshotDir(const QString &value);

    QString audioDevice() const { return m_audioDevice; }
    void setAudioDevice(const QString &value);
    QString audioChannels() const { return m_audioChannels; }
    void setAudioChannels(const QString &value);
    double audioDelay() const { return m_audioDelay; }
    void setAudioDelay(double value);
    double audioGain() const { return m_audioGain; }
    void setAudioGain(double value);
    bool audioSpdif() const { return m_audioSpdif; }
    void setAudioSpdif(bool value);
    bool audioNormalizeDownmix() const { return m_audioNormalizeDownmix; }
    void setAudioNormalizeDownmix(bool value);
    bool audioNormalize() const { return m_audioNormalize; }
    void setAudioNormalize(bool value);
    bool audioNightMode() const { return m_audioNightMode; }
    void setAudioNightMode(bool value);
    QString audioEq() const { return m_audioEq; }
    void setAudioEq(const QString &value);
    QString audioEqBands() const { return m_audioEqBands; }
    void setAudioEqBands(const QString &value);
    QVariantList audioEqBandCenters() const;
    // 只改第 index 段（0–9），其余段保留。滑杆拖动时逐段调用。
    Q_INVOKABLE void setAudioEqBand(int index, double gain);
    // 十段归零（「重置」）。
    Q_INVOKABLE void resetAudioEqBands();
    QVariantList audioEqCurves() const;
    // 把当前十段存成一条命名曲线（同名覆盖，名字首尾空白去掉，超长截断）。
    Q_INVOKABLE bool saveAudioEqCurve(const QString &name);
    // 应用一条命名曲线：写 bands 并把 audioEq 切到 custom（否则曲线改了也听不到）。
    Q_INVOKABLE bool applyAudioEqCurve(const QString &name);
    Q_INVOKABLE bool removeAudioEqCurve(const QString &name);
    // 只换一位；到头返回 false（界面据此把那一侧的箭头置灰）。
    Q_INVOKABLE bool moveAudioEqCurve(const QString &name, int delta);
    // 曲线的导出/导入（2.8.0）：只搬「名字 + 十段」，文件里不带本机路径、不改其它配置。
    // 导入按同名覆盖（保持原位）、新名字追加，总量仍受 kMaxEqCurves 约束；
    // 返回一行结果文案（也写进 audioEqNotice，供界面就地显示）。
    Q_INVOKABLE QString audioEqCurvesJson() const;
    Q_INVOKABLE QString importAudioEqCurves(const QString &json);
    Q_INVOKABLE void chooseExportAudioEqCurves();
    Q_INVOKABLE void chooseImportAudioEqCurves();
    bool exportAudioEqCurvesTo(const QString &path, QString *error = nullptr);
    bool importAudioEqCurvesFrom(const QString &path, QString *error = nullptr);
    // 显式路径的两条入口（给自动化与走查用：不弹文件对话框，结果仍写进 audioEqNotice）。
    Q_INVOKABLE bool exportAudioEqCurvesFile(const QString &path);
    Q_INVOKABLE bool importAudioEqCurvesFile(const QString &path);
    QString audioEqNotice() const { return m_audioEqNotice; }
    int audioEqCurveLimit() const { return kMaxEqCurves; }
    int audioEqCurveNameLimit() const { return kMaxEqCurveName; }
    bool audioEqBypass() const { return m_audioEqBypass; }
    Q_INVOKABLE void setAudioEqBypass(bool value);
    // 曲线名上限（超出截断）：配置里的一个键要装下所有曲线，名字不该撑爆文件。
    static constexpr int kMaxEqCurveName = 24;
    // 曲线条数上限：这是「记住几组自己调过的声音」，不是预设市场。导入也守同一条线。
    static constexpr int kMaxEqCurves = 16;
    void storeAudioEqCurves();
    bool systemMediaControls() const { return m_systemMediaControls; }
    void setSystemMediaControls(bool value);
    QStringList associationFormats() const { return m_associationFormats; }
    void setAssociationFormats(const QStringList &value);

    int thumbCacheLimitMb() const { return m_thumbCacheLimitMb; }
    void setThumbCacheLimitMb(int value);
    int logRetentionDays() const { return m_logRetentionDays; }
    void setLogRetentionDays(int value);
    QString storageNotice() const { return m_storageNotice; }

    QString language() const { return m_language; }
    void setLanguage(const QString &value);

    QString panelDock() const { return m_panelDock; }
    void setPanelDock(const QString &value);

    QString appearance() const { return m_appearance; }
    void setAppearance(const QString &value);
    bool darkAppearance() const;

    QString fontTier() const { return m_fontTier; }
    void setFontTier(const QString &value);
    QString motionTier() const { return m_motionTier; }
    void setMotionTier(const QString &value);
    // 只在构造时读一次：系统开关变化后要重启才反映（改完系统设置重开播放器是常见动作，
    // 为一个低频开关挂 WM_SETTINGCHANGE 监听，代价与收益不匹配）。
    bool systemReduceMotion() const { return m_systemReduceMotion; }
    QString chromeAutoHide() const { return m_chromeAutoHide; }
    void setChromeAutoHide(const QString &value);
    QString queueDockWidthTier() const { return m_queueDockWidthTier; }
    void setQueueDockWidthTier(const QString &value);
    QString accentSeed() const { return m_accentSeed; }
    void setAccentSeed(const QString &value);
    QString chromeStyle() const { return m_chromeStyle; }
    void setChromeStyle(const QString &value);
    double chromeOpacity() const { return m_chromeOpacity; }
    void setChromeOpacity(double value);
    bool seekPreview() const { return m_seekPreview; }
    void setSeekPreview(bool value);
    bool seekThumb() const { return m_seekThumb; }
    void setSeekThumb(bool value);
    QString seekThumbSize() const { return m_seekThumbSize; }
    void setSeekThumbSize(const QString &value);

    bool osdEnabled() const { return m_osdEnabled; }
    void setOsdEnabled(bool value);
    QString osdPosition() const { return m_osdPosition; }
    void setOsdPosition(const QString &value);
    QString osdSize() const { return m_osdSize; }
    void setOsdSize(const QString &value);
    QString osdMargin() const { return m_osdMargin; }
    void setOsdMargin(const QString &value);

    QString clickAction() const { return m_clickAction; }
    void setClickAction(const QString &value);
    QString doubleClickAction() const { return m_doubleClickAction; }
    void setDoubleClickAction(const QString &value);
    QString wheelAction() const { return m_wheelAction; }
    void setWheelAction(const QString &value);
    int wheelVolumeStep() const { return m_wheelVolumeStep; }
    void setWheelVolumeStep(int value);
    bool wheelInverted() const { return m_wheelInverted; }
    void setWheelInverted(bool value);
    int wheelSeekStepSec() const { return m_wheelSeekStepSec; }
    void setWheelSeekStepSec(int value);
    int chromeRevealDelayMs() const { return m_chromeRevealDelayMs; }
    void setChromeRevealDelayMs(int value);
    QString sideButtonAction() const { return m_sideButtonAction; }
    void setSideButtonAction(const QString &value);
    bool contextMenuOnRightClick() const { return m_contextMenuOnRightClick; }
    void setContextMenuOnRightClick(bool value);
    int doubleClickIntervalMs() const;

    bool queuePinned() const { return m_queuePinned; }
    void setQueuePinned(bool value);
    bool queueWatchEnabled() const { return m_queueWatchEnabled; }
    void setQueueWatchEnabled(bool value);
    QStringList queueWatchFolders() const { return m_queueWatchFolders; }
    void setQueueWatchFolders(const QStringList &value);
    // 增删单个监控目录（设置页与「打开文件夹」共用同一条归一化路径）。
    Q_INVOKABLE bool addQueueWatchFolder(const QString &path);
    Q_INVOKABLE bool removeQueueWatchFolder(const QString &path);

    QString updateChannel() const { return m_updateChannel; }
    void setUpdateChannel(const QString &value);
    bool autoCheckUpdates() const { return m_autoCheckUpdates; }
    void setAutoCheckUpdates(bool value);
    QString updateProxy() const { return m_updateProxy; }
    void setUpdateProxy(const QString &value);
    QString downloadDir() const { return m_downloadDir; }
    void setDownloadDir(const QString &value);

    Q_INVOKABLE QVariantList audioDevices() const;
    Q_INVOKABLE QVariantList keyRows() const;
    // 键位预设：换播放器过来的用户不必逐条改键。预设只覆盖常用动作（传输/音量/全屏/倍速/
    // 截图/循环），其余动作保持 Palune 默认——一次点完，不弹确认框。
    Q_INVOKABLE QVariantList keyPresets() const;
    // 当前生效的预设 id：与某个预设的覆盖表完全一致才算它，否则 custom。
    Q_INVOKABLE QString activeKeyPreset() const;
    Q_INVOKABLE void applyKeyPreset(const QString &id);
    // 清掉全部 keys.* 覆盖，回到出厂键位（同样一次点击）。
    Q_INVOKABLE void resetAllKeyBindings();
    // 撤销上一次「应用预设」：应用会把整套 keys.* 覆盖重写一遍，误点一次就没有回头路，
    // 所以应用前先存一份覆盖快照，撤销即按快照整份回写（含「解绑」那种空串覆盖）。
    // 快照只保一份、只到下次应用为止；手工改键不清快照——按钮文案写明「回到 X」，
    // 撤销就是回到应用之前那一整套，不做半还原。
    Q_INVOKABLE bool canUndoKeyPreset() const { return m_presetUndoValid; }
    // 快照里那一套等于哪个预设（中文名，如「VLC」）；手工改过的存「手工键位」。
    Q_INVOKABLE QString keyPresetUndoLabel() const;
    Q_INVOKABLE void undoKeyPreset();
    // 上一次「应用预设」冲掉的手工键位：[{id, label}]。应用是整份重写，
    // 手工调过的键会被静默盖掉——界面拿这份清单当场回执「覆盖了你改过的哪几项」。
    // 只报「不等于原预设期望值」的那部分：预设自己带来的覆盖不算手工改动。
    Q_INVOKABLE QVariantList keyPresetOverwritten() const;
    Q_INVOKABLE void setKeyBinding(const QString &id, const QString &spec);
    Q_INVOKABLE void clearKeyBinding(const QString &id);
    Q_INVOKABLE void resetKeyBinding(const QString &id);
    Q_INVOKABLE QString specForKey(int key, int modifiers) const;
    Q_INVOKABLE QVariantList keyConflicts() const;
    Q_INVOKABLE void chooseDownloadDir();
    Q_INVOKABLE void chooseSubtitleFile();
    Q_INVOKABLE void chooseScreenshotDir();
    // ICC 配置文件：选一个 .icc/.icm；返回空串表示用户取消（不改现状）。
    Q_INVOKABLE QString chooseIccProfile();
    // 未配置目录时回落到家目录，与 MpvClient::screenshotToDir 的落盘口径一致。
    Q_INVOKABLE QString screenshotDirEffective() const;
    Q_INVOKABLE void revealScreenshotDir();
    Q_INVOKABLE void openLicense();
    // 解析到的许可文件绝对路径（空表示没找到）；自动化据此断言文件存在。
    Q_INVOKABLE QString licensePath() const;
    Q_INVOKABLE void openConfigDir();
    Q_INVOKABLE void openCrashDir();
    Q_INVOKABLE QString downloadDirEffective() const;

    // 存储：占用统计、配置导出/导入（导入后可测试的纯路径版本供自动化使用）。
    Q_INVOKABLE QVariantMap storageUsage() const;
    Q_INVOKABLE void chooseExportConfig();
    Q_INVOKABLE void chooseImportConfig();
    bool exportConfigTo(const QString &path, QString *error = nullptr);
    bool importConfigFrom(const QString &path, QString *error = nullptr);
    Q_INVOKABLE void openStorageDir();

    QString keySpec(const QString &id) const;

signals:
    void preferencesChanged();
    // 只用 appearanceChanged：明暗切换不碰播放器/窗口，没必要让整页绑定重算。
    void appearanceChanged();

private:
    void store(const QString &key, const QVariant &value);
    QString stringValue(const QString &key, const QString &fallback) const;
    bool boolValue(const QString &key, bool fallback) const;
    int intValue(const QString &key, int fallback) const;
    double doubleValue(const QString &key, double fallback) const;
    void applyPlayback();
    // 画面组：裁切 / 去色带 / 色彩四项 / 目标色域与曲线，整组一起下发。
    void applyPicture();
    void applySubtitles();
    void applyAudio();
    void applyUpdates();
    void reload();
    void rebuildKeyOverrides();
    void purgeOldLogs();
    // 导入的实做（纯 JSON → 内容）：返回 true 表示有曲线落库；message 带回结果文案。
    bool importAudioEqCurvesJson(const QString &json, QString *message);

    Settings *m_settings = nullptr;
    MpvClient *m_player = nullptr;
    UpdateService *m_updater = nullptr;
    CompactController *m_compact = nullptr;
    ActionRegistry *m_actions = nullptr;

    // 应用预设前的键位覆盖快照（动作 id → 键位，空串表示显式解绑）。
    // 只保留最近一次，撤销后作废；下一次应用预设时被覆盖。
    QHash<QString, QString> m_presetUndoOverrides;
    bool m_presetUndoValid = false;
    // 快照当时等于哪个预设 id（"custom" 表示是手工键位），用于按钮文案。
    QString m_presetUndoFrom = QStringLiteral("custom");
    // 上一次应用预设冲掉的手工键位（动作 id + 本地化标签），供设置页当场回执。
    QVector<QPair<QString, QString>> m_presetOverwritten;

    int m_compactBreakpoint = 560;
    bool m_restoreLastSession = false;
    bool m_autoPlay = true;
    bool m_startupShowLibrary = false;
    bool m_startMaximized = false;
    bool m_closeToTray = false;
    bool m_minimizeToTray = false;
    bool m_confirmExit = false;
    QString m_logLevel = QStringLiteral("info");

    QString m_hwdecMode = QStringLiteral("auto");
    int m_cacheSeconds = 0;
    bool m_toneMapping = true;
    int m_targetPeakNits = 1000;
    bool m_hdrPassthrough = false;
    bool m_hdrComputePeak = false;
    QString m_deinterlace = QStringLiteral("auto");
    QString m_scaleAlgorithm = QStringLiteral("auto");
    int m_cropLeft = 0;
    int m_cropTop = 0;
    int m_cropRight = 0;
    int m_cropBottom = 0;
    int m_debandStrength = 0;
    int m_videoBrightness = 0;
    int m_videoContrast = 0;
    int m_videoSaturation = 0;
    int m_videoGamma = 0;
    QString m_targetPrim = QStringLiteral("auto");
    QString m_targetTrc = QStringLiteral("auto");
    // ICC：空路径 = 不手动指定；iccAuto 默认开（mpv 自己读系统 profile）。
    QString m_iccProfile;
    bool m_iccAuto = true;
    int m_sharpenLevel = 0;
    bool m_resumePlayback = true;
    bool m_autoNext = false;
    QString m_loopMode = QStringLiteral("off");
    QString m_dropAction = QStringLiteral("play");
    int m_introSkipSeconds = 0;
    int m_outroSkipSeconds = 0;
    bool m_fitWindowToVideo = true;

    int m_subtitleFontSize = 15;
    QString m_subtitleColor = QStringLiteral("#ffffff");
    double m_subtitleOutline = 1.0;
    double m_subtitleDelay = 0.0;
    int m_subtitlePosition = 8;
    // 18%：主字幕在 8% 一行，第二字幕正好叠在它上方一行，不压主字幕。
    int m_secondarySubtitlePos = 18;
    double m_secondarySubtitleDelay = 0.0;
    bool m_autoLoadSubtitles = true;
    QString m_subtitleEncoding = QStringLiteral("auto");
    QString m_openSubtitleApiKey;
    QString m_subtitleFontFamily;
    QString m_subtitleWeight = QStringLiteral("normal");
    QString m_subtitleBackground = QStringLiteral("#00000000");
    double m_subtitleShadow = 0.0;
    double m_subtitleSpacing = 0.5;
    // 默认 no = 跟随文件，与 1.1.x 的画面一致（mpv 的 yes 对带样式的 ASS 等同于 no，实测见台账）。
    QString m_subtitleAssOverride = QStringLiteral("no");
    QString m_subtitleAssColorCompat = QStringLiteral("basic");
    QString m_screenshotDir;

    QString m_audioDevice = QStringLiteral("auto");
    QString m_audioChannels = QStringLiteral("auto");
    double m_audioDelay = 0.0;
    double m_audioGain = 0.0;
    bool m_audioSpdif = false;
    bool m_audioNormalizeDownmix = false;
    bool m_audioNormalize = false;
    bool m_audioNightMode = false;
    QString m_audioEq = QStringLiteral("off");
    QString m_audioEqBands = QStringLiteral("0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0,0.0");
    // 命名曲线存成 JSON 字符串（配置里是一个键，不铺成一堆 key）。
    QJsonArray m_audioEqCurves;
    // 旁通试听：临时态，故意不落盘（见 Q_PROPERTY 注释）。
    bool m_audioEqBypass = false;
    bool m_systemMediaControls = true;
    QStringList m_associationFormats;

    QString m_updateChannel = QStringLiteral("stable");
    bool m_autoCheckUpdates = true;
    QString m_updateProxy = QStringLiteral("system");
    QString m_downloadDir;

    int m_thumbCacheLimitMb = 2000;
    int m_logRetentionDays = 14;
    QString m_storageNotice;
    // 音频页的导入/导出结果一行（与存储页的 storageNotice 同一种用法：只显示最近一次）。
    QString m_audioEqNotice;
    QString m_language = QStringLiteral("system");
    QString m_panelDock = QStringLiteral("auto");
    QString m_appearance = QStringLiteral("auto");
    QString m_fontTier = QStringLiteral("standard");
    QString m_motionTier = QStringLiteral("full");
    bool m_systemReduceMotion = false;
    QString m_chromeAutoHide = QStringLiteral("2.5s");
    QString m_queueDockWidthTier = QStringLiteral("standard");
    QString m_accentSeed;  // 空 = 皮肤默认琥珀（2.2）
    QString m_chromeStyle = QStringLiteral("tinted");
    double m_chromeOpacity = 0.92;
    bool m_seekPreview = true;
    bool m_seekThumb = true;
    QString m_seekThumbSize = QStringLiteral("medium");
    // 调整提示（2.10）：显示开关 + 位置 + 尺寸。
    bool m_osdEnabled = true;
    QString m_osdPosition = QStringLiteral("top");
    QString m_osdSize = QStringLiteral("standard");
    QString m_osdMargin = QStringLiteral("standard");
    // 鼠标（2.10）：单击/双击/滚轮/侧键/右键菜单。
    QString m_clickAction = QStringLiteral("playPause");
    QString m_doubleClickAction = QStringLiteral("fullscreen");
    QString m_wheelAction = QStringLiteral("volume");
    int m_wheelVolumeStep = 5;
    bool m_wheelInverted = false;
    int m_wheelSeekStepSec = 10;
    int m_chromeRevealDelayMs = 0;
    QString m_sideButtonAction = QStringLiteral("prevEpisode");
    bool m_contextMenuOnRightClick = true;
    bool m_queuePinned = false;
    bool m_queueWatchEnabled = false;
    QStringList m_queueWatchFolders;
};

} // namespace palune
