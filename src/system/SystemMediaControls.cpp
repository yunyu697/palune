#include "SystemMediaControls.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QMetaObject>
#include <QThread>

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

#include <chrono>
#include <string>
#endif

namespace palune {
namespace {

#ifdef _WIN32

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

MediaPlaybackStatus toStatus(int state)
{
    switch (state) {
    case 1:
        return MediaPlaybackStatus::Playing;
    case 2:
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

#endif // _WIN32

} // namespace

struct SystemMediaControls::Impl
{
#ifdef _WIN32
    SystemMediaTransportControls smtc{ nullptr };
    winrt::event_token buttonToken{};
    winrt::event_token seekToken{};
    bool hasButtonToken = false;
    bool hasSeekToken = false;
#endif
    QString title;
    QString subtitle;
    State state = State::Stopped;
    double position = 0.0;
    double duration = 0.0;
    bool canNext = false;
    bool canPrev = false;
    QString lastError;
};

SystemMediaControls::SystemMediaControls(QObject *parent)
    : QObject(parent)
    , d(new Impl)
{
}

SystemMediaControls::~SystemMediaControls()
{
#ifdef _WIN32
    // 必须先撤回调再放对象：事件 lambda 捕获了 this，对象销毁后系统再回调就是野指针。
    if (d && d->smtc) {
        try {
            if (d->hasButtonToken)
                d->smtc.ButtonPressed(d->buttonToken);
            if (d->hasSeekToken)
                d->smtc.PlaybackPositionChangeRequested(d->seekToken);
            d->smtc.IsEnabled(false);
        } catch (...) {
        }
    }
#endif
    delete d;
    d = nullptr;
}

bool SystemMediaControls::available()
{
#ifdef _WIN32
    return true;
#else
    return false;
#endif
}

bool SystemMediaControls::attach(quintptr hwnd)
{
#ifdef _WIN32
    if (hwnd == 0) {
        d->lastError = QStringLiteral("窗口句柄为空");
        return false;
    }
    // Qt 在 Windows 上已经做过 COM 初始化（拖放/剪贴板需要 STA）。这里保持同一套
    // 套间即可；init_apartment 在「已经是另一种套间」时不会推翻现有设置。
    try {
        winrt::init_apartment(winrt::apartment_type::single_threaded);
    } catch (...) {
    }
    try {
        if (!d->smtc) {
            winrt::hstring className{ L"Windows.Media.SystemMediaTransportControls" };
            winrt::com_ptr<ISystemMediaTransportControlsInterop> interop;
            winrt::check_hresult(::RoGetActivationFactory(
                reinterpret_cast<HSTRING>(winrt::get_abi(className)),
                __uuidof(ISystemMediaTransportControlsInterop), interop.put_void()));
            ISmtcAbi *raw = nullptr;
            winrt::check_hresult(interop->GetForWindow(
                reinterpret_cast<HWND>(hwnd), kSmtcIid, reinterpret_cast<void **>(&raw)));
            d->smtc = SystemMediaTransportControls{ raw, winrt::take_ownership_from_abi };

            d->buttonToken = d->smtc.ButtonPressed(
                [this](SystemMediaTransportControls const &,
                       SystemMediaTransportControlsButtonPressedEventArgs const &args) {
                    QString name;
                    switch (args.Button()) {
                    case SystemMediaTransportControlsButton::Play:
                        name = QStringLiteral("play");
                        break;
                    case SystemMediaTransportControlsButton::Pause:
                        name = QStringLiteral("pause");
                        break;
                    case SystemMediaTransportControlsButton::Stop:
                        name = QStringLiteral("stop");
                        break;
                    case SystemMediaTransportControlsButton::Next:
                        name = QStringLiteral("next");
                        break;
                    case SystemMediaTransportControlsButton::Previous:
                        name = QStringLiteral("previous");
                        break;
                    default:
                        break;
                    }
                    if (name.isEmpty())
                        return;
                    QMetaObject::invokeMethod(
                        this, [this, name]() { handleButton(name); }, Qt::QueuedConnection);
                });
            d->hasButtonToken = true;

            d->seekToken = d->smtc.PlaybackPositionChangeRequested(
                [this](SystemMediaTransportControls const &,
                       PlaybackPositionChangeRequestedEventArgs const &args) {
                    const double seconds = fromTimeSpan(args.RequestedPlaybackPosition());
                    QMetaObject::invokeMethod(
                        this, [this, seconds]() { emit seekRequested(seconds); }, Qt::QueuedConnection);
                });
            d->hasSeekToken = true;
        }

        // IsEnabled 要在拿到会话后立刻写：反过来的话系统会先弹一次浮层再撤掉。
        d->smtc.IsEnabled(m_enabled);
        m_attached = true;
        d->lastError.clear();
        pushStatus();
        pushMetadata();
        pushTimeline();
        return true;
    } catch (winrt::hresult_error const &e) {
        d->lastError = QStringLiteral("SMTC 初始化失败：0x%1 %2")
                           .arg(static_cast<quint32>(e.code()), 8, 16, QLatin1Char('0'))
                           .arg(fromHString(e.message()));
        m_attached = false;
        return false;
    } catch (...) {
        d->lastError = QStringLiteral("SMTC 初始化失败：未知异常");
        m_attached = false;
        return false;
    }
#else
    Q_UNUSED(hwnd)
    d->lastError = QStringLiteral("当前平台不支持系统媒体控制");
    return false;
#endif
}

void SystemMediaControls::detach()
{
#ifdef _WIN32
    if (d->smtc) {
        try {
            d->smtc.IsEnabled(false);
        } catch (...) {
        }
    }
#endif
    m_attached = false;
}

void SystemMediaControls::setEnabled(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
#ifdef _WIN32
    if (d->smtc) {
        try {
            d->smtc.IsEnabled(on);
        } catch (winrt::hresult_error const &e) {
            d->lastError = fromHString(e.message());
        } catch (...) {
        }
    }
#endif
}

void SystemMediaControls::setMetadata(const QString &title, const QString &subtitle)
{
    if (title == d->title && subtitle == d->subtitle)
        return;
    d->title = title;
    d->subtitle = subtitle;
    pushMetadata();
    pushStatus();
}

void SystemMediaControls::setState(State state)
{
    if (state == d->state)
        return;
    d->state = state;
    pushStatus();
}

void SystemMediaControls::setTimeline(double positionSec, double durationSec)
{
    d->position = positionSec > 0.0 ? positionSec : 0.0;
    d->duration = durationSec > 0.0 ? durationSec : 0.0;
    pushTimeline();
}

void SystemMediaControls::setCapabilities(bool canNext, bool canPrev)
{
    if (canNext == d->canNext && canPrev == d->canPrev)
        return;
    d->canNext = canNext;
    d->canPrev = canPrev;
    pushStatus();
}

void SystemMediaControls::pushStatus()
{
#ifdef _WIN32
    if (!d->smtc)
        return;
    try {
        const bool hasMedia = !d->title.isEmpty();
        const bool live = m_enabled && hasMedia;
        d->smtc.IsPlayEnabled(live);
        d->smtc.IsPauseEnabled(live);
        d->smtc.IsStopEnabled(live);
        d->smtc.IsNextEnabled(m_enabled && d->canNext);
        d->smtc.IsPreviousEnabled(m_enabled && d->canPrev);
        d->smtc.PlaybackStatus(hasMedia ? toStatus(static_cast<int>(d->state))
                                        : MediaPlaybackStatus::Closed);
    } catch (winrt::hresult_error const &e) {
        d->lastError = fromHString(e.message());
    } catch (...) {
    }
#endif
}

void SystemMediaControls::pushMetadata()
{
#ifdef _WIN32
    if (!d->smtc)
        return;
    try {
        SystemMediaTransportControlsDisplayUpdater updater = d->smtc.DisplayUpdater();
        if (d->title.isEmpty()) {
            updater.ClearAll();
            return;
        }
        updater.Type(MediaPlaybackType::Video);
        auto video = updater.VideoProperties();
        video.Title(winrt::hstring(d->title.toStdWString()));
        video.Subtitle(winrt::hstring(d->subtitle.toStdWString()));
        updater.Update();
    } catch (winrt::hresult_error const &e) {
        d->lastError = fromHString(e.message());
    } catch (...) {
    }
#endif
}

void SystemMediaControls::pushTimeline()
{
#ifdef _WIN32
    if (!d->smtc || d->title.isEmpty() || d->duration <= 0.0)
        return;
    try {
        SystemMediaTransportControlsTimelineProperties timeline;
        timeline.StartTime(toTimeSpan(0.0));
        timeline.MinSeekTime(toTimeSpan(0.0));
        timeline.MaxSeekTime(toTimeSpan(d->duration));
        timeline.EndTime(toTimeSpan(d->duration));
        timeline.Position(toTimeSpan(d->position));
        d->smtc.UpdateTimelineProperties(timeline);
    } catch (winrt::hresult_error const &e) {
        d->lastError = fromHString(e.message());
    } catch (...) {
    }
#endif
}

void SystemMediaControls::handleButton(const QString &button)
{
    if (!m_enabled)
        return;
    if (button == QLatin1String("playPause"))
        emit playPauseRequested();
    else if (button == QLatin1String("play"))
        emit playRequested();
    else if (button == QLatin1String("pause"))
        emit pauseRequested();
    else if (button == QLatin1String("stop"))
        emit stopRequested();
    else if (button == QLatin1String("next"))
        emit nextRequested();
    else if (button == QLatin1String("previous"))
        emit previousRequested();
}

void SystemMediaControls::pressForTest(const QString &button)
{
    handleButton(button);
}

void SystemMediaControls::requestSeekForTest(double seconds)
{
    if (!m_enabled)
        return;
    emit seekRequested(seconds);
}

SystemMediaControls::Readback SystemMediaControls::readback(bool shellSession, int timeoutMs) const
{
    Readback rb;
    rb.available = available();
    rb.attached = m_attached;
    rb.enabled = m_enabled;
    rb.source = QStringLiteral("self");
    if (!m_attached) {
        rb.error = d->lastError.isEmpty() ? QStringLiteral("未绑定窗口") : d->lastError;
        return rb;
    }

#ifdef _WIN32
    if (shellSession) {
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
                if (fromHString(candidate.SourceAppUserModelId()).compare(
                        QStringLiteral("app.palune.player"), Qt::CaseInsensitive)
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
        rb.enabled = d->smtc.IsEnabled();
        rb.playbackStatus = statusName(d->smtc.PlaybackStatus());
        rb.canPlay = d->smtc.IsPlayEnabled();
        rb.canPause = d->smtc.IsPauseEnabled();
        rb.canStop = d->smtc.IsStopEnabled();
        rb.canNext = d->smtc.IsNextEnabled();
        rb.canPrev = d->smtc.IsPreviousEnabled();
        auto updater = d->smtc.DisplayUpdater();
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
        rb.positionSec = d->position;
        rb.durationSec = d->duration;
    } catch (winrt::hresult_error const &e) {
        rb.error = fromHString(e.message());
    } catch (...) {
        rb.error = QStringLiteral("读取 SMTC 状态时发生未知异常");
    }
#else
    Q_UNUSED(shellSession)
    Q_UNUSED(timeoutMs)
    rb.error = QStringLiteral("当前平台不支持系统媒体控制");
#endif
    return rb;
}

} // namespace palune