// Windows 后端：SMTC（SystemMediaTransportControls）。
//
// 从 1.3.0 的单文件实现搬过来，逻辑不变，只是收进 SmcBackend 这一个类里，
// 让 macOS/Linux 可以各自一份 TU 而不互相 #ifdef。

#include "SystemMediaControls_p.h"

#ifdef _WIN32

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

#include <roapi.h>
#include <systemmediatransportcontrolsinterop.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Control.h>
#include <winrt/Windows.Media.h>

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMetaObject>
#include <QThread>

#include <chrono>
#include <string>

namespace palune {
namespace {

using winrt::Windows::Media::MediaPlaybackStatus;
using winrt::Windows::Media::MediaPlaybackType;
using winrt::Windows::Media::PlaybackPositionChangeRequestedEventArgs;
using winrt::Windows::Media::SystemMediaTransportControls;
using winrt::Windows::Media::SystemMediaTransportControlsButton;
using winrt::Windows::Media::SystemMediaTransportControlsButtonPressedEventArgs;
using winrt::Windows::Media::SystemMediaTransportControlsDisplayUpdater;
using winrt::Windows::Media::SystemMediaTransportControlsTimelineProperties;

// SMTC 默认接口的 IID。C++/WinRT 把 ISystemMediaTransportControls 投影成前向声明，
// 不带 __declspec(uuid)，__uuidof 在这个 TU 里会报 C2787；这里直接写 SDK 的登记值。
// 出处：Include\<SDK>\winrt\windows.media.h 里 ISystemMediaTransportControls 的 MIDL_INTERFACE。
const GUID kSmtcIid{
    0x99fa3ff4, 0x1742, 0x42a6, { 0x90, 0x2e, 0x08, 0x7d, 0x41, 0xf9, 0x65, 0xec }
};
using ISmtcAbi = winrt::Windows::Media::ISystemMediaTransportControls;

// 秒 → WinRT TimeSpan（100ns 为单位）。负数一律归零，SMTC 不接受负时间轴。
winrt::Windows::Foundation::TimeSpan toTimeSpan(double seconds)
{
    if (!(seconds > 0.0))
        return winrt::Windows::Foundation::TimeSpan{ 0 };
    const double ticks = seconds * 10'000'000.0;
    if (ticks > 9.2e18)
        return winrt::Windows::Foundation::TimeSpan{ 9223372036854775807LL };
    return winrt::Windows::Foundation::TimeSpan{ static_cast<int64_t>(ticks) };
}

double fromTimeSpan(winrt::Windows::Foundation::TimeSpan const &value)
{
    return static_cast<double>(value.count()) / 10'000'000.0;
}

QString fromHString(const winrt::hstring &value)
{
    if (value.empty())
        return QString();
    return QString::fromWCharArray(value.c_str(), static_cast<int>(value.size()));
}

MediaPlaybackStatus toStatus(SystemMediaControls::State state, bool hasMedia)
{
    if (!hasMedia)
        return MediaPlaybackStatus::Closed;
    switch (state) {
    case SystemMediaControls::State::Playing:
        return MediaPlaybackStatus::Playing;
    case SystemMediaControls::State::Paused:
        return MediaPlaybackStatus::Paused;
    default:
        return MediaPlaybackStatus::Stopped;
    }
}

QString statusName(MediaPlaybackStatus status)
{
    switch (status) {
    case MediaPlaybackStatus::Closed:
        return QStringLiteral("closed");
    case MediaPlaybackStatus::Changing:
        return QStringLiteral("changing");
    case MediaPlaybackStatus::Stopped:
        return QStringLiteral("stopped");
    case MediaPlaybackStatus::Playing:
        return QStringLiteral("playing");
    case MediaPlaybackStatus::Paused:
        return QStringLiteral("paused");
    }
    return QStringLiteral("unknown");
}

QString shellStatusName(winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus status)
{
    using S = winrt::Windows::Media::Control::GlobalSystemMediaTransportControlsSessionPlaybackStatus;
    switch (status) {
    case S::Closed:
        return QStringLiteral("closed");
    case S::Opened:
        return QStringLiteral("opened");
    case S::Changing:
        return QStringLiteral("changing");
    case S::Stopped:
        return QStringLiteral("stopped");
    case S::Playing:
        return QStringLiteral("playing");
    case S::Paused:
        return QStringLiteral("paused");
    }
    return QStringLiteral("unknown");
}

// 同步等一个 WinRT 异步操作：边走 Qt 事件循环边轮询，超时返回 false。
// 不能直接 .get()：完成回调要靠本线程的消息泵投递，阻塞住就自己等自己。
template <typename T>
bool waitForOp(winrt::Windows::Foundation::IAsyncOperation<T> const &op, int timeoutMs)
{
    QElapsedTimer clock;
    clock.start();
    while (op.Status() == winrt::Windows::Foundation::AsyncStatus::Started) {
        if (clock.elapsed() > timeoutMs)
            return false;
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
        QThread::msleep(1);
    }
    return op.Status() == winrt::Windows::Foundation::AsyncStatus::Completed;
}

} // namespace

class SmcWinBackend : public SmcBackend
{
public:
    ~SmcWinBackend() override
    {
        // 必须先撤回调再放对象：事件 lambda 捕获了 this，对象销毁后系统再回调就是野指针。
        if (smtc) {
            try {
                if (hasButtonToken)
                    smtc.ButtonPressed(buttonToken);
                if (hasSeekToken)
                    smtc.PlaybackPositionChangeRequested(seekToken);
                smtc.IsEnabled(false);
            } catch (...) {
            }
        }
    }

    QString name() const override { return QStringLiteral("win-smtc"); }

    bool attach(quintptr hwnd) override
    {
        if (hwnd == 0) {
            error = QStringLiteral("窗口句柄为空");
            return false;
        }
        // Qt 在 Windows 上已经做过 COM 初始化（拖放/剪贴板需要 STA）。这里保持同一套
        // 套间即可；init_apartment 在「已经是另一种套间」时不会推翻现有设置。
        try {
            winrt::init_apartment(winrt::apartment_type::single_threaded);
        } catch (...) {
        }
        try {
            if (!smtc) {
                winrt::hstring className{ L"Windows.Media.SystemMediaTransportControls" };
                winrt::com_ptr<ISystemMediaTransportControlsInterop> interop;
                winrt::check_hresult(::RoGetActivationFactory(
                    reinterpret_cast<HSTRING>(winrt::get_abi(className)),
                    __uuidof(ISystemMediaTransportControlsInterop), interop.put_void()));
                ISmtcAbi *raw = nullptr;
                winrt::check_hresult(interop->GetForWindow(
                    reinterpret_cast<HWND>(hwnd), kSmtcIid, reinterpret_cast<void **>(&raw)));
                smtc = SystemMediaTransportControls{ raw, winrt::take_ownership_from_abi };

                buttonToken = smtc.ButtonPressed(
                    [this](SystemMediaTransportControls const &,
                           SystemMediaTransportControlsButtonPressedEventArgs const &args) {
                        QString button;
                        switch (args.Button()) {
                        case SystemMediaTransportControlsButton::Play:
                            button = QStringLiteral("play");
                            break;
                        case SystemMediaTransportControlsButton::Pause:
                            button = QStringLiteral("pause");
                            break;
                        case SystemMediaTransportControlsButton::Stop:
                            button = QStringLiteral("stop");
                            break;
                        case SystemMediaTransportControlsButton::Next:
                            button = QStringLiteral("next");
                            break;
                        case SystemMediaTransportControlsButton::Previous:
                            button = QStringLiteral("previous");
                            break;
                        default:
                            break;
                        }
                        if (button.isEmpty())
                            return;
                        QMetaObject::invokeMethod(
                            context,
                            [this, button]() {
                                if (onButton)
                                    onButton(button);
                            },
                            Qt::QueuedConnection);
                    });
                hasButtonToken = true;

                seekToken = smtc.PlaybackPositionChangeRequested(
                    [this](SystemMediaTransportControls const &,
                           PlaybackPositionChangeRequestedEventArgs const &args) {
                        const double seconds = fromTimeSpan(args.RequestedPlaybackPosition());
                        QMetaObject::invokeMethod(
                            context,
                            [this, seconds]() {
                                if (onSeek)
                                    onSeek(seconds);
                            },
                            Qt::QueuedConnection);
                    });
                hasSeekToken = true;
            }

            // IsEnabled 要在拿到会话后立刻写：反过来的话系统会先弹一次浮层再撤掉。
            smtc.IsEnabled(enabled);
            error.clear();
            return true;
        } catch (winrt::hresult_error const &e) {
            error = QStringLiteral("SMTC 初始化失败：0x%1 %2")
                        .arg(static_cast<quint32>(e.code()), 8, 16, QLatin1Char('0'))
                        .arg(fromHString(e.message()));
            return false;
        } catch (...) {
            error = QStringLiteral("SMTC 初始化失败：未知异常");
            return false;
        }
    }

    void detach() override
    {
        if (smtc) {
            try {
                smtc.IsEnabled(false);
            } catch (...) {
            }
        }
    }

    void setEnabled(bool on) override
    {
        enabled = on;
        if (smtc) {
            try {
                smtc.IsEnabled(on);
            } catch (winrt::hresult_error const &e) {
                error = fromHString(e.message());
            } catch (...) {
            }
        }
    }

    void apply(const SmcSnapshot &snapshot) override
    {
        last = snapshot;
        if (!smtc)
            return;
        try {
            const bool hasMedia = !snapshot.title.isEmpty();
            const bool live = enabled && hasMedia;
            smtc.IsPlayEnabled(live);
            smtc.IsPauseEnabled(live);
            smtc.IsStopEnabled(live);
            smtc.IsNextEnabled(enabled && snapshot.canNext);
            smtc.IsPreviousEnabled(enabled && snapshot.canPrev);
            smtc.PlaybackStatus(toStatus(snapshot.state, hasMedia));

            SystemMediaTransportControlsDisplayUpdater updater = smtc.DisplayUpdater();
            if (hasMedia) {
                updater.Type(MediaPlaybackType::Video);
                auto video = updater.VideoProperties();
                video.Title(winrt::hstring(snapshot.title.toStdWString()));
                video.Subtitle(winrt::hstring(snapshot.subtitle.toStdWString()));
                updater.Update();
            } else {
                updater.ClearAll();
            }

            if (hasMedia && snapshot.duration > 0.0) {
                SystemMediaTransportControlsTimelineProperties timeline;
                timeline.StartTime(toTimeSpan(0.0));
                timeline.MinSeekTime(toTimeSpan(0.0));
                timeline.MaxSeekTime(toTimeSpan(snapshot.duration));
                timeline.EndTime(toTimeSpan(snapshot.duration));
                timeline.Position(toTimeSpan(snapshot.position));
                smtc.UpdateTimelineProperties(timeline);
            }
        } catch (winrt::hresult_error const &e) {
            error = fromHString(e.message());
        } catch (...) {
        }
    }

    QString lastError() const override { return error; }

    bool dispatchSystemButton(const QString &) override
    {
        // Windows 没有「往自己的 SMTC 会话里塞一次按键」的公开通道：
        // 真按键只能由人按硬件键或系统浮层触发，探针只能验到内部路径。
        return false;
    }

    SystemMediaControls::Readback readback(bool systemSide, int timeoutMs) const override
    {
        SystemMediaControls::Readback rb;
        rb.source = QStringLiteral("self");
        if (!smtc) {
            rb.error = error.isEmpty() ? QStringLiteral("SMTC 会话未建立") : error;
            return rb;
        }

        if (systemSide) {
            // 从 Shell 的视角读本进程会话：这正是音量浮层/锁屏上显示的那一份数据，
            // 比读自己写出去的值更能证明「系统真的收到了」。
            using namespace winrt::Windows::Media::Control;
            rb.source = QStringLiteral("shell");
            try {
                auto request = GlobalSystemMediaTransportControlsSessionManager::RequestAsync();
                if (!waitForOp(request, timeoutMs)) {
                    rb.error = QStringLiteral("取会话管理器超时");
                    return rb;
                }
                auto manager = request.GetResults();
                GlobalSystemMediaTransportControlsSession session{ nullptr };
                for (auto const &candidate : manager.GetSessions()) {
                    if (fromHString(candidate.SourceAppUserModelId())
                            .compare(QStringLiteral("app.palune.player"), Qt::CaseInsensitive)
                        == 0) {
                        session = candidate;
                        break;
                    }
                }
                if (!session) {
                    rb.error = QStringLiteral("Shell 里没有本进程会话");
                    return rb;
                }
                rb.playbackStatus = shellStatusName(session.GetPlaybackInfo().PlaybackStatus());
                auto controls = session.GetPlaybackInfo().Controls();
                rb.canPlay = controls.IsPlayEnabled();
                rb.canPause = controls.IsPauseEnabled();
                rb.canStop = controls.IsStopEnabled();
                rb.canNext = controls.IsNextEnabled();
                rb.canPrev = controls.IsPreviousEnabled();
                auto timeline = session.GetTimelineProperties();
                rb.positionSec = fromTimeSpan(timeline.Position());
                rb.durationSec = fromTimeSpan(timeline.EndTime());

                auto propsRequest = session.TryGetMediaPropertiesAsync();
                if (waitForOp(propsRequest, timeoutMs)) {
                    auto props = propsRequest.GetResults();
                    rb.title = fromHString(props.Title());
                    rb.subtitle = fromHString(props.Subtitle());
                } else {
                    rb.error = QStringLiteral("取媒体属性超时");
                }
                return rb;
            } catch (winrt::hresult_error const &e) {
                rb.error = QStringLiteral("0x%1 %2")
                               .arg(static_cast<quint32>(e.code()), 8, 16, QLatin1Char('0'))
                               .arg(fromHString(e.message()));
                return rb;
            } catch (...) {
                rb.error = QStringLiteral("读取 Shell 会话时发生未知异常");
                return rb;
            }
        }

        try {
            rb.enabled = smtc.IsEnabled();
            rb.playbackStatus = statusName(smtc.PlaybackStatus());
            rb.canPlay = smtc.IsPlayEnabled();
            rb.canPause = smtc.IsPauseEnabled();
            rb.canStop = smtc.IsStopEnabled();
            rb.canNext = smtc.IsNextEnabled();
            rb.canPrev = smtc.IsPreviousEnabled();
            auto updater = smtc.DisplayUpdater();
            const MediaPlaybackType type = updater.Type();
            if (type == MediaPlaybackType::Video) {
                auto video = updater.VideoProperties();
                rb.title = fromHString(video.Title());
                rb.subtitle = fromHString(video.Subtitle());
            } else if (type == MediaPlaybackType::Music) {
                auto music = updater.MusicProperties();
                rb.title = fromHString(music.Title());
                rb.subtitle = fromHString(music.Artist());
            }
            // 还没写过任何元数据时 Type 是 Unknown：此时读 Music/Video 属性会抛
            // 「尚未初始化媒体类型」，那不是故障，别当成错误报出去。
            rb.positionSec = last.position;
            rb.durationSec = last.duration;
        } catch (winrt::hresult_error const &e) {
            rb.error = fromHString(e.message());
        } catch (...) {
            rb.error = QStringLiteral("读取 SMTC 状态时发生未知异常");
        }
        return rb;
    }

private:
    SystemMediaTransportControls smtc{ nullptr };
    winrt::event_token buttonToken{};
    winrt::event_token seekToken{};
    bool hasButtonToken = false;
    bool hasSeekToken = false;
    bool enabled = true;
    SmcSnapshot last;
    QString error;
};

bool smcBackendAvailable()
{
    return true;
}

SmcBackend *createSmcBackend()
{
    return new SmcWinBackend;
}

} // namespace palune

#endif // _WIN32