#pragma once

#include "SystemChrome.h"

#include <QtGlobal>
#include <QString>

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
// 收敛后调用方只说"我要什么形状"，机制怎么选、要不要先关 DWM、残留 Region 怎么清，
// 全部只在这里决定。**改窗角只改这一个文件，所有窗口一起变。**
//
// 4.9.0（T-75）起只剩两种形状：**圆角（DWM 画）** 与 **直角（DWM 关掉圆角）**。
// 曾经的第三种「左圆右直」是用 SetWindowRgn 拼 Region 实现的，它唯一的用途是两窗模型下
// 让视频窗右两角变方、不从接缝里透出桌面。单窗之后画面与面板在同一帧里，右缘就是窗口边缘，
// 这个拼法不再有任何用途；留着它反而会在开面板时把窗口右侧压成直角（4.9.0-beta1 实测）。
//
// 门禁：全仓除本文件外，不得出现 CreateRoundRectRgn / SetWindowRgn / CombineRgn
// （tools/ci/check_catalog.py 的 C7）。

struct SurfaceShape {
    // 逻辑像素；0 = 四角直角（最大化/全屏）。四角恒同值——DWM 只接受"圆/不圆"，
    // 逐角半径做不到，也不需要再做了。
    int cornerLogical = 0;
};

// 把声明落到窗口上。返回 true 表示 DWM 接管了形状（Region 已清空）。
inline bool applySurfaceShape(qintptr handle, qreal dpr, const SurfaceShape &shape)
{
    Q_UNUSED(dpr)
#if defined(Q_OS_WIN)
    HWND hwnd = reinterpret_cast<HWND>(handle);
    if (!hwnd)
        return false;
    // 先清掉可能残留的 Region：DWM 与 Region 两套掩码同时生效时四角会留 1px 透明缝。
    SetWindowRgn(hwnd, nullptr, TRUE);
    // 圆角非零 → DWM 画圆角（抗锯齿、随系统缩放）；为 0（最大化/全屏）→ 只要关掉圆角，
    // 不装 Region 本身就是矩形，不需要再拼一个整窗矩形盖上去。
    return shape.cornerLogical > 0 && applySystemChrome(handle, shape.cornerLogical);
#else
    Q_UNUSED(handle)
    Q_UNUSED(shape)
    return false;
#endif
}

// 读回窗口的真实形状。**为什么需要读回**：形状有两套落点（DWM 画、Region 画），
// 而"开合右侧栏之后窗口四角还是不是圆的"这件事，肉眼只能靠用户截图发现——
// 整屏截图在 DWM 开启的 Windows 上抓不到别的窗口
// （QScreen::grabWindow(0) 只回桌面背景层），所以接缝类的缺陷一直没有机侧证据。
// Region 是形状本身的真身，直接读它比看图更硬：不依赖屏幕分辨率、不依赖合成通道。
//
// 每个角给的是「从角点沿**顶边/底边水平**往里走多远才落进 Region」，单位物理像素：
// 0 = 该角是直角（角点本身就在窗口内），>0 = 该角被切掉这么大半径的弧。
//
// 为什么沿水平边而不是沿对角线：对角线的进入深度只有半径的 (1-1/√2)≈0.293 倍，
// 12px 圆角量出来是 3，读数会把「12」说成「3」，看上去像"圆角跑掉了"。
// 沿边量到的第一命中点就是圆弧与边的切点，数值直接等于半径。
struct SurfaceShapeSample {
    bool valid = false;
    bool hasRegion = false; // false = 形状由 DWM 接管，此时 Region 为空，四角半径按系统档
    int width = 0;          // 物理像素
    int height = 0;
    int insetTL = -1;
    int insetTR = -1;
    int insetBL = -1;
    int insetBR = -1;
};

inline SurfaceShapeSample sampleSurfaceShape(qintptr handle)
{
    SurfaceShapeSample s;
#if defined(Q_OS_WIN)
    HWND hwnd = reinterpret_cast<HWND>(handle);
    if (!hwnd)
        return s;
    RECT rc{};
    if (!GetWindowRect(hwnd, &rc))
        return s;
    s.width = rc.right - rc.left;
    s.height = rc.bottom - rc.top;
    if (s.width <= 0 || s.height <= 0)
        return s;
    s.valid = true;

    // GetWindowRgn 是"复制一份给我"，区域对象用完必须删；SetWindowRgn 才是转移所有权。
    HRGN region = CreateRectRgn(0, 0, 0, 0);
    if (!region)
        return s;
    const int kind = GetWindowRgn(hwnd, region);
    if (kind == ERROR) {
        DeleteObject(region);
        s.hasRegion = false; // 没装 Region：DWM 在管形状
        return s;
    }
    s.hasRegion = true;
    const int limit = qMin(s.width, s.height) / 2;
    auto probe = [&](int ax, int ay, int dx) {
        for (int t = 0; t <= limit; ++t) {
            if (PtInRegion(region, ax + dx * t, ay) != 0)
                return t;
        }
        return limit;
    };
    s.insetTL = probe(0, 0, 1);                   // 顶边向右
    s.insetTR = probe(s.width - 1, 0, -1);        // 顶边向左
    s.insetBL = probe(0, s.height - 1, 1);        // 底边向右
    s.insetBR = probe(s.width - 1, s.height - 1, -1); // 底边向左
    DeleteObject(region);
#else
    Q_UNUSED(handle)
#endif
    return s;
}

// DWM 圆角能力与当前偏好：**只读**（Get 不改形状），给取证文件附一句环境事实。
//
// 为什么要单独探：applySystemChrome 的返回值把两件事压成了一个 bool——
// 「DwmSetWindowAttribute 成功」与「radius > 0」。拿它当"这台机器支不支持 DWM 圆角"
// 用，只要传进去的半径是 0，它必然回 false。让位态正是拿主题令牌做这个探测，
// 令牌一旦取到小值（A 皮肤 3），leftLogical 就悄悄退成 3 而不是系统 8，
// 表现为「开合右侧栏时窗口左角跳一下」，而且四个判据脚本全绿——没有一条会看窗角。
inline QString dwmCornerNote(qintptr handle)
{
#if defined(Q_OS_WIN)
    HWND hwnd = reinterpret_cast<HWND>(handle);
    if (!hwnd)
        return QStringLiteral("  DWM=未知");
    DWORD cur = 0;
    DWORD got = sizeof(cur);
    const HRESULT hr = DwmGetWindowAttribute(hwnd, 33 /* DWMWA_WINDOW_CORNER_PREFERENCE */,
                                             &cur, got);
    if (FAILED(hr))
        return QStringLiteral("  DWM偏好=读不到");
    // 1 = DONOTROUND, 2 = ROUND, 3 = ROUNDSMALL
    return QStringLiteral("  DWM偏好=%1").arg(int(cur));
#else
    Q_UNUSED(handle)
    return QString();
#endif
}

// 一行文本，直接进取证文件。逻辑像素（除以 DPR）才是判据口径——物理像素在 125%/150%
// 缩放下会变，判"是不是直角"只能认逻辑 0。
inline QString describeSurfaceShape(const QString &name, qintptr handle, qreal dpr)
{
    const SurfaceShapeSample s = sampleSurfaceShape(handle);
    if (!s.valid)
        return QStringLiteral("%1: <无效句柄>").arg(name);
    const qreal d = dpr > 0.0 ? dpr : 1.0;
    auto lx = [d](int v) { return QString::number(qRound(v / d)); };
    const QString head = QStringLiteral("%1  %2x%3 物理  %4x%5 逻辑  ")
                             .arg(name)
                             .arg(s.width)
                             .arg(s.height)
                             .arg(qRound(s.width / d))
                             .arg(qRound(s.height / d));
    if (!s.hasRegion)
        return head + QStringLiteral("形状=DWM(四角弧)  期望半径=%1 逻辑").arg(kDwmCornerLogical);
    return head
        + QStringLiteral("形状=Region  TL=%1 TR=%2 BL=%3 BR=%4（逻辑；0=直角）%5")
              .arg(lx(s.insetTL), lx(s.insetTR), lx(s.insetBL), lx(s.insetBR), dwmCornerNote(handle));
}

} // namespace palune