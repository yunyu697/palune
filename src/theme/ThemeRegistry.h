#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QUrl>

#include <functional>

class QQuickItem;

namespace palune {

class Settings;

// L3：主题注册表。负责主题枚举、合法性校验、资源存在性校验、持久化与回退。
// 回退规则（M1 完成标志 10）：缺键 / 非法值 / 主题资源缺失 → A，且不阻塞启动。
class ThemeRegistry : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QString currentTheme READ currentTheme NOTIFY currentThemeChanged)
    Q_PROPERTY(QString fallbackReason READ fallbackReason NOTIFY fallbackReasonChanged)
    Q_PROPERTY(QStringList themes READ themes CONSTANT)
    Q_PROPERTY(QUrl layoutSource READ layoutSource NOTIFY currentThemeChanged)
    Q_PROPERTY(double lastSwitchMs READ lastSwitchMs NOTIFY currentThemeChanged)

public:
    using ResourceChecker = std::function<bool(const QString &qrcPath)>;

    struct SwitchResult {
        bool ok = false;
        QString theme;
        QString error;
        double elapsedMs = 0.0;
        bool changed = false;
    };

    explicit ThemeRegistry(Settings *settings, ResourceChecker checker = {}, QObject *parent = nullptr);

    // 4.9.0-beta21（T-110）：B 主题（顶部扁平栏 + 右侧常驻检查器列）已移除。
    // 判据：它唯一独有的能力是「通高右列」，而 A + 播放列表面板已经覆盖同一用途；
    // 留着一套只有 8 处分支差异的布局，等于每个界面改动都要在两处保持同心。
    // 主题枚举只剩 A / C，旧配置里的 B 由 resolveInitialTheme 静默迁移到 A。
    static QStringList availableThemes() { return {QStringLiteral("A"), QStringLiteral("C")}; }
    static QUrl layoutUrl(const QString &themeId);
    static bool isValidTheme(const QString &themeId);
    // 窗口圆角（逻辑像素，仅 Windows 10 Region 回退使用）：A=12 / B=8 / C=18。
    // Win11 实际形状由 DWM 圆角决定，不再叠加这层 Region。
    static int windowRadius(const QString &themeId);

    QString currentTheme() const { return m_currentTheme; }
    QString fallbackReason() const { return m_fallbackReason; }
    QStringList themes() const { return availableThemes(); }
    QUrl layoutSource() const { return layoutUrl(m_currentTheme); }
    double lastSwitchMs() const { return m_lastSwitchMs; }
    QStringList switchLog() const { return m_switchLog; }

    // 校验 + 资源检查 + 持久化 + 发出信号。耗时包含校验与持久化。
    SwitchResult switchTo(const QString &themeId);
    Q_INVOKABLE QString cycleTheme();
    Q_INVOKABLE QString switchLogText() const;

signals:
    void currentThemeChanged();
    void fallbackReasonChanged();

private:
    void resolveInitialTheme();
    bool resourceExists(const QString &themeId) const;
    static QString qrcLayoutPath(const QString &themeId);

    Settings *m_settings = nullptr;
    ResourceChecker m_checker;
    QString m_currentTheme = QStringLiteral("A");
    QString m_fallbackReason;
    double m_lastSwitchMs = 0.0;
    QStringList m_switchLog;
};

} // namespace palune
