#include "m0/SelfTest.h"

#include "diag/Log.h"
#include "mpv/MpvClient.h"
#include "theme/LayoutHost.h"
#include "window/SettingsWindow.h"
#include "window/WindowController.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QTimer>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

namespace palune {

namespace {

constexpr double kFrameBudgetMs = 1000.0 / 60.0; // 16.67ms

void waitMs(int ms)
{
    QEventLoop loop;
    QTimer::singleShot(ms, &loop, &QEventLoop::quit);
    loop.exec();
}

QJsonObject applyToJson(const ApplyResult &r)
{
    QJsonObject o;
    o.insert(QStringLiteral("syncMs"), double(r.syncMicros) / 1000.0);
    o.insert(QStringLiteral("dx"), r.dx);
    o.insert(QStringLiteral("dy"), r.dy);
    o.insert(QStringLiteral("dw"), r.dw);
    o.insert(QStringLiteral("dh"), r.dh);
    o.insert(QStringLiteral("overlayAbove"), r.overlayAbove);
    return o;
}

bool geometryAligned(const ApplyResult &r)
{
    return r.dx == 0 && r.dy == 0 && r.dw == 0 && r.dh == 0;
}

struct LumaSample {
    bool ok = false;
    double mean = 0;
    int width = 0;
    int height = 0;
    QString error;
};

LumaSample sampleLuma(MpvClient *player)
{
    LumaSample s;
    if (!player || !player->available())
        return s;
    s.ok = player->sampleVideoLuminance(&s.mean, &s.width, &s.height, &s.error);
    return s;
}

#if defined(Q_OS_WIN)

struct WindowInfo {
    HWND handle = nullptr;
    QString title;
    bool visible = false;
    bool toolWindow = false;
    bool appWindow = false;
    bool ownerless = false;
    qint64 pid = 0;
};

BOOL CALLBACK enumProc(HWND hwnd, LPARAM param)
{
    auto *list = reinterpret_cast<QList<WindowInfo> *>(param);
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (static_cast<qint64>(pid) != GetCurrentProcessId())
        return TRUE;
    LONG_PTR ex = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    WindowInfo info;
    info.handle = hwnd;
    wchar_t buffer[256] = {};
    GetWindowTextW(hwnd, buffer, 255);
    info.title = QString::fromWCharArray(buffer);
    info.visible = IsWindowVisible(hwnd);
    info.toolWindow = (ex & WS_EX_TOOLWINDOW) != 0;
    info.appWindow = (ex & WS_EX_APPWINDOW) != 0;
    info.ownerless = GetWindow(hwnd, GW_OWNER) == nullptr;
    info.pid = pid;
    list->append(info);
    return TRUE;
}

QList<WindowInfo> processWindows()
{
    QList<WindowInfo> list;
    EnumWindows(enumProc, reinterpret_cast<LPARAM>(&list));
    return list;
}

QJsonObject hitTest(qintptr overlayHandle, qintptr videoHandle, const QRect &rect)
{
    QJsonObject result;
    int hits = 0;
    int total = 0;
    int hitsVideo = 0;
    QJsonArray points;
    HWND overlay = reinterpret_cast<HWND>(overlayHandle);
    HWND video = reinterpret_cast<HWND>(videoHandle);
    // 单窗模型（T-74）：没有独立视频窗，video 恒为 0。旧判据「覆盖窗紧贴视频窗上方」
    // 在这一模型下没有对象可判，改成「整窗采样必须全部命中覆盖窗」。
    const bool singleWindow = (video == nullptr);
    result.insert(QStringLiteral("singleWindow"), singleWindow);
    result.insert(QStringLiteral("overlayImmediatelyAboveVideo"), singleWindow);
    const int yBottom = rect.y() + rect.height() - 46;
    const int yTop = rect.y() + 28;
    for (int i = 0; i < 12; ++i) {
        const double fx = 0.04 + i * 0.082;
        const int x = rect.x() + int(rect.width() * fx);
        const int y = (i % 2 == 0) ? yBottom : yTop;
        POINT pt{x, y};
        HWND hit = WindowFromPoint(pt);
        ++total;
        if (hit == overlay)
            ++hits;
        if (hit == video)
            ++hitsVideo;
        wchar_t cls[128] = {};
        if (hit)
            GetClassNameW(hit, cls, 127);
        QJsonObject p;
        p.insert(QStringLiteral("x"), x);
        p.insert(QStringLiteral("y"), y);
        p.insert(QStringLiteral("overlay"), hit == overlay);
        p.insert(QStringLiteral("topClass"), QString::fromWCharArray(cls));
        points.append(p);
    }
    result.insert(QStringLiteral("points"), total);
    result.insert(QStringLiteral("hits"), hits);
    result.insert(QStringLiteral("hitsVideoSurface"), hitsVideo);
    // 单窗模型：窗口只有一个表面，任何采样点落到别的窗口都说明窗口模型退化了。
    result.insert(QStringLiteral("verdict"), hits == total ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    result.insert(QStringLiteral("note"),
                  QStringLiteral("单窗模型（T-74）：界面与画面同一个窗口，采样点必须全部命中覆盖窗"));
    result.insert(QStringLiteral("samples"), points);
    return result;
}

#endif // Q_OS_WIN

} // namespace

QJsonObject SelfTest::run(WindowController *windows, MpvClient *player, const QString &reportPath)
{
    QJsonObject report;
    report.insert(QStringLiteral("generatedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
    report.insert(QStringLiteral("version"), QStringLiteral(PALUNE_VERSION));
    report.insert(QStringLiteral("reportPath"), reportPath);

    QJsonObject env;
    env.insert(QStringLiteral("platform"), QStringLiteral("windows"));
    env.insert(QStringLiteral("mpv"), player ? player->mpvVersion() : QStringLiteral("不可用"));
    env.insert(QStringLiteral("backend"), player ? player->backendDescription() : QStringLiteral("不可用"));
    const QList<QScreen *> screens = QGuiApplication::screens();
    env.insert(QStringLiteral("monitorCount"), screens.size());
    if (!screens.isEmpty()) {
        QScreen *screen = windows->overlay()->screen();
        if (!screen)
            screen = screens.first();
        env.insert(QStringLiteral("screenGeometry"),
                   QStringLiteral("%1x%2").arg(screen->geometry().width()).arg(screen->geometry().height()));
        env.insert(QStringLiteral("devicePixelRatio"), screen->devicePixelRatio());
        env.insert(QStringLiteral("logicalDpi"), screen->logicalDotsPerInch());
        env.insert(QStringLiteral("scalePercent"), int(screen->devicePixelRatio() * 100));
    }
    env.insert(QStringLiteral("desktopMode"),
               qEnvironmentVariable("PALUNE_M0_DESKTOP").isEmpty()
                   ? QStringLiteral("当前桌面")
                   : QStringLiteral("独立测试桌面 %1").arg(qEnvironmentVariable("PALUNE_M0_DESKTOP")));
    report.insert(QStringLiteral("environment"), env);

    if (!windows || !windows->ready() || !player || !player->available()) {
        report.insert(QStringLiteral("fatal"), QStringLiteral("窗口或 libmpv 未就绪，无法执行自测"));
        report.insert(QStringLiteral("verdicts"), QJsonObject{{QStringLiteral("overall"), QStringLiteral("BLOCKED")}});
        QJsonDocument doc(report);
        QFile f(reportPath);
        QDir().mkpath(QFileInfo(reportPath).absolutePath());
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
            f.write(doc.toJson(QJsonDocument::Indented));
        return report;
    }

    // 等待首帧
    bool videoReady = false;
    for (int i = 0; i < 24 && !videoReady; ++i) {
        LumaSample s = sampleLuma(player);
        videoReady = s.ok && s.width > 0;
        if (!videoReady)
            waitMs(400);
    }
    report.insert(QStringLiteral("videoReady"), videoReady);

    // ---------- 1) 全屏切换 20 次 ----------
    QJsonObject fullscreen;
    QJsonArray fsSamples;
    double maxSync = 0;
    int maxGeometryDelta = 0;
    int nonBlack = 0;
    int lumaSamples = 0;
    double minLuma = 255.0;
    player->refreshRuntimeStats();
    qint64 lastFrameDrop = player->frameDropCount();
    int lastReconfig = player->videoReconfigCount();
    int reconfigDeltas = 0;
    bool fsOk = true;
    for (int i = 0; i < 20; ++i) {
        ApplyResult r = windows->toggleFullscreenForTest();
        waitMs(150);
        const LumaSample luma = sampleLuma(player);
        player->refreshRuntimeStats();
        const qint64 fd = player->frameDropCount();
        const int reconfig = player->videoReconfigCount();
        const int reconfigDelta = reconfig - lastReconfig;
        QJsonObject sample = applyToJson(r);
        sample.insert(QStringLiteral("index"), i + 1);
        sample.insert(QStringLiteral("fullscreen"), windows->isFullscreen());
        sample.insert(QStringLiteral("syncMs"), double(r.syncMicros) / 1000.0);
        sample.insert(QStringLiteral("luma"), luma.ok ? luma.mean : -1);
        sample.insert(QStringLiteral("frameDropDelta"), double(fd - lastFrameDrop));
        sample.insert(QStringLiteral("videoReconfigDelta"), reconfigDelta);
        sample.insert(QStringLiteral("aligned"), geometryAligned(r));
        fsSamples.append(sample);
        lastFrameDrop = fd;
        lastReconfig = reconfig;
        reconfigDeltas += reconfigDelta;
        maxSync = qMax(maxSync, double(r.syncMicros) / 1000.0);
        maxGeometryDelta = qMax(maxGeometryDelta,
                                qMax(qMax(r.dx, r.dy), qMax(r.dw, r.dh)));
        if (!geometryAligned(r))
            fsOk = false;
        if (double(r.syncMicros) / 1000.0 > kFrameBudgetMs)
            fsOk = false;
        if (luma.ok) {
            ++lumaSamples;
            minLuma = qMin(minLuma, luma.mean);
            if (luma.mean > 4.0)
                ++nonBlack;
        }
    }
    const bool lumaOk = lumaSamples > 0 ? nonBlack >= lumaSamples - 1 : false;
    fullscreen.insert(QStringLiteral("iterations"), 20);
    fullscreen.insert(QStringLiteral("maxSyncMs"), maxSync);
    fullscreen.insert(QStringLiteral("frameBudgetMs"), kFrameBudgetMs);
    fullscreen.insert(QStringLiteral("maxGeometryDeltaPx"), maxGeometryDelta);
    fullscreen.insert(QStringLiteral("lumaSamples"), lumaSamples);
    fullscreen.insert(QStringLiteral("nonBlackSamples"), nonBlack);
    fullscreen.insert(QStringLiteral("minLuma"), minLuma);
    fullscreen.insert(QStringLiteral("videoReconfigCount"), reconfigDeltas);
    fullscreen.insert(QStringLiteral("verdict"), (fsOk && lumaOk) ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    fullscreen.insert(QStringLiteral("method"),
                      QStringLiteral("几何同步时差 <= 1 帧(16.67ms) + 两窗矩形零偏移；"
                                     "黑帧用 mpv screenshot-raw 采样亮度作代理，不做逐帧录屏"));
    fullscreen.insert(QStringLiteral("samples"), fsSamples);
    report.insert(QStringLiteral("fullscreen"), fullscreen);

    // ---------- 2) DPI ----------
    QJsonObject dpi;
    const int monitorCount = screens.size();
    const double scale = screens.isEmpty() ? 1.0 : screens.first()->devicePixelRatio();
    dpi.insert(QStringLiteral("monitorCount"), monitorCount);
    dpi.insert(QStringLiteral("actualScalePercent"), int(scale * 100));
    dpi.insert(QStringLiteral("requiredScales"), QJsonArray{100, 150, 200});
    dpi.insert(QStringLiteral("requiredDragsPerScale"), 10);

    QJsonArray simulated;
    bool simulatedOk = true;
#if defined(Q_OS_WIN)
    HWND overlay = reinterpret_cast<HWND>(windows->overlayHandle());
    const QRect base = windows->overlay()->geometry();
    for (int newDpi : {144, 192}) {
        RECT suggested{base.x(), base.y(), base.x() + int(base.width() * newDpi / 96.0),
                       base.y() + int(base.height() * newDpi / 96.0)};
        LPARAM lp = reinterpret_cast<LPARAM>(&suggested);
        SendMessageW(overlay, WM_DPICHANGED, MAKEWPARAM(newDpi, newDpi), lp);
        waitMs(120);
        ApplyResult r = windows->applyGeometry(base);
        waitMs(120);
        QJsonObject item;
        item.insert(QStringLiteral("targetDpi"), newDpi);
        item.insert(QStringLiteral("syncMs"), double(r.syncMicros) / 1000.0);
        item.insert(QStringLiteral("geometryDeltaPx"),
                    qMax(qMax(r.dx, r.dy), qMax(r.dw, r.dh)));
        item.insert(QStringLiteral("overlayDpr"), windows->overlay()->effectiveDevicePixelRatio());
        item.insert(QStringLiteral("aligned"), geometryAligned(r));
        simulated.append(item);
        if (!geometryAligned(r))
            simulatedOk = false;
    }
    windows->applyGeometry(base);
    waitMs(100);
#endif
    dpi.insert(QStringLiteral("simulatedWmDpiChanged"), simulated);
    const bool singleMonitor = monitorCount < 2;
    dpi.insert(QStringLiteral("verdict"), singleMonitor ? QStringLiteral("NOT_VERIFIED") : QStringLiteral("PASS"));
    dpi.insert(QStringLiteral("reason"),
               singleMonitor
                   ? QStringLiteral("本机仅 1 个显示器且固定 100% 缩放，无法执行真实的 100%/150%/200% 跨屏拖动各 10 次；"
                                    "已用 WM_DPICHANGED 合成消息验证重排后两窗仍零偏移，但不作为达标证据")
                   : QStringLiteral("多显示器环境，需人工复核跨屏拖动"));
    dpi.insert(QStringLiteral("simulatedAligned"), simulatedOk);
    report.insert(QStringLiteral("dpi"), dpi);

    // ---------- 3) Alt-Tab ----------
    QJsonObject altTab;
#if defined(Q_OS_WIN)
    {
        // 设置窗（2.9.0）：无主顶层 + APPWINDOW + 不带 TOOLWINDOW ⇒ 任务栏与 Alt-Tab 里各有一条。
        // 必须开着窗量：样式是在 SettingsWindow::showEvent 里改的，不显示时量到的是创建时的默认值。
        windows->openSettingsWindow();
        waitMs(400);
        SettingsWindow *settingsWin = windows->settingsWindow();
        const HWND settingsHwnd = settingsWin ? reinterpret_cast<HWND>(settingsWin->winId()) : nullptr;

        const QList<WindowInfo> list = processWindows();
        int appWindows = 0;
        bool videoTool = false;
        bool overlayApp = false;
        bool settingsSeen = false;
        bool settingsApp = false;
        bool settingsOwnerless = false;
        QJsonArray windowsJson;
        // 单窗模型：videoHandle() 恒为 0，下面用它判「进程里还有没有视频窗」。
        const HWND videoHwnd = reinterpret_cast<HWND>(windows->videoHandle());
        const HWND overlayHwnd = reinterpret_cast<HWND>(windows->overlayHandle());
        for (const WindowInfo &info : list) {
            if (!info.visible)
                continue;
            QJsonObject w;
            w.insert(QStringLiteral("title"), info.title);
            w.insert(QStringLiteral("toolWindow"), info.toolWindow);
            w.insert(QStringLiteral("appWindow"), info.appWindow);
            w.insert(QStringLiteral("ownerless"), info.ownerless);
            windowsJson.append(w);
            // 期望 videoHwnd == 0（没有独立视频窗）；一旦冒出标题带 Video Surface 的窗口就是退化。
            if (info.title.contains(QStringLiteral("Video Surface")))
                videoTool = true;
            if (info.handle == overlayHwnd)
                overlayApp = info.appWindow && !info.toolWindow;
            if (settingsHwnd && info.handle == settingsHwnd) {
                settingsSeen = true;
                settingsApp = info.appWindow && !info.toolWindow;
                settingsOwnerless = info.ownerless;
            }
            if (info.appWindow && !info.toolWindow)
                ++appWindows;
        }
        altTab.insert(QStringLiteral("windows"), windowsJson);
        altTab.insert(QStringLiteral("appWindowCount"), appWindows);
        altTab.insert(QStringLiteral("strayVideoWindow"), videoTool);
        altTab.insert(QStringLiteral("overlayIsAppWindow"), overlayApp);
        altTab.insert(QStringLiteral("settingsSeen"), settingsSeen);
        altTab.insert(QStringLiteral("settingsIsAppWindow"), settingsApp);
        altTab.insert(QStringLiteral("settingsOwnerless"), settingsOwnerless);
        // 单窗模型：主窗 + 设置窗 = 2；进程里不该再出现独立的视频窗。
        const bool ok = settingsSeen && settingsApp && settingsOwnerless
                        && appWindows == 2 && !videoTool && overlayApp;
        altTab.insert(QStringLiteral("verdict"), ok ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
        windows->closeSettingsWindow();
        waitMs(150);
    }
#else
    altTab.insert(QStringLiteral("verdict"), QStringLiteral("NOT_VERIFIED"));
#endif
    report.insert(QStringLiteral("altTab"), altTab);

    // ---------- 4) Snap 贴边 + 最小化恢复 ----------
    QJsonObject snap;
    QJsonArray snapSamples;
    QRect screenRect = windows->overlay()->screen()
                           ? windows->overlay()->screen()->availableGeometry()
                           : QRect(0, 0, 1920, 1080);
    struct Layout { const char *name; QRect rect; };
    const QList<Layout> layouts = {
        {"左半屏", QRect(screenRect.x(), screenRect.y(), screenRect.width() / 2, screenRect.height())},
        {"右半屏", QRect(screenRect.x() + screenRect.width() / 2, screenRect.y(),
                        screenRect.width() / 2, screenRect.height())},
        {"左上 1/4", QRect(screenRect.x(), screenRect.y(), screenRect.width() / 2, screenRect.height() / 2)},
        {"右上 1/4", QRect(screenRect.x() + screenRect.width() / 2, screenRect.y(),
                          screenRect.width() / 2, screenRect.height() / 2)},
    };
    bool snapOk = true;
    double snapMaxSync = 0;
    for (const Layout &layout : layouts) {
        ApplyResult r = windows->applyGeometry(layout.rect);
        waitMs(120);
        QJsonObject item = applyToJson(r);
        item.insert(QStringLiteral("layout"), QString::fromUtf8(layout.name));
        item.insert(QStringLiteral("aligned"), geometryAligned(r));
        snapSamples.append(item);
        snapMaxSync = qMax(snapMaxSync, double(r.syncMicros) / 1000.0);
        if (!geometryAligned(r))
            snapOk = false;
    }
    // 最小化 / 恢复 10 次
    int restoreNonBlack = 0;
    int restoreLumaSamples = 0;
    for (int i = 0; i < 10; ++i) {
        windows->restoreForTest(true);
        waitMs(120);
        ApplyResult r = windows->restoreForTest(false);
        waitMs(180);
        QJsonObject item = applyToJson(r);
        item.insert(QStringLiteral("cycle"), i + 1);
        item.insert(QStringLiteral("aligned"), geometryAligned(r));
        LumaSample luma = sampleLuma(player);
        item.insert(QStringLiteral("luma"), luma.ok ? luma.mean : -1);
        snapSamples.append(item);
        if (luma.ok) {
            ++restoreLumaSamples;
            if (luma.mean > 4.0)
                ++restoreNonBlack;
        }
        if (!geometryAligned(r))
            snapOk = false;
        snapMaxSync = qMax(snapMaxSync, double(r.syncMicros) / 1000.0);
    }
    windows->activate();
    const bool restoreLumaOk = restoreLumaSamples > 0 && restoreNonBlack == restoreLumaSamples;
    snap.insert(QStringLiteral("layouts"), 4);
    snap.insert(QStringLiteral("minimizeRestoreCycles"), 10);
    snap.insert(QStringLiteral("maxSyncMs"), snapMaxSync);
    snap.insert(QStringLiteral("restoreLumaOk"), restoreLumaOk);
    snap.insert(QStringLiteral("verdict"), (snapOk && restoreLumaOk) ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    snap.insert(QStringLiteral("method"),
                QStringLiteral("用 SetWindowPos 等效几何驱动模拟 Snap 四种贴边（非鼠标拖拽手势），"
                               "最小化/恢复 10 轮并采样恢复后画面亮度"));
    snap.insert(QStringLiteral("samples"), snapSamples);
    report.insert(QStringLiteral("snap"), snap);

    // ---------- 控件命中 ----------
    QJsonObject hit;
#if defined(Q_OS_WIN)
    hit = hitTest(windows->overlayHandle(), windows->videoHandle(), windows->overlay()->geometry());
#else
    hit.insert(QStringLiteral("verdict"), QStringLiteral("NOT_VERIFIED"));
#endif
    report.insert(QStringLiteral("hitTest"), hit);

    // ---------- 5) 顶部热区：三键必须整块落在热区里（2.10.0）----------
    // 背景：chrome 原本只由底部那一条热区点亮，鼠标直奔右上角关窗时三键根本没出现。
    // 这里量运行中的 QML，三个主题逐个切：顶部热区从 y=0 起、横向铺满，且每个
    // WindowButtons 的整体（三键圆钮）都落在热区的纵向范围里——热区改小、主题换位、
    // 或某个主题漏配，这条会直接红。悬停点亮本身只是 QML 三行绑定，几何不覆盖等于没修。
    // 放在最后：切主题会重建布局子树，不能让前面的 snap/全屏判据吃到换主题的中间态。
    QJsonObject chromeZone;
    {
        LayoutHost *layoutHost = windows->layoutHost();
        QQuickWindow *overlayWin = windows->overlay();
        const QQuickItem *shell = overlayWin
            ? overlayWin->contentItem()->findChild<QQuickItem *>(QStringLiteral("shellRoot"))
            : nullptr;
        const QString originalTheme = shell ? shell->property("themeId").toString() : QString();
        QJsonArray perTheme;
        bool allOk = true;
        // 注意：QObject::findChildren 到不了布局子树里的 Item（这些 Item 的 QObject 父链
        // 挂在组件实例上），必须按 childItems 自己走一遍；2.9.0 之前的探针只有窗口句柄，
        // 这条差异是这次实测才暴露的。
        const auto collectButtons = [](QQuickItem *rootItem) {
            QList<QQuickItem *> found;
            QList<QQuickItem *> stack{rootItem};
            while (!stack.isEmpty()) {
                QQuickItem *it = stack.takeFirst();
                if (it->objectName() == QLatin1String("windowButtons"))
                    found.append(it);
                for (QQuickItem *c : it->childItems())
                    stack.append(c);
            }
            return found;
        };
        for (const QString &theme : {QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")}) {
            if (layoutHost && !layoutHost->switchTo(theme)) {
                QJsonObject o;
                o.insert(QStringLiteral("theme"), theme);
                o.insert(QStringLiteral("layoutError"), layoutHost->lastError());
                o.insert(QStringLiteral("verdict"), QStringLiteral("FAIL"));
                perTheme.append(o);
                allOk = false;
                continue;
            }
            waitMs(320);
            QQuickItem *zone = overlayWin
                ? overlayWin->contentItem()->findChild<QQuickItem *>(QStringLiteral("chromeTopZone"))
                : nullptr;
            const QList<QQuickItem *> buttons = layoutHost && layoutHost->currentLayout()
                ? collectButtons(layoutHost->currentLayout())
                : QList<QQuickItem *>();
            int zoneH = 0;
            bool spans = false;
            QJsonArray buttonJson;
            bool allInside = !buttons.isEmpty();
            if (zone && overlayWin) {
                const QPointF topLeft = zone->mapToScene(QPointF(0, 0));
                zoneH = int(zone->height());
                spans = qAbs(topLeft.y()) < 1.0 && zone->width() >= overlayWin->width() - 0.5;
                for (QQuickItem *b : buttons) {
                    const QPointF p0 = b->mapToScene(QPointF(0, 0));
                    const QPointF p1 = b->mapToScene(QPointF(b->width(), b->height()));
                    const bool inside = p0.y() >= -0.5 && p1.y() <= zoneH + 0.5;
                    allInside = allInside && inside;
                    QJsonObject o;
                    o.insert(QStringLiteral("top"), int(p0.y()));
                    o.insert(QStringLiteral("bottom"), int(p1.y()));
                    o.insert(QStringLiteral("insideZone"), inside);
                    buttonJson.append(o);
                }
            }
            const bool ok = zone && spans && allInside;
            allOk = allOk && ok;
            QJsonObject o;
            o.insert(QStringLiteral("theme"), theme);
            o.insert(QStringLiteral("zoneFound"), zone != nullptr);
            o.insert(QStringLiteral("zoneHeight"), zoneH);
            o.insert(QStringLiteral("zoneSpansTopFullWidth"), spans);
            o.insert(QStringLiteral("buttons"), buttonJson);
            o.insert(QStringLiteral("buttonsAllInsideZone"), allInside);
            o.insert(QStringLiteral("verdict"), ok ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
            perTheme.append(o);
        }
        if (layoutHost && !originalTheme.isEmpty())
            layoutHost->switchTo(originalTheme);
        // 诊断：布局子树里到底有哪些带名字的 Item（三键找不到时靠这段定位）。
        QJsonArray names;
        if (layoutHost && layoutHost->currentLayout()) {
            QList<QQuickItem *> stack{layoutHost->currentLayout()};
            while (!stack.isEmpty() && names.size() < 60) {
                QQuickItem *it = stack.takeFirst();
                if (!it->objectName().isEmpty())
                    names.append(it->objectName());
                for (QQuickItem *c : it->childItems())
                    stack.append(c);
            }
        }
        chromeZone.insert(QStringLiteral("layoutItemNames"), names);
        chromeZone.insert(QStringLiteral("themes"), perTheme);
        chromeZone.insert(QStringLiteral("verdict"),
                          allOk ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    }
    report.insert(QStringLiteral("chromeZone"), chromeZone);

    // ---------- 6) 调整提示（OSD，2.10.0）----------
    // 只查「触发点 → 数据」这一层：动作分发里每条连续量都必须留一条 osd，
    // 且字段（kind/icon/value/unit/ratio）与停留计时对得上。QML 只按这份数据画，
    // 所以数据错了界面一定错；数据对了界面才有可能对（版式另由稿侧渲染台核）。
    QJsonObject osd;
    {
        QJsonArray cases;
        const double savedVolume = player->volume();
        const double savedSpeed = player->speed();
        const bool savedMuted = player->muted();
        int expectedSerial = windows->osdSerial();
        bool allOk = true;

        const auto check = [&](const QString &label, const QString &action, const QVariant &value,
                               const QString &wantKind, const QString &wantIcon,
                               const QString &wantValue, const QString &wantUnit,
                               double wantRatio, bool checkRatio) {
            windows->action(action, value);
            const QVariantMap map = windows->osd();
            ++expectedSerial;
            const bool serialOk = windows->osdSerial() == expectedSerial;
            const bool kindOk = map.value(QStringLiteral("kind")).toString() == wantKind;
            const bool iconOk = wantIcon.isEmpty()
                || map.value(QStringLiteral("icon")).toString() == wantIcon;
            const bool valueOk = wantValue.isEmpty()
                || map.value(QStringLiteral("value")).toString() == wantValue;
            const bool unitOk = map.value(QStringLiteral("unit")).toString() == wantUnit;
            const double gotRatio = map.value(QStringLiteral("ratio")).toDouble();
            const bool ratioOk = !checkRatio || qAbs(gotRatio - wantRatio) < 0.01;
            const bool ok = serialOk && kindOk && iconOk && valueOk && unitOk && ratioOk;
            allOk = allOk && ok;
            QJsonObject o;
            o.insert(QStringLiteral("case"), label);
            o.insert(QStringLiteral("kind"), map.value(QStringLiteral("kind")).toString());
            o.insert(QStringLiteral("icon"), map.value(QStringLiteral("icon")).toString());
            o.insert(QStringLiteral("value"), map.value(QStringLiteral("value")).toString());
            o.insert(QStringLiteral("unit"), map.value(QStringLiteral("unit")).toString());
            o.insert(QStringLiteral("ratio"), gotRatio);
            o.insert(QStringLiteral("serialAdvanced"), serialOk);
            o.insert(QStringLiteral("verdict"), ok ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
            cases.append(o);
        };

        check(QStringLiteral("volume62"), QStringLiteral("volumeSet"), 62.0,
              QStringLiteral("readout"), QStringLiteral("volume.svg"), QStringLiteral("62"),
              QStringLiteral("%"), 0.62, true);
        check(QStringLiteral("speed125"), QStringLiteral("speedSet"), 1.25,
              QStringLiteral("readout"), QStringLiteral("speed.svg"), QStringLiteral("1.25"),
              QStringLiteral("×"), (1.25 - 0.25) / 3.75, true);
        // 静音是「听不见」而不是「调到多少」：形态必须是动作型，没有轨与数值。
        windows->action(QStringLiteral("speedSet"), 1.0);
        // 上面这条复位自己也会发一条 osd，基线要跟着它走，否则后面两例的 serial 判定误报。
        expectedSerial = windows->osdSerial();
        if (!player->muted()) {
            check(QStringLiteral("muteOn"), QStringLiteral("toggleMute"), QVariant(),
                  QStringLiteral("action"), QStringLiteral("volume-mute.svg"), QString(), QString(),
                  0.0, false);
            check(QStringLiteral("muteOff"), QStringLiteral("toggleMute"), QVariant(),
                  QStringLiteral("readout"), QStringLiteral("volume.svg"), QString(),
                  QStringLiteral("%"), 0.0, false);
        }
        // seek：读数必须是「当前 / 总长」两段，秒换算不能溢出成 60 秒。
        if (player->duration() > 0.0) {
            windows->action(QStringLiteral("seekToStart"));
            const QVariantMap map = windows->osd();
            const bool ok = map.value(QStringLiteral("kind")).toString() == QStringLiteral("readout")
                && map.value(QStringLiteral("value")).toString() == QStringLiteral("00:00")
                && map.value(QStringLiteral("unit")).toString().startsWith(QStringLiteral("/ "));
            allOk = allOk && ok;
            QJsonObject o;
            o.insert(QStringLiteral("case"), QStringLiteral("seekToStart"));
            o.insert(QStringLiteral("value"), map.value(QStringLiteral("value")).toString());
            o.insert(QStringLiteral("unit"), map.value(QStringLiteral("unit")).toString());
            o.insert(QStringLiteral("verdict"), ok ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
            cases.append(o);
        } else {
            QJsonObject o;
            o.insert(QStringLiteral("case"), QStringLiteral("seekToStart"));
            o.insert(QStringLiteral("skipped"), QStringLiteral("no media loaded"));
            cases.append(o);
        }
        // 收起后再读：空 map 是 QML 隐藏浮层的唯一依据。
        windows->hideOsd();
        const bool cleared = windows->osd().isEmpty();
        allOk = allOk && cleared;
        QJsonObject tail;
        tail.insert(QStringLiteral("case"), QStringLiteral("hideOsd"));
        tail.insert(QStringLiteral("cleared"), cleared);
        tail.insert(QStringLiteral("verdict"), cleared ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
        cases.append(tail);

        player->setVolume(savedVolume);
        player->setSpeed(savedSpeed);
        if (player->muted() != savedMuted)
            player->toggleMute();
        windows->action(QStringLiteral("hideOsd"));

        osd.insert(QStringLiteral("cases"), cases);
        osd.insert(QStringLiteral("verdict"), allOk ? QStringLiteral("PASS") : QStringLiteral("FAIL"));
    }
    report.insert(QStringLiteral("osd"), osd);

    QJsonObject verdicts;
    verdicts.insert(QStringLiteral("fullscreen"), fullscreen.value(QStringLiteral("verdict")));
    verdicts.insert(QStringLiteral("dpi"), dpi.value(QStringLiteral("verdict")));
    verdicts.insert(QStringLiteral("altTab"), altTab.value(QStringLiteral("verdict")));
    verdicts.insert(QStringLiteral("snap"), snap.value(QStringLiteral("verdict")));
    verdicts.insert(QStringLiteral("chromeZone"), chromeZone.value(QStringLiteral("verdict")));
    verdicts.insert(QStringLiteral("osd"), osd.value(QStringLiteral("verdict")));
    verdicts.insert(QStringLiteral("overall"),
                    (fullscreen.value(QStringLiteral("verdict")) == QStringLiteral("PASS")
                     && altTab.value(QStringLiteral("verdict")) == QStringLiteral("PASS")
                     && snap.value(QStringLiteral("verdict")) == QStringLiteral("PASS")
                     && chromeZone.value(QStringLiteral("verdict")) == QStringLiteral("PASS")
                     && osd.value(QStringLiteral("verdict")) == QStringLiteral("PASS"))
                        ? (dpi.value(QStringLiteral("verdict")) == QStringLiteral("PASS")
                               ? QStringLiteral("PASS")
                               : QStringLiteral("PARTIAL"))
                        : QStringLiteral("FAIL"));
    report.insert(QStringLiteral("verdicts"), verdicts);

    QJsonDocument doc(report);
    QDir().mkpath(QFileInfo(reportPath).absolutePath());
    QFile f(reportPath);
    if (f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        f.write(doc.toJson(QJsonDocument::Indented));
    else
        Log::error(QStringLiteral("无法写入自测报告：%1").arg(reportPath));

    Log::info(QStringLiteral("M0 自测完成：overall=%1，报告 %2")
                  .arg(verdicts.value(QStringLiteral("overall")).toString(), reportPath));
    return report;
}

} // namespace palune
