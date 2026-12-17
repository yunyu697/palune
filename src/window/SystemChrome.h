#pragma once

#include <QColor>
#include <QtGlobal>

#if defined(Q_OS_WIN)
#  include <windows.h>
#  include <dwmapi.h>
#endif

namespace palune {

// 系统窗框的统一入口：圆角偏好 + 暗色模式 + 边框线，三者必须一起下发。
//
// 返回值表示「DWM 是否真的接管了窗口形状」：Win11 上 DWMWA_WINDOW_CORNER_PREFERENCE
// 调用成功时返回 true；Win10 上该属性不存在，返回 false，调用方应回退到原生 Region。
//
// 关键约束一：DWM 圆角和 SetWindowRgn 是两套独立的掩码，半径不同。同时启用时，
// 两套边界之间会留下一条 1 像素透明缝——深色窗口在浅色桌面上，这条缝就是
// 四个圆角内侧那圈"白边"。所以形状只能有一个来源：DWM 接管时不要再设 Region。
//
// 关键约束二：窗口边缘那 1 像素线由 DWM 画，颜色跟 DWMWA_BORDER_COLOR 走。实测
// （Win11 26300，无边框 WS_POPUP 窗口）该属性**可写**（Set 返回 S_OK，Get 返回
// E_INVALIDARG，只有 Get 不支持），但一旦给了具体颜色，它就会比内容底色亮一点：
// 面板色是 layerSolid（比纯黑底亮一档），于是整圈边缘看起来就是"一圈白边"。
// 播放器不需要这圈线——轮廓交给圆角即可，所以这里一律下发 DWMWA_COLOR_NONE 关掉。
//
// radius <= 0（最大化/全屏）时调成不圆角，避免与系统边框叠成两道。
inline bool applySystemChrome(qintptr handle, int radius)
{
#if defined(Q_OS_WIN)
    HWND hwnd = reinterpret_cast<HWND>(handle);
    if (!hwnd)
        return false;
    const DWORD corner = radius > 0 ? 2u /* DWMWCP_ROUND */ : 1u /* DWMWCP_DONOTROUND */;
    const HRESULT cornerHr =
        DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    // 关掉那圈系统画的 1 像素边线（DWMWA_COLOR_NONE）；见文件头「关键约束二」。
    const COLORREF none = 0xFFFFFFFEul; // DWMWA_COLOR_NONE
    DwmSetWindowAttribute(hwnd, 34 /* DWMWA_BORDER_COLOR */, &none, sizeof(none));
    return SUCCEEDED(cornerHr) && radius > 0;
#else
    Q_UNUSED(handle)
    Q_UNUSED(radius)
    return false;
#endif
}

} // namespace palune
