#pragma once

#include <QColor>
#include <QtGlobal>

#if defined(Q_OS_WIN)
#  include <windows.h>
#  include <dwmapi.h>
#endif

namespace palune {

// 系统窗框的统一入口：圆角偏好 + 暗色模式 + 边框色，三者必须一起下发。
//
// 返回值表示「DWM 是否真的接管了窗口形状」：Win11 上 DWMWA_WINDOW_CORNER_PREFERENCE
// 调用成功时返回 true；Win10 上该属性不存在，返回 false，调用方应回退到原生 Region。
//
// 关键约束：DWM 圆角和 SetWindowRgn 是两套独立的掩码，半径不同。同时启用时，
// 两套边界之间会留下一条 1 像素透明缝——深色窗口在浅色桌面上，这条缝就是
// 四个圆角内侧那圈"白边"。所以形状只能有一个来源：DWM 接管时不要再设 Region。
//
// radius <= 0（最大化/全屏）时调成不圆角，避免与系统边框叠成两道。
inline bool applySystemChrome(qintptr handle, const QColor &border, int radius)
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
    if (border.isValid()) {
        const COLORREF color = RGB(border.red(), border.green(), border.blue());
        DwmSetWindowAttribute(hwnd, 34 /* DWMWA_BORDER_COLOR */, &color, sizeof(color));
    }
    return SUCCEEDED(cornerHr) && radius > 0;
#else
    Q_UNUSED(handle)
    Q_UNUSED(border)
    Q_UNUSED(radius)
    return false;
#endif
}

} // namespace palune
