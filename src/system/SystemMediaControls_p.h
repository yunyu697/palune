#pragma once

// SystemMediaControls 的平台后端接口（内部头，只给 src/system/*.cpp 用）。
//
// 三个平台各一份实现，语义对齐：
//   Windows  SMTC（SystemMediaTransportControls，绑窗口会话）
//   macOS    Now Playing（MPNowPlayingInfoCenter + MPRemoteCommandCenter）
//   Linux    MPRIS2（D-Bus 服务 org.mpris.MediaPlayer2.palune）
//
// 为什么要这层：facade（SystemMediaControls.cpp）只负责持有状态、发信号、兜错误，
// 平台代码各自一个 TU，实现之间不会互相污染；Windows 侧还要单独一份 .mm/.cpp
// 才能在 macOS 上用 Objective-C++。

#include "SystemMediaControls.h"

#include <functional>

namespace palune {

// 后端快照：把「要写给系统的那一份状态」一次性交出去，后端不反过来读 facade 的
// 私有字段。谁写系统、谁读自己的值，界线清楚。
struct SmcSnapshot
{
    bool enabled = true;
    QString title;
    QString subtitle;
    SystemMediaControls::State state = SystemMediaControls::State::Stopped;
    double position = 0.0;
    double duration = 0.0;
    bool canNext = false;
    bool canPrev = false;
    double volume = 1.0; // 0..1，MPRIS 的 Volume；其它平台忽略
};

// 一个平台的实现。回调用 std::function 而不是 Qt 信号：后端只是 facade 的一段实现，
// 不是对外类型，暴露成信号会让「谁能连」变得含糊。
class SmcBackend
{
public:
    virtual ~SmcBackend() = default;

    // facade 对象本身（QObject）。系统回调要跨线程转回 GUI 线程时用它做 context；
    // 后端自己不是 QObject，不能拿 this 当 invokeMethod 的目标。
    QObject *context = nullptr;

    // 系统侧来的动作，全部回灌给 facade 再发信号，走的是和界面按钮同一条动作路径。
    std::function<void(const QString &)> onButton;  // play|pause|stop|next|previous
    std::function<void(double)> onSeek;             // 绝对秒
    std::function<void(const QString &)> onOpenUri; // file://…（只有 MPRIS 有这条入口）
    std::function<void(double)> onVolume;           // 0..1

    virtual bool attach(quintptr handle) = 0;
    virtual void detach() = 0;
    virtual void setEnabled(bool on) = 0;
    virtual void apply(const SmcSnapshot &snapshot) = 0;
    virtual QString lastError() const = 0;

    // systemSide=true 读系统侧视角（Shell 会话 / nowPlayingInfo / D-Bus 服务），
    // 也就是用户在音量浮层、锁屏、桌面媒体面板上真正看到的那一份数据。
    virtual SystemMediaControls::Readback readback(bool systemSide, int timeoutMs) const = 0;

    // 从系统通道真的发一次按键。Linux 走第二条 D-Bus 连接调自己的方法（真的过一遍
    // 总线），Windows/macOS 没有可注入的通道，返回 false。
    virtual bool dispatchSystemButton(const QString &button) = 0;

    virtual QString name() const = 0;

    // 诊断串：本平台后端眼里「系统侧应该看到什么」。失败时写进报告，
    // 免得只看到一句「总线上的 Metadata 里没有 xesam:title」却不知道是
    // 接口没导出、属性类型错了还是元数据没写。无诊断的平台返回空串。
    virtual QString diagnostics() const { return {}; }
};

// 本平台有没有实现（不建对象，便宜）。Linux 上还要看 session bus 是否连得上。
bool smcBackendAvailable();

// 建一个后端；本平台没有实现时返回 nullptr。
SmcBackend *createSmcBackend();

} // namespace palune