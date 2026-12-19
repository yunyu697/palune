// macOS 后端：Now Playing（显示）+ MPRemoteCommandCenter（控制）。
//
// 为什么是这两样：macOS 上「媒体键归谁」由系统的 Now Playing 决定——谁把
// nowPlayingInfo 写进去、并接管 remote command，音量浮层、控制中心、锁屏、
// AirPods 的按键就投给谁。用全局热键（CGEventTap / RegisterEventHotKey）抢键
// 既需要辅助功能授权，也拿不到那张系统卡片，还会把别的播放器顶掉。
//
// 与 SMTC 的语义对齐：
//   title 为空        → nowPlayingInfo = nil + playbackState = Stopped（浮层消失）
//   设置里关掉开关     → 同上，并把所有 remote command 禁用（媒体键交还系统）
//   没有上一集/下一集   → 对应 command 禁用（浮层里置灰，而不是点了没反应）

#include "SystemMediaControls_p.h"

#ifdef __APPLE__

#import <Foundation/Foundation.h>
#import <MediaPlayer/MediaPlayer.h>

namespace palune {
namespace {

// 系统版本地板：MPNowPlayingInfoCenter/MPRemoteCommandCenter 在 macOS 10.12.2 起
// 才有 playbackState 与 command 中心；更老的系统上我们直接报不可用。
bool nowPlayingSupported()
{
    if (@available(macOS 10.12.2, *))
        return true;
    return false;
}

QString nsToQString(NSString *value)
{
    if (value == nil)
        return QString();
    return QString::fromNSString(value);
}

NSString *qStringToNs(const QString &value)
{
    return value.toNSString();
}

QString statusForState(SystemMediaControls::State state)
{
    switch (state) {
    case SystemMediaControls::State::Playing:
        return QStringLiteral("playing");
    case SystemMediaControls::State::Paused:
        return QStringLiteral("paused");
    default:
        return QStringLiteral("stopped");
    }
}

} // namespace

class SmcMacBackend : public SmcBackend
{
public:
    SmcMacBackend()
    {
        if (!nowPlayingSupported())
            return;
        if (@available(macOS 10.12.2, *)) {
            tokens = [[NSMutableArray alloc] init];
            this->registerCommands();
        }
    }

    ~SmcMacBackend() override
    {
        // 顺序要紧：先撤 handler 再清 nowPlayingInfo，否则撤的过程中系统还可能回调。
        if (@available(macOS 10.12.2, *)) {
            MPRemoteCommandCenter *center = [MPRemoteCommandCenter sharedCommandCenter];
            // removeTarget:nil 一次撤掉该 command 上的全部 handler（我们每个只挂了一个）。
            [center.playCommand removeTarget:nil];
            [center.pauseCommand removeTarget:nil];
            [center.togglePlayPauseCommand removeTarget:nil];
            [center.stopCommand removeTarget:nil];
            [center.nextTrackCommand removeTarget:nil];
            [center.previousTrackCommand removeTarget:nil];
            [center.changePlaybackPositionCommand removeTarget:nil];
            [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = nil;
            [tokens release];
            tokens = nil;
        }
    }

    QString name() const override { return QStringLiteral("mac-nowplaying"); }

    bool attach(quintptr) override
    {
        if (!nowPlayingSupported()) {
            error = QStringLiteral("系统版本过低（需要 macOS 10.12.2 及以上）");
            return false;
        }
        error.clear();
        attached = true;
        return true;
    }

    void detach() override
    {
        if (!attached)
            return;
        if (@available(macOS 10.12.2, *)) {
            [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = nil;
            [MPNowPlayingInfoCenter defaultCenter].playbackState = MPNowPlayingPlaybackStateStopped;
            setCommandsEnabled(false, false, false, false);
        }
        attached = false;
    }

    void setEnabled(bool on) override
    {
        enabled = on;
        if (!on) {
            if (@available(macOS 10.12.2, *)) {
                [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo = nil;
                [MPNowPlayingInfoCenter defaultCenter].playbackState = MPNowPlayingPlaybackStateStopped;
                setCommandsEnabled(false, false, false, false);
            }
        }
    }

    void apply(const SmcSnapshot &snapshot) override
    {
        last = snapshot;
        if (!nowPlayingSupported() || !attached)
            return;
        if (@available(macOS 10.12.2, *)) {
            MPNowPlayingInfoCenter *center = [MPNowPlayingInfoCenter defaultCenter];
            const bool hasMedia = !snapshot.title.isEmpty();
            if (!enabled || !hasMedia) {
                center.nowPlayingInfo = nil;
                center.playbackState = MPNowPlayingPlaybackStateStopped;
                setCommandsEnabled(false, false, false, false);
                return;
            }

            NSMutableDictionary *info = [NSMutableDictionary dictionary];
            [info setObject:qStringToNs(snapshot.title) forKey:MPMediaItemPropertyTitle];
            if (!snapshot.subtitle.isEmpty())
                [info setObject:qStringToNs(snapshot.subtitle) forKey:MPMediaItemPropertyArtist];
            if (snapshot.duration > 0.0)
                [info setObject:@(snapshot.duration) forKey:MPMediaItemPropertyPlaybackDuration];
            [info setObject:@(snapshot.position) forKey:MPNowPlayingInfoPropertyElapsedPlaybackTime];
            const bool playing = snapshot.state == SystemMediaControls::State::Playing;
            [info setObject:@(playing ? 1.0 : 0.0) forKey:MPNowPlayingInfoPropertyPlaybackRate];
            [info setObject:@(MPNowPlayingInfoMediaTypeVideo)
                       forKey:MPNowPlayingInfoPropertyMediaType];
            center.nowPlayingInfo = info;
            center.playbackState = playing ? MPNowPlayingPlaybackStatePlaying
                                           : MPNowPlayingPlaybackStatePaused;
            setCommandsEnabled(true, snapshot.canNext, snapshot.canPrev, snapshot.duration > 0.0);
        }
    }

    QString lastError() const override { return error; }

    bool dispatchSystemButton(const QString &) override
    {
        // macOS 没有「从进程内投递一次媒体键」的正规通道：真按键只能由人或系统浮层
        // 触发，探针只能验到内部路径。合成 CGEvent 需要辅助功能授权，CI 上拿不到。
        return false;
    }

    SystemMediaControls::Readback readback(bool systemSide, int timeoutMs) const override
    {
        Q_UNUSED(timeoutMs)
        SystemMediaControls::Readback rb;
        if (systemSide) {
            // 系统侧视角：MPNowPlayingInfoCenter 里那一份就是浮层/控制中心在读的副本。
            rb.source = QStringLiteral("system");
            if (@available(macOS 10.12.2, *)) {
                MPNowPlayingInfoCenter *center = [MPNowPlayingInfoCenter defaultCenter];
                NSDictionary *info = center.nowPlayingInfo;
                rb.playbackStatus = statusForState(last.state);
                rb.canPlay = [MPRemoteCommandCenter sharedCommandCenter].playCommand.isEnabled;
                rb.canPause = [MPRemoteCommandCenter sharedCommandCenter].pauseCommand.isEnabled;
                rb.canStop = [MPRemoteCommandCenter sharedCommandCenter].stopCommand.isEnabled;
                rb.canNext = [MPRemoteCommandCenter sharedCommandCenter].nextTrackCommand.isEnabled;
                rb.canPrev = [MPRemoteCommandCenter sharedCommandCenter].previousTrackCommand.isEnabled;
                if (info == nil) {
                    rb.playbackStatus = QStringLiteral("stopped");
                    rb.error = QStringLiteral("系统侧没有 Now Playing 条目（未在播或已关闭）");
                    return rb;
                }
                rb.title = nsToQString([info objectForKey:MPMediaItemPropertyTitle]);
                rb.subtitle = nsToQString([info objectForKey:MPMediaItemPropertyArtist]);
                NSNumber *duration = [info objectForKey:MPMediaItemPropertyPlaybackDuration];
                NSNumber *elapsed = [info objectForKey:MPNowPlayingInfoPropertyElapsedPlaybackTime];
                rb.durationSec = duration != nil ? duration.doubleValue : 0.0;
                rb.positionSec = elapsed != nil ? elapsed.doubleValue : 0.0;
                MPNowPlayingPlaybackState state = center.playbackState;
                if (state == MPNowPlayingPlaybackStatePlaying)
                    rb.playbackStatus = QStringLiteral("playing");
                else if (state == MPNowPlayingPlaybackStatePaused)
                    rb.playbackStatus = QStringLiteral("paused");
                else if (state == MPNowPlayingPlaybackStateStopped)
                    rb.playbackStatus = QStringLiteral("stopped");
                return rb;
            }
            rb.error = QStringLiteral("系统版本过低（需要 macOS 10.12.2 及以上）");
            return rb;
        }

        rb.source = QStringLiteral("self");
        rb.enabled = enabled;
        rb.playbackStatus = statusForState(last.state);
        rb.canPlay = last.enabled && !last.title.isEmpty();
        rb.canPause = rb.canPlay;
        rb.canStop = rb.canPlay;
        rb.canNext = last.enabled && last.canNext;
        rb.canPrev = last.enabled && last.canPrev;
        rb.positionSec = last.position;
        rb.durationSec = last.duration;
        if (@available(macOS 10.12.2, *)) {
            NSDictionary *info = [MPNowPlayingInfoCenter defaultCenter].nowPlayingInfo;
            if (info != nil)
                rb.title = nsToQString([info objectForKey:MPMediaItemPropertyTitle]);
        }
        return rb;
    }

private:
    // 把每个 command 都接到同一个 lambda 上：handler 只负责把「哪个键」丢回 GUI 线程，
    // 具体动作仍由 facade 发信号、AppController 走既有动作路径，不另开一条播放路径。
    void registerCommands()
    {
        MPRemoteCommandCenter *center = [MPRemoteCommandCenter sharedCommandCenter];

        auto hook = [this](MPRemoteCommand *command, const QString &button) {
            // 按值拷一份再进 block：block 会被复制到堆上，捕获引用会指到已销毁的
            // 临时对象（DT-1103 那类「按键点了没反应/随机崩」就是这么来的）。
            const QString name = button;
            id token = [command addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *event) {
                Q_UNUSED(event)
                SmcMacBackend *self = this;
                dispatch_async(dispatch_get_main_queue(), ^{
                    if (self->onButton)
                        self->onButton(name);
                });
                return MPRemoteCommandHandlerStatusSuccess;
            }];
            if (token != nil)
                [tokens addObject:token];
        };

        hook(center.playCommand, QStringLiteral("play"));
        hook(center.pauseCommand, QStringLiteral("pause"));
        hook(center.togglePlayPauseCommand, QStringLiteral("playPause"));
        hook(center.stopCommand, QStringLiteral("stop"));
        hook(center.nextTrackCommand, QStringLiteral("next"));
        hook(center.previousTrackCommand, QStringLiteral("previous"));

        // 浮层拖进度条：系统给的是绝对秒数。
        id seekToken = [center.changePlaybackPositionCommand
            addTargetWithHandler:^MPRemoteCommandHandlerStatus(MPRemoteCommandEvent *event) {
                if (![event isKindOfClass:[MPChangePlaybackPositionCommandEvent class]])
                    return MPRemoteCommandHandlerStatusCommandFailed;
                const double seconds =
                    ((MPChangePlaybackPositionCommandEvent *)event).positionTime;
                SmcMacBackend *self = this;
                dispatch_async(dispatch_get_main_queue(), ^{
                    if (self->onSeek)
                        self->onSeek(seconds);
                });
                return MPRemoteCommandHandlerStatusSuccess;
            }];
        if (seekToken != nil)
            [tokens addObject:seekToken];
    }

    void setCommandsEnabled(bool live, bool canNext, bool canPrev, bool canSeek)
    {
        MPRemoteCommandCenter *center = [MPRemoteCommandCenter sharedCommandCenter];
        center.playCommand.enabled = live;
        center.pauseCommand.enabled = live;
        center.togglePlayPauseCommand.enabled = live;
        center.stopCommand.enabled = live;
        center.nextTrackCommand.enabled = canNext;
        center.previousTrackCommand.enabled = canPrev;
        center.changePlaybackPositionCommand.enabled = canSeek;
    }

    NSMutableArray *tokens = nil;
    bool attached = false;
    bool enabled = true;
    SmcSnapshot last;
    QString error;
};

bool smcBackendAvailable()
{
    return nowPlayingSupported();
}

SmcBackend *createSmcBackend()
{
    if (!nowPlayingSupported())
        return nullptr;
    return new SmcMacBackend;
}

} // namespace palune

#endif // __APPLE__