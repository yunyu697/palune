#include "settings/Preferences.h"
#include "media/MediaSuffixes.h"

#include "diag/Log.h"
#include "mpv/LoopMode.h"
#include "mpv/MpvClient.h"
#include "settings/Settings.h"
#include "ui/ActionRegistry.h"
#include "ui/CompactController.h"
#include "update/UpdateService.h"
#include "core/AppPaths.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QGuiApplication>
#include <QNetworkProxy>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QStyleHints>
#include <QUrl>

#include <algorithm>

#ifdef Q_OS_WIN
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace palune {

namespace {
// 配置键常量：与 docs/SETTINGS-GAP.md §7 的键表一一对应。
const QString kCompactBelow = QStringLiteral("ui.layout.%1.compactBelow");
const QString kRestoreSession = QStringLiteral("ui.restoreLastSession");
const QString kAutoPlay = QStringLiteral("ui.autoPlay");
const QString kStartupShowLibrary = QStringLiteral("ui.startupShowLibrary");
const QString kStartMax = QStringLiteral("ui.startMaximized");
const QString kCloseToTray = QStringLiteral("ui.closeToTray");
const QString kMinimizeToTray = QStringLiteral("ui.minimizeToTray");
const QString kConfirmExit = QStringLiteral("ui.confirmExit");

const QString kHwdec = QStringLiteral("playback.hwdec");
const QString kCache = QStringLiteral("playback.cacheSeconds");
const QString kToneMapping = QStringLiteral("playback.toneMapping");
const QString kTargetPeak = QStringLiteral("playback.targetPeakNits");
const QString kHdrPassthrough = QStringLiteral("playback.hdrPassthrough");
const QString kHdrComputePeak = QStringLiteral("playback.hdrComputePeak");
const QString kDeinterlace = QStringLiteral("playback.deinterlace");
const QString kScaleAlgorithm = QStringLiteral("playback.scale");
const QString kCropLeft = QStringLiteral("playback.cropLeft");
const QString kCropTop = QStringLiteral("playback.cropTop");
const QString kCropRight = QStringLiteral("playback.cropRight");
const QString kCropBottom = QStringLiteral("playback.cropBottom");
const QString kDebandStrength = QStringLiteral("playback.deband");
const QString kVideoBrightness = QStringLiteral("picture.brightness");
const QString kVideoContrast = QStringLiteral("picture.contrast");
const QString kVideoSaturation = QStringLiteral("picture.saturation");
const QString kVideoGamma = QStringLiteral("picture.gamma");
const QString kTargetPrim = QStringLiteral("picture.targetPrim");
const QString kTargetTrc = QStringLiteral("picture.targetTrc");
const QString kIccProfile = QStringLiteral("picture.iccProfile");
const QString kIccAuto = QStringLiteral("picture.iccAuto");
const QString kSharpenLevel = QStringLiteral("picture.sharpenLevel");
const QString kResume = QStringLiteral("playback.resume");
const QString kAutoNext = QStringLiteral("playback.autoNext");
const QString kLoopMode = QStringLiteral("playback.loop");
const QString kDropAction = QStringLiteral("playback.dropAction");
const QString kIntroSkip = QStringLiteral("playback.introSkip");
const QString kOutroSkip = QStringLiteral("playback.outroSkip");
const QString kFitWindowToVideo = QStringLiteral("ui.fitWindowToVideo");
const QString kVolume = QStringLiteral("audio.volume");
const QString kMuted = QStringLiteral("audio.muted");
const QString kSpeed = QStringLiteral("playback.speed");

const QString kSubFont = QStringLiteral("sub.fontSize");
const QString kSubColor = QStringLiteral("sub.color");
const QString kSubOutline = QStringLiteral("sub.outline");
const QString kSubDelay = QStringLiteral("sub.delay");
const QString kSubPos = QStringLiteral("sub.position");
const QString kSubSecondaryPos = QStringLiteral("sub.secondaryPos");
const QString kSubAuto = QStringLiteral("sub.autoLoad");
const QString kSubEncoding = QStringLiteral("sub.encoding");
const QString kSubApiKey = QStringLiteral("sub.openSubtitlesApiKey");
const QString kSubFontFamily = QStringLiteral("sub.fontFamily");
const QString kSubWeight = QStringLiteral("sub.weight");
const QString kSubBackground = QStringLiteral("sub.background");
const QString kSubShadow = QStringLiteral("sub.shadow");
const QString kSubSpacing = QStringLiteral("sub.spacing");
const QString kSubAssOverride = QStringLiteral("sub.assOverride");
const QString kSubAssColorCompat = QStringLiteral("sub.assColorCompat");
const QString kSubSecondaryDelay = QStringLiteral("sub.secondaryDelay");
const QString kScreenshotDir = QStringLiteral("storage.screenshotDir");

const QString kAudioDevice = QStringLiteral("audio.device");
const QString kAudioChannels = QStringLiteral("audio.channels");
const QString kAudioDelay = QStringLiteral("audio.delay");
const QString kAudioGain = QStringLiteral("audio.gain");
const QString kAudioSpdif = QStringLiteral("audio.spdif");
const QString kAudioNormalizeDownmix = QStringLiteral("audio.normalizeDownmix");
const QString kAudioNormalize = QStringLiteral("audio.normalize");
const QString kAudioNightMode = QStringLiteral("audio.nightMode");
const QString kAudioEq = QStringLiteral("audio.eq");
// 十段增益（dB，逗号分隔，顺序与 MpvClient::eqBandCenters 一致）。只在 audio.eq=custom 下参与拼链。
const QString kAudioEqBands = QStringLiteral("audio.eqBands");
constexpr int kEqBandCount = 10;
// 命名曲线：JSON 数组 [{name,bands}] 存成一个键，不按曲线名铺一堆 key（删改名时不会留下孤儿键）。
const QString kAudioEqCurves = QStringLiteral("audio.eqCurves");
const QString kAssociationFormats = QStringLiteral("integration.formats");
// 系统媒体控制（Windows SMTC）：默认开，关掉后系统浮层与媒体键交还其它播放器。
const QString kSystemMediaControls = QStringLiteral("integration.mediaControls");

const QString kUpdateChannel = QStringLiteral("update.channel");
const QString kAutoCheck = QStringLiteral("update.autoCheck");
const QString kUpdateProxy = QStringLiteral("update.proxy");
const QString kDownloadDir = QStringLiteral("update.downloadDir");

const QString kThumbCacheLimit = QStringLiteral("storage.thumbCacheLimitMb");
const QString kLogRetention = QStringLiteral("storage.logRetentionDays");
const QString kLanguage = QStringLiteral("ui.language");
const QString kPanelDock = QStringLiteral("ui.panelDock");
// 界面明暗：auto / light / dark。auto 读系统深浅色（QStyleHints::colorScheme）。
const QString kAppearance = QStringLiteral("ui.appearance");
// 界面自定义四组（2.1）：字号档、动效档、控制条自动隐藏、播放队列列宽档。
// 只存档名不存像素：档位到数值的换算在令牌层一处做，改数值不需要迁移配置。
const QString kFontTier = QStringLiteral("ui.fontTier");
const QString kMotionTier = QStringLiteral("ui.motionTier");
const QString kChromeAutoHide = QStringLiteral("ui.chromeAutoHide");
const QString kQueueDockWidthTier = QStringLiteral("ui.queueDockWidthTier");
// 界面自定义（2.2）：强调色种子、控制条底板样式与不透明度。
// 种子只存一个 #rrggbb，亮/暗两套强调色由令牌层算出来；样式只存档名。
const QString kAccentSeed = QStringLiteral("ui.accentSeed");
const QString kChromeStyle = QStringLiteral("ui.chromeStyle");
const QString kChromeOpacity = QStringLiteral("ui.chromeOpacity");
const QString kSeekPreview = QStringLiteral("ui.seekPreview");
// 4.9.0（T-113）：进度条缩略图开关与尺寸档（small / medium / large）。
const QString kSeekThumb = QStringLiteral("ui.seekThumb");
const QString kSeekThumbSize = QStringLiteral("ui.seekThumbSize");
// 调整提示与鼠标（2.10）：只存档名与开关，像素与步长换算在令牌层与 QML 里各写一次。
const QString kOsdEnabled = QStringLiteral("ui.osdEnabled");
const QString kOsdPosition = QStringLiteral("ui.osdPosition");
const QString kOsdSize = QStringLiteral("ui.osdSize");
const QString kOsdMargin = QStringLiteral("ui.osdMargin");
const QString kClickAction = QStringLiteral("mouse.clickAction");
const QString kDoubleClickAction = QStringLiteral("mouse.doubleClickAction");
const QString kWheelAction = QStringLiteral("mouse.wheelAction");
const QString kWheelVolumeStep = QStringLiteral("mouse.wheelVolumeStep");
const QString kWheelInverted = QStringLiteral("mouse.wheelInverted");
const QString kWheelSeekStepSec = QStringLiteral("mouse.wheelSeekStepSec");
const QString kChromeRevealDelayMs = QStringLiteral("ui.chromeRevealDelayMs");
const QString kSideButtonAction = QStringLiteral("mouse.sideButtonAction");
const QString kContextMenuOnRightClick = QStringLiteral("mouse.contextMenuOnRightClick");
const QString kQueuePinned = QStringLiteral("queue.pinned");
const QString kQueueWatchEnabled = QStringLiteral("queue.watchEnabled");
const QString kQueueWatchFolders = QStringLiteral("queue.watchFolders");

// ASS 样式归属只认这三个值（mpv 的 sub-ass-override）。
// 实测（2026-12-18，1280×720 纯样式样片）：mpv 的 yes 对「带样式表的 ASS」与 no 完全一样，
// 只有当某行没有样式时才用用户样式——做成第三个档位会让人点了没反应，所以只暴露三档。
// 老的 yes（以及任何写坏的值）一律按 no 处理，画面与 1.1.x 一致。
const QString normalizeAssOverride(const QString &value)
{
    const QString lowered = value.trimmed().toLower();
    if (lowered == QLatin1String("force") || lowered == QLatin1String("strip"))
        return lowered;
    return QStringLiteral("no");
}

// libass 颜色换算只认这四档（mpv 0.42 的 sub-ass-vsfilter-color-compat 实测枚举）：
//   no / basic(默认) / full / force-601。手改 toml 写坏的值一律回 basic。
// 老版本的 blur-compat 上游已移除，这里也不保留键（写了只会刷 property not found）。
const QString normalizeAssColorCompat(const QString &value)
{
    const QString lowered = value.trimmed().toLower();
    if (lowered == QLatin1String("no") || lowered == QLatin1String("full")
        || lowered == QLatin1String("force-601"))
        return lowered;
    return QStringLiteral("basic");
}

// 均衡预设只认这几档；写坏的（旧配置、手改 toml、未来删掉的档）一律按 off，
// 免得拿着一个不存在的 id 去拼滤镜链、最后 af 整条写失败。
// custom = 十段自定义，配 audio.eqBands 使用（2.3.0）。
const QString normalizeAudioEq(const QString &value)
{
    const QString lowered = value.trimmed().toLower();
    if (lowered == QLatin1String("vocal") || lowered == QLatin1String("bass")
        || lowered == QLatin1String("cinema") || lowered == QLatin1String("bright")
        || lowered == QLatin1String("custom"))
        return lowered;
    return QStringLiteral("off");
}

// 十段增益一律归一成「10 个逗号分隔的数字、单位 dB、夹在 ±12」：
//   - 少写/多写/写坏 → 缺的补 0，多的丢，坏的那段按 0；
//   - 统一一位小数输出，配置里不会出现 "3.0000000001" 这种脏值。
// 归一的结果同时充当"是否写过"的判据（全 0 与原值相等时 setter 不落盘）。
QString normalizeEqBands(const QString &value)
{
    QStringList parts = value.split(QLatin1Char(','), Qt::SkipEmptyParts);
    QStringList out;
    for (int i = 0; i < kEqBandCount; ++i) {
        double gain = 0.0;
        if (i < parts.size()) {
            bool ok = false;
            const double parsed = parts.at(i).trimmed().toDouble(&ok);
            if (ok && qIsFinite(parsed))
                gain = qBound(-12.0, parsed, 12.0);
        }
        out << QString::number(gain, 'f', 1);
    }
    return out.join(QLatin1Char(','));
}

// 命名曲线读入时也纠一遍：空名丢、bands 走同一套归一（十段/夹 ±12/一位小数）、
// 同名只留最后一条。配置被手改成两条同名或塞进半截值，界面拿到的仍是干净数据。
// 上限 16 条：这是"记住几组自己调过的声音"，不是预设市场。
QJsonArray normalizeEqCurves(const QJsonArray &raw)
{
    QJsonArray out;
    for (const QJsonValue &item : raw) {
        const QJsonObject obj = item.toObject();
        const QString name =
            obj.value(QStringLiteral("name")).toString().trimmed().left(Preferences::kMaxEqCurveName);
        if (name.isEmpty())
            continue;
        QJsonObject entry;
        entry.insert(QStringLiteral("name"), name);
        entry.insert(QStringLiteral("bands"),
                     normalizeEqBands(obj.value(QStringLiteral("bands")).toString()));
        for (int i = out.size() - 1; i >= 0; --i) {
            if (out.at(i).toObject().value(QStringLiteral("name")).toString() == name)
                out.removeAt(i);
        }
        if (out.size() >= Preferences::kMaxEqCurves)
            continue;
        out.append(entry);
    }
    return out;
}

// 递归统计目录字节数（只用于展示占用，忽略符号链接与错误）。
qint64 dirBytes(const QString &path)
{
    qint64 total = 0;
    QDir dir(path);
    if (!dir.exists())
        return 0;
    const QFileInfoList entries = dir.entryInfoList(
        QDir::Files | QDir::Dirs | QDir::NoDotAndDotDot | QDir::Hidden);
    for (const QFileInfo &info : entries) {
        if (info.isDir())
            total += dirBytes(info.absoluteFilePath());
        else
            total += info.size();
    }
    return total;
}

QString humanBytes(qint64 bytes)
{
    const double kb = 1024.0;
    if (bytes < kb)
        return QStringLiteral("%1 B").arg(bytes);
    if (bytes < kb * kb)
        return QStringLiteral("%1 KB").arg(QString::number(bytes / kb, 'f', 1));
    if (bytes < kb * kb * kb)
        return QStringLiteral("%1 MB").arg(QString::number(bytes / (kb * kb), 'f', 1));
    return QStringLiteral("%1 GB").arg(QString::number(bytes / (kb * kb * kb), 'f', 2));
}

QString defaultScreenshotDir()
{
    QString base = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    if (base.isEmpty())
        base = QDir::homePath();
    return QDir(base).filePath(QStringLiteral("Palune"));
}

// 系统深浅色：只问 QStyleHints（Windows 上对应 AppsUseLightTheme，macOS 对应外观设置）。
// 没有 QGuiApplication 时（单测、纯控制台探针）按深色返回，与 1.6.x 的既有观感一致，
// 免得探针在没有窗口的环境里拿到一个和实机不同的判定。
bool systemPrefersDark()
{
    if (auto *gui = qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        return gui->styleHints()->colorScheme() == Qt::ColorScheme::Dark;
    return true;
}
} // namespace

Preferences::Preferences(Settings *settings, MpvClient *player, UpdateService *updater,
                         CompactController *compact, ActionRegistry *actions, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
    , m_player(player)
    , m_updater(updater)
    , m_compact(compact)
    , m_actions(actions)
{
    reload();

    // 系统「减少动态效果」：只在构造时读一次。SPI_GETCLIENTAREAANIMATION 为 0 表示
    // 用户要的是「动画关掉」，这是无障碍要求，令牌层会把它当 dur-0 的总闸。
    // 读失败按「未开启」处理——宁可多播一次动效，也不要无端把界面弄成硬切。
#ifdef Q_OS_WIN
    BOOL animationsOn = TRUE;
    if (SystemParametersInfoW(SPI_GETCLIENTAREAANIMATION, 0, &animationsOn, 0))
        m_systemReduceMotion = !animationsOn;
#endif

    // auto 档下系统换了深浅色，令牌要立刻跟着换：不连这个信号就只能等下次启动，
    // 用户看到的是「系统已经切白了，播放器还是黑的」。
    if (auto *gui = qobject_cast<QGuiApplication *>(QCoreApplication::instance())) {
        connect(gui->styleHints(), &QStyleHints::colorSchemeChanged, this, [this] {
            if (m_appearance == QLatin1String("auto"))
                emit appearanceChanged();
        });
    }

    // 键位覆盖：settings.toml 的 [keys] 表按 actionId 存键位字符串，空串表示解绑。
    rebuildKeyOverrides();
}

// ---------------------------------------------------------------------------
// 读取
// ---------------------------------------------------------------------------

QString Preferences::stringValue(const QString &key, const QString &fallback) const
{
    if (!m_settings)
        return fallback;
    const QVariant raw = m_settings->value(key);
    if (!raw.isValid() || raw.toString().isEmpty())
        return fallback;
    return raw.toString();
}

bool Preferences::boolValue(const QString &key, bool fallback) const
{
    if (!m_settings || !m_settings->value(key).isValid())
        return fallback;
    return m_settings->value(key).toBool();
}

int Preferences::intValue(const QString &key, int fallback) const
{
    if (!m_settings || !m_settings->value(key).isValid())
        return fallback;
    bool ok = false;
    const int value = m_settings->value(key).toInt(&ok);
    return ok ? value : fallback;
}

double Preferences::doubleValue(const QString &key, double fallback) const
{
    if (!m_settings || !m_settings->value(key).isValid())
        return fallback;
    bool ok = false;
    const double value = m_settings->value(key).toDouble(&ok);
    return ok ? value : fallback;
}

void Preferences::reload()
{
    m_compactBreakpoint = CompactController::kDefaultBreakpoint;
    if (m_compact) {
        m_compactBreakpoint = m_compact->breakpoint();
    } else if (m_settings) {
        m_compactBreakpoint = intValue(kCompactBelow.arg(QStringLiteral("A")),
                                       CompactController::kDefaultBreakpoint);
    }

    m_restoreLastSession = boolValue(kRestoreSession, false);
    m_autoPlay = boolValue(kAutoPlay, true);
    m_startupShowLibrary = boolValue(kStartupShowLibrary, false);
    m_startMaximized = boolValue(kStartMax, false);
    m_closeToTray = boolValue(kCloseToTray, false);
    m_minimizeToTray = boolValue(kMinimizeToTray, false);
    m_confirmExit = boolValue(kConfirmExit, false);
    m_logLevel = stringValue(QStringLiteral("diag.logLevel"), QStringLiteral("info"));

    m_hwdecMode = stringValue(kHwdec, QStringLiteral("auto"));
    m_cacheSeconds = intValue(kCache, 0);
    m_toneMapping = boolValue(kToneMapping, true);
    m_targetPeakNits = intValue(kTargetPeak, 1000);
    m_hdrPassthrough = boolValue(kHdrPassthrough, false);
    m_hdrComputePeak = boolValue(kHdrComputePeak, false);
    m_deinterlace = stringValue(kDeinterlace, QStringLiteral("auto"));
    m_scaleAlgorithm = stringValue(kScaleAlgorithm, QStringLiteral("auto"));
    // 裁切四边与画质滑杆读盘时都夹一次：手改配置文件写出 200% 或 -999 也不该让画面消失。
    m_cropLeft = qBound(0, intValue(kCropLeft, 0), 40);
    m_cropTop = qBound(0, intValue(kCropTop, 0), 40);
    m_cropRight = qBound(0, intValue(kCropRight, 0), 40);
    m_cropBottom = qBound(0, intValue(kCropBottom, 0), 40);
    m_debandStrength = qBound(0, intValue(kDebandStrength, 0), 3);
    m_videoBrightness = qBound(-100, intValue(kVideoBrightness, 0), 100);
    m_videoContrast = qBound(-100, intValue(kVideoContrast, 0), 100);
    m_videoSaturation = qBound(-100, intValue(kVideoSaturation, 0), 100);
    m_videoGamma = qBound(-100, intValue(kVideoGamma, 0), 100);
    m_targetPrim = stringValue(kTargetPrim, QStringLiteral("auto"));
    m_targetTrc = stringValue(kTargetTrc, QStringLiteral("auto"));
    m_iccProfile = stringValue(kIccProfile, QString());
    m_iccAuto = boolValue(kIccAuto, true);
    m_sharpenLevel = qBound(0, intValue(kSharpenLevel, 0), 3);
    m_resumePlayback = boolValue(kResume, true);
    m_autoNext = boolValue(kAutoNext, false);
    m_loopMode = normalizeLoopMode(stringValue(kLoopMode, QStringLiteral("off")));
    // 只认 play / append；写坏的值按 play 处理（默认档是「拖进来就播」，符合大多数人的直觉）。
    m_dropAction = stringValue(kDropAction, QStringLiteral("play")) == QStringLiteral("append")
                       ? QStringLiteral("append")
                       : QStringLiteral("play");
    // 上限 600 秒：片头/片尾都是「几分钟级」的配置，比这更长的更像误输入，
    // 直接夹住比让它跳到一个随意位置好。
    m_introSkipSeconds = qBound(0, intValue(kIntroSkip, 0), 600);
    m_outroSkipSeconds = qBound(0, intValue(kOutroSkip, 0), 600);
    m_fitWindowToVideo = boolValue(kFitWindowToVideo, true);

    m_subtitleFontSize = intValue(kSubFont, 15);
    m_subtitleColor = stringValue(kSubColor, QStringLiteral("#ffffff"));
    m_subtitleOutline = doubleValue(kSubOutline, 1.0);
    m_subtitleDelay = doubleValue(kSubDelay, 0.0);
    m_subtitlePosition = intValue(kSubPos, 8);
    m_secondarySubtitlePos = intValue(kSubSecondaryPos, 18);
    m_secondarySubtitleDelay = qBound(-10.0, doubleValue(kSubSecondaryDelay, 0.0), 10.0);
    m_autoLoadSubtitles = boolValue(kSubAuto, true);
    m_subtitleEncoding = stringValue(kSubEncoding, QStringLiteral("auto"));
    m_openSubtitleApiKey = stringValue(kSubApiKey, QString());
    m_subtitleFontFamily = stringValue(kSubFontFamily, QString());
    m_subtitleWeight = stringValue(kSubWeight, QStringLiteral("normal"));
    m_subtitleBackground = stringValue(kSubBackground, QStringLiteral("#00000000"));
    m_subtitleShadow = doubleValue(kSubShadow, 0.0);
    m_subtitleSpacing = doubleValue(kSubSpacing, 0.5);
    m_subtitleAssOverride = normalizeAssOverride(
        stringValue(kSubAssOverride, QStringLiteral("no")));
    m_subtitleAssColorCompat = normalizeAssColorCompat(
        stringValue(kSubAssColorCompat, QStringLiteral("basic")));
    m_screenshotDir = stringValue(kScreenshotDir, defaultScreenshotDir());

    m_audioDevice = stringValue(kAudioDevice, QStringLiteral("auto"));
    m_audioChannels = stringValue(kAudioChannels, QStringLiteral("auto"));
    m_audioDelay = doubleValue(kAudioDelay, 0.0);
    m_audioGain = doubleValue(kAudioGain, 0.0);
    m_audioSpdif = boolValue(kAudioSpdif, false);
    m_audioNormalizeDownmix = boolValue(kAudioNormalizeDownmix, false);
    m_audioNormalize = boolValue(kAudioNormalize, false);
    m_audioNightMode = boolValue(kAudioNightMode, false);
    m_audioEq = normalizeAudioEq(stringValue(kAudioEq, QStringLiteral("off")));
    m_audioEqBands = normalizeEqBands(stringValue(kAudioEqBands, QString()));
    // 曲线是本机手写进配置也不会炸的字段：解析失败就当没存过，不拦启动。
    m_audioEqCurves = normalizeEqCurves(
        QJsonDocument::fromJson(stringValue(kAudioEqCurves, QString()).toUtf8()).array());
    m_systemMediaControls = boolValue(kSystemMediaControls, true);
    const QVariant rawFormats = m_settings ? m_settings->value(kAssociationFormats) : QVariant();
    m_associationFormats = rawFormats.isValid() ? rawFormats.toStringList() : mediaSuffixes();

    m_updateChannel = stringValue(kUpdateChannel, QStringLiteral("stable"));
    m_autoCheckUpdates = boolValue(kAutoCheck, true);
    m_updateProxy = stringValue(kUpdateProxy, QStringLiteral("system"));
    m_downloadDir = stringValue(kDownloadDir, QString());

    m_thumbCacheLimitMb = intValue(kThumbCacheLimit, 2000);
    m_logRetentionDays = intValue(kLogRetention, 14);
    m_language = stringValue(kLanguage, QStringLiteral("system"));
    if (m_language != QLatin1String("zh_CN") && m_language != QLatin1String("en_US"))
        m_language = QStringLiteral("system");

    m_panelDock = stringValue(kPanelDock, QStringLiteral("auto"));
    // 认 auto/float/squeeze 三档；写坏的值回 auto（按皮肤身份取，最不容易出怪形态）。
    if (m_panelDock != QLatin1String("auto") && m_panelDock != QLatin1String("float")
        && m_panelDock != QLatin1String("squeeze"))
        m_panelDock = QStringLiteral("auto");

    m_appearance = stringValue(kAppearance, QStringLiteral("auto"));
    // 写坏的值按 auto：宁可跟系统，也不要停在一套谁也不认识的配色上。
    if (m_appearance != QLatin1String("light") && m_appearance != QLatin1String("dark"))
        m_appearance = QStringLiteral("auto");

    // 界面自定义四组：每项只认自己的合法档，写坏一律回标准档（界面不会因为一个坏值变形）。
    m_fontTier = stringValue(kFontTier, QStringLiteral("standard"));
    if (m_fontTier != QLatin1String("small") && m_fontTier != QLatin1String("large"))
        m_fontTier = QStringLiteral("standard");
    m_motionTier = stringValue(kMotionTier, QStringLiteral("full"));
    if (m_motionTier != QLatin1String("reduced") && m_motionTier != QLatin1String("off"))
        m_motionTier = QStringLiteral("full");
    m_chromeAutoHide = stringValue(kChromeAutoHide, QStringLiteral("2.5s"));
    if (m_chromeAutoHide != QLatin1String("5s") && m_chromeAutoHide != QLatin1String("10s")
            && m_chromeAutoHide != QLatin1String("never"))
        m_chromeAutoHide = QStringLiteral("2.5s");
    m_queueDockWidthTier = stringValue(kQueueDockWidthTier, QStringLiteral("standard"));
    if (m_queueDockWidthTier != QLatin1String("narrow") && m_queueDockWidthTier != QLatin1String("wide"))
        m_queueDockWidthTier = QStringLiteral("standard");

    // 2.2 强调色种子：只认小写 #rrggbb（令牌层的正则同口径），其余一律清空 = 皮肤默认。
    // 手改 toml 写 "red"/"#fff"/空 都不会让界面停在一套算不出对比度的配色上。
    m_accentSeed = stringValue(kAccentSeed, QString()).trimmed().toLower();
    {
        static const QRegularExpression seedPattern(QStringLiteral("^#[0-9a-f]{6}$"));
        if (!seedPattern.match(m_accentSeed).hasMatch())
            m_accentSeed.clear();
    }
    m_chromeStyle = stringValue(kChromeStyle, QStringLiteral("tinted"));
    if (m_chromeStyle != QLatin1String("solid") && m_chromeStyle != QLatin1String("glass"))
        m_chromeStyle = QStringLiteral("tinted");
    // 不透明度：0 与负数会让底板彻底消失、1 以上等于实色（有实色档），一律回默认 0.92。
    // 低于令牌层下限的合法值不在这里夹——下限属于「明暗相关」的规则，只有令牌层知道。
    m_chromeOpacity = doubleValue(kChromeOpacity, 0.92);
    if (!(m_chromeOpacity > 0.0 && m_chromeOpacity <= 1.0))
        m_chromeOpacity = 0.92;
    // 悬停预览默认开：不点不动，只是把目标时间先亮出来，关掉也不丢任何功能。
    m_seekPreview = boolValue(kSeekPreview, true);
    // 缩略图默认开、中档：默认就比「只有时间」好定位，又不会把气泡撑得挡画面。
    // 档位只认四档（beta24 起小/中/大/特大），别的值（旧配置、手改成奇怪名字）一律回中档。
    m_seekThumb = boolValue(kSeekThumb, true);
    m_seekThumbSize = stringValue(kSeekThumbSize, QStringLiteral("medium"));
    if (m_seekThumbSize != QLatin1String("small") && m_seekThumbSize != QLatin1String("medium")
        && m_seekThumbSize != QLatin1String("large") && m_seekThumbSize != QLatin1String("xlarge"))
        m_seekThumbSize = QStringLiteral("medium");

    // 调整提示默认开、顶部居中、标准宽度：中间偏上是画面主体，压那儿必然挡内容。
    // 位置只认三档、尺寸只认三档，别的值一律回默认，免得旧配置或手改成不可渲染的值。
    m_osdEnabled = boolValue(kOsdEnabled, true);
    m_osdPosition = stringValue(kOsdPosition, QStringLiteral("top"));
    if (m_osdPosition != QLatin1String("top") && m_osdPosition != QLatin1String("center")
        && m_osdPosition != QLatin1String("bottom"))
        m_osdPosition = QStringLiteral("top");
    m_osdSize = stringValue(kOsdSize, QStringLiteral("standard"));
    if (m_osdSize != QLatin1String("narrow") && m_osdSize != QLatin1String("standard")
        && m_osdSize != QLatin1String("wide"))
        m_osdSize = QStringLiteral("standard");
    m_osdMargin = stringValue(kOsdMargin, QStringLiteral("standard"));
    if (m_osdMargin != QLatin1String("tight") && m_osdMargin != QLatin1String("standard")
        && m_osdMargin != QLatin1String("loose"))
        m_osdMargin = QStringLiteral("standard");

    // 鼠标：默认沿用 2.9 及以前的实际行为（单击暂停、双击全屏、滚轮音量 5%）。
    m_clickAction = stringValue(kClickAction, QStringLiteral("playPause"));
    if (m_clickAction != QLatin1String("playPause") && m_clickAction != QLatin1String("none"))
        m_clickAction = QStringLiteral("playPause");
    m_doubleClickAction = stringValue(kDoubleClickAction, QStringLiteral("fullscreen"));
    if (m_doubleClickAction != QLatin1String("fullscreen")
        && m_doubleClickAction != QLatin1String("playPause")
        && m_doubleClickAction != QLatin1String("none"))
        m_doubleClickAction = QStringLiteral("fullscreen");
    m_wheelAction = stringValue(kWheelAction, QStringLiteral("volume"));
    if (m_wheelAction != QLatin1String("volume") && m_wheelAction != QLatin1String("seek"))
        m_wheelAction = QStringLiteral("volume");
    m_wheelVolumeStep = intValue(kWheelVolumeStep, 5);
    if (m_wheelVolumeStep != 1 && m_wheelVolumeStep != 2 && m_wheelVolumeStep != 5)
        m_wheelVolumeStep = 5;
    m_wheelInverted = boolValue(kWheelInverted, false);
    m_wheelSeekStepSec = intValue(kWheelSeekStepSec, 10);
    if (m_wheelSeekStepSec != 3 && m_wheelSeekStepSec != 5 && m_wheelSeekStepSec != 10)
        m_wheelSeekStepSec = 10;
    m_chromeRevealDelayMs = intValue(kChromeRevealDelayMs, 0);
    if (m_chromeRevealDelayMs != 0 && m_chromeRevealDelayMs != 150 && m_chromeRevealDelayMs != 300)
        m_chromeRevealDelayMs = 0;
    m_sideButtonAction = stringValue(kSideButtonAction, QStringLiteral("prevEpisode"));
    if (m_sideButtonAction != QLatin1String("prevEpisode")
        && m_sideButtonAction != QLatin1String("nextEpisode")
        && m_sideButtonAction != QLatin1String("none"))
        m_sideButtonAction = QStringLiteral("prevEpisode");
    m_contextMenuOnRightClick = boolValue(kContextMenuOnRightClick, true);

    m_queuePinned = boolValue(kQueuePinned, false);
    // 监控默认关：这是"替用户动队列"的自动化，必须由用户显式打开。
    m_queueWatchEnabled = boolValue(kQueueWatchEnabled, false);
    const QVariant rawWatch = m_settings ? m_settings->value(kQueueWatchFolders) : QVariant();
    m_queueWatchFolders = rawWatch.isValid() ? rawWatch.toStringList() : QStringList();
}

// ---------------------------------------------------------------------------
// 写入（即时落盘）
// ---------------------------------------------------------------------------

void Preferences::store(const QString &key, const QVariant &value)
{
    if (!m_settings)
        return;
    m_settings->setValue(key, value);
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("设置写入失败 %1：%2").arg(key, error));
}

void Preferences::setCompactBreakpoint(int value)
{
    const int clamped = qBound(CompactController::kMinBreakpoint, value,
                               CompactController::kMaxBreakpoint);
    if (clamped == m_compactBreakpoint)
        return;
    m_compactBreakpoint = clamped;
    const QString theme = m_compact ? m_compact->themeId() : QStringLiteral("A");
    store(kCompactBelow.arg(theme), clamped);
    if (m_compact)
        m_compact->reloadBreakpoint();
    emit preferencesChanged();
}

void Preferences::setRestoreLastSession(bool value)
{
    if (value == m_restoreLastSession) return;
    m_restoreLastSession = value;
    store(kRestoreSession, value);
    emit preferencesChanged();
}

void Preferences::setAutoPlay(bool value)
{
    if (value == m_autoPlay) return;
    m_autoPlay = value;
    store(kAutoPlay, value);
    emit preferencesChanged();
}

void Preferences::setStartupShowLibrary(bool value)
{
    if (value == m_startupShowLibrary) return;
    m_startupShowLibrary = value;
    store(kStartupShowLibrary, value);
    emit preferencesChanged();
}

void Preferences::setStartMaximized(bool value)
{
    if (value == m_startMaximized) return;
    m_startMaximized = value;
    store(kStartMax, value);
    emit preferencesChanged();
}

void Preferences::setCloseToTray(bool value)
{
    if (value == m_closeToTray) return;
    m_closeToTray = value;
    store(kCloseToTray, value);
    emit preferencesChanged();
}

void Preferences::setMinimizeToTray(bool value)
{
    if (value == m_minimizeToTray) return;
    m_minimizeToTray = value;
    store(kMinimizeToTray, value);
    emit preferencesChanged();
}

void Preferences::setConfirmExit(bool value)
{
    if (value == m_confirmExit) return;
    m_confirmExit = value;
    store(kConfirmExit, value);
    emit preferencesChanged();
}

void Preferences::setLogLevel(const QString &value)
{
    const QString normalized = value.toLower();
    if (normalized == m_logLevel) return;
    if (!Log::setMinimumLevelName(normalized)) {
        Log::warn(QStringLiteral("非法日志级别：%1").arg(value));
        return;
    }
    m_logLevel = normalized;
    store(QStringLiteral("diag.logLevel"), normalized);
    emit preferencesChanged();
}

void Preferences::setHwdecMode(const QString &value)
{
    if (value == m_hwdecMode) return;
    m_hwdecMode = value;
    store(kHwdec, value);
    applyPlayback();
    emit preferencesChanged();
}

void Preferences::setCacheSeconds(int value)
{
    value = qBound(0, value, 120);
    if (value == m_cacheSeconds) return;
    m_cacheSeconds = value;
    store(kCache, value);
    applyPlayback();
    emit preferencesChanged();
}

void Preferences::setToneMapping(bool value)
{
    if (value == m_toneMapping) return;
    m_toneMapping = value;
    store(kToneMapping, value);
    applyPlayback();
    emit preferencesChanged();
}

void Preferences::setTargetPeakNits(int value)
{
    value = qBound(200, value, 2000);
    if (value == m_targetPeakNits) return;
    m_targetPeakNits = value;
    store(kTargetPeak, value);
    applyPlayback();
    emit preferencesChanged();
}

void Preferences::setHdrPassthrough(bool value)
{
    if (value == m_hdrPassthrough) return;
    m_hdrPassthrough = value;
    store(kHdrPassthrough, value);
    applyPlayback();
    emit preferencesChanged();
}

void Preferences::setHdrComputePeak(bool value)
{
    if (value == m_hdrComputePeak) return;
    m_hdrComputePeak = value;
    store(kHdrComputePeak, value);
    applyPlayback();
    emit preferencesChanged();
}

void Preferences::setDeinterlace(const QString &value)
{
    if (value == m_deinterlace) return;
    m_deinterlace = value;
    store(kDeinterlace, value);
    applyPlayback();
    emit preferencesChanged();
}

void Preferences::setScaleAlgorithm(const QString &value)
{
    if (value == m_scaleAlgorithm) return;
    m_scaleAlgorithm = value;
    store(kScaleAlgorithm, value);
    applyPlayback();
    emit preferencesChanged();
}

void Preferences::setCropLeft(int value)
{
    const int bounded = qBound(0, value, 40);
    if (bounded == m_cropLeft) return;
    m_cropLeft = bounded;
    store(kCropLeft, bounded);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setCropTop(int value)
{
    const int bounded = qBound(0, value, 40);
    if (bounded == m_cropTop) return;
    m_cropTop = bounded;
    store(kCropTop, bounded);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setCropRight(int value)
{
    const int bounded = qBound(0, value, 40);
    if (bounded == m_cropRight) return;
    m_cropRight = bounded;
    store(kCropRight, bounded);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setCropBottom(int value)
{
    const int bounded = qBound(0, value, 40);
    if (bounded == m_cropBottom) return;
    m_cropBottom = bounded;
    store(kCropBottom, bounded);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setDebandStrength(int value)
{
    const int bounded = qBound(0, value, 3);
    if (bounded == m_debandStrength) return;
    m_debandStrength = bounded;
    store(kDebandStrength, bounded);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setVideoBrightness(int value)
{
    const int bounded = qBound(-100, value, 100);
    if (bounded == m_videoBrightness) return;
    m_videoBrightness = bounded;
    store(kVideoBrightness, bounded);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setVideoContrast(int value)
{
    const int bounded = qBound(-100, value, 100);
    if (bounded == m_videoContrast) return;
    m_videoContrast = bounded;
    store(kVideoContrast, bounded);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setVideoSaturation(int value)
{
    const int bounded = qBound(-100, value, 100);
    if (bounded == m_videoSaturation) return;
    m_videoSaturation = bounded;
    store(kVideoSaturation, bounded);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setVideoGamma(int value)
{
    const int bounded = qBound(-100, value, 100);
    if (bounded == m_videoGamma) return;
    m_videoGamma = bounded;
    store(kVideoGamma, bounded);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setTargetPrim(const QString &value)
{
    if (value == m_targetPrim) return;
    m_targetPrim = value;
    store(kTargetPrim, value);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setTargetTrc(const QString &value)
{
    if (value == m_targetTrc) return;
    m_targetTrc = value;
    store(kTargetTrc, value);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setIccProfile(const QString &value)
{
    // 文件被删掉后不要在每次启动都往 mpv 塞一条坏路径：这里不校验存在性，
    // 校验放在 chooseIccProfile 的选择环节（用户当场就知道选了什么）。
    if (value == m_iccProfile) return;
    m_iccProfile = value;
    store(kIccProfile, value);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setIccAuto(bool value)
{
    if (value == m_iccAuto) return;
    m_iccAuto = value;
    store(kIccAuto, value);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setSharpenLevel(int value)
{
    const int bounded = qBound(0, value, 3);
    if (bounded == m_sharpenLevel) return;
    m_sharpenLevel = bounded;
    store(kSharpenLevel, bounded);
    applyPicture();
    emit preferencesChanged();
}

void Preferences::setResumePlayback(bool value)
{
    if (value == m_resumePlayback) return;
    m_resumePlayback = value;
    store(kResume, value);
    emit preferencesChanged();
}

void Preferences::setAutoNext(bool value)
{
    if (value == m_autoNext) return;
    m_autoNext = value;
    store(kAutoNext, value);
    emit preferencesChanged();
}

void Preferences::setLoopMode(const QString &value)
{
    const QString mode = normalizeLoopMode(value);
    if (mode == m_loopMode) return;
    m_loopMode = mode;
    store(kLoopMode, mode);
    // 即时生效：切到 one 时 loop-file 立刻写进 mpv，切出去立刻清掉。
    // all 档这里不写任何 mpv 属性，由 WindowController 在 end-file 时处理队列回绕。
    if (m_player)
        m_player->setLoopFile(loopFileEnabled(mode));
    emit preferencesChanged();
}

void Preferences::setDropAction(const QString &value)
{
    const QString mode = value == QStringLiteral("append") ? QStringLiteral("append")
                                                          : QStringLiteral("play");
    if (mode == m_dropAction) return;
    m_dropAction = mode;
    store(kDropAction, mode);
    emit preferencesChanged();
}

void Preferences::setIntroSkipSeconds(int value)
{
    value = qBound(0, value, 600);
    if (value == m_introSkipSeconds) return;
    m_introSkipSeconds = value;
    store(kIntroSkip, value);
    emit preferencesChanged();
}

void Preferences::setOutroSkipSeconds(int value)
{
    value = qBound(0, value, 600);
    if (value == m_outroSkipSeconds) return;
    m_outroSkipSeconds = value;
    store(kOutroSkip, value);
    emit preferencesChanged();
}

void Preferences::setFitWindowToVideo(bool value)
{
    if (value == m_fitWindowToVideo) return;
    m_fitWindowToVideo = value;
    store(kFitWindowToVideo, value);
    emit preferencesChanged();
}

void Preferences::setSubtitleFontSize(int value)
{
    value = qBound(8, value, 64);
    if (value == m_subtitleFontSize) return;
    m_subtitleFontSize = value;
    store(kSubFont, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitleColor(const QString &value)
{
    if (value == m_subtitleColor) return;
    m_subtitleColor = value;
    store(kSubColor, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitleOutline(double value)
{
    value = qBound(0.0, value, 6.0);
    if (qFuzzyCompare(value + 1.0, m_subtitleOutline + 1.0)) return;
    m_subtitleOutline = value;
    store(kSubOutline, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitleDelay(double value)
{
    value = qBound(-10.0, value, 10.0);
    if (qFuzzyCompare(value + 1.0, m_subtitleDelay + 1.0)) return;
    m_subtitleDelay = value;
    store(kSubDelay, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitlePosition(int value)
{
    value = qBound(0, 40, value);
    if (value == m_subtitlePosition) return;
    m_subtitlePosition = value;
    store(kSubPos, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSecondarySubtitlePos(int value)
{
    value = qBound(0, value, 60);
    if (value == m_secondarySubtitlePos) return;
    m_secondarySubtitlePos = value;
    store(kSubSecondaryPos, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setAutoLoadSubtitles(bool value)
{
    if (value == m_autoLoadSubtitles) return;
    m_autoLoadSubtitles = value;
    store(kSubAuto, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitleEncoding(const QString &value)
{
    if (value == m_subtitleEncoding) return;
    m_subtitleEncoding = value;
    store(kSubEncoding, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setOpenSubtitleApiKey(const QString &value)
{
    const QString trimmed = value.trimmed();
    if (trimmed == m_openSubtitleApiKey) return;
    m_openSubtitleApiKey = trimmed;
    store(kSubApiKey, trimmed);
    emit preferencesChanged();
}

void Preferences::setSubtitleFontFamily(const QString &value)
{
    const QString trimmed = value.trimmed();
    if (trimmed == m_subtitleFontFamily) return;
    m_subtitleFontFamily = trimmed;
    store(kSubFontFamily, trimmed);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitleWeight(const QString &value)
{
    const QString weight = value == QLatin1String("bold") ? QStringLiteral("bold")
                                                          : QStringLiteral("normal");
    if (weight == m_subtitleWeight) return;
    m_subtitleWeight = weight;
    store(kSubWeight, weight);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitleAssOverride(const QString &value)
{
    const QString normalized = normalizeAssOverride(value);
    if (normalized == m_subtitleAssOverride) return;
    m_subtitleAssOverride = normalized;
    store(kSubAssOverride, normalized);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSecondarySubtitleDelay(double value)
{
    value = qBound(-10.0, value, 10.0);
    if (qFuzzyCompare(value + 1.0, m_secondarySubtitleDelay + 1.0)) return;
    m_secondarySubtitleDelay = value;
    store(kSubSecondaryDelay, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitleAssColorCompat(const QString &value)
{
    const QString normalized = normalizeAssColorCompat(value);
    if (normalized == m_subtitleAssColorCompat) return;
    m_subtitleAssColorCompat = normalized;
    store(kSubAssColorCompat, normalized);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitleBackground(const QString &value)
{
    if (value == m_subtitleBackground) return;
    m_subtitleBackground = value;
    store(kSubBackground, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitleShadow(double value)
{
    value = qBound(0.0, value, 6.0);
    if (qFuzzyCompare(value + 1.0, m_subtitleShadow + 1.0)) return;
    m_subtitleShadow = value;
    store(kSubShadow, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setSubtitleSpacing(double value)
{
    value = qBound(0.0, value, 10.0);
    if (qFuzzyCompare(value + 1.0, m_subtitleSpacing + 1.0)) return;
    m_subtitleSpacing = value;
    store(kSubSpacing, value);
    applySubtitles();
    emit preferencesChanged();
}

void Preferences::setScreenshotDir(const QString &value)
{
    if (value == m_screenshotDir) return;
    m_screenshotDir = value;
    store(kScreenshotDir, value);
    emit preferencesChanged();
}

void Preferences::setAudioDevice(const QString &value)
{
    if (value == m_audioDevice) return;
    m_audioDevice = value;
    store(kAudioDevice, value);
    applyAudio();
    emit preferencesChanged();
}

void Preferences::setAudioChannels(const QString &value)
{
    if (value == m_audioChannels) return;
    m_audioChannels = value;
    store(kAudioChannels, value);
    applyAudio();
    emit preferencesChanged();
}

void Preferences::setAudioDelay(double value)
{
    value = qBound(-10.0, value, 10.0);
    if (qFuzzyCompare(value + 1.0, m_audioDelay + 1.0)) return;
    m_audioDelay = value;
    store(kAudioDelay, value);
    applyAudio();
    emit preferencesChanged();
}

void Preferences::setAssociationFormats(const QStringList &value)
{
    QStringList normalized;
    for (const QString &suffix : value) {
        const QString lower = suffix.toLower();
        if (mediaSuffixes().contains(lower) && !normalized.contains(lower))
            normalized << lower;
    }
    normalized.sort();
    if (normalized == m_associationFormats)
        return;
    m_associationFormats = normalized;
    store(kAssociationFormats, normalized);
    emit preferencesChanged();
}

void Preferences::setAudioGain(double value)
{
    value = qBound(-20.0, value, 20.0);
    if (qFuzzyCompare(value + 1.0, m_audioGain + 1.0)) return;
    m_audioGain = value;
    store(kAudioGain, value);
    applyAudio();
    emit preferencesChanged();
}

void Preferences::setAudioSpdif(bool value)
{
    if (value == m_audioSpdif) return;
    m_audioSpdif = value;
    store(kAudioSpdif, value);
    applyAudio();
    emit preferencesChanged();
}

void Preferences::setAudioNormalizeDownmix(bool value)
{
    if (value == m_audioNormalizeDownmix) return;
    m_audioNormalizeDownmix = value;
    store(kAudioNormalizeDownmix, value);
    applyAudio();
    emit preferencesChanged();
}

void Preferences::setAudioNormalize(bool value)
{
    if (value == m_audioNormalize) return;
    m_audioNormalize = value;
    store(kAudioNormalize, value);
    applyAudio();
    emit preferencesChanged();
}

void Preferences::setAudioNightMode(bool value)
{
    if (value == m_audioNightMode) return;
    m_audioNightMode = value;
    store(kAudioNightMode, value);
    applyAudio();
    emit preferencesChanged();
}

void Preferences::setAudioEq(const QString &value)
{
    const QString normalized = normalizeAudioEq(value);
    if (normalized == m_audioEq) return;
    m_audioEq = normalized;
    store(kAudioEq, normalized);
    applyAudio();
    emit preferencesChanged();
}

void Preferences::setAudioEqBands(const QString &value)
{
    const QString normalized = normalizeEqBands(value);
    if (normalized == m_audioEqBands) return;
    m_audioEqBands = normalized;
    store(kAudioEqBands, normalized);
    applyAudio();
    emit preferencesChanged();
}

void Preferences::setAudioEqBand(int index, double gain)
{
    // 滑杆一次只改一段：读回当前十段、替换第 index 段、整串写回。
    // 走 setAudioEqBands 才不会漏掉归一化与 af 重写。
    if (index < 0 || index >= kEqBandCount)
        return;
    QStringList parts = m_audioEqBands.split(QLatin1Char(','));
    while (parts.size() < kEqBandCount)
        parts << QStringLiteral("0.0");
    parts[index] = QString::number(qBound(-12.0, gain, 12.0), 'f', 1);
    setAudioEqBands(parts.join(QLatin1Char(',')));
}

QVariantList Preferences::audioEqBandCenters() const
{
    // 单一来源：频段表在 MpvClient 里（拼链要用同一份），界面只负责显示。
    QVariantList out;
    for (int hz : MpvClient::eqBandCenters())
        out.append(hz);
    return out;
}

void Preferences::resetAudioEqBands()
{
    setAudioEqBands(QString());
}

// 命名曲线只存「十段值 + 名字」，不改拼链：应用一条曲线就是把它的 bands 写进 audioEqBands。
// 换布局、换主题都不影响它，因为链始终按当前 audioEq/audioEqBands 现拼。
QVariantList Preferences::audioEqCurves() const
{
    QVariantList out;
    for (const QJsonValue &item : m_audioEqCurves) {
        const QJsonObject obj = item.toObject();
        QVariantMap map;
        map.insert(QStringLiteral("name"), obj.value(QStringLiteral("name")).toString());
        map.insert(QStringLiteral("bands"), obj.value(QStringLiteral("bands")).toString());
        out.append(map);
    }
    return out;
}

void Preferences::storeAudioEqCurves()
{
    store(kAudioEqCurves,
          QString::fromUtf8(QJsonDocument(m_audioEqCurves).toJson(QJsonDocument::Compact)));
}

bool Preferences::saveAudioEqCurve(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return false;  // 空名字不落盘：没有名字就没法在下一次启动找回它
    const QString key = trimmed.left(kMaxEqCurveName);
    QJsonArray next;
    bool exists = false;
    for (const QJsonValue &item : m_audioEqCurves) {
        if (item.toObject().value(QStringLiteral("name")).toString() != key)
            next.append(item);
        else
            exists = true;
    }
    // 到上限只挡「新名字」：同名覆盖仍然允许，否则存满之后连修一条都做不到。
    if (!exists && m_audioEqCurves.size() >= kMaxEqCurves) {
        m_audioEqNotice = QStringLiteral("已存满 %1 条曲线，先删一条再存").arg(kMaxEqCurves);
        emit preferencesChanged();
        return false;
    }
    QJsonObject entry;
    entry.insert(QStringLiteral("name"), key);
    entry.insert(QStringLiteral("bands"), m_audioEqBands);
    next.append(entry);  // 同名覆盖：旧的先剔掉，新的排到最后
    m_audioEqCurves = next;
    storeAudioEqCurves();
    Log::info(QStringLiteral("均衡器曲线已保存：%1 ← %2").arg(key, m_audioEqBands));
    emit preferencesChanged();
    return true;
}

bool Preferences::applyAudioEqCurve(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return false;
    for (const QJsonValue &item : m_audioEqCurves) {
        const QJsonObject obj = item.toObject();
        if (obj.value(QStringLiteral("name")).toString() != trimmed)
            continue;
        setAudioEqBands(obj.value(QStringLiteral("bands")).toString());
        // 只改值是听不到的：预设档不是 custom 时 af 里根本没有 equalizer 条目。
        setAudioEq(QStringLiteral("custom"));
        return true;
    }
    return false;
}

bool Preferences::removeAudioEqCurve(const QString &name)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty())
        return false;
    QJsonArray next;
    bool removed = false;
    for (const QJsonValue &item : m_audioEqCurves) {
        if (item.toObject().value(QStringLiteral("name")).toString() == trimmed) {
            removed = true;
            continue;
        }
        next.append(item);
    }
    if (!removed)
        return false;
    m_audioEqCurves = next;
    storeAudioEqCurves();
    Log::info(QStringLiteral("均衡器曲线已删除：%1").arg(trimmed));
    emit preferencesChanged();
    return true;
}

bool Preferences::moveAudioEqCurve(const QString &name, int delta)
{
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty() || delta == 0)
        return false;
    int from = -1;
    for (int i = 0; i < m_audioEqCurves.size(); ++i) {
        if (m_audioEqCurves.at(i).toObject().value(QStringLiteral("name")).toString() == trimmed) {
            from = i;
            break;
        }
    }
    if (from < 0)
        return false;
    // 只换一位：越界当作到头，不静默夹到另一端（一次点击跳完整排会让人找不着刚才那条）。
    const int to = from + (delta > 0 ? 1 : -1);
    if (to < 0 || to >= m_audioEqCurves.size())
        return false;
    QJsonArray next;
    for (int i = 0; i < m_audioEqCurves.size(); ++i) {
        if (i == from)
            next.append(m_audioEqCurves.at(to));
        else if (i == to)
            next.append(m_audioEqCurves.at(from));
        else
            next.append(m_audioEqCurves.at(i));
    }
    m_audioEqCurves = next;
    storeAudioEqCurves();
    Log::info(QStringLiteral("均衡器曲线已调整顺序：%1 %2 → %3")
                  .arg(trimmed, QString::number(from), QString::number(to)));
    emit preferencesChanged();
    return true;
}

// ── 曲线导出/导入（2.8.0）──────────────────────────────────────────────────
// 只搬「名字 + 十段」，不带本机路径、不动其它配置：这份文件要能发给别人用。
// 文件形状：{ "schema": "palune.eqCurves", "version": 1, "curves": [ { name, bands: [10 个数字] } ] }
// 也接受直接是数组、以及 bands 写成逗号串的老形状（手写与早期配置都长这样）。
namespace {

// 导入用：数组或逗号串都收；拿不到段值返回空串（＝这条不算曲线）。
QString eqBandsFromJson(const QJsonValue &value)
{
    if (value.isArray()) {
        QStringList parts;
        const QJsonArray arr = value.toArray();
        for (const QJsonValue &item : arr) {
            if (item.isDouble())
                parts << QString::number(item.toDouble(), 'f', 1);
            else if (item.isString())
                parts << item.toString().trimmed();
            else
                parts << QStringLiteral("0");
        }
        return parts.isEmpty() ? QString() : parts.join(QLatin1Char(','));
    }
    if (value.isString())
        return value.toString().trimmed();
    return QString();
}

struct EqImportCount {
    int added = 0;
    int replaced = 0;
    int skipped = 0;
    QString error;
};

// 把一段 JSON 合并进 curves：同名覆盖（保持原位）、新名字追加、总量守 kMaxEqCurves。
EqImportCount importEqCurvesInto(QJsonArray *curves, const QString &json)
{
    EqImportCount count;
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        count.error = QStringLiteral("文件读不懂：不是合法 JSON（偏移 %1）")
                          .arg(parseError.offset);
        return count;
    }
    QJsonArray incoming;
    if (doc.isArray())
        incoming = doc.array();
    else if (doc.isObject())
        incoming = doc.object().value(QStringLiteral("curves")).toArray();
    if (incoming.isEmpty()) {
        count.error = QStringLiteral("文件里没有曲线");
        return count;
    }

    for (const QJsonValue &item : incoming) {
        const QJsonObject obj = item.toObject();
        const QString name =
            obj.value(QStringLiteral("name")).toString().trimmed().left(Preferences::kMaxEqCurveName);
        const QString bands = eqBandsFromJson(obj.value(QStringLiteral("bands")));
        if (name.isEmpty() || bands.isEmpty()) {
            ++count.skipped;  // 没名字或没段值：不是一条曲线，丢并计入跳过
            continue;
        }
        QJsonObject entry;
        entry.insert(QStringLiteral("name"), name);
        entry.insert(QStringLiteral("bands"), normalizeEqBands(bands));

        int existing = -1;
        for (int i = 0; i < curves->size(); ++i) {
            if (curves->at(i).toObject().value(QStringLiteral("name")).toString() == name) {
                existing = i;
                break;
            }
        }
        if (existing >= 0) {
            curves->replace(existing, entry);  // 覆盖保持原位：导入不该把列表整个洗一遍
            ++count.replaced;
        } else if (curves->size() < Preferences::kMaxEqCurves) {
            curves->append(entry);
            ++count.added;
        } else {
            ++count.skipped;  // 到上限：多的不塞，宁可让用户自己删一条再来
        }
    }
    return count;
}

}  // namespace

QString Preferences::audioEqCurvesJson() const
{
    QJsonArray curves;
    for (const QJsonValue &item : m_audioEqCurves) {
        const QJsonObject obj = item.toObject();
        QJsonArray bands;
        const QStringList parts = obj.value(QStringLiteral("bands")).toString().split(QLatin1Char(','));
        for (const QString &part : parts) {
            bool ok = false;
            const double gain = part.trimmed().toDouble(&ok);
            bands.append(ok ? gain : 0.0);
        }
        QJsonObject entry;
        entry.insert(QStringLiteral("name"), obj.value(QStringLiteral("name")).toString());
        entry.insert(QStringLiteral("bands"), bands);
        curves.append(entry);
    }
    QJsonObject root;
    root.insert(QStringLiteral("schema"), QStringLiteral("palune.eqCurves"));
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("source"), QStringLiteral("Palune"));
    root.insert(QStringLiteral("curves"), curves);
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Indented));
}

bool Preferences::importAudioEqCurvesJson(const QString &json, QString *message)
{
    const EqImportCount count = importEqCurvesInto(&m_audioEqCurves, json);
    const bool changed = count.added + count.replaced > 0;
    QString text;
    if (!count.error.isEmpty()) {
        text = count.error;
    } else if (!changed) {
        text = QStringLiteral("没有导入任何曲线（跳过 %1 条：到上限，或名字/段值无效）").arg(count.skipped);
    } else {
        text = QStringLiteral("已导入 %1 条曲线（新增 %2、覆盖 %3）")
                   .arg(count.added + count.replaced)
                   .arg(count.added)
                   .arg(count.replaced);
        if (count.skipped > 0)
            text += QStringLiteral("，跳过 %1 条（超出 %2 条上限或名字/段值无效）")
                        .arg(count.skipped)
                        .arg(kMaxEqCurves);
    }
    if (changed) {
        storeAudioEqCurves();
        Log::info(QStringLiteral("均衡器曲线已导入：%1").arg(text));
    }
    m_audioEqNotice = text;
    emit preferencesChanged();
    if (message)
        *message = text;
    return changed;
}

QString Preferences::importAudioEqCurves(const QString &json)
{
    QString message;
    importAudioEqCurvesJson(json, &message);
    return message;
}

bool Preferences::exportAudioEqCurvesTo(const QString &path, QString *error)
{
    if (m_audioEqCurves.isEmpty()) {
        if (error)
            *error = QStringLiteral("还没有已存曲线");
        return false;
    }
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        if (error)
            *error = QStringLiteral("写不进去：%1").arg(file.errorString());
        return false;
    }
    file.write(audioEqCurvesJson().toUtf8());
    file.close();
    m_audioEqNotice = QStringLiteral("已导出 %1 条曲线：%2")
                          .arg(m_audioEqCurves.size())
                          .arg(QFileInfo(path).fileName());
    Log::info(QStringLiteral("均衡器曲线已导出：%1（%2 条）")
                  .arg(path)
                  .arg(m_audioEqCurves.size()));
    emit preferencesChanged();
    return true;
}

bool Preferences::importAudioEqCurvesFrom(const QString &path, QString *error)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error)
            *error = QStringLiteral("打不开文件：%1").arg(file.errorString());
        return false;
    }
    const QByteArray raw = file.readAll();
    file.close();
    QString message;
    const bool changed = importAudioEqCurvesJson(QString::fromUtf8(raw), &message);
    if (!changed && error)
        *error = message;
    return changed;
}

bool Preferences::exportAudioEqCurvesFile(const QString &path)
{
    QString error;
    if (exportAudioEqCurvesTo(path, &error))
        return true;
    m_audioEqNotice = QStringLiteral("导出失败：%1").arg(error);
    emit preferencesChanged();
    return false;
}

bool Preferences::importAudioEqCurvesFile(const QString &path)
{
    QString error;
    if (importAudioEqCurvesFrom(path, &error))
        return true;
    m_audioEqNotice = QStringLiteral("导入失败：%1").arg(error);
    emit preferencesChanged();
    return false;
}

void Preferences::chooseExportAudioEqCurves()
{
    if (m_audioEqCurves.isEmpty()) {
        m_audioEqNotice = QStringLiteral("还没有已存曲线，先存一条再导出");
        emit preferencesChanged();
        return;
    }
    const QString defaultPath =
        AppPaths::configDir() + QStringLiteral("/palune-eq-curves.json");
    const QString path = QFileDialog::getSaveFileName(
        nullptr, QStringLiteral("导出曲线"), defaultPath, QStringLiteral("JSON (*.json)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!exportAudioEqCurvesTo(path, &error)) {
        m_audioEqNotice = QStringLiteral("导出失败：%1").arg(error);
        emit preferencesChanged();
    }
}

void Preferences::chooseImportAudioEqCurves()
{
    const QString path = QFileDialog::getOpenFileName(
        nullptr, QStringLiteral("导入曲线"), AppPaths::configDir(),
        QStringLiteral("JSON (*.json)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!importAudioEqCurvesFrom(path, &error)) {
        m_audioEqNotice = QStringLiteral("导入失败：%1").arg(error);
        emit preferencesChanged();
    }
}

void Preferences::setAudioEqBypass(bool value)
{
    if (value == m_audioEqBypass)
        return;
    m_audioEqBypass = value;
    // 不 store：旁通是试听动作，重启要回到用户存下的音色。
    applyAudio();
    Log::info(value ? QStringLiteral("均衡器旁通：开（只改听到的链，不改十段值与预设）")
                    : QStringLiteral("均衡器旁通：关"));
    emit preferencesChanged();
}

void Preferences::setSystemMediaControls(bool value)
{
    if (value == m_systemMediaControls) return;
    m_systemMediaControls = value;
    store(kSystemMediaControls, value);
    // 生效在 AppController（它持有 SMTC 会话），这里只落盘并广播。
    emit preferencesChanged();
}

void Preferences::setUpdateChannel(const QString &value)
{
    if (value == m_updateChannel) return;
    m_updateChannel = value;
    store(kUpdateChannel, value);
    applyUpdates();
    emit preferencesChanged();
}

void Preferences::setAutoCheckUpdates(bool value)
{
    if (value == m_autoCheckUpdates) return;
    m_autoCheckUpdates = value;
    store(kAutoCheck, value);
    emit preferencesChanged();
}

void Preferences::setUpdateProxy(const QString &value)
{
    if (value == m_updateProxy) return;
    m_updateProxy = value;
    store(kUpdateProxy, value);
    applyUpdates();
    emit preferencesChanged();
}

void Preferences::setDownloadDir(const QString &value)
{
    if (value == m_downloadDir) return;
    m_downloadDir = value;
    store(kDownloadDir, value);
    applyUpdates();
    emit preferencesChanged();
}

void Preferences::setThumbCacheLimitMb(int value)
{
    value = qBound(100, value, 20000);
    if (value == m_thumbCacheLimitMb) return;
    m_thumbCacheLimitMb = value;
    store(kThumbCacheLimit, value);
    emit preferencesChanged();
}

void Preferences::setLogRetentionDays(int value)
{
    value = qBound(1, value, 365);
    if (value == m_logRetentionDays) return;
    m_logRetentionDays = value;
    store(kLogRetention, value);
    // 修改后立即清理一次，启动时还会再按当前值清理。
    purgeOldLogs();
    emit preferencesChanged();
}

void Preferences::setLanguage(const QString &value)
{
    QString normalized = value;
    if (normalized != QLatin1String("zh_CN") && normalized != QLatin1String("en_US"))
        normalized = QStringLiteral("system");
    if (normalized == m_language) return;
    m_language = normalized;
    store(kLanguage, normalized);
    // 翻译在 QApplication 启动时装载，切换后需重启才生效。
    emit preferencesChanged();
}

void Preferences::setPanelDock(const QString &value)
{
    const QString mode = value == QLatin1String("squeeze") ? QStringLiteral("squeeze")
                        : value == QLatin1String("float")   ? QStringLiteral("float")
                                                            : QStringLiteral("auto");
    if (mode == m_panelDock)
        return;
    m_panelDock = mode;
    store(kPanelDock, mode);
    emit preferencesChanged();
}

void Preferences::setAppearance(const QString &value)
{
    QString normalized = value.trimmed().toLower();
    if (normalized != QLatin1String("light") && normalized != QLatin1String("dark"))
        normalized = QStringLiteral("auto");
    if (normalized == m_appearance)
        return;
    m_appearance = normalized;
    store(kAppearance, normalized);
    emit appearanceChanged();
}

void Preferences::setFontTier(const QString &value)
{
    const QString tier = value == QLatin1String("small") || value == QLatin1String("large")
                             ? value : QStringLiteral("standard");
    if (tier == m_fontTier)
        return;
    m_fontTier = tier;
    store(kFontTier, tier);
    emit preferencesChanged();
}

void Preferences::setMotionTier(const QString &value)
{
    const QString tier = value == QLatin1String("reduced") || value == QLatin1String("off")
                             ? value : QStringLiteral("full");
    if (tier == m_motionTier)
        return;
    m_motionTier = tier;
    store(kMotionTier, tier);
    emit preferencesChanged();
}

void Preferences::setChromeAutoHide(const QString &value)
{
    const QString tier = value == QLatin1String("5s") || value == QLatin1String("10s")
                             || value == QLatin1String("never")
                             ? value : QStringLiteral("2.5s");
    if (tier == m_chromeAutoHide)
        return;
    m_chromeAutoHide = tier;
    store(kChromeAutoHide, tier);
    emit preferencesChanged();
}

void Preferences::setQueueDockWidthTier(const QString &value)
{
    const QString tier = value == QLatin1String("narrow") || value == QLatin1String("wide")
                             ? value : QStringLiteral("standard");
    if (tier == m_queueDockWidthTier)
        return;
    m_queueDockWidthTier = tier;
    store(kQueueDockWidthTier, tier);
    emit preferencesChanged();
}

void Preferences::setAccentSeed(const QString &value)
{
    // 归一化与 reload() 同口径：不合规就落到空串（皮肤默认），不保留半成品值。
    QString seed = value.trimmed().toLower();
    static const QRegularExpression seedPattern(QStringLiteral("^#[0-9a-f]{6}$"));
    if (!seedPattern.match(seed).hasMatch())
        seed.clear();
    if (seed == m_accentSeed)
        return;
    m_accentSeed = seed;
    store(kAccentSeed, seed);
    emit preferencesChanged();
}

void Preferences::setChromeStyle(const QString &value)
{
    const QString style = value == QLatin1String("solid") || value == QLatin1String("glass")
                              ? value : QStringLiteral("tinted");
    if (style == m_chromeStyle)
        return;
    m_chromeStyle = style;
    store(kChromeStyle, style);
    emit preferencesChanged();
}

void Preferences::setChromeOpacity(double value)
{
    const double opacity = (value > 0.0 && value <= 1.0) ? value : 0.92;
    // 拖动滑杆会连续触发：只在真的变了时写盘（0.005 是四舍五入到两位小数的粒度）。
    if (qAbs(opacity - m_chromeOpacity) < 0.005)
        return;
    m_chromeOpacity = opacity;
    store(kChromeOpacity, opacity);
    emit preferencesChanged();
}

void Preferences::setSeekPreview(bool value)
{
    if (value == m_seekPreview)
        return;
    m_seekPreview = value;
    store(kSeekPreview, value);
    emit preferencesChanged();
}

void Preferences::setSeekThumb(bool value)
{
    if (value == m_seekThumb)
        return;
    m_seekThumb = value;
    store(kSeekThumb, value);
    emit preferencesChanged();
}

void Preferences::setSeekThumbSize(const QString &value)
{
    const QString tier = value == QLatin1String("small") || value == QLatin1String("medium")
                                 || value == QLatin1String("large") || value == QLatin1String("xlarge")
                             ? value : QStringLiteral("medium");
    if (tier == m_seekThumbSize)
        return;
    m_seekThumbSize = tier;
    store(kSeekThumbSize, tier);
    emit preferencesChanged();
}

bool Preferences::darkAppearance() const
{
    if (m_appearance == QLatin1String("dark"))
        return true;
    if (m_appearance == QLatin1String("light"))
        return false;
    return systemPrefersDark();
}

void Preferences::setQueuePinned(bool value)
{
    if (value == m_queuePinned)
        return;
    m_queuePinned = value;
    store(kQueuePinned, value);
    emit preferencesChanged();
}

void Preferences::setOsdEnabled(bool value)
{
    if (value == m_osdEnabled)
        return;
    m_osdEnabled = value;
    store(kOsdEnabled, value);
    emit preferencesChanged();
}

void Preferences::setOsdPosition(const QString &value)
{
    const QString position = (value == QLatin1String("center") || value == QLatin1String("bottom"))
                                 ? value : QStringLiteral("top");
    if (position == m_osdPosition)
        return;
    m_osdPosition = position;
    store(kOsdPosition, position);
    emit preferencesChanged();
}

void Preferences::setOsdSize(const QString &value)
{
    const QString size = (value == QLatin1String("narrow") || value == QLatin1String("wide"))
                             ? value : QStringLiteral("standard");
    if (size == m_osdSize)
        return;
    m_osdSize = size;
    store(kOsdSize, size);
    emit preferencesChanged();
}

void Preferences::setOsdMargin(const QString &value)
{
    const QString margin = (value == QLatin1String("tight") || value == QLatin1String("loose"))
                               ? value : QStringLiteral("standard");
    if (margin == m_osdMargin)
        return;
    m_osdMargin = margin;
    store(kOsdMargin, margin);
    emit preferencesChanged();
}

void Preferences::setClickAction(const QString &value)
{
    const QString action = value == QLatin1String("none") ? value : QStringLiteral("playPause");
    if (action == m_clickAction)
        return;
    m_clickAction = action;
    store(kClickAction, action);
    emit preferencesChanged();
}

void Preferences::setDoubleClickAction(const QString &value)
{
    const QString action = (value == QLatin1String("playPause") || value == QLatin1String("none"))
                               ? value : QStringLiteral("fullscreen");
    if (action == m_doubleClickAction)
        return;
    m_doubleClickAction = action;
    store(kDoubleClickAction, action);
    emit preferencesChanged();
}

void Preferences::setWheelAction(const QString &value)
{
    const QString action = value == QLatin1String("seek") ? value : QStringLiteral("volume");
    if (action == m_wheelAction)
        return;
    m_wheelAction = action;
    store(kWheelAction, action);
    emit preferencesChanged();
}

void Preferences::setWheelVolumeStep(int value)
{
    const int step = (value == 1 || value == 2) ? value : 5;
    if (step == m_wheelVolumeStep)
        return;
    m_wheelVolumeStep = step;
    store(kWheelVolumeStep, step);
    emit preferencesChanged();
}

void Preferences::setWheelInverted(bool value)
{
    if (value == m_wheelInverted)
        return;
    m_wheelInverted = value;
    store(kWheelInverted, value);
    emit preferencesChanged();
}

void Preferences::setWheelSeekStepSec(int value)
{
    const int step = (value == 3 || value == 5) ? value : 10;
    if (step == m_wheelSeekStepSec)
        return;
    m_wheelSeekStepSec = step;
    store(kWheelSeekStepSec, step);
    emit preferencesChanged();
}

void Preferences::setChromeRevealDelayMs(int value)
{
    const int delay = (value == 150 || value == 300) ? value : 0;
    if (delay == m_chromeRevealDelayMs)
        return;
    m_chromeRevealDelayMs = delay;
    store(kChromeRevealDelayMs, delay);
    emit preferencesChanged();
}

void Preferences::setSideButtonAction(const QString &value)
{
    const QString action = (value == QLatin1String("nextEpisode") || value == QLatin1String("none"))
                               ? value : QStringLiteral("prevEpisode");
    if (action == m_sideButtonAction)
        return;
    m_sideButtonAction = action;
    store(kSideButtonAction, action);
    emit preferencesChanged();
}

void Preferences::setContextMenuOnRightClick(bool value)
{
    if (value == m_contextMenuOnRightClick)
        return;
    m_contextMenuOnRightClick = value;
    store(kContextMenuOnRightClick, value);
    emit preferencesChanged();
}

int Preferences::doubleClickIntervalMs() const
{
    // 系统设置里的双击速度，不在本层写死：Windows 默认 500ms，用户调过快/慢都要跟。
    // 单测与纯控制台探针里只有 QCoreApplication，styleHints() 会拿到空指针，这里按 400ms 兜底。
    int interval = 0;
    if (auto *gui = qobject_cast<QGuiApplication *>(QCoreApplication::instance()))
        interval = gui->styleHints()->mouseDoubleClickInterval();
    return interval > 0 ? interval : 400;
}

void Preferences::setQueueWatchEnabled(bool value)
{
    if (value == m_queueWatchEnabled)
        return;
    m_queueWatchEnabled = value;
    store(kQueueWatchEnabled, value);
    emit preferencesChanged();
}

void Preferences::setQueueWatchFolders(const QStringList &value)
{
    // 统一成绝对路径 + 去重 + 保序：同一目录既能从设置页加，也能从「打开文件夹」加，
    // 两种写法（带/不带结尾分隔符、大小写差异）不能变成两条监控项。
    QStringList normalized;
    for (const QString &entry : value) {
        const QString path = QDir::cleanPath(entry);
        if (path.isEmpty())
            continue;
        bool exists = false;
        for (const QString &kept : normalized) {
            if (kept.compare(path, Qt::CaseInsensitive) == 0) {
                exists = true;
                break;
            }
        }
        if (!exists)
            normalized << path;
    }
    if (normalized == m_queueWatchFolders)
        return;
    m_queueWatchFolders = normalized;
    store(kQueueWatchFolders, normalized);
    emit preferencesChanged();
}

bool Preferences::addQueueWatchFolder(const QString &path)
{
    if (path.trimmed().isEmpty() || !QFileInfo(path).isDir())
        return false;
    if (m_queueWatchFolders.contains(QDir::cleanPath(path)))
        return false;
    QStringList next = m_queueWatchFolders;
    next << path;
    setQueueWatchFolders(next);
    return true;
}

bool Preferences::removeQueueWatchFolder(const QString &path)
{
    QStringList next;
    const QString cleaned = QDir::cleanPath(path);
    for (const QString &entry : m_queueWatchFolders) {
        if (entry == cleaned)
            continue;
        next << entry;
    }
    if (next.size() == m_queueWatchFolders.size())
        return false;
    setQueueWatchFolders(next);
    return true;
}

// ---------------------------------------------------------------------------
// 作用到播放器 / 更新模块
// ---------------------------------------------------------------------------

void Preferences::applyPlayback()
{
    if (!m_player)
        return;
    m_player->setHwdecMode(m_hwdecMode);
    m_player->setCacheSeconds(m_cacheSeconds);
    m_player->setToneMapping(m_toneMapping, m_targetPeakNits);
    m_player->setHdrPassthrough(m_hdrPassthrough);
    m_player->setHdrComputePeak(m_hdrComputePeak);
    m_player->setDeinterlace(m_deinterlace);
    m_player->setScaleAlgorithm(m_scaleAlgorithm);
    applyPicture();
    // 启动回读：循环档位与跳片头/片尾都是「下次开还在」的设置，
    // 只有 one 档需要写 mpv；all 档由 end-file 的队列回绕实现。
    m_player->setLoopFile(loopFileEnabled(m_loopMode));
}

void Preferences::applyPicture()
{
    if (!m_player)
        return;
    // 裁切、去色带、色彩四项、目标色域/曲线一次全下发：它们互相独立，
    // 单独改任何一项都要把整组重放，避免漏项（比如只改伽马却把裁切清掉了）。
    m_player->setVideoCrop(m_cropLeft, m_cropTop, m_cropRight, m_cropBottom);
    m_player->setDebandStrength(m_debandStrength);
    m_player->setColorAdjust(m_videoBrightness, m_videoContrast, m_videoSaturation, m_videoGamma);
    m_player->setTargetColor(m_targetPrim, m_targetTrc);
    // ICC 与锐化：ICC 是「颜色管线入口」，锐化是「缩放入口」，两者都只在 vo 重建或换片后
    // 才可能被 mpv 清掉，所以跟裁切一样由 applyPicture 整组重放。
    m_player->setIcc(m_iccProfile, m_iccAuto);
    m_player->setSharpen(m_sharpenLevel);
}

void Preferences::applySubtitles()
{
    if (!m_player)
        return;
    m_player->setSubtitleStyle(m_subtitleFontSize, m_subtitleColor, m_subtitleOutline,
                               m_subtitlePosition, m_subtitleFontFamily, m_subtitleWeight,
                               m_subtitleBackground, m_subtitleShadow, m_subtitleSpacing,
                               m_subtitleAssOverride, m_subtitleAssColorCompat);
    m_player->setSubtitleDelayAbsolute(m_subtitleDelay);
    m_player->setSecondarySubtitleDelay(m_secondarySubtitleDelay);
    m_player->setSubtitleAutoLoad(m_autoLoadSubtitles);
    m_player->setSubtitleEncoding(m_subtitleEncoding);
    // 双字幕位置：开关在字幕菜单里，高度是长期偏好，所以放这里统一下发。
    m_player->setSecondarySubtitlePos(m_secondarySubtitlePos);
}

void Preferences::applyAudio()
{
    if (!m_player)
        return;
    m_player->setAudioDevice(m_audioDevice);
    m_player->setAudioChannels(m_audioChannels);
    m_player->setAudioNormalizeDownmix(m_audioNormalizeDownmix);
    m_player->setAudioDelay(m_audioDelay);
    m_player->setAudioGain(m_audioGain);
    m_player->setAudioSpdif(m_audioSpdif);
    // 旁通：把预设当成「不使用」下发，十段值与当前档位一个都不改——切回关时原样恢复。
    m_player->setAudioFilters(m_audioNormalize, m_audioNightMode,
                              m_audioEqBypass ? QStringLiteral("off") : m_audioEq,
                              m_audioEqBands);
}

void Preferences::applyUpdates()
{
    QNetworkProxy proxy;
    if (m_updateProxy.startsWith(QLatin1String("manual:"))) {
        const QString endpoint = m_updateProxy.mid(7);
        const QStringList parts = endpoint.split(QLatin1Char(':'));
        if (parts.size() == 2)
            proxy = QNetworkProxy(QNetworkProxy::HttpProxy, parts.at(0), parts.at(1).toUShort());
    } else if (m_updateProxy == QLatin1String("none")) {
        proxy = QNetworkProxy(QNetworkProxy::NoProxy);
    }
    // system：不设置，沿用 Qt 的系统代理配置。
    QNetworkProxy::setApplicationProxy(proxy);

    if (m_updater) {
        m_updater->setChannel(m_updateChannel);
        m_updater->setDownloadDirOverride(m_downloadDir);
    }
}

void Preferences::applyAll()
{
    // 启动时按 storage.logRetentionDays 清理超期日志（默认 14 天）。
    purgeOldLogs();

    applyPlayback();
    applySubtitles();
    applyAudio();
    applyUpdates();

    if (m_settings) {
        if (m_player) {
            m_player->setVolume(doubleValue(kVolume, 100.0));
            // applyAll 会在 mpv 就绪前后各跑一次（启动期先落空一次），toggle 是非幂等的，
            // 状态不一致时才切，避免第二次调用把用户设的静音又翻回去。
            if (boolValue(kMuted, false) != m_player->muted())
                m_player->toggleMute();
            const double speed = doubleValue(kSpeed, 1.0);
            if (speed > 0.25 && speed < 4.0)
                m_player->setSpeed(speed);
        }
    }
}

void Preferences::saveSessionState()
{
    if (!m_settings)
        return;
    if (m_player) {
        store(kVolume, m_player->volume());
        store(kMuted, m_player->muted());
        store(kSpeed, m_player->speed());
    }
}

// ---------------------------------------------------------------------------
// QML 辅助
// ---------------------------------------------------------------------------

QVariantList Preferences::audioDevices() const
{
    return m_player ? m_player->audioDevices() : QVariantList();
}

QString Preferences::keySpec(const QString &id) const
{
    if (!m_actions)
        return QString();
    return m_actions->keysFor(id, ActionRegistry::currentPlatform());
}

QVariantList Preferences::keyRows() const
{
    QVariantList rows;
    if (!m_actions)
        return rows;
    for (const ActionRegistry::Action &action : ActionRegistry::actionTable()) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), action.id);
        row.insert(QStringLiteral("label"), action.zh);
        row.insert(QStringLiteral("group"), action.group);
        row.insert(QStringLiteral("key"), keySpec(action.id));
        row.insert(QStringLiteral("defaultKey"),
                   m_actions->defaultKeyFor(action.id, ActionRegistry::currentPlatform()));
        row.insert(QStringLiteral("custom"),
                   m_settings && m_settings->value(QStringLiteral("keys.") + action.id).isValid());
        rows.append(row);
    }
    return rows;
}

void Preferences::rebuildKeyOverrides()
{
    if (!m_actions || !m_settings)
        return;
    QVariantMap overrides;
    for (const ActionRegistry::Action &action : ActionRegistry::actionTable()) {
        const QString key = QStringLiteral("keys.") + action.id;
        if (m_settings->value(key).isValid())
            overrides.insert(action.id, m_settings->value(key).toString());
    }
    m_actions->setOverrides(overrides);
}

void Preferences::setKeyBinding(const QString &id, const QString &spec)
{
    if (!m_settings || id.isEmpty())
        return;
    store(QStringLiteral("keys.") + id, spec);
    rebuildKeyOverrides();
    emit preferencesChanged();
}

void Preferences::clearKeyBinding(const QString &id)
{
    if (!m_settings || id.isEmpty())
        return;
    // 用空串表示「解绑」，与「没有覆盖」区分。
    store(QStringLiteral("keys.") + id, QString());
    rebuildKeyOverrides();
    emit preferencesChanged();
}

void Preferences::resetKeyBinding(const QString &id)
{
    if (!m_settings || id.isEmpty())
        return;
    m_settings->removeValue(QStringLiteral("keys.") + id);
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("键位恢复失败：%1").arg(error));
    rebuildKeyOverrides();
    emit preferencesChanged();
}

QString Preferences::specForKey(int key, int modifiers) const
{
    if (!m_actions)
        return QString();
    return m_actions->specForKey(key, modifiers);
}

QVariantList Preferences::keyConflicts() const
{
    return m_actions ? m_actions->conflicts() : QVariantList();
}

QVariantList Preferences::keyPresets() const
{
    QVariantList rows;
    for (const ActionRegistry::KeyPreset &preset : ActionRegistry::presetTable()) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), preset.id);
        row.insert(QStringLiteral("label"), preset.zh);
        row.insert(QStringLiteral("note"), preset.note);
        row.insert(QStringLiteral("count"), preset.keys.size());
        // 摘要第二行要把「改了几项 / 另外几项与出厂一致」说全，总数从这里取，
        // 界面不自己数动作表（数错了没人发现）。
        row.insert(QStringLiteral("total"), ActionRegistry::actionTable().size());
        rows.append(row);
    }
    return rows;
}

QString Preferences::activeKeyPreset() const
{
    if (!m_actions || !m_settings)
        return QStringLiteral("custom");
    const QString platform = ActionRegistry::currentPlatform();
    for (const ActionRegistry::KeyPreset &preset : ActionRegistry::presetTable()) {
        bool matches = true;
        for (const ActionRegistry::Action &action : ActionRegistry::actionTable()) {
            // 预设没登记的动作要求「没有覆盖」，否则切换预设留下的旧覆盖会被误认为仍在该预设里。
            bool covered = false;
            QString expected = action.keys;
            for (const auto &pair : preset.keys) {
                if (pair.first == action.id) {
                    covered = true;
                    expected = pair.second;
                    break;
                }
            }
            const QVariant raw = m_settings->value(QStringLiteral("keys.") + action.id);
            if (!covered) {
                if (raw.isValid()) {
                    matches = false;
                    break;
                }
                continue;
            }
            if (expected.isEmpty()) {
                // 预设明确解绑（mpv 的停止键）：覆盖存在且为空串才算对。
                if (!raw.isValid() || !raw.toString().isEmpty()) {
                    matches = false;
                    break;
                }
                continue;
            }
            // 与 platformKeySpec 同一条换算：默认键位统一写 Ctrl，macOS 上是 Command。
            const QString wanted = platform == QLatin1String("macos")
                                       ? QString(expected).replace(QLatin1String("Ctrl+"),
                                                                   QLatin1String("Meta+"))
                                       : expected;
            if (m_actions->effectiveKeyFor(action.id, platform) != wanted) {
                matches = false;
                break;
            }
        }
        if (matches)
            return preset.id;
    }
    return QStringLiteral("custom");
}

void Preferences::applyKeyPreset(const QString &id)
{
    if (!m_actions || !m_settings)
        return;
    const ActionRegistry::KeyPreset *chosen = nullptr;
    for (const ActionRegistry::KeyPreset &preset : ActionRegistry::presetTable()) {
        if (preset.id == id) {
            chosen = &preset;
            break;
        }
    }
    if (!chosen)
        return;

    // 先存快照再动键位：应用是「整份重写」，误点一次就没有回头路，撤销要靠这一份。
    // 快照取「应用之前的全部 keys.* 覆盖」，空串（显式解绑）也是覆盖，必须一起记住。
    m_presetUndoOverrides.clear();
    for (const ActionRegistry::Action &action : ActionRegistry::actionTable()) {
        const QVariant raw = m_settings->value(QStringLiteral("keys.") + action.id);
        if (raw.isValid())
            m_presetUndoOverrides.insert(action.id, raw.toString());
    }
    m_presetUndoFrom = activeKeyPreset();
    m_presetUndoValid = true;

    // 应用前先算出「这次整份重写会冲掉哪些手工键位」，供界面当场回执。
    // 判据：应用前存在覆盖，且该覆盖不属于「当前这套键位最像的那个预设」——
    // 预设自己带来的那部分覆盖不算手工改动，否则从 mpv 切到 VLC 会报「覆盖了 15 项」。
    //
    // 这里不能用 activeKeyPreset() 判：它只要有一项被手改就返回 custom，
    // 于是「VLC 上改了一个键」会被判成「12 项全是手工」。改成按匹配度取最像的那一档：
    // 覆盖里有几项与它的期望一致就记几分，分最高者胜出；全不匹配时胜出的是
    // 出厂档（覆盖表为空），于是每一项都算手工——正是要的结果。
    m_presetOverwritten.clear();
    {
        const ActionRegistry::KeyPreset *closest = nullptr;
        int bestScore = -1;
        for (const ActionRegistry::KeyPreset &preset : ActionRegistry::presetTable()) {
            int score = 0;
            for (const ActionRegistry::Action &action : ActionRegistry::actionTable()) {
                const auto it = m_presetUndoOverrides.constFind(action.id);
                if (it == m_presetUndoOverrides.constEnd())
                    continue;
                for (const auto &pair : preset.keys) {
                    if (pair.first != action.id)
                        continue;
                    // 与下面写入时同一条换算，否则 macOS 上会把预设自带项误判成手工。
                    if (it.value() == ActionRegistry::platformKeySpec(pair.second))
                        ++score;
                    break;
                }
            }
            if (score > bestScore) {
                bestScore = score;
                closest = &preset;
            }
        }
        for (const ActionRegistry::Action &action : ActionRegistry::actionTable()) {
            const auto it = m_presetUndoOverrides.constFind(action.id);
            if (it == m_presetUndoOverrides.constEnd())
                continue;
            bool ownedByPreset = false;
            if (closest) {
                for (const auto &pair : closest->keys) {
                    if (pair.first != action.id)
                        continue;
                    ownedByPreset = (it.value() == ActionRegistry::platformKeySpec(pair.second));
                    break;
                }
            }
            if (!ownedByPreset)
                m_presetOverwritten.append({action.id, action.zh});
        }
    }

    // 先清掉全部 keys.* 覆盖，再按预设写一遍：切换预设不能留下上一个预设的残留
    // （mpv 的「停止键解绑」这类空串覆盖留在 VLC 上，用户会以为键坏了）。
    for (const ActionRegistry::Action &action : ActionRegistry::actionTable())
        m_settings->removeValue(QStringLiteral("keys.") + action.id);
    for (const auto &pair : chosen->keys) {
        // 预设表统一用 Ctrl 书写；写进覆盖前按平台换算，macOS 上落到 Command。
        // 覆盖是不做换算直接生效的（effectiveKeyFor 原样返回），这里漏掉一步，
        // macOS 上整套预设就会绑到 Control 上——按下去什么都不发生。
        const QString spec = ActionRegistry::platformKeySpec(pair.second);
        m_settings->setValue(QStringLiteral("keys.") + pair.first, spec);
    }
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("键位预设写入失败：%1").arg(error));
    rebuildKeyOverrides();
    emit preferencesChanged();
}

void Preferences::resetAllKeyBindings()
{
    applyKeyPreset(QStringLiteral("palune"));
}

QString Preferences::keyPresetUndoLabel() const
{
    if (!m_presetUndoValid)
        return QString();
    // 手工键位（custom）没有名字，交给界面按本地化文案兜底。
    if (m_presetUndoFrom == QLatin1String("custom"))
        return QString();
    for (const ActionRegistry::KeyPreset &preset : ActionRegistry::presetTable()) {
        if (preset.id == m_presetUndoFrom)
            return preset.zh;
    }
    return QString();
}

QVariantList Preferences::keyPresetOverwritten() const
{
    QVariantList rows;
    for (const auto &pair : m_presetOverwritten) {
        QVariantMap row;
        row.insert(QStringLiteral("id"), pair.first);
        row.insert(QStringLiteral("label"), pair.second);
        rows.append(row);
    }
    return rows;
}

void Preferences::undoKeyPreset()
{
    if (!m_presetUndoValid || !m_settings)
        return;
    // 与 applyKeyPreset 对称：先清空再按快照回写，快照里没有的动作就是「无覆盖」。
    for (const ActionRegistry::Action &action : ActionRegistry::actionTable())
        m_settings->removeValue(QStringLiteral("keys.") + action.id);
    for (auto it = m_presetUndoOverrides.constBegin(); it != m_presetUndoOverrides.constEnd(); ++it)
        m_settings->setValue(QStringLiteral("keys.") + it.key(), it.value());
    QString error;
    if (!m_settings->save(&error))
        Log::warn(QStringLiteral("键位撤销写入失败：%1").arg(error));
    rebuildKeyOverrides();
    // 撤销只能撤一次：再按一次没有意义（快照已经用掉了）。
    m_presetUndoOverrides.clear();
    m_presetUndoFrom = QStringLiteral("custom");
    m_presetUndoValid = false;
    // 已经还原，覆盖回执就该消失，否则红字会一直挂着说「覆盖了 3 项」。
    m_presetOverwritten.clear();
    emit preferencesChanged();
}

QString Preferences::downloadDirEffective() const
{
    if (!m_downloadDir.isEmpty())
        return m_downloadDir;
    const QString base = QStandardPaths::writableLocation(QStandardPaths::DownloadLocation);
    return QDir::toNativeSeparators(base + QStringLiteral("/Palune"));
}

void Preferences::chooseDownloadDir()
{
    const QString dir = QFileDialog::getExistingDirectory(
        nullptr, QStringLiteral("选择更新包下载目录"), downloadDirEffective());
    if (!dir.isEmpty())
        setDownloadDir(QDir::toNativeSeparators(dir));
}

void Preferences::chooseSubtitleFile()
{
    const QString file = QFileDialog::getOpenFileName(
        nullptr, QStringLiteral("加载外挂字幕"), QString(),
        QStringLiteral("字幕文件 (*.srt *.ass *.ssa *.vtt *.sub);;所有文件 (*)"));
    if (file.isEmpty() || !m_player)
        return;
    m_player->addSubtitleFile(file);
}

void Preferences::chooseScreenshotDir()
{
    const QString dir = QFileDialog::getExistingDirectory(
        nullptr, QStringLiteral("选择截图保存目录"), screenshotDir());
    if (!dir.isEmpty())
        setScreenshotDir(QDir::toNativeSeparators(dir));
}

// 截图目录未配置时与截图落盘口径一致（家目录），不能让「打开目录」跳到一个不存在的路径。
QString Preferences::chooseIccProfile()
{
    const QString file = QFileDialog::getOpenFileName(
        nullptr, QStringLiteral("选择 ICC 配置文件"), QString(),
        QStringLiteral("颜色配置文件 (*.icc *.icm);;所有文件 (*)"));
    if (file.isEmpty())
        return QString();
    const QString native = QDir::toNativeSeparators(file);
    setIccProfile(native);
    return native;
}
QString Preferences::screenshotDirEffective() const
{
    if (!m_screenshotDir.trimmed().isEmpty())
        return m_screenshotDir;
    return QDir::toNativeSeparators(QDir::homePath());
}

void Preferences::revealScreenshotDir()
{
    const QString dir = screenshotDirEffective();
    QDir().mkpath(dir);
    QDesktopServices::openUrl(QUrl::fromLocalFile(dir));
}

QString Preferences::licensePath() const
{
    const QStringList candidates = {
        QCoreApplication::applicationDirPath() + QStringLiteral("/NOTICE.md"),
        QCoreApplication::applicationDirPath() + QStringLiteral("/../share/palune/NOTICE.md"),
    };
    for (const QString &path : candidates) {
        if (QFileInfo::exists(path))
            return path;
    }
    return {};
}

void Preferences::openLicense()
{
    const QString path = licensePath();
    if (path.isEmpty()) {
        Log::warn(QStringLiteral("未找到 NOTICE.md，无法打开许可说明"));
        return;
    }
    Log::info(QStringLiteral("打开许可文件：%1").arg(path));
    QDesktopServices::openUrl(QUrl::fromLocalFile(path));
}

void Preferences::openConfigDir()
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(AppPaths::configDir()));
}

void Preferences::openCrashDir()
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(AppPaths::crashDir()));
}

void Preferences::purgeOldLogs()
{
    QDir dir(AppPaths::logDir());
    if (!dir.exists())
        return;
    const QDateTime cutoff = QDateTime::currentDateTime().addDays(-m_logRetentionDays);
    const QString active = QFileInfo(Log::filePath()).absoluteFilePath();
    int removed = 0;
    const QFileInfoList entries = dir.entryInfoList(QDir::Files | QDir::Hidden);
    for (const QFileInfo &info : entries) {
        // 当前正在写入的日志不能删（Windows 上也会失败）。
        if (info.absoluteFilePath() == active)
            continue;
        if (info.lastModified() < cutoff && QFile::remove(info.absoluteFilePath()))
            ++removed;
    }
    if (removed > 0)
        Log::info(QStringLiteral("日志保留 %1 天：已清理 %2 个超期文件")
                      .arg(m_logRetentionDays).arg(removed));
}

QVariantMap Preferences::storageUsage() const
{
    const QString libraryDir = AppPaths::configDir() + QStringLiteral("/library");
    const qint64 thumbs = dirBytes(libraryDir + QStringLiteral("/thumbs"));
    const qint64 index = QFileInfo(libraryDir + QStringLiteral("/index.json")).size();
    const qint64 logs = dirBytes(AppPaths::logDir());
    const qint64 config = QFileInfo(AppPaths::settingsFile()).size();
    // 播放封面是另一处缓存：WindowController 抓帧落在 configDir/thumbs，
    // 与媒体库的 library/thumbs 不共用目录，必须单独统计，否则永远显示 0。
    const qint64 covers = dirBytes(AppPaths::configDir() + QStringLiteral("/thumbs"));

    QVariantMap out;
    out.insert(QStringLiteral("thumbsBytes"), thumbs);
    out.insert(QStringLiteral("thumbsText"), humanBytes(thumbs));
    out.insert(QStringLiteral("indexBytes"), index);
    out.insert(QStringLiteral("indexText"), humanBytes(index));
    out.insert(QStringLiteral("logsBytes"), logs);
    out.insert(QStringLiteral("logsText"), humanBytes(logs));
    out.insert(QStringLiteral("configBytes"), config);
    out.insert(QStringLiteral("configText"), humanBytes(config));
    out.insert(QStringLiteral("coversBytes"), covers);
    out.insert(QStringLiteral("coversText"), humanBytes(covers));
    out.insert(QStringLiteral("coversLimitText"), humanBytes(Settings::coverCacheMaxBytes()));
    out.insert(QStringLiteral("totalBytes"), thumbs + index + logs + config + covers);
    out.insert(QStringLiteral("totalText"), humanBytes(thumbs + index + logs + config + covers));
    // 3.10.0 存储页堆叠条：条的分母是「预算」而不是「已用」。
    // 只画已用的话，六项占比加起来永远是 100%，用户看不出「还剩多少空间」，
    // 也就看不出「缩略图已经吃掉上限的几成」——而这正是这一页最该回答的问题。
    // 预算 = 两项有上限的缓存各自的上限 + 三项没上限的实际占用；
    // 余量按「上限 - 实占」逐项算完再相加，任何一项超限都按 0 计（不出现负段）。
    const qint64 thumbLimit = static_cast<qint64>(thumbCacheLimitMb()) * 1024 * 1024;
    const qint64 coverLimit = Settings::coverCacheMaxBytes();
    const qint64 spare = std::max<qint64>(0, thumbLimit - thumbs)
            + std::max<qint64>(0, coverLimit - covers);
    out.insert(QStringLiteral("thumbsLimitBytes"), thumbLimit);
    out.insert(QStringLiteral("coversLimitBytes"), coverLimit);
    out.insert(QStringLiteral("spareBytes"), spare);
    out.insert(QStringLiteral("spareText"), humanBytes(spare));
    out.insert(QStringLiteral("budgetBytes"), thumbs + covers + index + logs + config + spare);
    out.insert(QStringLiteral("budgetText"),
               humanBytes(thumbs + covers + index + logs + config + spare));
    out.insert(QStringLiteral("configDir"), AppPaths::configDir());
    return out;
}

bool Preferences::exportConfigTo(const QString &path, QString *error)
{
    if (path.isEmpty()) {
        if (error)
            *error = QStringLiteral("导出路径为空");
        return false;
    }
    const QString source = AppPaths::settingsFile();
    if (!QFileInfo::exists(source) && m_settings) {
        QString saveError;
        m_settings->save(&saveError);
    }
    const QString dest = QFileInfo(path).absoluteFilePath();
    QDir().mkpath(QFileInfo(dest).absolutePath());
    // QFile::copy 不覆盖已有文件，导出到同名路径时先移除。
    if (QFileInfo::exists(dest) && !QFile::remove(dest)) {
        if (error)
            *error = QStringLiteral("无法覆盖已有文件：%1").arg(dest);
        return false;
    }
    if (!QFile::copy(source, dest)) {
        if (error)
            *error = QStringLiteral("复制配置失败：%1 → %2").arg(source, dest);
        return false;
    }
    m_storageNotice = QStringLiteral("已导出配置：%1").arg(QDir::toNativeSeparators(dest));
    Log::info(QStringLiteral("配置已导出：%1").arg(dest));
    emit preferencesChanged();
    return true;
}

bool Preferences::importConfigFrom(const QString &path, QString *error)
{
    if (!QFileInfo::exists(path)) {
        if (error)
            *error = QStringLiteral("文件不存在：%1").arg(path);
        return false;
    }
    // 先用 Settings 读取一次，TOML 解析失败时拒绝导入，避免把启动配置写坏。
    Settings probe(path);
    QString probeError;
    probe.load(&probeError);
    if (probe.parseFailed()) {
        if (error)
            *error = QStringLiteral("配置格式无效：%1").arg(probeError);
        return false;
    }
    const QString target = AppPaths::settingsFile();
    const QString backup = target + QStringLiteral(".import-backup");
    if (QFileInfo::exists(target)) {
        QFile::remove(backup);
        QFile::copy(target, backup);
    }
    QFile::remove(target);
    if (!QFile::copy(path, target)) {
        if (error)
            *error = QStringLiteral("写入配置失败：%1").arg(target);
        return false;
    }
    m_storageNotice = QStringLiteral("已导入配置，重启 Palune 后生效（旧配置备份在 settings.toml.import-backup）");
    Log::info(QStringLiteral("配置已导入：%1").arg(path));
    emit preferencesChanged();
    return true;
}

void Preferences::chooseExportConfig()
{
    const QString defaultPath = AppPaths::configDir() + QStringLiteral("/palune-settings-export.toml");
    const QString path = QFileDialog::getSaveFileName(
        nullptr, QStringLiteral("导出配置"), defaultPath, QStringLiteral("TOML (*.toml)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!exportConfigTo(path, &error)) {
        m_storageNotice = QStringLiteral("导出失败：%1").arg(error);
        emit preferencesChanged();
    }
}

void Preferences::chooseImportConfig()
{
    const QString path = QFileDialog::getOpenFileName(
        nullptr, QStringLiteral("导入配置"), AppPaths::configDir(),
        QStringLiteral("TOML (*.toml)"));
    if (path.isEmpty())
        return;
    QString error;
    if (!importConfigFrom(path, &error)) {
        m_storageNotice = QStringLiteral("导入失败：%1").arg(error);
        emit preferencesChanged();
    }
}

void Preferences::openStorageDir()
{
    QDesktopServices::openUrl(QUrl::fromLocalFile(AppPaths::configDir()));
}

} // namespace palune
