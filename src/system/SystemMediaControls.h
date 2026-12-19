#pragma once

#include <QObject>
#include <QString>

namespace palune {

class SmcBackend;

// 系统媒体控制桥：把「现在播什么、什么状态」交给操作系统，再把系统来的按钮
// 回灌成应用动作。三个平台各一套系统设施：
//
//   Windows  SMTC（SystemMediaTransportControls）。为什么不用 RegisterHotKey：
//            媒体键由 Shell 投递给「当前 SMTC 会话」，抢占会把这些键从其它播放器
//            手里永久拿走，也拿不到音量浮层那张卡。SMTC 一次解决「媒体键 + 浮层」。
//   macOS    Now Playing（MPNowPlayingInfoCenter）负责浮层与锁屏显示，
//            MPRemoteCommandCenter 接管键盘媒体键与 AirPods 手势。
//   Linux    MPRIS2（D-Bus 服务 org.mpris.MediaPlayer2.palune），KDE/GNOME 的媒体
//            面板、锁屏部件、蓝牙耳机按键、playerctl 都通过它控制播放。
//
// 语义在三平台保持一致：title 为空=没有在播（浮层清空）、关掉开关=交出媒体键与控制权
// （不假装还可以控制）。
//
// 线程模型：系统回调不保证落在 GUI 线程，平台后端一律经
// QMetaObject::invokeMethod(..., Qt::QueuedConnection) 转回本对象所在线程再发信号。
class SystemMediaControls : public QObject
{
    Q_OBJECT
public:
    enum class State { Stopped, Playing, Paused };

    explicit SystemMediaControls(QObject *parent = nullptr);
    ~SystemMediaControls() override;

    // 当前平台是否有实现（Windows / macOS / Linux 均有；Linux 还要求 session bus 可用）。
    static bool available();

    // 后端名：win-smtc | mac-nowplaying | linux-mpris | none。探针报告用它区分平台。
    static QString backendName();

    // 绑定主窗（Windows 是顶层窗口句柄；macOS/Linux 不用句柄，传 0 即可）。
    bool attach(quintptr hwnd);
    void detach();
    bool attached() const { return m_attached; }

    // 设置里关掉「系统媒体控制」时出版面：Windows 走 IsEnabled(false)，macOS 清空
    // Now Playing 并禁用远程命令，Linux 注销 D-Bus 服务。之后媒体键由别的播放器接管。
    void setEnabled(bool on);
    bool isEnabled() const { return m_enabled; }

    // 标题与副标题（剧集名/文件名）。空标题表示没有在播，浮层清空。
    void setMetadata(const QString &title, const QString &subtitle);
    void setState(State state);
    void setTimeline(double positionSec, double durationSec);
    // 没有上一集/下一集时把对应按钮置灰，而不是点了没反应。
    void setCapabilities(bool canNext, bool canPrev);
    // 0..1。只有 MPRIS 有 Volume 属性，其它平台忽略（但值会记住，切到 Linux 时可用）。
    void setVolume(double volume01);

    // 读回。默认读本进程写出去的值与系统属性；systemSide（旧参数名 shellSession）为
    // true 时改读系统侧视角：
    //   Windows  GlobalSystemMediaTransportControlsSessionManager 眼里的本进程会话
    //   macOS    MPNowPlayingInfoCenter.nowPlayingInfo（系统持有的那一份）
    //   Linux    经第二条 D-Bus 连接去问自己的服务（真的过一遍总线）
    // 探针就靠这一路求证「系统真的收到了」。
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
        QString source; // self | shell | system | bus
        QString error;  // 空表示正常
    };
    Readback readback(bool systemSide = false, int timeoutMs = 3000) const;

    // 探针用：走与系统按钮完全相同的内部路径，不必真的按键。
    // 注意这只能证明「按钮 → 动作」这段通，OS 投递那一段仍需真人按硬件键。
    void pressForTest(const QString &button); // play|pause|stop|next|previous|playPause
    void requestSeekForTest(double seconds);

    // 探针用：从系统通道真的发一次按键（Linux：过 D-Bus）。Windows/macOS 没有可注入
    // 的通道，返回 false——这两个平台的「OS 投递」只能由真人按键覆盖。
    bool dispatchSystemButton(const QString &button);

    // 上一次 dispatchSystemButton 的失败原因（空表示成功）。探针把它写进报告，
    // 免得 CI 上只看到 dispatched=false，却看不出是方法名、接口还是总线的问题。
    QString lastDispatchError() const;

    // 后端自述的系统侧导出情况（Linux：adaptor 的 classinfo + 总线上真实接口列表）。
    // 只在探针里写进报告，正常运行时没人读。
    QString diagnostics() const;

signals:
    void playPauseRequested();
    void playRequested();
    void pauseRequested();
    void stopRequested();
    void nextRequested();
    void previousRequested();
    void seekRequested(double seconds);
    // Linux MPRIS 的 OpenUri / macOS 无此来源；AppController 用它打开文件。
    void openUriRequested(const QString &uri);
    // MPRIS 面板拖音量条。
    void volumeRequested(double volume01);

private:
    void handleButton(const QString &button);
    void pushAll();

    SmcBackend *d = nullptr;
    QString m_title;
    QString m_subtitle;
    State m_state = State::Stopped;
    double m_position = 0.0;
    double m_duration = 0.0;
    bool m_canNext = false;
    bool m_canPrev = false;
    double m_volume = 1.0;
    bool m_attached = false;
    bool m_enabled = true;
};

} // namespace palune