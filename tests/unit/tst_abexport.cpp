// A-B 片段导出的纯逻辑判据（4.6.1 / T-34）。
// 这几个值决定「菜单点得下去吗」「导出叫什么名字」，两处都不该各写一份：
// 判据错了会让用户按下去才被告知区间太短，文件名错了会把非法字符带进路径。

#include "ui/AbExport.h"

#include <QTest>

class TestAbExport : public QObject
{
    Q_OBJECT

private slots:
    void rangeNeedsBothPointsAndHalfSecond();
    void stampUsesMinutesAndSeconds();
    void defaultNameDropsExtensionAndIllegalChars();
    void defaultNameFallsBackWhenTitleEmpty();
};

void TestAbExport::rangeNeedsBothPointsAndHalfSecond()
{
    // 正常区间
    QVERIFY(Palune::AbExport::validRange(1.0, 45.0));
    // 没有 A（-1 是「未设置」的哨兵值）
    QVERIFY(!Palune::AbExport::validRange(-1.0, 45.0));
    // 没有 B
    QVERIFY(!Palune::AbExport::validRange(1.0, -1.0));
    // B 在 A 左边
    QVERIFY(!Palune::AbExport::validRange(10.0, 5.0));
    // 两点重合
    QVERIFY(!Palune::AbExport::validRange(10.0, 10.0));
    // 刚好半秒可导，少一毫秒不可导
    QVERIFY(Palune::AbExport::validRange(10.0, 10.5));
    QVERIFY(!Palune::AbExport::validRange(10.0, 10.49));
}

void TestAbExport::stampUsesMinutesAndSeconds()
{
    QCOMPARE(Palune::AbExport::stamp(1.0), QStringLiteral("00m01s"));
    QCOMPARE(Palune::AbExport::stamp(45.4), QStringLiteral("00m45s"));
    QCOMPARE(Palune::AbExport::stamp(75.6), QStringLiteral("01m16s"));
    QCOMPARE(Palune::AbExport::stamp(0.0), QStringLiteral("00m00s"));
    // 负数不该出现，但真出现了也要给出可用的文件名（不是 "-01m"）
    QCOMPARE(Palune::AbExport::stamp(-3.0), QStringLiteral("00m00s"));
    // 600 秒 = 10 分钟，位数不能塌
    QCOMPARE(Palune::AbExport::stamp(600.0), QStringLiteral("10m00s"));
}

void TestAbExport::defaultNameDropsExtensionAndIllegalChars()
{
    const QString name = Palune::AbExport::defaultFileName(QStringLiteral("sample60.mp4"), 1.0, 45.0);
    QCOMPARE(name, QStringLiteral("sample60 [00m01s-00m45s].mkv"));

    // 标题里带 Windows 非法字符（媒体标题常带冒号）→ 换成下划线，扩展名照样去掉
    const QString messy =
        Palune::AbExport::defaultFileName(QStringLiteral("EP01: 开场/片段.mkv"), 2.0, 62.0);
    QCOMPARE(messy, QStringLiteral("EP01_ 开场_片段 [00m02s-01m02s].mkv"));
}

void TestAbExport::defaultNameFallsBackWhenTitleEmpty()
{
    QCOMPARE(Palune::AbExport::defaultFileName(QString(), 0.0, 3.0),
             QStringLiteral("clip [00m00s-00m03s].mkv"));
    // 只有扩展名的标题去掉后是空的，同样落到 clip
    QCOMPARE(Palune::AbExport::defaultFileName(QStringLiteral(".mp4"), 0.0, 3.0),
             QStringLiteral("clip [00m00s-00m03s].mkv"));
}

QTEST_APPLESS_MAIN(TestAbExport)
#include "tst_abexport.moc"