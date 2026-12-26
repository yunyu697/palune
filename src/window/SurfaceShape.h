#pragma once

#include "SystemChrome.h"

#include <QtGlobal>

#if defined(Q_OS_WIN)
#  include <windows.h>
#endif

namespace palune {

// 窗口形状的**唯一声明与唯一落笔点**。
//
// 为什么必须集中：形状可来自两套机制（DWM 的 DWMWCP_ROUND、SetWindowRgn 原生 Region），
// 两套掩码同时生效时半径不同，四角内侧会留一条 1px 透明缝——深色窗口在浅色桌面上
// 就是"四角内侧一圈白边"。而"哪个窗口该用哪套、半径取几"如果各窗口自己判断，
// 开合侧栏、切皮肤、换 DPI 时就必然漂移：窗角跳一下、一边圆一边直、换个窗口又冒白边。
//
// 收敛后调用方只说"我要什么形状"，机制怎么选、要不要先关 DWM、Region 怎么拼，
// 全部只在这里决定。**改窗角只改这一个文件，所有窗口一起变。**
//
// 门禁：全仓除本文件外，不得出现 CreateRoundRectRgn / SetWindowRgn / CombineRgn
// （tools/ci/check_catalog.py 的 C7）。

struct SurfaceShape {
    // 逻辑像素。四角同值时才可能交给 DWM——DWM 只接受"圆/不圆"的偏好档，
    // 不支持逐角半径，做不到「左圆右直」。
    int cornerLogical = 0;
    // 右两角压成直角：画面与队列列是同一条连续表面，交界处留圆角，桌面就从那个角里透出来。
    bool squareRight = false;
};

// 把声明落到窗口上。返回 true 表示 DWM 接管了形状（Region 已清空）。
inline bool applySurfaceShape(qintptr handle, qreal dpr, const SurfaceShape &shape)
{
#if defined(Q_OS_WIN)
    HWND hwnd = reinterpret_cast<HWND>(handle);
    if (!hwnd)
        return false;

    // 情形一：四角同值且非零 —— 交给 DWM。它抗锯齿、随系统缩放，是唯一"好看"的路径。
    if (!shape.squareRight && shape.cornerLogical > 0
        && applySystemChrome(handle, shape.cornerLogical)) {
        SetWindowRgn(hwnd, nullptr, TRUE); // 清掉可能残留的 Region，两套掩码不许同在
        return true;
    }

    // 走到这里只有三种情况：要「左圆右直」、圆角为 0（最大化/全屏）、系统没有 DWM 圆角。
    // 三者都要整窗交给 Region，所以先把 DWM 的圆角关掉。
    // 先用圆角档探一次「DWM 到底管不管形状」——让位态的左角半径要跟它同值。
    const bool dwmCapable =
        applySystemChrome(handle, shape.cornerLogical > 0 ? shape.cornerLogical : 1);
    if (dwmCapable)
        applySystemChrome(handle, 0);

    RECT rc{};
    GetWindowRect(hwnd, &rc);
    const int w = rc.right - rc.left;
    const int h = rc.bottom - rc.top;
    if (w <= 0 || h <= 0)
        return false;

    // 左两角必须和 DWM 平时画的那个圆角一样大，否则开合侧栏时窗角会跳一下；
    // DWM 不可用（Win10）时才退回主题令牌。
    const int leftLogical = dwmCapable ? kDwmCornerLogical : shape.cornerLogical;
    const int corner = qBound(0, qRound(leftLogical * dpr), qMin(w, h) / 2);

    HRGN region = CreateRoundRectRgn(0, 0, w + 1, h + 1, corner * 2, corner * 2);
    if (!region)
        return false;
    if (shape.squareRight && corner > 0) {
        // 右半幅整块并进来：右两角的圆弧被矩形盖住，只剩左两角是圆的。
        HRGN rightHalf = CreateRectRgn(w - corner, 0, w + 1, h + 1);
        if (rightHalf) {
            CombineRgn(region, region, rightHalf, RGN_OR);
            DeleteObject(rightHalf);
        }
    }
    if (SetWindowRgn(hwnd, region, TRUE) == 0) {
        DeleteObject(region);
        return false;
    }
    return false;
#else
    Q_UNUSED(handle)
    Q_UNUSED(dpr)
    Q_UNUSED(shape)
    return false;
#endif
}

} // namespace palune