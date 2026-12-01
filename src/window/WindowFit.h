#pragma once

#include <QRect>
#include <QtGlobal>

namespace palune {

// 「贴合视频比例」的目标窗口高度（逻辑像素）。
// 规则：宽度保持不变，按视频显示宽高比（videoW:videoH，通常取 mpv 的
// video-params/dw,dh）算高度；结果夹在可用区域内，避免越出屏幕底部、
// 也避免连续打开不同比例文件时把窗口越调越大。
//
// - available：当前显示器可用区域（逻辑像素）；
// - top：窗口当前顶边 y（保持不变，只调高度）。
// 返回 0 表示参数无效（调用方应跳过本次调整）。
inline int fitWindowHeight(int width, int videoW, int videoH, const QRect &available, int top)
{
    if (width <= 0 || videoW <= 0 || videoH <= 0 || !available.isValid())
        return 0;

    int h = qRound(static_cast<double>(width) * static_cast<double>(videoH)
                   / static_cast<double>(videoW));

    // 最小高度兜底，避免极端竖屏比例压成一条缝。
    const int minH = 200;
    if (h < minH)
        h = minH;
    // 不能比可用区域还高。
    if (h > available.height())
        h = available.height();
    // 顶边不动时，不能让底边越出可用区域。
    const int maxByBottom = available.bottom() - top + 1;
    if (maxByBottom < minH)
        return minH;
    if (h > maxByBottom)
        h = maxByBottom;
    return h;
}

} // namespace palune
