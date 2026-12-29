#pragma once

#include <QColor>
#include <QOperatingSystemVersion>
#include <QtGlobal>

#if defined(Q_OS_WIN)
#  include <windows.h>
#  include <dwmapi.h>
#endif

namespace palune {

// DWM 的圆角是**固定半径**的档位，不是数值：Win11 只有两档——
// DWMWCP_ROUND（逻辑 8）与 DWMWCP_ROUNDSMALL（逻辑 4），都随 DPI 缩放。
// 这意味着主题令牌里的 12/18 **到不了系统那一层**：写 18 也是画 8（旧版实测如此），
// 而自家 Region 能画 12/18 却一定带锯齿（二值掩码没有抗锯齿）。
// 4.9.0（T-84）起口径改成「外框只认系统真在画的那两档」，取值跟着这两个常量走；
// 皮肤之间的区分交给内层圆角与其它令牌，不靠外框弧大小撑。
constexpr int kDwmCornerLogical = 8;       // DWMWCP_ROUND
constexpr int kDwmCornerSmallLogical = 4;  // DWMWCP_ROUNDSMALL

// DWMWA_WINDOW_CORNER_PREFERENCE 的取值（DWM 收的是 UINT；这里用 quint32 而不是 DWORD，
// 因为这两个常量与 DwmCornerPolicy 也要在 Linux 的覆盖率任务里编得过——DWORD 只在 windows.h 里有）。
constexpr quint32 kDwmCornerDoNotRound = 1;
constexpr quint32 kDwmCornerRound = 2;
constexpr quint32 kDwmCornerRoundSmall = 3;

// Win11（内部版本 22000）才有 DWMWA_WINDOW_CORNER_PREFERENCE 的实际效果。
inline bool dwmRoundedCornersAvailable()
{
    static const bool ok = QOperatingSystemVersion::current()
        >= QOperatingSystemVersion(QOperatingSystemVersion::Windows, 10, 0, 22000);
    return ok;
}

// DWM 只替**带系统框样式**的窗口画圆角。裸 WS_POPUP 窗上 DwmSetWindowAttribute
// 会"接受设置但不画弧"——读回是 2（ROUND），屏幕上四角见方，T-78 就是栽在这里。
// 所以补回 WS_THICKFRAME（OverlayWindow / SettingsWindow 都做了，配套接管 WM_NCCALCSIZE）
// 才是 DWM 圆角生效的前提；样式不在就老老实实回 Region 兜底。
inline bool dwmRoundableStyle(qintptr styleBits)
{
#if defined(Q_OS_WIN)
    return (styleBits & (WS_THICKFRAME | WS_CAPTION)) != 0;
#else
    Q_UNUSED(styleBits)
    return false;
#endif
}

// 窗口该拿到的圆角档位：给定想要的逻辑半径与"这个窗能不能被 DWM 画"，返回
// ①要下发给 DWM 的偏好、②DWM 实际会画的逻辑半径。radius<=0 或画不了 → 直角。
struct DwmCornerPolicy {
    quint32 preference = 1; // 1=DONOTROUND
    int logical = 0;        // DWM 实画半径（逻辑像素）
};

inline DwmCornerPolicy dwmCornerPolicy(int wantedLogical, bool roundable)
{
    if (wantedLogical <= 0 || !roundable)
        return DwmCornerPolicy{kDwmCornerDoNotRound, 0};
    if (wantedLogical >= kDwmCornerLogical)
        return DwmCornerPolicy{kDwmCornerRound, kDwmCornerLogical};
    return DwmCornerPolicy{kDwmCornerRoundSmall, kDwmCornerSmallLogical};
}

// 系统窗框的统一入口：圆角偏好 + 暗色模式 + 边框线，三者必须一起下发。
//
// 返回值表示「DWM 是否真的接管了这个窗口的形状」：Win11 且窗口带系统框样式时为 true，
// 调用方不要再装 Region（两套掩码半径不同，四角内侧会留 1px 透明缝，深色窗口在浅色桌面上
// 就是"四角内侧一圈白边"）。Win10 或无框样式时 false，调用方回退原生 Region。
//
// 关键约束：窗口边缘那 1 像素线由 DWM 画，颜色跟 DWMWA_BORDER_COLOR 走。实测
// （Win11 26300）该属性**可写**（Set 返回 S_OK，Get 返回 E_INVALIDARG），但一旦给了具体颜色，
// 它就会比内容底色亮一点：面板色是 layerSolid（比纯黑底亮一档），整圈边缘看起来就是
// "一圈白边"。播放器不需要这圈线——轮廓交给圆角即可，所以这里一律下发 DWMWA_COLOR_NONE 关掉。
//
// radius <= 0（最大化/全屏）时调成不圆角，避免与系统边框叠成两道。
inline bool applySystemChrome(qintptr handle, int radius)
{
#if defined(Q_OS_WIN)
    HWND hwnd = reinterpret_cast<HWND>(handle);
    if (!hwnd)
        return false;
    const bool roundable =
        dwmRoundedCornersAvailable()
        && dwmRoundableStyle(qintptr(GetWindowLongPtrW(hwnd, GWL_STYLE)));
    const DwmCornerPolicy policy = dwmCornerPolicy(radius, roundable);
    DWORD corner = static_cast<DWORD>(policy.preference);
    const HRESULT cornerHr =
        DwmSetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */, &corner, sizeof(corner));
    const BOOL dark = TRUE;
    DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
    // 关掉那圈系统画的 1 像素边线（DWMWA_COLOR_NONE）；见文件头「关键约束」。
    const COLORREF none = 0xFFFFFFFEul; // DWMWA_COLOR_NONE
    DwmSetWindowAttribute(hwnd, 34 /* DWMWA_BORDER_COLOR */, &none, sizeof(none));
    return SUCCEEDED(cornerHr) && policy.preference >= kDwmCornerRound;
#else
    Q_UNUSED(handle)
    Q_UNUSED(radius)
    return false;
#endif
}

} // namespace palune
