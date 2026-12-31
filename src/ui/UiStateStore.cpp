#include "ui/UiStateStore.h"

#include "diag/Log.h"
#include "settings/Settings.h"

namespace palune {

UiStateStore::UiStateStore(Settings *settings, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
{
    if (m_settings) {
        // 4.9.0-beta21（T-110）：B 主题移除，面板宽度记忆只剩 A / C 两条。
        for (const QString &theme : {QStringLiteral("A"), QStringLiteral("C")})
            m_panelWidths.insert(theme, m_settings->panelWidth(theme));
    }
}

void UiStateStore::setScrollIndex(int index)
{
    const int clamped = qMax(0, index);
    if (m_scrollIndex == clamped)
        return;
    m_scrollIndex = clamped;
    emit scrollIndexChanged();
}

void UiStateStore::setSelectedItemId(const QString &id)
{
    if (m_selectedItemId == id)
        return;
    m_selectedItemId = id;
    emit selectedItemIdChanged();
}

void UiStateStore::setFocusActionId(const QString &id)
{
    if (m_focusActionId == id)
        return;
    m_focusActionId = id;
    emit focusActionIdChanged();
}

// 全部四条带的写入口（4.9.0 T-106）。语义有三层，别混：
//   · setChromeVisible(bool)     = 两条带一起翻（快捷键 toggleChrome、全屏进出、
//                                  最小化恢复、demo 台架都要「整窗控件一起亮/灭」）；
//   · setChromeTopVisible / Bottom = 单带，热区各写自己那一条；
//   · 聚合 chromeVisible / chromeReveal = 由 syncChromeAggregate 维护的派生值，不单独写。
void UiStateStore::setChromeVisible(bool visible)
{
    setChromeTopVisible(visible);
    setChromeBottomVisible(visible);
    // 两带本来就同值，syncChromeAggregate 已经在两次调用里跑过；这里只兜一次
    // 「初值就是 true、两带都没变化」的场合（例如启动时为 true 再被显式置 true）。
    syncChromeAggregate();
}

void UiStateStore::setChromeTopVisible(bool visible)
{
    if (m_chromeTopVisible == visible)
        return;
    m_chromeTopVisible = visible;
    emit chromeTopVisibleChanged();
    syncChromeAggregate();
}

void UiStateStore::setChromeBottomVisible(bool visible)
{
    if (m_chromeBottomVisible == visible)
        return;
    m_chromeBottomVisible = visible;
    emit chromeBottomVisibleChanged();
    syncChromeAggregate();
}

void UiStateStore::setChromeReveal(qreal progress)
{
    // 老入口：一次写两条带。QML 侧已改为每条带各写各的，这里留着给
    // 「整窗一起淡」的场合（截图钩子、台架）。
    setChromeTopReveal(progress);
    setChromeBottomReveal(progress);
}

void UiStateStore::setChromeTopReveal(qreal progress)
{
    // 夹到 0..1：动画末帧可能因浮点落在 1.0000001，布局里的 > 0.004 判定不该被它带偏。
    const qreal clamped = qBound(0.0, progress, 1.0);
    if (qFuzzyCompare(m_chromeTopReveal + 1.0, clamped + 1.0))
        return;
    m_chromeTopReveal = clamped;
    emit chromeTopRevealChanged();
    syncChromeAggregate();
}

void UiStateStore::setChromeBottomReveal(qreal progress)
{
    const qreal clamped = qBound(0.0, progress, 1.0);
    if (qFuzzyCompare(m_chromeBottomReveal + 1.0, clamped + 1.0))
        return;
    m_chromeBottomReveal = clamped;
    emit chromeBottomRevealChanged();
    syncChromeAggregate();
}

void UiStateStore::setDockReveal(qreal progress)
{
    // 与 chromeReveal 同口径夹到 0..1：动画末帧浮点可能越一点，布局按 >0 判让位是否还在。
    const qreal clamped = qBound(0.0, progress, 1.0);
    if (qFuzzyCompare(m_dockReveal + 1.0, clamped + 1.0))
        return;
    m_dockReveal = clamped;
    emit dockRevealChanged();
}

void UiStateStore::syncChromeAggregate()
{
    const bool visible = m_chromeTopVisible || m_chromeBottomVisible;
    if (visible != m_chromeVisible) {
        m_chromeVisible = visible;
        emit chromeVisibleChanged();
    }
    const qreal reveal = qMax(m_chromeTopReveal, m_chromeBottomReveal);
    if (!qFuzzyCompare(m_chromeReveal + 1.0, reveal + 1.0)) {
        m_chromeReveal = reveal;
        emit chromeRevealChanged();
    }
}

void UiStateStore::setOverlayOpen(bool open)
{
    if (m_overlayOpen == open)
        return;
    m_overlayOpen = open;
    emit overlayOpenChanged();
}

void UiStateStore::setOverlayName(const QString &name)
{
    if (m_overlayName == name)
        return;
    m_overlayName = name;
    emit overlayNameChanged();
    // 面板名与「是否有面板打开」必须同步，避免布局拿到一半状态。
    setOverlayOpen(!name.isEmpty());
}

void UiStateStore::setBarHovered(bool hovered)
{
    if (m_barHovered == hovered)
        return;
    m_barHovered = hovered;
    emit barHoveredChanged();
}

// 队列面板本体的悬停（4.9.0 T-105）。写入端只有 QueuePanel 根项下的 HoverHandler，
// 读取端是 Main.qml 的自动收起计时器——和 barHovered 一样，两处各养一份就会「一处收得掉、
// 另一处收不掉」。
void UiStateStore::setQueuePanelHovered(bool hovered)
{
    if (m_queuePanelHovered == hovered)
        return;
    m_queuePanelHovered = hovered;
    emit queuePanelHoveredChanged();
}

// 「最近一次输入是键盘才开始画焦点环」（4.9.0 T-80）。写入端只有窗口事件过滤器，
// 放这里是为了 QML 组件不必各自养一份输入来源状态——那是 7 份会各自漂的实现。
void UiStateStore::setFocusRingArmed(bool armed)
{
    if (m_focusRingArmed == armed)
        return;
    m_focusRingArmed = armed;
    emit focusRingArmedChanged();
}
int UiStateStore::panelWidth(const QString &themeId) const
{
    const int width = m_panelWidths.value(themeId).toInt();
    return width > 0 ? width : 320;
}

void UiStateStore::setPanelWidth(const QString &themeId, int width)
{
    const int clamped = qBound(160, width, 720);
    if (panelWidth(themeId) == clamped && m_panelWidths.contains(themeId))
        return;
    m_panelWidths.insert(themeId, clamped);
    if (m_settings) {
        m_settings->setPanelWidth(themeId, clamped);
        QString error;
        if (!m_settings->save(&error))
            Log::warn(QStringLiteral("面板宽度持久化失败：%1").arg(error));
    }
    emit panelWidthsChanged();
}

} // namespace palune
