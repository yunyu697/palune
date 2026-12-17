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

// 窗口有多少比例的面积落在可用区里（0..1）。
// 恢复上次几何时用它判「这份几何还能不能用」：只判 intersects() 会把
// 「只剩几十像素搭在屏幕上」也当成可用，窗口恢复出来就是半截在屏幕外。
inline double visibleAreaRatio(const QRect &rect, const QRect &available)
{
    if (rect.isEmpty() || !available.isValid())
        return 0.0;
    const QRect overlap = rect.intersected(available);
    if (overlap.isEmpty())
        return 0.0;
    const double area = static_cast<double>(rect.width()) * rect.height();
    return (static_cast<double>(overlap.width()) * overlap.height()) / area;
}

// 把窗口收进可用区：先截尺寸（不能比可用区大），再挪位置（四边都不许越界）。
// 小屏 / 高缩放 / 换屏这三种情况下，上次保存的几何可能比当前屏幕还大，
// 只 move 不 resize 会让右边和下边永远露在屏幕外（设置窗 1020×660 掉到 640×480
// 的会话里就是这样，用户看到的「显示不对」有一半是这条）。
inline QRect clampRectInto(QRect rect, const QRect &available)
{
    if (!available.isValid() || rect.isEmpty())
        return rect;
    if (rect.width() > available.width())
        rect.setWidth(available.width());
    if (rect.height() > available.height())
        rect.setHeight(available.height());
    if (rect.left() < available.left())
        rect.moveLeft(available.left());
    if (rect.top() < available.top())
        rect.moveTop(available.top());
    if (rect.right() > available.right())
        rect.moveRight(available.right());
    if (rect.bottom() > available.bottom())
        rect.moveBottom(available.bottom());
    return rect;
}

} // namespace palune
