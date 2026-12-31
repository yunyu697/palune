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
    // 控件带可见位（4.9.0 T-106）：顶带 = 标题条/窗控三键，底带 = 控制栏。
    // 拆两位的理由是用户明确要求「控制栏、标题栏、播放列表按各自的热区独立唤醒」：
    // 指针进顶带只该亮标题栏，进底带只该亮控制栏，进右缘只该弹播放列表。
    // 以前只有一个 chromeVisible，任何一条热区一亮就是整窗 chrome 全亮，
    // 鼠标扫过窗顶会在窗底凭空冒出一条控制栏。
    Q_PROPERTY(bool chromeTopVisible READ chromeTopVisible WRITE setChromeTopVisible
               NOTIFY chromeTopVisibleChanged)
    Q_PROPERTY(bool chromeBottomVisible READ chromeBottomVisible WRITE setChromeBottomVisible
               NOTIFY chromeBottomVisibleChanged)
    // 聚合位 = 两条带任一可见 / 任一进度。保留它是因为「带」这个概念之外还有一批
    // 消费者只关心「控件在不在」：窗口日志、走查脚本读的 .state.json、快捷键 toggleChrome、
    // 单测断言、B 主题那条通高右列。让它们读聚合值，就不必跟着拆成两路。
    Q_PROPERTY(bool chromeVisible READ chromeVisible WRITE setChromeVisible NOTIFY chromeVisibleChanged)
    // 控制条亮相进度 0..1：chromeVisible 是「该不该在」，这个是「现在到几分」。
    // 由 QML 侧的 Behavior 逐帧写进来（动画在本机跑，不在 C++ 里跑），
    // 三套布局只读它来算 opacity / 位移，避免每个布局各自养一份过渡状态。
    // T-106 起按带各有一份（topReveal / bottomReveal），chromeReveal = 两者的 max。
    Q_PROPERTY(qreal chromeReveal READ chromeReveal WRITE setChromeReveal NOTIFY chromeRevealChanged)
    Q_PROPERTY(qreal chromeTopReveal READ chromeTopReveal WRITE setChromeTopReveal
               NOTIFY chromeTopRevealChanged)
    Q_PROPERTY(qreal chromeBottomReveal READ chromeBottomReveal WRITE setChromeBottomReveal
               NOTIFY chromeBottomRevealChanged)
    // 队列让位进度 0..1（4.9.0 T-123）：由 Main.qml 的 queueLoader.reveal 逐帧写入，
    // 视频内缩 / 让位带 / A/C 顶栏与控制条 / C 胶囊 / 队列面板平移全读这一位。
    // 动画在 QML 跑；这里只保存当前拍，避免每个表面各自起一套过渡而失步重叠。
    Q_PROPERTY(qreal dockReveal READ dockReveal WRITE setDockReveal NOTIFY dockRevealChanged)
    Q_PROPERTY(bool overlayOpen READ overlayOpen WRITE setOverlayOpen NOTIFY overlayOpenChanged)
    // 控制条本体是否被悬停（4.1.3）。三套布局的底条各挂一个 HoverHandler 往这里报。
    // 4.1.2 把同一个值写在 `Window.window` 上——`Window.window` 是 QQuickView 那个窗口，
    // 而 chromeBarHovered 定义在 Main.qml 的根 Item 上，写 Window 等于写了一个不存在的属性，
    // 静默丢弃，判定始终为 false，「鼠标停在控制条上照旧闪」。放到 uiState 才跨布局可达。
    Q_PROPERTY(bool barHovered READ barHovered WRITE setBarHovered NOTIFY barHoveredChanged)
    // 播放队列面板本体是否被悬停（4.9.0 T-105）。队列面板是壳层子项，它的悬停只有它自己
    // 知道；而「开关开着时指针离开面板就收」这条判定在 Main.qml。放这里与 barHovered 同法。
    Q_PROPERTY(bool queuePanelHovered READ queuePanelHovered WRITE setQueuePanelHovered
               NOTIFY queuePanelHoveredChanged)
    // 「焦点环该不该画」= 最近一次输入是不是键盘（4.9.0 T-80）。
    // 之前每个按钮都拿 activeFocus 当高亮条件，而 MouseArea 的 onClicked 里又 forceActiveFocus()，
    // 于是鼠标点过的键会永久挂一个 2px 强调色环——用户读作「按键高亮做得很粗糙」。
    // 这里只记输入来源，环画不画由组件读它决定；写入方是 WindowController / SettingsWindow
    // 的事件过滤器（指针按下 → false，按键 → true），QML 只读不写。
    // 截图/走查钩子 PALUNE_SHOT_FOCUS 也从写入端点亮它，否则锁屏会话里按键事件进不来。
    Q_PROPERTY(bool focusRingArmed READ focusRingArmed WRITE setFocusRingArmed NOTIFY focusRingArmedChanged)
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
    bool chromeTopVisible() const { return m_chromeTopVisible; }
    void setChromeTopVisible(bool visible);
    bool chromeBottomVisible() const { return m_chromeBottomVisible; }
    void setChromeBottomVisible(bool visible);
    qreal chromeReveal() const { return m_chromeReveal; }
    void setChromeReveal(qreal progress);
    qreal chromeTopReveal() const { return m_chromeTopReveal; }
    void setChromeTopReveal(qreal progress);
    qreal chromeBottomReveal() const { return m_chromeBottomReveal; }
    void setChromeBottomReveal(qreal progress);
    qreal dockReveal() const { return m_dockReveal; }
    void setDockReveal(qreal progress);
    bool overlayOpen() const { return m_overlayOpen; }
    void setOverlayOpen(bool open);
    bool barHovered() const { return m_barHovered; }
    void setBarHovered(bool hovered);
    bool queuePanelHovered() const { return m_queuePanelHovered; }
    void setQueuePanelHovered(bool hovered);
    bool focusRingArmed() const { return m_focusRingArmed; }
    void setFocusRingArmed(bool armed);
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
    void chromeTopVisibleChanged();
    void chromeBottomVisibleChanged();
    void chromeRevealChanged();
    void chromeTopRevealChanged();
    void chromeBottomRevealChanged();
    void dockRevealChanged();
    void overlayOpenChanged();
    void overlayNameChanged();
    void barHoveredChanged();
    void queuePanelHoveredChanged();
    void focusRingArmedChanged();

private:
    // 两带变化后重算聚合位，只在聚合值真的翻面时发信号——否则顶带每一帧动画都会
    // 触发一遍 chromeRevealChanged，三套布局跟着重算，等于把动画帧率乘三。
    void syncChromeAggregate();

    Settings *m_settings = nullptr;
    int m_scrollIndex = 0;
    QString m_selectedItemId;
    QString m_focusActionId;
    QVariantMap m_panelWidths;
    bool m_chromeVisible = true;
    qreal m_chromeReveal = 1.0;
    bool m_chromeTopVisible = true;
    bool m_chromeBottomVisible = true;
    qreal m_chromeTopReveal = 1.0;
    qreal m_chromeBottomReveal = 1.0;
    qreal m_dockReveal = 0.0;
    bool m_overlayOpen = false;
    QString m_overlayName;
    bool m_barHovered = false;
    bool m_queuePanelHovered = false;
    // 默认 false：启动后到第一次按键之前没有焦点环（指针党的常态），
    // 老用户从「点完还挂个蓝圈」里出来的第一眼就是干净的。
    bool m_focusRingArmed = false;
};

} // namespace palune
