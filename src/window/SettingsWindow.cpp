#include "window/SettingsWindow.h"
#include "window/SystemChrome.h"

#include "app/ShotContexts.h"
#include "media/MediaLibraryService.h"
#include <QGuiApplication>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QScreen>
#include <QShowEvent>

#include "mpv/MpvClient.h"
#include "settings/Preferences.h"
#include "theme/ThemeRegistry.h"
#include "ui/CompactController.h"
#include "update/UpdateService.h"
#include "window/WindowController.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace palune {

namespace {
constexpr int kToolWindowExStyle = 0x00000080; // WS_EX_TOOLWINDOW
}

SettingsWindow::SettingsWindow(WindowController *controller,
                               ThemeRegistry *theme,
                               MpvClient *player,
                               UpdateService *updater,
                               Settings *settings,
                               CompactController *compact,
                               QQuickView *owner,
                               QObject *parent)
    : QQuickView(nullptr)
{
    Q_UNUSED(parent);
    m_controller = controller;
    m_theme = theme;
    m_owner = owner;

    // 真正的独立顶层窗口：不设瞬态父窗、不使用 Qt::Tool。
    // 早期用 Tool + setTransientParent 会让设置窗在系统层面从属于主窗：主窗最小化/切走时
    // 设置窗跟着被盖住，用户没法“只开设置窗调参数”。现在它是普通顶层窗口，
    // 仅通过原生 WS_EX_TOOLWINDOW 隐藏任务栏条目，位置不再跟随主窗。
    setFlags(Qt::Window | Qt::FramelessWindowHint | Qt::NoDropShadowWindowHint);
    setColor(Qt::transparent);
    setResizeMode(QQuickView::SizeRootObjectToView);
    setTitle(QStringLiteral("Palune 设置"));

    QQmlContext *ctx = engine()->rootContext();
    ctx->setContextProperty(QStringLiteral("win"), controller);
    ctx->setContextProperty(QStringLiteral("themeRegistry"), theme);
    ctx->setContextProperty(QStringLiteral("player"), player);
    ctx->setContextProperty(QStringLiteral("updater"), updater);
    ctx->setContextProperty(QStringLiteral("compactMode"), compact);
    ctx->setContextProperty(QStringLiteral("settingsWindow"), this);
    ctx->setContextProperty(QStringLiteral("prefs"), controller ? controller->preferences() : nullptr);
    // 实机截图/Plex 登录态取证：用桩数据替换真实媒体库，避免触网与写入凭据。
    if (const QString shotLibraryMode = qEnvironmentVariable("PALUNE_SHOT_LIBRARY");
        !shotLibraryMode.isEmpty()) {
        static ShotLibrary shotLibrary;
        if (shotLibraryMode == QLatin1String("plex"))
            shotLibrary.usePlex();
        else
            shotLibrary.useServers();
        ctx->setContextProperty(QStringLiteral("library"), &shotLibrary);
    } else {
        ctx->setContextProperty(QStringLiteral("library"),
                                controller ? controller->library() : nullptr);
    }
    const QString current = theme ? theme->currentTheme() : QStringLiteral("A");
    ctx->setContextProperty(QStringLiteral("settingsPanelRadius"), radiusForTheme(current));

    setSource(QUrl(QStringLiteral("qrc:/qml/SettingsWindow.qml")));
    QSize windowSize = sizeForTheme(current);
    // 实机截图：Plex 登录态/服务器列表需要更高窗口，允许 QA 显式指定逻辑高度。
    if (const int shotHeight = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_HEIGHT");
        shotHeight > 0) {
        windowSize.setHeight(shotHeight);
    }
    // 同时允许指定逻辑宽度：小屏把窗口压窄是窄窗缺陷的复现条件，走查要能在本机降尺寸。
    if (const int shotWidth = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_WIDTH");
        shotWidth > 0) {
        windowSize.setWidth(shotWidth);
    }
    resize(windowSize);
}

QSize SettingsWindow::sizeForTheme(const QString &theme)
{
    if (theme == QLatin1String("C"))
        return QSize(560, 452);
    if (theme == QLatin1String("B"))
        return QSize(1080, 660);
    return QSize(1020, 660);
}

int SettingsWindow::radiusForTheme(const QString &theme)
{
    // 与主窗口共用同一张表，不再各自维护一份（以前这里是 B?8:18，主窗口是 10/14/20）。
    return ThemeRegistry::windowRadius(theme);
}

void SettingsWindow::open(const QRect &ownerLogical)
{
    if (!m_theme)
        return;
    // refreshForTheme -> reposition 内部有 isVisible 守卫，窗口首次 show 之前会被跳过，
    // 导致 C 主题（右下角弹出卡）按 Qt 默认居中。这里先 show 再定位。
    refreshForTheme(ownerLogical);
    show();
    reposition(ownerLogical);
    raise();
    requestActivate();
}

void SettingsWindow::reposition(const QRect &ownerLogical)
{
    Q_UNUSED(ownerLogical);
    if (!isVisible())
        return;
    QSize target = sizeForTheme(m_theme->currentTheme());
    // 与 resize 保持一致：QA 截图高度覆盖同样参与居中定位，避免被再次压回主题高度。
    if (const int shotHeight = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_HEIGHT");
        shotHeight > 0) {
        target.setHeight(shotHeight);
    }
    // 宽度覆盖必须一起带进来：setGeometry 会覆盖前面 resize 的结果，
    // 只补高度会让 PALUNE_SHOT_SETTINGS_WIDTH 静默失效，抓出来的"窄窗"其实是 1020 宽。
    if (const int shotWidth = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_WIDTH");
        shotWidth > 0) {
        target.setWidth(shotWidth);
    }
    QScreen *scr = m_owner ? m_owner->screen() : screen();
    // 独立窗口：只按当前屏幕居中一次，不再贴着主窗右下角或随主窗移动。
    QRect rect = scr ? scr->availableGeometry() : QRect(0, 0, target.width(), target.height());
    rect = QRect(rect.x() + (rect.width() - target.width()) / 2,
                 rect.y() + (rect.height() - target.height()) / 2,
                 target.width(), target.height());


    if (scr) {
        const QRect available = scr->availableGeometry();
        if (rect.right() > available.right())
            rect.moveRight(available.right());
        if (rect.bottom() > available.bottom())
            rect.moveBottom(available.bottom());
        if (rect.left() < available.left())
            rect.moveLeft(available.left());
        if (rect.top() < available.top())
            rect.moveTop(available.top());
    }
    setGeometry(rect);
}

void SettingsWindow::refreshForTheme(const QRect &ownerLogical)
{
    if (!m_theme)
        return;
    const QString theme = m_theme->currentTheme();
    const int radius = radiusForTheme(theme);
    if (QQmlContext *ctx = engine() ? engine()->rootContext() : nullptr)
        ctx->setContextProperty(QStringLiteral("settingsPanelRadius"), radius);
    QSize windowSize = sizeForTheme(theme);
    // 与构造函数保持一致：QA 截图可指定更高的逻辑高度，容纳 Plex 列表等长内容。
    if (const int shotHeight = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_HEIGHT");
        shotHeight > 0) {
        windowSize.setHeight(shotHeight);
    }
    // 同样允许指定逻辑宽度：小屏（1020×660 被屏幕压到 560 左右）是窄窗缺陷的高发区，
    // 走查必须能在不换机器的前提下降到这里复现。
    if (const int shotWidth = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_WIDTH");
        shotWidth > 0) {
        windowSize.setWidth(shotWidth);
    }
    resize(windowSize);
    applyNativeRegion();
    reposition(ownerLogical);
}

void SettingsWindow::closeSelf()
{
    if (m_controller)
        m_controller->closeSettingsWindow();
    else {
        hide();
        if (m_owner)
            m_owner->requestActivate();
    }
}

void SettingsWindow::setPage(int page)
{
    if (QQuickItem *item = rootObject())
        item->setProperty("page", qBound(0, page, 7));
}

void SettingsWindow::scrollContentTo(double y)
{
    // 走查专用：把内容区滚到指定位置（传很大值即滚到底）。
    // 用来复现「长页滚到底再切到短页，新页首标题被裁」——换页是否回顶有图可查。
    if (QQuickItem *item = rootObject())
        item->setProperty("contentScrollY", qMax(0.0, y));
}

void SettingsWindow::showEvent(QShowEvent *event)
{
    QQuickView::showEvent(event);
#ifdef Q_OS_WIN
    HWND hwnd = reinterpret_cast<HWND>(winId());
    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle | kToolWindowExStyle);
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    style &= ~WS_THICKFRAME; // 设置窗固定尺寸，不保留系统缩放边框。
    SetWindowLongPtrW(hwnd, GWL_STYLE, style);
#endif
    applyNativeRegion();
}

void SettingsWindow::applyNativeRegion()
{
#ifdef Q_OS_WIN
    if (width() <= 0 || height() <= 0)
        return;
    const QString theme = m_theme ? m_theme->currentTheme() : QStringLiteral("A");
    const double dpr = devicePixelRatio();
    const int logicalRadius = radiusForTheme(theme);
    // 系统窗框与主窗口同一入口：形状只能有一个来源。Win11 由 DWM 圆角接管，
    // 不再设 Region；Win10 没有 DWM 圆角时才回退到原生 Region。
    if (applySystemChrome(winId(), QColor(0x0d, 0x0e, 0x11), logicalRadius)) {
        SetWindowRgn(reinterpret_cast<HWND>(winId()), nullptr, TRUE);
        return;
    }
    const int physicalRadius = qRound(logicalRadius * dpr);
    const int w = qRound(width() * dpr);
    const int h = qRound(height() * dpr);
    HRGN region = CreateRoundRectRgn(0, 0, w + 1, h + 1, physicalRadius * 2, physicalRadius * 2);
    SetWindowRgn(reinterpret_cast<HWND>(winId()), region, TRUE);
#endif
}

} // namespace palune
