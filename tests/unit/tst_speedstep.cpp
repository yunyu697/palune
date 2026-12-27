// 倍速步进测试（4.6.1 / T-34）。
// 判据是「按一次显示的就是属性值」：读数落 0.1 网格、上下限夹住、连按不漂。

#include "ui/SpeedStep.h"

#include <QtTest>

using Palune::Speed::step;

class TstSpeedStep : public QObject
{
    Q_OBJECT

private slots:
    void stepsLandOnTenthGrid();
    void repeatedStepsDoNotDrift();
    void clampsAtBounds();
    void zeroDirectionJustSnaps();
};

void TstSpeedStep::stepsLandOnTenthGrid()
{
    QCOMPARE(step(1.0, +1), 1.1);
    QCOMPARE(step(1.0, -1), 0.9);
    QCOMPARE(step(1.25, +1), 1.4); // 旧档位留下的 1.25 也要回到网格上
}

void TstSpeedStep::repeatedStepsDoNotDrift()
{
    double v = 1.0;
    for (int i = 0; i < 10; ++i)
        v = step(v, +1);
    QCOMPARE(v, 2.0);

    v = 1.0;
    for (int i = 0; i < 9; ++i)
        v = step(v, -1);
    QCOMPARE(v, 0.1); // 1.0 减九格正好落到下限，不是 0.0999…
}

void TstSpeedStep::clampsAtBounds()
{
    QCOMPARE(step(4.0, +1), 4.0);
    QCOMPARE(step(0.1, -1), 0.1);
}

void TstSpeedStep::zeroDirectionJustSnaps()
{
    QCOMPARE(step(1.2345, 0), 1.2);
}

QTEST_APPLESS_MAIN(TstSpeedStep)
#include "tst_speedstep.moc"