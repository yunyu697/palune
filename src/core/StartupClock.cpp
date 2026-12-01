#include "core/StartupClock.h"

#include "diag/Log.h"

#include <QHash>

namespace palune {

namespace {
QElapsedTimer &timer()
{
    static QElapsedTimer t;
    return t;
}

QHash<QString, qint64> &marks()
{
    static QHash<QString, qint64> m;
    return m;
}
} // namespace

void StartupClock::mark()
{
    marks().clear();
    timer().start();
}

qint64 StartupClock::elapsedMs()
{
    return timer().isValid() ? timer().elapsed() : 0;
}

void StartupClock::checkpoint(const QString &name, qint64 ms)
{
    const qint64 value = ms >= 0 ? ms : elapsedMs();
    marks().insert(name, value);
    Log::info(QStringLiteral("启动时间轴：%1 = %2ms").arg(name).arg(value));
}

qint64 StartupClock::checkpointMs(const QString &name)
{
    return marks().value(name, -1);
}

QVariantMap StartupClock::checkpointMap()
{
    QVariantMap map;
    for (auto it = marks().cbegin(); it != marks().cend(); ++it)
        map.insert(it.key(), it.value());
    return map;
}

} // namespace palune
