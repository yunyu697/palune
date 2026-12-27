#pragma once

#include <algorithm>
#include <cmath>

// 倍速步进（4.6.1 / T-34）。
//
// 为什么不是「乘 1.25」：倍速按钮旁边写着 1.00x，用户按十下 `Shift+]` 期望看到
// 1.10 → 1.20 这样的整齐读数，乘法得到的是 1.25/1.5625/1.953…，读数得四舍五入才敢显示，
// 而内部值又和显示值不一致，`speedSet` 的相等判断随即失效（菜单里没有一档被点亮）。
// 所以改成加法 + 对齐到 0.1 网格：显示什么，属性就是什么。
namespace Palune {
namespace Speed {

inline constexpr double kMin = 0.1;
inline constexpr double kMax = 4.0;
inline constexpr double kStep = 0.1;

// direction > 0 加速，< 0 减速，== 0 返回对齐后的当前值。
// 对齐用 kStep 的整数倍而不是直接 qRound(v*10)：0.1 在二进制里不精确，
// 连续加十次会积出 1.0999999999999999 这类值，按整数倍回写才不会漂。
inline double step(double current, int direction)
{
    const double base = std::round(current / kStep) * kStep;
    const double next = std::clamp(base + (direction > 0 ? kStep : (direction < 0 ? -kStep : 0.0)),
                                   kMin, kMax);
    return std::round(next * 10.0) / 10.0;
}

} // namespace Speed
} // namespace Palune