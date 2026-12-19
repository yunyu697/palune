#pragma once

#include <QObject>
#include <QString>

namespace palune {

// Windows 系统媒体传输控制（SMTC）桥。
//
// 为什么走 SMTC 而不是 RegisterHotKey：Windows 上的媒体键（播放/暂停、上一集、
// 下一集）由 Shell 投递给「当前 SMTC 会话」，用 RegisterHotKey 抢占会把这些键从
// 其它播放器手里永久抢走，而且拿不到音量浮层那张卡片。SMTC 一次同时解决
// 「媒体键」和「系统浮层」两件事：会话建立后，按键与浮层按钮都会以
// ButtonPressed 的形式回到本进程。
//
// 线程模型：WinRT 的按钮回调不保证落在 GUI 线程，所有回调都经
// QMetaObject::invokeMethod(..., Qt::QueuedConnection) 转回本对象所在线程再发信号。
class SystemMediaControls : public QObject
{
    Q_OBJECT
public:
    enum class State { Stopped, Playing, Paused };

    explicit SystemMediaControls(QObject *parent = nullptr);
    ~SystemMediaControls() override;

    // 当前平台是否有实现（目前只有 Windows 有）。
    static bool available();

    // 绑定主窗原生句柄（顶层窗口）。必须先有窗口；重复调用只保留同一会话。
    bool attach(quintptr hwnd);
    void detach();
    bool attached() const { return m_attached; }

    // 设置里关掉「系统媒体控制」时出版面：IsEnabled(false) 之后系统浮层与媒体键
    // 都不再落到本进程，其它播放器重新接管。
    void setEnabled(bool on);
    bool isEnabled() const { return m_enabled; }

    // 标题与副标题（剧集名/文件名）。空标题表示没有在播，浮层清空。
    void setMetadata(const QString &title, const QString &subtitle);
    void setState(State state);
    void setTimeline(double positionSec, double durationSec);
    // 没有上一集/下一集时把对应按钮置灰，而不是点了没反应。
    void setCapabilities(bool canNext, bool canPrev);

    // 读回。默认读本对象写出去的值与系统属性（系统对时间轴没有读接口）；
    // shellSession 为 true 时改读「Shell 眼里的本进程会话」
    // （GlobalSystemMediaTransportControlsSessionManager），用于探针求证。
    struct Readback {
        bool available = false;
        bool attached = false;
        bool enabled = false;
        QString playbackStatus; // closed | opened | changing | stopped | playing | paused
        QString title;
        QString subtitle;
        double positionSec = -1.0;
        double durationSec = -1.0;
        bool canPlay = false;
        bool canPause = false;
        bool canStop = false;
        bool canNext = false;
        bool canPrev = false;
        QString source; // self | shell
        QString error;  // 空表示正常
    };
    Readback readback(bool shellSession = false, int timeoutMs = 3000) const;

    // 探针用：走与系统按钮完全相同的内部路径，不必真的按键。
    // 注意这只能证明「按钮 → 动作」这段通，OS 投递那一段仍需真人按硬件键。
    void pressForTest(const QString &button); // play|pause|stop|next|previous
    void requestSeekForTest(double seconds);

signals:
    void playPauseRequested();
    void playRequested();
    void pauseRequested();
    void stopRequested();
    void nextRequested();
    void previousRequested();
    void seekRequested(double seconds);

private:
    void handleButton(const QString &button);
    void pushStatus();
    void pushMetadata();
    void pushTimeline();

    struct Impl;
    Impl *d = nullptr;
    bool m_attached = false;
    bool m_enabled = true;
};

} // namespace palune