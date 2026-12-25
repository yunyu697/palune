#pragma once

#include <QObject>
#include <QString>
#include <QVariantMap>

namespace palune {

class Settings;

// L3：UI 状态存储骨架（M2 完整实现）。M1 只保证：
// 切换主题不重置滚动位置/选中项/焦点 ActionId，面板宽度按主题独立持久化。
class UiStateStore : public QObject
{
    Q_OBJECT
    Q_PROPERTY(int scrollIndex READ scrollIndex WRITE setScrollIndex NOTIFY scrollIndexChanged)
    Q_PROPERTY(QString selectedItemId READ selectedItemId WRITE setSelectedItemId NOTIFY selectedItemIdChanged)
    Q_PROPERTY(QString focusActionId READ focusActionId WRITE setFocusActionId NOTIFY focusActionIdChanged)
    Q_PROPERTY(QVariantMap panelWidths READ panelWidths NOTIFY panelWidthsChanged)
    Q_PROPERTY(bool chromeVisible READ chromeVisible WRITE setChromeVisible NOTIFY chromeVisibleChanged)
    // 控制条亮相进度 0..1：chromeVisible 是「该不该在」，这个是「现在到几分」。
    // 由 QML 侧的 Behavior 逐帧写进来（动画在本机跑，不在 C++ 里跑），
    // 三套布局只读它来算 opacity / 位移，避免每个布局各自养一份过渡状态。
    Q_PROPERTY(qreal chromeReveal READ chromeReveal WRITE setChromeReveal NOTIFY chromeRevealChanged)
    Q_PROPERTY(bool overlayOpen READ overlayOpen WRITE setOverlayOpen NOTIFY overlayOpenChanged)
    // 控制条本体是否被悬停（4.1.3）。三套布局的底条各挂一个 HoverHandler 往这里报。
    // 4.1.2 把同一个值写在 `Window.window` 上——`Window.window` 是 QQuickView 那个窗口，
    // 而 chromeBarHovered 定义在 Main.qml 的根 Item 上，写 Window 等于写了一个不存在的属性，
    // 静默丢弃，判定始终为 false，「鼠标停在控制条上照旧闪」。放到 uiState 才跨布局可达。
    Q_PROPERTY(bool barHovered READ barHovered WRITE setBarHovered NOTIFY barHoveredChanged)
    // 当前打开的面板名（library / settings / queue，空串 = 无）。
    // 布局靠它区分「媒体库侧栏需要让位」和「整窗设置/队列不需要让位」。
    Q_PROPERTY(QString overlayName READ overlayName WRITE setOverlayName NOTIFY overlayNameChanged)

public:
    explicit UiStateStore(Settings *settings, QObject *parent = nullptr);

    int scrollIndex() const { return m_scrollIndex; }
    void setScrollIndex(int index);

    QString selectedItemId() const { return m_selectedItemId; }
    void setSelectedItemId(const QString &id);

    QString focusActionId() const { return m_focusActionId; }
    void setFocusActionId(const QString &id);

    QVariantMap panelWidths() const { return m_panelWidths; }

    bool chromeVisible() const { return m_chromeVisible; }
    void setChromeVisible(bool visible);
    qreal chromeReveal() const { return m_chromeReveal; }
    void setChromeReveal(qreal progress);
    bool overlayOpen() const { return m_overlayOpen; }
    void setOverlayOpen(bool open);
    bool barHovered() const { return m_barHovered; }
    void setBarHovered(bool hovered);
    QString overlayName() const { return m_overlayName; }
    void setOverlayName(const QString &name);

    Q_INVOKABLE int panelWidth(const QString &themeId) const;
    Q_INVOKABLE void setPanelWidth(const QString &themeId, int width);

signals:
    void scrollIndexChanged();
    void selectedItemIdChanged();
    void focusActionIdChanged();
    void panelWidthsChanged();
    void chromeVisibleChanged();
    void chromeRevealChanged();
    void overlayOpenChanged();
    void overlayNameChanged();
    void barHoveredChanged();

private:
    Settings *m_settings = nullptr;
    int m_scrollIndex = 0;
    QString m_selectedItemId;
    QString m_focusActionId;
    QVariantMap m_panelWidths;
    bool m_chromeVisible = true;
    qreal m_chromeReveal = 1.0;
    bool m_overlayOpen = false;
    QString m_overlayName;
    bool m_barHovered = false;
};

} // namespace palune
