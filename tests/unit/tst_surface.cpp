#include <QtTest>

#include "theme/ThemeRegistry.h"
#include "window/SurfaceShape.h"
#include "window/SystemChrome.h"

using namespace palune;

// 窗口外框的机制判据（4.9.0-beta8 / T-84）。
// 这里只测**可判的纯函数**：DWM 能不能画弧、要下发哪个偏好、实际会画的逻辑半径。
// 真圆没圆只能看像素——机侧探针 tools/qa/capture_window_corner.ps1 负责那一段，
// 单测不假装能替代它（T-78 的教训：读回成功不等于画了弧）。
class TestSurface : public QObject
{
    Q_OBJECT

private slots:
    // DWM 只替带系统框样式的窗口画圆角：裸 WS_POPUP 上它"接受设置但不画弧"。
    // WS_* 只在 windows.h 里有，非 Windows 上这条没有可测对象（dwmRoundableStyle 恒 false），
    // 直接跳过——CI 的覆盖率任务在 Linux 上也会编这个文件，不能让它因为缺符号变红。
    void roundableStyleRequiresFrameBits()
    {
#if defined(Q_OS_WIN)
        QVERIFY(!dwmRoundableStyle(0));
        QVERIFY(dwmRoundableStyle(qintptr(WS_THICKFRAME)));
        QVERIFY(dwmRoundableStyle(qintptr(WS_CAPTION)));
        QVERIFY(!dwmRoundableStyle(qintptr(WS_POPUP)));
#else
        QSKIP("WS_* 只在 Windows 上存在，无框样式判据在本平台没有可测对象");
#endif
    }

    // 想要的逻辑半径 → DWM 偏好 + 实际会画的半径。只有 8 / 4 两档，
    // 写 12/18 一律落回 8（这就是旧版 A=12、C=18 在屏幕上看不出区别的原因）。
    void policyClampsToDwmTiers()
    {
        const DwmCornerPolicy big = dwmCornerPolicy(12, true);
        QVERIFY(big.preference == kDwmCornerRound);
        QCOMPARE(big.logical, kDwmCornerLogical);

        const DwmCornerPolicy huge = dwmCornerPolicy(18, true);
        QCOMPARE(huge.logical, kDwmCornerLogical);

        const DwmCornerPolicy exact = dwmCornerPolicy(kDwmCornerLogical, true);
        QVERIFY(exact.preference == kDwmCornerRound);
        QCOMPARE(exact.logical, kDwmCornerLogical);

        // 变量别叫 small：windows.h（rpcndr.h）把 small 定义成 char 宏，会在这里炸出莫名其妙的语法错。
        const DwmCornerPolicy smallTier = dwmCornerPolicy(4, true);
        QVERIFY(smallTier.preference == kDwmCornerRoundSmall);
        QCOMPARE(smallTier.logical, kDwmCornerSmallLogical);
    }

    // 画不了（Win10 / 无框样式）与"要直角"都必须落到 DONOTROUND，
    // 否则 applySurfaceShape 会误以为 DWM 接管了形状，Region 也不装、四角直接见方。
    void policyFallsBackToSquare()
    {
        for (int wanted : {0, -1}) {
            const DwmCornerPolicy p = dwmCornerPolicy(wanted, true);
            QVERIFY(p.preference == kDwmCornerDoNotRound);
            QCOMPARE(p.logical, 0);
        }
        for (int wanted : {4, 8, 12}) {
            const DwmCornerPolicy p = dwmCornerPolicy(wanted, false);
            QVERIFY(p.preference == kDwmCornerDoNotRound);
            QCOMPARE(p.logical, 0);
        }
    }

    // 三套皮肤统一走 DWM 的 ROUND(8)：外框由系统给，不承担皮肤识别（4.9.0-beta12 / T-98）。
    void windowRadiusIsUniformRound()
    {
        QCOMPARE(ThemeRegistry::windowRadius(QStringLiteral("A")), kDwmCornerLogical);
        QCOMPARE(ThemeRegistry::windowRadius(QStringLiteral("C")), kDwmCornerLogical);
        QCOMPARE(ThemeRegistry::windowRadius(QStringLiteral("C")), kDwmCornerLogical);
        // 未知主题按 A 处理，不能退成 0（退成 0 就是直角窗）。
        QCOMPARE(ThemeRegistry::windowRadius(QStringLiteral("Z")), kDwmCornerLogical);
    }
};

// 纯逻辑用例，不需要 GUI：用 GUILESS 起 QCoreApplication。
// 用 QTEST_MAIN 会要一个 QGuiApplication，而 CI 的无头任务里没有平台插件，
// 报的是「no Qt platform plugin could be initialized」，与这些判据无关却整条红。
QTEST_GUILESS_MAIN(TestSurface)
#include "tst_surface.moc"
