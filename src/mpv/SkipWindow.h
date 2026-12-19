#pragma once

#include <QString>
#include <QtGlobal>

namespace palune {

// 跳片头 / 片尾：只做「手动按一下跳到哪儿」的判定，不自动跳。
// 抽成纯函数的原因与 LiveRetry 相同：把「什么时候不该跳」的四条理由
// （没有时长、时长设为 0、目标点太靠近边界、已经过了目标点）钉在单测里，
// 否则用户按了没反应时，只能靠猜是配置没存、还是判定把它挡掉了。
enum class SkipKind {
    Intro,
    Outro,
};

struct SkipDecision {
    bool ok = false;
    double target = 0.0;
    // 失败原因：unknown-duration | unset | too-short | passed（空串表示成功）。
    QString reason;
};

inline SkipDecision computeSkip(SkipKind kind, double position, double duration, int seconds)
{
    SkipDecision decision;
    // 直播、还没加载完、时长未知：没有「片头/片尾」这回事，跳了就是乱跳。
    if (duration <= 0.0) {
        decision.reason = QStringLiteral("unknown-duration");
        return decision;
    }
    if (seconds <= 0) {
        decision.reason = QStringLiteral("unset");
        return decision;
    }

    const double secondsValue = static_cast<double>(seconds);
    const double target = kind == SkipKind::Intro ? secondsValue : duration - secondsValue;
    decision.target = qBound(0.0, target, duration);

    // 目标点落在片头 0.5s 内或片尾 0.5s 内：跳过去等于「原地不动」或直接结束，
    // 这种配置本身就是错的，让它失败并给出提示，比默默把播放器推到结尾安全。
    if (target <= 0.5 || target >= duration - 0.5) {
        decision.reason = QStringLiteral("too-short");
        return decision;
    }
    // 已经过了目标点（含 1 秒容差）：再按一次不该把人往回拖——片尾尤其明显，
    // 差 1 秒到结尾时把画面拉回去会像「播放器抽了一下」。
    // position > 0 的前提：刚开播（0 秒）按「跳过片头」是正常用法，
    // 片头设成 1 秒时若也算「已过」，这个设置就永远不会生效。
    if (position > 0.0 && position >= target - 1.0) {
        decision.reason = QStringLiteral("passed");
        return decision;
    }

    decision.ok = true;
    return decision;
}

} // namespace palune