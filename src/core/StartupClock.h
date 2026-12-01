#pragma once

#include <QElapsedTimer>
#include <QString>
#include <QVariantMap>

namespace palune {

// 进程启动计时：main() 在构造 QApplication 前 mark()，性能判据从进程开始算冷启动。
// checkpoint(name) 记录「进程启动 → 该节点」的毫秒数，并写 info 日志；
// 各段耗时由相邻 checkpoint 相减得出（例如 qmlLoaded - qtReady）。
class StartupClock
{
public:
    static void mark();
    static qint64 elapsedMs();
    static void checkpoint(const QString &name, qint64 ms = -1); // ms<0 取当前时刻
    static qint64 checkpointMs(const QString &name); // 未记录返回 -1
    static QVariantMap checkpointMap();
};

} // namespace palune
