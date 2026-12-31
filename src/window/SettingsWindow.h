#pragma once

#include <QColor>
#include <QQuickView>
#include <QRect>
#include <QString>

namespace palune {

class WindowController;
class ThemeRegistry;
class MpvClient;
class UpdateService;
class Settings;
class CompactController;

// 设置窗口：真正的顶层窗口（Tool + 瞬态父窗），不再作为主窗内的 QML 弹层。
// 原因：主窗是透明无边框窗且带原生 Region 裁剪，任何子级弹层都会被主窗边界裁掉，
// 也会被视频子窗的 Z 序压住；设置必须脱离这条父子/裁剪链。
class SettingsWindow : public QQuickView
{
    Q_OBJECT

public:
    SettingsWindow(WindowController *controller,
                   ThemeRegistry *theme,
                   MpvClient *player,
                   UpdateService *updater,
                   Settings *settings,
                   CompactController *compact,
                   QQuickView *owner,
                   QObject *parent = nullptr);

    // 设置窗尺寸（三皮肤同值 1020×660）：尺寸不随皮肤变，T-77 起由
    // tools/ci/check_settings_geometry.py 守着。
    static QSize sizeForTheme(const QString &theme);
    // 设置窗宽度上限 = 该主题设计宽 ×1.25（4.8.0 / T-20：高分屏长行需要更宽，取整到 10）。
    static int maxWidthForTheme(const QString &theme);
    // 内容块宽度基准 = 该主题设计宽：宽窗里内容块按它居中，不铺满整窗（4.8.0 / T-20）。
    static int designWidthForTheme(const QString &theme);
    // 面板圆角（A/C 18、B 8），与设计稿 --radius-panel 一致。
    static int radiusForTheme(const QString &theme);

    void open(const QRect &ownerLogical);
    void reposition(const QRect &ownerLogical);
    // 主题变化后重新取尺寸/圆角并回到锚点。
    void refreshForTheme(const QRect &ownerLogical);
    void closeSelf();

    bool isOpen() const { return isVisible(); }

    Q_INVOKABLE void requestClose() { closeSelf(); }
    // 自动化/截图：切到指定设置页（0 通用 / 1 播放 / 2 字幕 / 3 音频 / 4 快捷键 / 5 媒体库 / 6 存储 / 7 关于）。
    Q_INVOKABLE void setPage(int page);
    Q_INVOKABLE void scrollContentTo(double y);
    // 命令面板（4.5.0）：设置项索引与定位。索引由 QML 侧从 SettingRow 现算，
    // 这里只做转发——设置行文案不许在 C++ 或声明表里再存一份。
    QVariantList settingEntries() const;
    bool activateSetting(const QString &key);
    // 4.9.0 T-122：设置页按页懒加载后，搜索索引由构建期从同一份 SettingRow 生成，
    // 这里把生成的源文案表交给 QML（QML 侧再按 SettingsPanel 上下文过 qsTr）。
    Q_INVOKABLE QVariantList settingsSearchIndex() const;
    // 无边框设置窗没有系统标题栏，拖动必须由标题区域主动发起系统移动循环。
    Q_INVOKABLE void startMove() { startSystemMove(); }

protected:
    void showEvent(QShowEvent *event) override;
    // 焦点环输入来源（4.9.0 T-80）：设置窗是独立顶层窗，主窗的事件过滤器收不到它的输入，
    // 所以这里补同一口径；否则设置页的控件在键盘操作下永远不亮环。
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    // 4.9.0-beta8（T-84）：为了拿到 DWM 带抗锯齿的圆角，设置窗也要补 WS_THICKFRAME
    //（DWM 不替裸 WS_POPUP 画弧）。补了就得接管非客户区，否则会多出系统那圈 1px 边框：
    // 客户区=整窗、非客户区不画、边缘不给缩放命中（设置窗是定尺寸窗）。
    bool nativeEvent(const QByteArray &eventType, void *message, qintptr *result) override;

private:
    void applyNativeRegion();

    WindowController *m_controller = nullptr;
    ThemeRegistry *m_theme = nullptr;
    QQuickView *m_owner = nullptr;
};

} // namespace palune
