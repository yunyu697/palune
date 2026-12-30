#include "theme/ThemeRegistry.h"

#include "diag/Log.h"
#include "settings/Settings.h"

// 圆角阶梯的 C++ 投影（由 tools/gen/gen_radius_tokens.py 从 Tokens.qml 生成）
#include "generated/RadiusTokens.inc"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace palune {

namespace {
const QString kFallbackTheme = QStringLiteral("A");

QString qrcRoot()
{
    return QStringLiteral(":/qml/layouts/");
}
} // namespace

ThemeRegistry::ThemeRegistry(Settings *settings, ResourceChecker checker, QObject *parent)
    : QObject(parent)
    , m_settings(settings)
    , m_checker(std::move(checker))
{
    if (!m_checker) {
        m_checker = [](const QString &path) { return QFile::exists(path); };
    }
    resolveInitialTheme();
}

QUrl ThemeRegistry::layoutUrl(const QString &themeId)
{
    return QUrl(QStringLiteral("qrc:/qml/layouts/Layout%1/Layout%1.qml").arg(themeId));
}

QString ThemeRegistry::qrcLayoutPath(const QString &themeId)
{
    return QStringLiteral(":/qml/layouts/Layout%1/Layout%1.qml").arg(themeId);
}

bool ThemeRegistry::isValidTheme(const QString &themeId)
{
    return availableThemes().contains(themeId);
}

int ThemeRegistry::windowRadius(const QString &themeId)
{
    // 圆角阶梯的真值是 qml/tokens/Tokens.qml（五档 4/6/8/12/18），C++ 侧只写
    // 具名常量（RadiusTokens 由 tools/gen/gen_radius_tokens.py 生成）。
    // 以前这里写 8/18/12 再靠注释标「// radiusS」对齐：D8 能判「值在阶梯内」，
    // 判不出「用的是哪一档」——把 A 从 radiusM 换成 radiusS，D8 依然绿，
    // 而外框圆角与内部卡片就不同心了。写具名常量后，改阶梯值自动跟随。
    //
    // 4.9.0-beta8（T-84）：外框弧改由 DWM 画（Region 是二值掩码，必带锯齿），
    // 而 DWM 只有两档——ROUND 逻辑 8、ROUNDSMALL 逻辑 4，传 12/18 也是画 8。
    //
    // 4.9.0-beta12（T-98）：B 原先走 ROUNDSMALL(4)，实机看是「同一个窗口，换个布局窗角
    // 就变小一圈」，皮肤区别靠外框弧大小表达本身就是误解——外框是系统给的，不该承担
    // 皮肤识别。B 的区分改由内层令牌（面/线、控制条形态、检查器列宽）承担，三套同值。
    // 4.9.0-beta21（T-110）：B 已整体移除，这里只剩 A / C 两套，仍同档。
    // tools/ci/check_design_tokens.py D8 校验：返回值只允许 RadiusTokens::s / RadiusTokens::xs，
    // 且三套必须同档（写回「两套各占一档」会红）。
    return RadiusTokens::s;
}

bool ThemeRegistry::resourceExists(const QString &themeId) const
{
    return m_checker(qrcLayoutPath(themeId));
}

void ThemeRegistry::resolveInitialTheme()
{
    const QString raw = m_settings ? m_settings->rawTheme() : QString();
    if (raw.isEmpty()) {
        m_currentTheme = kFallbackTheme;
        m_fallbackReason = tr("缺少 [ui] theme，已回退到布局 A");
        Log::warn(QStringLiteral("主题：%1").arg(m_fallbackReason));
        return;
    }
    // 4.9.0-beta21（T-110）：B 主题已移除。旧配置里 theme=B 的用户不该看到
    // 「非法主题值」——那个值曾经合法，是我自己把它删掉的，不是用户填错。
    // 这里静默落到 A 并把新值写回，下次启动不再进这条分支。
    if (raw == QLatin1String("B")) {
        m_currentTheme = kFallbackTheme;
        m_fallbackReason.clear();
        if (m_settings && m_settings->setTheme(m_currentTheme)) {
            QString saveError;
            if (!m_settings->save(&saveError))
                Log::warn(QStringLiteral("主题迁移写回失败：%1").arg(saveError));
        }
        Log::info(QStringLiteral("主题：B 已移除（4.9.0-beta21），迁移到 A 并写回配置"));
        return;
    }
    if (!isValidTheme(raw)) {
        m_currentTheme = kFallbackTheme;
        m_fallbackReason = tr("非法主题值 \"%1\"，已回退到布局 A").arg(raw);
        Log::warn(QStringLiteral("主题：%1").arg(m_fallbackReason));
        return;
    }
    if (!resourceExists(raw)) {
        m_currentTheme = kFallbackTheme;
        m_fallbackReason = tr("主题 %1 资源缺失，已回退到布局 A").arg(raw);
        Log::warn(QStringLiteral("主题：%1").arg(m_fallbackReason));
        return;
    }
    m_currentTheme = raw;
    m_fallbackReason.clear();
}

ThemeRegistry::SwitchResult ThemeRegistry::switchTo(const QString &themeId)
{
    SwitchResult result;
    result.theme = themeId;
    QElapsedTimer timer;
    timer.start();

    if (!isValidTheme(themeId)) {
        result.error = QStringLiteral("未知主题：%1").arg(themeId);
        m_lastSwitchMs = timer.nsecsElapsed() / 1.0e6;
        Log::error(QStringLiteral("主题切换失败：%1").arg(result.error));
        return result;
    }
    if (!resourceExists(themeId)) {
        result.error = QStringLiteral("主题 %1 资源缺失").arg(themeId);
        m_lastSwitchMs = timer.nsecsElapsed() / 1.0e6;
        Log::error(QStringLiteral("主题切换失败：%1").arg(result.error));
        return result;
    }

    result.changed = m_currentTheme != themeId;
    m_currentTheme = themeId;
    m_fallbackReason.clear();
    if (m_settings && m_settings->setTheme(themeId)) {
        QString saveError;
        if (!m_settings->save(&saveError))
            Log::warn(QStringLiteral("主题持久化失败：%1").arg(saveError));
    }
    m_lastSwitchMs = timer.nsecsElapsed() / 1.0e6;
    result.ok = true;
    result.elapsedMs = m_lastSwitchMs;

    m_switchLog << QStringLiteral("%1 -> %2 (%3ms)")
                       .arg(themeId)
                       .arg(result.changed ? QStringLiteral("重建") : QStringLiteral("无变化"))
                       .arg(QString::number(m_lastSwitchMs, 'f', 1));
    while (m_switchLog.size() > 50)
        m_switchLog.removeFirst();

    emit fallbackReasonChanged();
    emit currentThemeChanged();
    Log::info(QStringLiteral("主题切换为 %1，耗时 %2ms")
                  .arg(themeId, QString::number(m_lastSwitchMs, 'f', 2)));
    return result;
}

QString ThemeRegistry::cycleTheme()
{
    const QStringList themes = availableThemes();
    const int index = themes.indexOf(m_currentTheme);
    const QString next = themes.at((index + 1) % themes.size());
    switchTo(next);
    return m_currentTheme;
}

QString ThemeRegistry::switchLogText() const
{
    return m_switchLog.join(QLatin1Char('\n'));
}

} // namespace palune
