#include "window/SettingsWindow.h"
#include "window/SystemChrome.h"
#include "window/SurfaceShape.h"
#include "window/WindowFit.h"

#include "app/ShotContexts.h"
#include "media/MediaLibraryService.h"
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QQmlContext>
#include <QQmlEngine>
#include <QQuickItem>
#include <QScreen>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QShowEvent>
#include <QVariantMap>
#include <iterator>

#include "mpv/MpvClient.h"
#include "settings/Preferences.h"
#include "theme/ThemeRegistry.h"
#include "ui/CompactController.h"
#include "ui/UiStateStore.h"
#include "update/UpdateService.h"
#include "window/WindowController.h"

#ifdef Q_OS_WIN
#include <windows.h>
#include <dwmapi.h>
#pragma comment(lib, "dwmapi.lib")
#endif

namespace palune {

namespace {
// 2.9.0 起设置窗要能在任务栏 / 任务视图（Alt-Tab、Win+Tab）里被点到：那正是「主窗被盖住、
// 想直接切回设置」的唯一入口。以前这里挂 WS_EX_TOOLWINDOW 把任务栏条目藏掉，结果是
// 主窗一挡、任务栏里只剩主窗，设置窗只能靠鼠标去点露出来的那一角。
// 无主顶层窗口只要不带 TOOLWINDOW 就会进任务栏；APPWINDOW 是保险丝——某些外壳
// （远程桌面、部分多桌面工具）会按「弹出式」处理 WS_POPUP 窗口，显式声明应用窗口才稳。
#ifdef Q_OS_WIN
constexpr LONG_PTR kAppWindowExStyle = 0x00040000; // WS_EX_APPWINDOW
constexpr LONG_PTR kToolWindowExStyle = 0x00000080; // WS_EX_TOOLWINDOW
#endif
// 设置窗与可用区之间留出的最小边距：贴边会让人以为窗口卡在屏幕外，
// 也让 DWM 圆角紧贴任务栏/屏幕边缘，看起来像被切掉一块。
constexpr int kScreenMargin = 24;

// 设计尺寸是上限，不是硬尺寸：小屏（1280×720）、高缩放（200% 时 1920×1080 逻辑只有
// 960×540）、远程桌面（640×480）下，1020×660 会超出屏幕，右/下两边永远露在外面。
// 先截到可用区（留边距），再由 reposition 居中。
QSize fitToScreen(QSize target, const QScreen *screen)
{
    if (!screen)
        return target;
    const QRect available = screen->availableGeometry();
    const int maxW = qMax(480, available.width() - kScreenMargin * 2);
    const int maxH = qMax(320, available.height() - kScreenMargin * 2);
    return QSize(qMin(target.width(), maxW), qMin(target.height(), maxH));
}

// 取证用的尺寸钉住：宽高都显式给了 PALUNE_SHOT_SETTINGS_WIDTH/HEIGHT 时不再按屏幕收缩。
// 本机无显示器时系统只报 640×480，fitToScreen 会把 1500×950 压成 592×384——长页只能分屏
// 滚着拍，图宽、右缘对齐这类形状判据就量不准（2026-12-25 实测）。grabWindow() 取的是窗口
// 自己的渲染表面，超屏照样完整，所以这一档只跳过收缩，不动产品默认路径。
bool shotSizePinned()
{
    return qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_WIDTH") > 0
           && qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_HEIGHT") > 0;
}
} // namespace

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
    // 设置窗跟着被盖住，用户没法“只开设置窗调参数”。现在它是普通顶层窗口，位置不再跟随主窗，
    // 并且**在任务栏与任务视图里各有自己的条目**（2.9.0，见 showEvent 的窗口样式）。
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
    // 焦点环口径（4.9.0 T-80）：设置窗的控件要读同一个 input-modality 字段。
    ctx->setContextProperty(QStringLiteral("uiState"),
                            controller ? controller->uiState() : nullptr);
    ctx->setContextProperty(QStringLiteral("settingsWindow"), this);
    // 走查：PALUNE_SHOT_OPEN_SELECT=<键> 让对应的 SettingSelect 自动展开，拍「下拉清单展开」态。
    ctx->setContextProperty(QStringLiteral("settingsShotOpenSelect"),
                            qEnvironmentVariable("PALUNE_SHOT_OPEN_SELECT"));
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
    // 4.8.0（T-20）：内容块宽度基准，宽窗里按它居中（与 refreshForTheme 同一口径）。
    ctx->setContextProperty(QStringLiteral("settingsDesignWidth"),
                            designWidthForTheme(current));

    setSource(QUrl(QStringLiteral("qrc:/qml/SettingsWindow.qml")));
    QSize windowSize = sizeForTheme(current);
    // 实机截图：Plex 登录态/服务器列表需要更高窗口，允许 QA 显式指定逻辑高度。
    if (const int shotHeight = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_HEIGHT");
        shotHeight > 0) {
        windowSize.setHeight(shotHeight);
    }
    // 同时允许指定逻辑宽度：小屏把窗口压窄是窄窗缺陷的复现条件，走查要能在本机降尺寸。
    const int shotWidth = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_WIDTH");
    if (shotWidth > 0) {
        windowSize.setWidth(shotWidth);
    }
    // 4.3.4：宽度上限 = 该主题设计宽（与 refreshForTheme 同一口径，见那里的注释）。
    setMaximumWidth(qMax(maxWidthForTheme(current), shotWidth));
    resize(shotSizePinned() ? windowSize : fitToScreen(windowSize, screen()));
    // 首帧之前就把系统窗框属性（圆角偏好 / 暗色模式 / 边框色）下发下去：
    // 以前要等 showEvent，窗口已经可见一次才会拿到这些属性，第一次合成时用的是
    // 系统默认（浅色）边框，圆角处就闪一下亮边。
    winId();
    applyNativeRegion();
}

QSize SettingsWindow::sizeForTheme(const QString &theme)
{
    // 4.9.0（T-77）：设置窗尺寸**与皮肤无关**，三皮肤同一个窗。
    //
    // 以前这里是 A 1020×660 / B 1080×660 / C 560×452 一张按皮肤分叉的表，C 那条
    // 来自「沉浸 = 右下角弹出卡」的旧形态。但设置页内容只有一套排版：560 宽塞不下
    // 三档分段控件（机侧实测「界面动效 完整/精简/无动画」的第三档被窗口右缘裁掉），
    // 而且切皮肤时窗口会当场跳尺寸。换皮肤只该改配色、圆角、材质与内距。
    Q_UNUSED(theme)
    return QSize(1020, 660);
}

int SettingsWindow::maxWidthForTheme(const QString &theme)
{
    // 4.8.0（T-20）：上限从「设计宽」放宽到「设计宽 ×1.25」——高分屏（4K/200%）上音轨映射、
    // 链路图这类长行需要更宽的窗口，而硬钳在设计宽时窗口根本拉不动。
    //
    // 关键：窗口变宽不等于内容变长。内容块仍按设计宽居中（SettingsPanel 的 padH 按设计宽
    // 均分两侧留白），所以放宽只增加左右空白，不会把行内弹簧拉成 4.3.4 抱怨的
    // 「一行横跳半屏」。取整到 10，读数是 1280（T-77 起三皮肤同值）。
    const double widened = sizeForTheme(theme).width() * 1.25;
    return static_cast<int>(qRound(widened / 10.0) * 10);
}

int SettingsWindow::designWidthForTheme(const QString &theme)
{
    // 内容块的宽度基准仍然是设计宽（不是上面那个放宽上限）：宽窗里内容块不铺满整窗。
    return sizeForTheme(theme).width();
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
    if (!scr)
        scr = QGuiApplication::primaryScreen();
    // 独立窗口：只按当前屏幕居中一次，不再贴着主窗右下角或随主窗移动。
    // 目标尺寸必须走同一条 fitToScreen：setGeometry 会覆盖前面 resize 的结果，
    // 这里再按设计尺寸算一遍就等于把"截到屏幕内"作废了。
    target = shotSizePinned() ? target : fitToScreen(target, scr);
    QRect rect = scr ? scr->availableGeometry() : QRect(0, 0, target.width(), target.height());
    rect = QRect(rect.x() + (rect.width() - target.width()) / 2,
                 rect.y() + (rect.height() - target.height()) / 2,
                 target.width(), target.height());
    // 四边统一收敛（不再只夹右下两条边）：居中之后的负坐标也要兜住。
    // 钉住尺寸的取证档不夹：夹回屏幕就又把超屏尺寸改回去了。
    if (!shotSizePinned())
        rect = clampRectInto(rect, scr ? scr->availableGeometry() : rect);
    setGeometry(rect);
}

void SettingsWindow::refreshForTheme(const QRect &ownerLogical)
{
    if (!m_theme)
        return;
    const QString theme = m_theme->currentTheme();
    const int radius = radiusForTheme(theme);
    if (QQmlContext *ctx = engine() ? engine()->rootContext() : nullptr) {
        ctx->setContextProperty(QStringLiteral("settingsPanelRadius"), radius);
        // 4.8.0（T-20）：内容块按设计宽居中，宽窗只加两侧留白。
        ctx->setContextProperty(QStringLiteral("settingsDesignWidth"),
                                designWidthForTheme(theme));
    }
    QSize windowSize = sizeForTheme(theme);
    // 与构造函数保持一致：QA 截图可指定更高的逻辑高度，容纳 Plex 列表等长内容。
    if (const int shotHeight = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_HEIGHT");
        shotHeight > 0) {
        windowSize.setHeight(shotHeight);
    }
    // 同样允许指定逻辑宽度：小屏（1020×660 被屏幕压到 560 左右）是窄窗缺陷的高发区，
    // 走查必须能在不换机器的前提下降到这里复现。
    const int shotWidth = qEnvironmentVariableIntValue("PALUNE_SHOT_SETTINGS_WIDTH");
    if (shotWidth > 0) {
        windowSize.setWidth(shotWidth);
    }
    // 4.8.0（T-20）：宽度上限 = 该主题设计宽 ×1.25（见 maxWidthForTheme 的注释）。
    // 走查用 PALUNE_SHOT_SETTINGS_WIDTH 指定更宽的窗口时上限跟着放，否则「窗口被拖宽后
    // 右侧一大块空白」这种形态在 QA 通道里复现不出来。
    setMaximumWidth(qMax(maxWidthForTheme(theme), shotWidth));
    resize(shotSizePinned() ? windowSize : fitToScreen(windowSize, screen()));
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
    if (QQuickItem *item = rootObject()) {
        // T-122：页数以 QML pageKeys 为唯一事实源；以前硬编码 qBound(..., 8)，
        // 新增鼠标页后「关于」变成第 10 页，会被钳回存储页。
        const QVariant keys = item->property("pageKeys");
        const QVariantList keyList = keys.toList();
        const int maxPage = keyList.isEmpty() ? page : qMax(0, keyList.size() - 1);
        item->setProperty("page", qBound(0, page, maxPage));
    }
}

void SettingsWindow::scrollContentTo(double y)
{
    // 走查专用：把内容区滚到指定位置（传很大值即滚到底）。
    // 用来复现「长页滚到底再切到短页，新页首标题被裁」——换页是否回顶有图可查。
    if (QQuickItem *item = rootObject())
        item->setProperty("contentScrollY", qMax(0.0, y));
}

namespace {

struct SettingsSearchIndexEntry
{
    QString pageKey;
    QString label;
    QString tech;
    QString hint;
};

const SettingsSearchIndexEntry kSettingsSearchIndexEntries[] = {
#include "generated/SettingsSearchIndex.inc"
};

} // namespace

QVariantList SettingsWindow::settingsSearchIndex() const
{
    QVariantList out;
    out.reserve(static_cast<qsizetype>(std::size(kSettingsSearchIndexEntries)));
    for (const SettingsSearchIndexEntry &entry : kSettingsSearchIndexEntries) {
        QVariantMap row;
        row.insert(QStringLiteral("pageKey"), entry.pageKey);
        row.insert(QStringLiteral("label"), entry.label);
        row.insert(QStringLiteral("tech"), entry.tech);
        row.insert(QStringLiteral("hint"), entry.hint);
        out.append(row);
    }
    return out;
}

QVariantList SettingsWindow::settingEntries() const
{
    // QML 侧给出的是 JSON 字符串（见 SettingsWindow.qml 的注释：JS 数组转
    // QVariantList 在 invokeMethod 这条路上不可靠）。这里解析成 QVariantList 交给面板。
    QQuickItem *item = const_cast<SettingsWindow *>(this)->rootObject();
    if (!item)
        return {};
    QVariant raw;
    if (!QMetaObject::invokeMethod(item, "settingEntriesJson", Q_RETURN_ARG(QVariant, raw)))
        return {};
    const QByteArray json = raw.toString().toUtf8();
    if (json.isEmpty())
        return {};
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    return doc.isArray() ? doc.array().toVariantList() : QVariantList{};
}

bool SettingsWindow::activateSetting(const QString &key)
{
    QQuickItem *item = rootObject();
    if (!item || key.isEmpty())
        return false;
    QVariant ok;
    if (!QMetaObject::invokeMethod(item, "activateSetting", Q_RETURN_ARG(QVariant, ok),
                                   Q_ARG(QVariant, key)))
        return false;
    return ok.toBool();
}

// 设置窗自己的输入来源口径（4.9.0 T-80）：主窗的 eventFilter 收不到这个顶层窗的事件，
// 所以两处各写一次、共用同一个 UiStateStore 字段，QML 侧只有一套读法。
void SettingsWindow::keyPressEvent(QKeyEvent *event)
{
    if (UiStateStore *ui = m_controller ? m_controller->uiState() : nullptr)
        ui->setFocusRingArmed(true);
    QQuickView::keyPressEvent(event);
}

void SettingsWindow::mousePressEvent(QMouseEvent *event)
{
    if (UiStateStore *ui = m_controller ? m_controller->uiState() : nullptr)
        ui->setFocusRingArmed(false);
    QQuickView::mousePressEvent(event);
}

void SettingsWindow::showEvent(QShowEvent *event)
{
    QQuickView::showEvent(event);
#ifdef Q_OS_WIN
    HWND hwnd = reinterpret_cast<HWND>(winId());
    LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
    // 先摘掉 TOOLWINDOW 再挂 APPWINDOW：两者同时在时 Windows 按 TOOLWINDOW 处理
    // （不进任务栏、不进 Alt-Tab），只挂 APPWINDOW 不够。
    exStyle &= ~kToolWindowExStyle;
    exStyle |= kAppWindowExStyle;
    SetWindowLongPtrW(hwnd, GWL_EXSTYLE, exStyle);
    LONG_PTR style = GetWindowLongPtrW(hwnd, GWL_STYLE);
    // 4.9.0-beta8（T-84）：以前这里摘掉 WS_THICKFRAME（设置窗定尺寸，不要系统缩放边框）。
    // 但 DWM 只在**带系统框样式**的窗口上画圆角，摘掉之后设置窗只能回 Region 硬边，
    // 和主窗并排就是"一个平滑一个锯齿"。现在保留 WS_THICKFRAME，
    // 由 nativeEvent 接管 WM_NCCALCSIZE（客户区=整窗）与 WM_NCHITTEST（边缘不给缩放命中），
    // 视觉上仍然没有系统边框，但拿得到 DWM 的弧。
    style |= WS_THICKFRAME;
    SetWindowLongPtrW(hwnd, GWL_STYLE, style);
    SetWindowPos(hwnd, nullptr, 0, 0, 0, 0,
                 SWP_NOMOVE | SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED);
#endif
    applyNativeRegion();
}

bool SettingsWindow::nativeEvent(const QByteArray &eventType, void *message, qintptr *result)
{
#ifdef Q_OS_WIN
    if (eventType == "windows_generic_MSG" && message) {
        MSG *msg = static_cast<MSG *>(message);
        switch (msg->message) {
        case WM_NCCALCSIZE:
            if (msg->wParam == TRUE) {
                *result = 0; // 客户区 = 整窗，不留系统非客户区
                return true;
            }
            break;
        case WM_NCPAINT:
            *result = 0; // 非客户区不画（WS_THICKFRAME 的那圈浅灰边框）
            return true;
        case WM_NCACTIVATE:
            // 不交给 DefWindowProc：失焦时它会按 WS_THICKFRAME 重画一圈边框。
            *result = TRUE;
            return true;
        case WM_NCHITTEST:
            // 定尺寸窗：边缘不能给出缩放命中，否则光标变成缩放箭头、拖了又拖不动。
            *result = HTCLIENT;
            return true;
        default:
            break;
        }
    }
#else
    Q_UNUSED(eventType)
    Q_UNUSED(message)
    Q_UNUSED(result)
#endif
    return QQuickView::nativeEvent(eventType, message, result);
}

void SettingsWindow::applyNativeRegion()
{
#ifdef Q_OS_WIN
    if (width() <= 0 || height() <= 0)
        return;
    const QString theme = m_theme ? m_theme->currentTheme() : QStringLiteral("A");
    // 系统窗框与主窗口同一入口：这里只声明半径，机制由 surface::applySurfaceShape
    // 决定（四角同值交给 DWM、否则整窗交给 Region）。改窗角只改 SurfaceShape.h。
    // 系统那圈 1px 边线在里面一律关掉（DWMWA_COLOR_NONE）：它比面板色亮一档，
    // 就是用户报的「设置窗圆角白边」。轮廓只由圆角负责。
    applySurfaceShape(winId(), devicePixelRatio(), SurfaceShape{radiusForTheme(theme)});
#endif
}

} // namespace palune
