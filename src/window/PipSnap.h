#pragma once

#include <QRect>

namespace Palune::PipSnap {

// 迷你窗（PiP）贴角吸附的阈值。
// 与迷你窗默认落位的 24px 边距同一口径：用户手动把窗摆到离边 24px 的位置，
// 应该和程序摆出来的默认位置一样算「贴边」——两套数字会让同一个动作有时吸有时不吸。
inline constexpr int kThreshold = 24;

// 拖动停手后调用：外缘距屏幕可用区边缘 ≤ threshold 就贴上去，横竖各自独立判定，
// 所以「只贴左边、不贴上下」这种半贴是正常结果。窗口本身尺寸永不改变：
// 迷你窗是一块按 16:9 算好的画面，吸附顺手改宽高就成了另一档布局。
//
// 窗口比可用区还大时直接原样返回：贴上去只会让更糟的一边露在屏幕外，
// 而这一步的正确处理（夹回可用区）在进迷你态时已经做过了。
inline QRect snap(const QRect &rect, const QRect &available, int threshold = kThreshold)
{
    if (rect.isEmpty() || available.isEmpty())
        return rect;
    if (rect.width() > available.width() || rect.height() > available.height())
        return rect;

    QRect r = rect;
    const int dxLeft = r.left() - available.left();
    const int dxRight = available.right() - r.right();
    if (dxLeft <= threshold && dxLeft <= dxRight)
        r.moveLeft(available.left());
    else if (dxRight <= threshold)
        r.moveRight(available.right());

    const int dyTop = r.top() - available.top();
    const int dyBottom = available.bottom() - r.bottom();
    if (dyTop <= threshold && dyTop <= dyBottom)
        r.moveTop(available.top());
    else if (dyBottom <= threshold)
        r.moveBottom(available.bottom());

    return r;
}

// 拖动去抖：系统拖动（startSystemMove）期间窗口位置由 Windows 改，Qt 只在每一步收到
// x/yChanged，没有「松手」事件可挂。停手 220ms 没有新位置就认定拖完了——
// 比这短会在拖动中途把窗吸走（手感像卡住），比这长用户已经去点别的地方了。
inline constexpr int kSettleMs = 220;

} // namespace Palune::PipSnap