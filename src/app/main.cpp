#include "app/AppController.h"
#include "app/BrandIcon.h"
#include "app/FileAssociations.h"
#include "app/SingleInstance.h"

#include "core/AppPaths.h"
#include "core/StartupClock.h"
#include "diag/CrashBreadcrumb.h"
#include "diag/Log.h"
#include "settings/Settings.h"
#include "window/MpvRenderItem.h"

#include <QApplication>
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIcon>
#include <QLibraryInfo>
#include <QLocale>
#include <QQuickWindow>
#include <QSGRendererInterface>
#include <QTranslator>
#include <QUrlQuery>
#include <QtQml>

#include <clocale>

#include <cstdio>
#include <cstdlib>

#if defined(Q_OS_WIN)
#include <shobjidl.h>
#include <windows.h>
#endif

using namespace palune;

namespace {

bool hasArg(int argc, char **argv, const char *name)
{
    for (int i = 1; i < argc; ++i) {
        if (qstrcmp(argv[i], name) == 0)
            return true;
    }
    return false;
}

QString valueArg(int argc, char **argv, const char *name)
{
    for (int i = 1; i < argc - 1; ++i) {
        if (qstrcmp(argv[i], name) == 0)
            return QString::fromLocal8Bit(argv[i + 1]);
    }
    return {};
}

#if defined(Q_OS_WIN)
void registerUrlScheme()
{
    const QString exe = QDir::toNativeSeparators(QCoreApplication::applicationFilePath());
    HKEY key = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\palune", 0, nullptr, 0,
                        KEY_WRITE, nullptr, &key, nullptr) != ERROR_SUCCESS) {
        return;
    }
    const wchar_t description[] = L"URL:Palune Protocol";
    RegSetValueExW(key, nullptr, 0, REG_SZ, reinterpret_cast<const BYTE *>(description),
                   sizeof(description));
    const wchar_t protocol[] = L"";
    RegSetValueExW(key, L"URL Protocol", 0, REG_SZ, reinterpret_cast<const BYTE *>(protocol),
                   sizeof(protocol));
    RegCloseKey(key);

    HKEY commandKey = nullptr;
    if (RegCreateKeyExW(HKEY_CURRENT_USER, L"Software\\Classes\\palune\\shell\\open\\command",
                        0, nullptr, 0, KEY_WRITE, nullptr, &commandKey, nullptr) != ERROR_SUCCESS) {
        return;
    }
    const QString command = QStringLiteral("\"%1\" \"%2\"").arg(exe, QStringLiteral("%1"));
    RegSetValueExW(commandKey, nullptr, 0, REG_SZ,
                   reinterpret_cast<const BYTE *>(command.utf16()),
                   static_cast<DWORD>((command.size() + 1) * sizeof(wchar_t)));
    RegCloseKey(commandKey);
}
#endif

#if defined(Q_OS_WIN)
// QApplication 还没构造，applicationDirPath() 不可用；直接问 Win32。
QString executableDir()
{
    wchar_t buffer[MAX_PATH] = {};
    const DWORD length = GetModuleFileNameW(nullptr, buffer, MAX_PATH);
    if (length == 0 || length >= MAX_PATH)
        return {};
    const QString path = QString::fromWCharArray(buffer, int(length));
    return QDir::cleanPath(path + QStringLiteral("/.."));
}

// 部署版只信任自己目录里的平台插件。外部环境（其他 Qt 应用、开发终端）留下的
// 插件路径可能指向另一套 Qt，版本不匹配时 QApplication 构造阶段直接 qFatal，
// 用户只会看到一个英文报错框。这里先清理外部变量，并把 DLL 搜索目录钉在应用目录。
void preparePlatformPlugins(const QString &appDir)
{
    // 依赖解析钉死：只认应用目录 + System32，PATH 上的同名 DLL 一律不再参与。
    // 这是“插件找到了、却被另一套 Qt6Core/Qt6Gui 抢先解析”的根因修复。
    SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    const QString nativeDir = QDir::toNativeSeparators(appDir);
    SetDllDirectoryW(reinterpret_cast<LPCWSTR>(nativeDir.utf16()));

    // 把带 Qt6Core/Qt6Gui 的其它目录从 PATH 里剔除，避免第三方软件自带的 Qt
    // 通过 PATH 混进来（SetDefaultDllDirectories 已挡住 DLL，但子进程会继承 PATH）。
    const QStringList pathEntries =
        qEnvironmentVariable("PATH").split(QLatin1Char(';'), Qt::SkipEmptyParts);
    QStringList kept;
    for (const QString &entry : pathEntries) {
        const QString dir = QDir::cleanPath(entry.trimmed());
        if (dir.isEmpty() || dir.compare(nativeDir, Qt::CaseInsensitive) == 0
            || QFileInfo::exists(dir + QStringLiteral("/Qt6Core.dll"))
            || QFileInfo::exists(dir + QStringLiteral("/Qt6Gui.dll"))) {
            continue;
        }
        kept << entry;
    }
    qputenv("PATH", kept.join(QLatin1Char(';')).toLocal8Bit());

    if (QFileInfo::exists(appDir + QStringLiteral("/platforms/qwindows.dll"))) {
        qputenv("QT_PLUGIN_PATH", appDir.toLocal8Bit());
        qunsetenv("QT_QPA_PLATFORM_PLUGIN_PATH");
    } else if (QFileInfo::exists(appDir + QStringLiteral("/plugins/platforms/qwindows.dll"))) {
        qputenv("QT_PLUGIN_PATH", (appDir + QStringLiteral("/plugins")).toLocal8Bit());
        qunsetenv("QT_QPA_PLATFORM_PLUGIN_PATH");
    }

    // 开发终端/CI 常留下 QT_QPA_PLATFORM（offscreen、bogus）。请求的平台插件不在
    // 本目录时清掉它，让 Qt 回到默认的 windows 平台；否则 Qt 同样会在
    // QApplication 构造阶段弹 "no Qt platform plugin could be initialized"。
    const QByteArray requested = qgetenv("QT_QPA_PLATFORM");
    if (!requested.isEmpty()) {
        const QString platform = QString::fromLocal8Bit(requested)
                                     .section(QLatin1Char(':'), 0, 0)
                                     .trimmed();
        const bool localPlugin = platform.isEmpty()
            || QFileInfo::exists(appDir + QStringLiteral("/platforms/q%1.dll").arg(platform))
            || QFileInfo::exists(appDir + QStringLiteral("/plugins/platforms/q%1.dll").arg(platform));
        if (!localPlugin)
            qunsetenv("QT_QPA_PLATFORM");
    }
}

// 只认应用目录里的插件。部署版的 Qt6Core.dll 就在 exe 旁边，Qt 的插件前缀由
// 这个 DLL 的位置推导（= exe 目录），不会再去找开发机上 C:\Qt 那套；把
// QLibraryInfo 前缀也算作“可用”会让自检在开发机上撒谎，真正启动时才 qFatal。
QString platformPluginPath(const QString &appDir)
{
    const QStringList candidates = {
        appDir + QStringLiteral("/platforms/qwindows.dll"),
        appDir + QStringLiteral("/plugins/platforms/qwindows.dll"),
    };
    for (const QString &path : candidates) {
        if (QFileInfo::exists(path))
            return path;
    }
    return {};
}

// 文件在也可能加载失败：缺 CRT、依赖被隔离、位数不符都会让 Qt 在
// QApplication 构造阶段弹英文框。这里先真正 LoadLibrary 一次，失败就走中文提示。
bool platformPluginLoadable(const QString &path, unsigned long *error)
{
    const QString native = QDir::toNativeSeparators(path);
    HMODULE module = LoadLibraryExW(reinterpret_cast<LPCWSTR>(native.utf16()), nullptr,
                                    LOAD_LIBRARY_SEARCH_APPLICATION_DIR
                                        | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (module) {
        // 不释放：Qt 随后会用同一个模块，保持加载可避免依赖被卸载。
        return true;
    }
    if (error)
        *error = GetLastError();
    return false;
}

// 启动前自检失败：Qt 自己的英文弹窗会先于业务代码出现，这里用一句中文替代它，
// 只给可执行的下一步；插件路径等内部信息只写日志。
void reportMissingPlatform(const QString &logPath, const QString &appDir)
{
    // 此时 Log 还没初始化，先落到同一个日志文件；细节只进日志，对话框只说人话。
    Log::init(logPath);
    Log::error(QStringLiteral("启动自检失败：找不到平台插件 qwindows.dll；"
                              "应用目录：%1；Qt 插件前缀：%2")
                   .arg(appDir, QLibraryInfo::path(QLibraryInfo::PluginsPath)));
    MessageBoxW(nullptr,
                L"Palune 缺少运行所需的组件，无法启动。\n"
                L"请重新安装 Palune；如果装了安全软件，请先把安装目录加入信任列表。\n"
                L"仍然无法启动时，请把日志文件发给支持人员。",
                L"Palune", MB_OK | MB_ICONERROR);
}

// 插件文件在、但加载不起来的兜底：同样不让 Qt 的原生英文框接手。
void reportUnloadablePlatform(const QString &logPath, const QString &pluginPath, unsigned long error)
{
    Log::init(logPath);
    Log::error(QStringLiteral("启动自检失败：平台插件存在但无法加载（Win32 错误 %1）：%2")
                   .arg(QString::number(qulonglong(error)), pluginPath));
    MessageBoxW(nullptr,
                L"Palune 缺少运行所需的组件，无法启动。\n"
                L"请重新安装 Palune；如果装了安全软件，请先把安装目录加入信任列表。\n"
                L"仍然无法启动时，请把日志文件发给支持人员。",
                L"Palune", MB_OK | MB_ICONERROR);
}
#endif

// palune://play?url=... —— 只接受一个 url 参数，交给正常播放入口。
QString resolveProtocolUrl(const QString &path)
{
    if (!path.startsWith(QLatin1String("palune://")))
        return path;
    const QUrl url(path);
    const QUrlQuery query(url);
    const QString target = query.queryItemValue(QStringLiteral("url"), QUrl::FullyDecoded);
    return target.isEmpty() ? QString() : target;
}

// QApplication 构造阶段的 qFatal（平台插件、QML 引擎内部错误等）会走 Qt 默认
// 处理器，在 Windows 上直接弹英文 MessageBox。这个处理器在 QApplication 之前
// 装上，把这些诊断先写进日志，并用中文说明替代 Qt 的原生对话框。
QString g_startupLogPath;

void startupMessageHandler(QtMsgType type, const QMessageLogContext &, const QString &message)
{
    if (!g_startupLogPath.isEmpty()) {
        QFile file(g_startupLogPath);
        if (file.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
            const char *level = type == QtFatalMsg ? "FATAL"
                : type == QtCriticalMsg ? "ERROR"
                : type == QtWarningMsg ? "WARN" : "INFO";
            file.write(QStringLiteral("%1 [%2] %3\n")
                           .arg(QDateTime::currentDateTime().toString(Qt::ISODate),
                                QLatin1String(level), message)
                           .toUtf8());
        }
    }
    if (type == QtFatalMsg) {
#if defined(Q_OS_WIN)
        const QString detail = QStringLiteral(
            "Palune 无法启动：运行环境不完整。\n\n"
            "日志：%1\n\n"
            "请重新安装 Palune；如果仍然失败，请把日志文件发给支持人员。")
            .arg(g_startupLogPath);
        MessageBoxW(nullptr, reinterpret_cast<LPCWSTR>(detail.utf16()),
                    L"Palune", MB_OK | MB_ICONERROR);
#endif
        std::abort();
    }
}

} // namespace

int main(int argc, char *argv[])
{
    // Windows 单窗零拷贝（T-128）：Qt Quick 走 D3D11 RHI，mpv 用同一个 ID3D11Device
    // 建 D3D11 渲染上下文直接画进场景图纹理（d3d11va 零拷贝）；macOS/Linux 仍走 OpenGL FBO。
    // 这一行必须在任何 QQuickWindow 之前跑（QML 里的视频项依赖它）。
#if defined(Q_OS_WIN)
    QQuickWindow::setGraphicsApi(QSGRendererInterface::Direct3D11);
#else
    QQuickWindow::setGraphicsApi(QSGRendererInterface::OpenGL);
#endif
    StartupClock::mark();
    if (hasArg(argc, argv, "--version")) {
        const QString version = QStringLiteral(PALUNE_VERSION);
        std::printf("Palune %s\n", version.toUtf8().constData());
        return 0;
    }

    qmlRegisterType<palune::MpvRenderItem>("Palune.Native", 1, 0, "MpvRenderItem");
    qputenv("QT_QUICK_CONTROLS_STYLE", "basic");
    QApplication::setHighDpiScaleFactorRoundingPolicy(
        Qt::HighDpiScaleFactorRoundingPolicy::PassThrough);
    QCoreApplication::setApplicationName(QStringLiteral("Palune"));
    QCoreApplication::setOrganizationName(QStringLiteral("Palune"));

#if defined(Q_OS_WIN)
    // 隐藏桌面必须由启动器用 STARTUPINFO.lpDesktop 指定：mpv 的 VO 线程不会继承
    // SetThreadDesktop 的结果，线程级切换会让 wid 子窗创建失败。这里只记录当前桌面。
    if (hasArg(argc, argv, "--hidden-desktop")) {
        HDESK desk = GetThreadDesktop(GetCurrentThreadId());
        wchar_t deskName[256] = {};
        DWORD needed = 0;
        if (desk && GetUserObjectInformationW(desk, UOI_NAME, deskName, sizeof(deskName), &needed))
            qputenv("PALUNE_M0_DESKTOP", QString::fromWCharArray(deskName).toUtf8());
    }
#endif

    // 测试与自动化可以用 PALUNE_CONFIG_DIR 把配置、日志、崩溃目录重定向到临时目录。
    const QString configOverride = qEnvironmentVariable("PALUNE_CONFIG_DIR");
    if (!configOverride.isEmpty())
        AppPaths::setConfigDirOverride(configOverride);

    // QApplication 之前就接管 Qt 诊断：这一阶段没有 Log，也不能让 Qt 弹英文框。
    g_startupLogPath = AppPaths::logFile();
    QDir().mkpath(QFileInfo(g_startupLogPath).absolutePath());
    qInstallMessageHandler(startupMessageHandler);

#if defined(Q_OS_WIN)
    const QString appDir = executableDir();
    preparePlatformPlugins(appDir);
    const QString pluginPath = platformPluginPath(appDir);
    if (pluginPath.isEmpty()) {
        reportMissingPlatform(AppPaths::logFile(), appDir);
        return 1;
    }
    unsigned long pluginError = 0;
    if (!platformPluginLoadable(pluginPath, &pluginError)) {
        reportUnloadablePlatform(AppPaths::logFile(), pluginPath, pluginError);
        return 1;
    }
#endif

    QApplication app(argc, argv);
    // Qt 平台插件/字体库初始化到此完成；日志尚未 open，先记下时间点，稍后统一落盘。
    const qint64 qtReadyMs = StartupClock::elapsedMs();
    // libmpv 要求 LC_NUMERIC 为 C；QApplication 构造时可能按系统环境重设 locale，
    // 因此必须在其之后固定。Qt 的格式化走 QLocale，不受这里影响。
    std::setlocale(LC_NUMERIC, "C");
    app.setApplicationVersion(QStringLiteral(PALUNE_VERSION));
    app.setApplicationDisplayName(QStringLiteral("Palune"));
    // 窗口/任务栏图标：同一份品牌 PNG 阶梯（16..1024），Windows 按 DPI 选档，避免单张 256 被硬缩。
    app.setWindowIcon(brandAppIcon());

    // 测试与自动化可以用 PALUNE_CONFIG_DIR 把配置、日志、崩溃目录重定向到临时目录。
    Settings settings;
    QString settingsError;
    settings.load(&settingsError);

    Log::init(AppPaths::logFile());
    // Qt 自身的告警（QML 绑定、插件、字体）一律进日志，不弹窗。
    Log::installQtHandler();
    if (!settingsError.isEmpty())
        Log::warn(settingsError);
    if (!Log::setMinimumLevelName(settings.rawLogLevel()))
        Log::warn(QStringLiteral("settings.toml 中的 logLevel 非法，沿用 info"));
    Log::info(QStringLiteral("Palune %1 启动").arg(QStringLiteral(PALUNE_VERSION)));
    StartupClock::checkpoint(QStringLiteral("qtReady"), qtReadyMs);
    Log::info(QStringLiteral("配置目录：%1").arg(AppPaths::configDir()));
    Log::info(QStringLiteral("日志级别：%1，日志：%2").arg(Log::minimumLevelName(), Log::filePath()));
    CrashBreadcrumb::install(QStringLiteral(PALUNE_VERSION));
    CrashBreadcrumb::record(QStringLiteral("进程启动"));

#if defined(Q_OS_WIN)
    SetCurrentProcessExplicitAppUserModelID(L"app.palune.player");
#endif

    AppController::Options options;
    options.selftest = hasArg(argc, argv, "--m0-selftest");
    options.videoPath = valueArg(argc, argv, "--video");
    options.reportPath = valueArg(argc, argv, "--report");
    options.shotDir = valueArg(argc, argv, "--ui-shot");
    options.updateUrl = valueArg(argc, argv, "--update-url");
    options.downloadDir = valueArg(argc, argv, "--download-dir");
    options.e2eMode = valueArg(argc, argv, "--e2e-mode");
    options.updateCheckOnly = hasArg(argc, argv, "--update-check");
    options.restarted = hasArg(argc, argv, "--e2e-restarted");
    options.restartMarker = valueArg(argc, argv, "--e2e-marker");
    options.hiddenDesktop = hasArg(argc, argv, "--hidden-desktop");
    options.openPath = valueArg(argc, argv, "--open");
    options.m1Smoke = hasArg(argc, argv, "--m1-smoke");
    options.m1Perf = hasArg(argc, argv, "--m1-perf");
    options.m1ThemeSwitch = hasArg(argc, argv, "--m1-theme-switch");
    options.m1Soak = hasArg(argc, argv, "--m1-soak");
    options.mediaPath = valueArg(argc, argv, "--media");
    if (hasArg(argc, argv, "--switch-count"))
        options.switchCount = valueArg(argc, argv, "--switch-count").toInt();
    if (hasArg(argc, argv, "--soak-minute"))
        options.soakMinutes = valueArg(argc, argv, "--soak-minute").toInt();

    options.m2StateSwitch = hasArg(argc, argv, "--m2-stateswitch");
    options.m2Compact = hasArg(argc, argv, "--m2-compact");
    options.m2ConfigCheck = hasArg(argc, argv, "--m2-config-check");
    options.m2Actions = hasArg(argc, argv, "--m2-actions");
    options.m2UiPerf = hasArg(argc, argv, "--m2-ui-perf");
    options.m2Window = hasArg(argc, argv, "--m2-window");
    options.resumeProbe = hasArg(argc, argv, "--resume-probe");
    options.shotMatrix = hasArg(argc, argv, "--shot-matrix");
    options.backdropPath = valueArg(argc, argv, "--shot-backdrop");
    options.uiTheme = valueArg(argc, argv, "--ui-theme");
    options.uiPanel = valueArg(argc, argv, "--ui-panel");
    options.uiCapture = valueArg(argc, argv, "--ui-capture");
    options.uiScreenCapture = valueArg(argc, argv, "--ui-screen-capture");
    options.uiActions = valueArg(argc, argv, "--ui-actions");
    options.uiSize = [&]() {
        const QString raw = valueArg(argc, argv, "--ui-size");
        const QStringList parts = raw.split(QLatin1Char('x'), Qt::SkipEmptyParts);
        if (parts.size() != 2)
            return QSize();
        bool okW = false;
        bool okH = false;
        const int w = parts.at(0).toInt(&okW);
        const int h = parts.at(1).toInt(&okH);
        if (!okW || !okH || w < 480 || h < 270)
            return QSize();
        return QSize(w, h);
    }();
    // --ui-size 只管主窗几何；设置页抓图的尺寸是另一条链路，只读 PALUNE_SHOT_SETTINGS_WIDTH/HEIGHT。
    // 两套口径不打通时 `--ui-size 560x760` 会静默输出 1020x660 的图（实拍 2040x1320 像素、DPR2），
    // 走查拿"窄窗"证据其实是满宽。这里把 CLI 值同步成环境变量；环境变量仍然优先，可单独覆盖。
    if (options.uiSize.isValid()) {
        if (!qEnvironmentVariableIsSet("PALUNE_SHOT_SETTINGS_WIDTH"))
            qputenv("PALUNE_SHOT_SETTINGS_WIDTH", QByteArray::number(options.uiSize.width()));
        if (!qEnvironmentVariableIsSet("PALUNE_SHOT_SETTINGS_HEIGHT"))
            qputenv("PALUNE_SHOT_SETTINGS_HEIGHT", QByteArray::number(options.uiSize.height()));
    }
    options.panelTiming = hasArg(argc, argv, "--panel-timing");
    options.libraryGateProbe = hasArg(argc, argv, "--library-gate-probe");
    options.seekPreviewShot = valueArg(argc, argv, "--seek-preview-shot");
    options.seekScrubProbe = valueArg(argc, argv, "--seek-scrub-probe");
    options.seekLatencyProbe = valueArg(argc, argv, "--seek-latency-probe");
    options.queueDockProbe = valueArg(argc, argv, "--queue-dock-probe");
    options.chromeBandProbe = valueArg(argc, argv, "--chrome-band-probe");
    options.qmlCheck = hasArg(argc, argv, "--qml-check");
    options.p0Probe = hasArg(argc, argv, "--p0-probe");
    // 系统媒体控制探针：--media-controls-probe 是正式名，--smtc-probe 是 1.3.0 的旧名，保留兼容。
    options.mediaControlsProbe = hasArg(argc, argv, "--media-controls-probe")
        || hasArg(argc, argv, "--smtc-probe");
    options.pqProbe = hasArg(argc, argv, "--pq-probe");
    if (hasArg(argc, argv, "--pq-seconds"))
        options.pqSeconds = valueArg(argc, argv, "--pq-seconds").toInt();
    if (hasArg(argc, argv, "--pq-shot"))
        options.pqShotDir = valueArg(argc, argv, "--pq-shot");
    options.pqShotSubtitles = hasArg(argc, argv, "--pq-shot-subtitles");
    const QString shotSize = valueArg(argc, argv, "--shot-size");
    if (!shotSize.isEmpty()) {
        const QStringList parts = shotSize.split(QLatin1Char('x'));
        if (parts.size() == 2 && parts.at(0).toInt() > 0 && parts.at(1).toInt() > 0)
            options.shotSize = QSize(parts.at(0).toInt(), parts.at(1).toInt());
    }
    if (hasArg(argc, argv, "--state-switch-count"))
        options.stateSwitchCount = valueArg(argc, argv, "--state-switch-count").toInt();

    const bool automation = options.selftest || options.updateCheckOnly || !options.e2eMode.isEmpty()
        || options.m1Smoke || options.m1Perf || options.m1ThemeSwitch || options.m1Soak
        || options.m2StateSwitch || options.m2Compact || options.m2ConfigCheck
        || options.m2Actions
        || options.m2UiPerf
        || options.m2Window
        || options.qmlCheck
        || options.p0Probe
        || options.pqProbe
        || options.libraryGateProbe
        || options.mediaControlsProbe
        || !options.shotDir.isEmpty();

    // 位置参数作为待打开文件（跳过已知的取值参数，避免把 flag 的值误当文件）
    const char *valueFlags[] = {"--video", "--report", "--ui-shot", "--update-url",
                                "--download-dir", "--e2e-mode", "--e2e-marker", "--open",
                                "--media", "--switch-count", "--soak-minute",
                                "--state-switch-count", "--shot-backdrop", "--shot-size",
                                "--ui-theme", "--ui-panel", "--ui-capture", "--ui-screen-capture", "--ui-actions", "--ui-size", "--lang",
                                "--settings-query", "--settings-search-select",
                                "--settings-preset",
                                "--seek-preview-shot", "--seek-scrub-probe", "--seek-latency-probe",
                                "--queue-dock-probe",
                                "--chrome-band-probe",
                                "--assoc-root", "--pq-seconds", "--pq-shot"};
    for (int i = 1; i < argc; ++i) {
        const QString arg = QString::fromLocal8Bit(argv[i]);
        bool isValueFlag = false;
        for (const char *flag : valueFlags) {
            if (arg == QLatin1String(flag)) {
                isValueFlag = true;
                ++i; // 跳过该 flag 的值
                break;
            }
        }
        if (isValueFlag || arg.startsWith(QLatin1Char('-')))
            continue;
        options.openPath = arg;
    }
    options.openPath = resolveProtocolUrl(options.openPath);

    // 安装器/卸载器调用的一次性文件关联注册：写完即退出，不建窗口。
    // --assoc-root 仅用于测试隔离，正常安装不传。
    if (hasArg(argc, argv, "--register-associations")
        || hasArg(argc, argv, "--unregister-associations")) {
        QString classesRoot = valueArg(argc, argv, "--assoc-root");
        if (classesRoot.isEmpty())
            classesRoot = QStringLiteral("Software\\Classes");
        const bool unregister = hasArg(argc, argv, "--unregister-associations");
        const FileAssociationResult result =
            unregister ? unregisterFileAssociations(classesRoot)
                       : registerFileAssociations(QCoreApplication::applicationFilePath(), classesRoot);
        if (!result.ok()) {
            for (const QString &error : result.errors)
                std::fprintf(stderr, "%s\n", error.toLocal8Bit().constData());
            return 2;
        }
        return 0;
    }

    // 单实例：同名 QLocalServer 已被占用时，把待打开文件转发给主实例后退出。
    // 自动化模式（截图/探针）允许并行实例，不参与单实例。
    SingleInstanceGuard instanceGuard;
    if (!automation) {
        const QString instanceKey = SingleInstanceGuard::keyForConfigDir(AppPaths::configDir());
        if (!instanceGuard.tryListen(instanceKey)) {
            const bool delivered = SingleInstanceGuard::forward(instanceKey, options.openPath);
            Log::info(delivered
                          ? QStringLiteral("已有实例在运行，打开请求已转发，本次退出")
                          : QStringLiteral("已有实例在运行，但转发失败；本次启动退出"));
            return 0;
        }
    }

    if (options.reportPath.isEmpty() && options.selftest)
        options.reportPath = QDir::currentPath() + QStringLiteral("/m0-report.json");

#if defined(Q_OS_WIN)
    if (!automation) {
        registerUrlScheme();
        CrashBreadcrumb::record(QStringLiteral("已确认 palune:// 协议注册"));
    }
#endif

    // 界面语言：优先级 --lang > [ui] language > 系统语言。
    // [ui] language 取值 system（默认）/ zh_CN / en_US，在设置「通用」页修改，重启生效。
    QTranslator translator;
    QString language = valueArg(argc, argv, "--lang");
    if (language.isEmpty()) {
        const QString pref = settings.value(QStringLiteral("ui.language"),
                                            QStringLiteral("system")).toString();
        if (pref == QLatin1String("zh_CN")) {
            language = QStringLiteral("zh_CN");
        } else if (pref == QLatin1String("en_US")) {
            language = QStringLiteral("en_US");
        } else {
            const QStringList uiLanguages = QLocale::system().uiLanguages();
            language = uiLanguages.isEmpty() ? QString() : uiLanguages.value(0);
        }
    }
    if (!language.startsWith(QLatin1String("zh")) && translator.load(
            QStringLiteral(":/i18n/palune_en_US.qm"))) {
        app.installTranslator(&translator);
    }
    Log::info(QStringLiteral("界面语言：%1").arg(language));

    AppController controller(options, &settings);
    if (!automation) {
        QObject::connect(&instanceGuard, &SingleInstanceGuard::openRequested, &controller,
                         &AppController::openExternal);
    }
    controller.start();
    return app.exec();
}
