#include <QtTest>

#include "window/PipSnap.h"

using namespace Palune::PipSnap;

namespace {

const QRect kScreen(0, 0, 1920, 1040);

QRect window(int x, int y, int w = 420, int h = 236)
{
    return QRect(x, y, w, h);
}

} // namespace

class TestPipSnap : public QObject
{
    Q_OBJECT

private slots:
    void snapsToTopLeftCorner()
    {
        const QRect r = snap(window(10, 12), kScreen);
        QCOMPARE(r.topLeft(), QPoint(0, 0));
        QCOMPARE(r.size(), QSize(420, 236));
    }

    void snapsToBottomRightCorner()
    {
        // 右缘差 15、下缘差 8，两个方向都在阈值内。
        const QRect src = window(kScreen.right() - 420 - 15, kScreen.bottom() - 236 - 8);
        const QRect r = snap(src, kScreen);
        QCOMPARE(r.right(), kScreen.right());
        QCOMPARE(r.bottom(), kScreen.bottom());
        QCOMPARE(r.size(), QSize(420, 236));
    }

    void snapsOnlyTheNearEdge()
    {
        // 左边贴住，垂直方向在屏幕中间：只动 x，不动 y。
        const QRect r = snap(window(12, 400), kScreen);
        QCOMPARE(r.left(), kScreen.left());
        QCOMPARE(r.top(), 400);
    }

    void leavesMiddleAlone()
    {
        const QRect src = window(700, 400);
        QCOMPARE(snap(src, kScreen), src);
    }

    void doesNotSnapPastThreshold()
    {
        // 阈值 24，这里差 25：一寸都不能动，否则「差一点点」会被读成吸附没边。
        const QRect src = window(kThreshold + 1, kThreshold + 1);
        QCOMPARE(snap(src, kScreen), src);
    }

    void keepsOversizedWindowInPlace()
    {
        // 窗比屏幕大（换了小屏/分辨率降了）：吸附只会让它更偏，交给夹取逻辑处理。
        const QRect src = window(-40, -30, 2200, 1200);
        QCOMPARE(snap(src, kScreen), src);
    }

    void isIdempotent()
    {
        const QRect once = snap(window(10, kScreen.bottom() - 236 - 6), kScreen);
        QCOMPARE(snap(once, kScreen), once);
    }

    void respectsNonZeroScreenOrigin()
    {
        // 副屏可用区不从 0,0 开始：吸附目标是那块屏的边缘，不是主屏坐标。
        const QRect second(1920, 0, 1280, 1000);
        const QRect r = snap(window(1920 + 9, 5, 420, 236), second);
        QCOMPARE(r.topLeft(), QPoint(1920, 0));
    }
};

// 吸附是纯几何（QRect 进、QRect 出），不需要 GUI：用 GUILESS 而不是 MAIN。
// QTEST_MAIN 会拉起 QApplication，在没有 X/Wayland 的 Linux CI 上直接
// 「no Qt platform plugin could be initialized」子进程崩掉，整条 Release 卡在打包前。
QTEST_GUILESS_MAIN(TestPipSnap)
#include "tst_pipsnap.moc"