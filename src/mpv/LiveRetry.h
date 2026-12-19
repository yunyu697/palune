#pragma once

namespace palune {

// 直播断流的处置判定（纯函数，便于单测）。
// 之前这段判断直接长在 WindowController 的 endFile 回调里，只有把真机直播拔网线
// 才能验一次，于是「断流提示」长期只有一张没归档的截图。抽出来之后：
// 什么时候重连、第几次放弃、什么情况根本不管，都由单测钉死；窗口侧只管发提示与重开地址。
//
// 规则：
// - 只有「已在直播态 + 网络源 + 非正常结束（非 eof）」才动。本地文件播完、点播出错都不重连；
// - 前两次断开自动重连（attempt 从 1 起），第三次断开给出口，不再空转。
enum class LiveRetryAction {
    None,   // 不管
    Retry,  // 重连，attempt 是这一次的序号（1 或 2）
    GiveUp, // 放弃并给提示
};

struct LiveRetryDecision {
    LiveRetryAction action = LiveRetryAction::None;
    int attempt = 0;
};

inline LiveRetryDecision liveRetryDecision(bool liveSource, bool remoteSource,
                                           bool endedByEof, int attemptsSoFar)
{
    if (!liveSource || !remoteSource || endedByEof)
        return {};
    if (attemptsSoFar >= 2)
        return {LiveRetryAction::GiveUp, attemptsSoFar};
    return {LiveRetryAction::Retry, attemptsSoFar + 1};
}

} // namespace palune