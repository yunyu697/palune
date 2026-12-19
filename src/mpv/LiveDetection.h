#pragma once

#include <QString>

namespace palune {

// 直播判定（纯函数，便于单测）：
// - 只认网络源：本地文件 duration 为 0 属于「读不出时长 / 文件坏了」，不是直播；
// - seekable=0 是 mpv 的直接结论，优先信它；
// - partially-seekable=1 是直播源带时移窗口的形态（HLS 直播基本都这样：
//   seekable=1，但只能在滑动的窗口里拖），必须当成直播，否则整个 HLS 直播被判成点播；
// - seekable=1 且不是部分可拖 → 点播；
// - durationGrowing：播放中总时长还在往上长，是直播时移窗口（DVR）的形态。
//   HLS 直播实测 seeksable=1 / partially-seekable=0，唯一稳定的信号就是 duration 在长；
// - 还没有任何结论时（-1）退回 duration：拿不到总时长先按直播对待。
inline bool isLiveSource(bool remote, int seekableHint, double durationSeconds,
                         int partiallySeekableHint = -1, bool durationGrowing = false)
{
    if (!remote)
        return false;
    if (durationGrowing)
        return true;
    if (seekableHint == 0)
        return true;
    if (partiallySeekableHint == 1)
        return true;
    if (seekableHint > 0)
        return false;
    return durationSeconds <= 0.0;
}

// 媒体地址是不是网络源（含 palune:// 之外的任意 scheme）。
inline bool isRemoteSource(const QString &path)
{
    return path.contains(QStringLiteral("://"));
}

} // namespace palune