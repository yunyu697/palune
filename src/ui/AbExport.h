// A-B 片段导出的纯逻辑（4.6.1 / T-34）。
// 只做两件事：判断区间能不能导、给一个默认文件名。真正的取流由 MpvClient 的
// dump-cache 承担（不重编码，直接把 demuxer 缓存里的包写到文件）。
// 单测 tst_abexport 直接对着这三个函数跑，窗口控制器与菜单共用同一套读数，
// 避免「菜单上写着可导、按下却说区间太短」这种两处各写一份阈值的错。

#pragma once

#include <QChar>
#include <QString>
#include <QtGlobal>

namespace Palune::AbExport {

// 短于半秒的区间在播放器里几乎选不出来（A/B 两点按下去本来就带 ±50ms 精度），
// 低于这个值不导出，只回一句「区间太短」。
inline constexpr double kMinDuration = 0.5;

// A 必须在 0 之后、B 必须在 A 之后、且区间不短于 kMinDuration。
inline bool validRange(double a, double b)
{
    return a >= 0.0 && b > a && (b - a) >= kMinDuration;
}

// 00m45s：与状态带、「取消 A-B 循环」行的短读同一形状，
// 文件名里也用它，省得同一段区间在界面与磁盘上出现两种写法。
inline QString stamp(double seconds)
{
    const int total = qMax(0, int(seconds + 0.5));
    const int m = total / 60;
    const int s = total % 60;
    return QStringLiteral("%1m%2s")
        .arg(m, 2, 10, QLatin1Char('0'))
        .arg(s, 2, 10, QLatin1Char('0'));
}

// <片名> [00m01s-00m45s].mkv —— 片名去扩展名、Windows 非法字符换成下划线；
// 容器固定 mkv：dump-cache 写的是原始包，mkv 对「尾部可能不完整」最宽容。
inline QString defaultFileName(const QString &title, double a, double b)
{
    QString base = title.trimmed();
    const int dot = base.lastIndexOf(QLatin1Char('.'));
    // dot == 0（形如 ".mp4"）也截：截完是空串，下面落到 clip，比留一个「点开头」的文件名好。
    if (dot >= 0)
        base.truncate(dot);
    const QString illegal = QStringLiteral("\\/:*?\"<>|");
    for (const QChar &c : illegal) {
        if (base.contains(c))
            base.replace(c, QLatin1Char('_'));
    }
    if (base.isEmpty())
        base = QStringLiteral("clip");
    return QStringLiteral("%1 [%2-%3].mkv").arg(base, stamp(a), stamp(b));
}

} // namespace Palune::AbExport