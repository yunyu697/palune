#pragma once

#include <QString>

namespace palune {

// 循环档位：off（不循环）/ one（单个文件）/ all（整个播放队列）。
// 纯函数集中在这里，是因为同一份语义有三处消费：设置页的三档文案、
// 动作 `toggleLoop` 的三段循环、启动时回读 settings.toml。
// 三处各写一套字符串的下场是「设置里显示单个循环，动作却按 all 走」。
inline QString normalizeLoopMode(const QString &value)
{
    if (value == QLatin1String("one") || value == QLatin1String("all"))
        return value;
    // 空串、写坏的旧值一律按「不循环」：循环是会让文件反复播的行为，
    // 出错时必须落在「什么都不做」那一侧。
    return QStringLiteral("off");
}

inline QString nextLoopMode(const QString &current)
{
    const QString mode = normalizeLoopMode(current);
    if (mode == QLatin1String("off"))
        return QStringLiteral("one");
    if (mode == QLatin1String("one"))
        return QStringLiteral("all");
    return QStringLiteral("off");
}

// 只有「单个文件」才把 loop-file 写进 mpv；「整个队列」由 WindowController
// 在 end-file 时回到队列首项，两套循环不能同时生效（否则队列永远走不下去）。
inline bool loopFileEnabled(const QString &mode)
{
    return normalizeLoopMode(mode) == QLatin1String("one");
}

} // namespace palune