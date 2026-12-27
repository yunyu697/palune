// A-B 片段导出的执行器（4.6.1 / T-34）。
//
// 为什么另起一个 libmpv 实例，而不是让正在播放的那个去写文件：
//  · dump-cache 实测在这版 mpv（v0.42）上忽略 start/end——请求 2–4 秒与 2–3 秒产出的
//    文件字节数完全相同（都是整段缓存），既不准也不可解释；
//  · mpv 的 encode 模式（--o/--ovc）只能在实例启动时设定，播放中的实例改不了；
//  · 这份 libmpv 构建不接受 --ovc=copy（日志直接报 codec 'copy' not found），
//    所以只能重编码。对几秒到几分钟的片段，libx264 + aac 是毫秒到十几秒的代价，
//    换来的是「导出的就是 A 到 B，不多一帧也不少一帧」。
//
// 实例跑在独立线程：编码再快也不许卡界面；进度不求（几秒的事），只发一次结束信号。

#pragma once

#include <QObject>
#include <QString>
#include <atomic>
#include <thread>

namespace palune {

class AbClipExporter : public QObject
{
    Q_OBJECT
public:
    explicit AbClipExporter(QObject *parent = nullptr);
    ~AbClipExporter() override;

    bool busy() const { return m_busy.load(); }

    // 同步函数里不做重活：起线程、立刻返回。a/b 单位秒，target 为完整路径。
    void start(const QString &source, double a, double b, const QString &target);

signals:
    // ok=false 时 message 是给用户看的一句话原因；bytes 为产物体积（失败时为 0）。
    void finished(bool ok, const QString &message, qint64 bytes);

private:
    void run(QString source, double a, double b, QString target);

    std::thread m_thread;
    std::atomic<bool> m_busy{false};
};

} // namespace palune