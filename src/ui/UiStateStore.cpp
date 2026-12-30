#include "ui/UiStateStore.h"

#include "diag/Log.h"
#include "settings/Settings.h"

namespace palune {

UiStateStore::UiStateStore(Settings *settings, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
{
    if (m_settings) {
        for (const QString &theme : {QStringLiteral("A"), QStringLiteral("B"), QStringLiteral("C")})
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

void UiStateStore::setChromeVisible(bool visible)
{
    if (m_chromeVisible == visible)
        return;
    m_chromeVisible = visible;
    emit chromeVisibleChanged();
}

void UiStateStore::setChromeReveal(qreal progress)
{
    // 夹到 0..1：动画末帧可能因浮点落在 1.0000001，布局里的 > 0.004 判定不该被它带偏。
    const qreal clamped = qBound(0.0, progress, 1.0);
    if (qFuzzyCompare(m_chromeReveal + 1.0, clamped + 1.0))
        return;
    m_chromeReveal = clamped;
    emit chromeRevealChanged();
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
