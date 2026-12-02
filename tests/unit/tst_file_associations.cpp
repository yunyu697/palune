#include <QtTest>

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSettings>
#include <QUuid>

#include "app/FileAssociations.h"

using namespace palune;

class TestFileAssociations : public QObject
{
    Q_OBJECT

private:
    // 隔离到 HKCU\Software\PaluneTest\...：真实 Classes 归用户所有，测试不碰。
    QString m_root;

    QSettings openRoot() const
    {
        return QSettings(QStringLiteral("HKEY_CURRENT_USER\\") + m_root, QSettings::NativeFormat);
    }

private slots:
    void init()
    {
        m_root = QStringLiteral("Software\\PaluneTest\\Assoc-")
            + QUuid::createUuid().toString(QUuid::WithoutBraces);
        unregisterFileAssociations(m_root);
    }

    void cleanup() { unregisterFileAssociations(m_root); }

    void registerWritesProgIdOpenWithAndSupportedTypes();
    void existingDefaultHandlerIsNotOverwritten();
    void selectiveFormatsOnlyWriteCheckedOnes();
    void defaultIconPointsToMultiSizeIco();
    void unregisterRemovesEverythingItWrote();
};

void TestFileAssociations::registerWritesProgIdOpenWithAndSupportedTypes()
{
    const QString exe = QStringLiteral("C:\\Program Files\\Palune\\bin\\Palune.exe");
    const FileAssociationResult result = registerFileAssociations(exe, m_root);
    QVERIFY2(result.ok(), qPrintable(result.errors.join(QStringLiteral("; "))));
    QVERIFY(result.written > 0);

    QSettings settings = openRoot();
    QCOMPARE(settings.value(QStringLiteral("Palune.mp4/shell/open/command/.")).toString(),
             QStringLiteral("\"C:\\Program Files\\Palune\\bin\\Palune.exe\" \"%1\""));
    QCOMPARE(settings.value(QStringLiteral(".mp4/OpenWithProgids/Palune.mp4")).toString(),
             QString());
    QCOMPARE(settings.value(QStringLiteral("Applications/Palune.exe/SupportedTypes/.mkv"))
                 .toString(),
             QString());
    // 只写「打开方式」，绝不写 .ext 默认值（默认由用户自己选）。
    QVERIFY(!settings.contains(QStringLiteral(".mp4/.")));

    // 默认应用入口：RegisteredApplications 指向自家 Capabilities，后者声明可关联扩展名。
    QCOMPARE(settings.value(QStringLiteral("RegisteredApplications/Palune")).toString(),
             m_root + QStringLiteral("\\Palune\\Capabilities"));
    QSettings caps(QStringLiteral("HKEY_CURRENT_USER\\") + m_root
                       + QStringLiteral("\\Palune\\Capabilities"),
                   QSettings::NativeFormat);
    QCOMPARE(caps.value(QStringLiteral("ApplicationName")).toString(), QStringLiteral("Palune"));
    QCOMPARE(caps.value(QStringLiteral("FileAssociations/.mp4")).toString(),
             QStringLiteral("Palune.mp4"));
    QCOMPARE(caps.value(QStringLiteral("FileAssociations/.mkv")).toString(),
             QStringLiteral("Palune.mkv"));
}

void TestFileAssociations::selectiveFormatsOnlyWriteCheckedOnes()
{
    const QString exe = QStringLiteral("C:\\Palune\\Palune.exe");
    QVERIFY(applyFileAssociations(exe, {QStringLiteral("mp4")}, m_root).ok());

    QSettings settings = openRoot();
    QVERIFY(settings.contains(QStringLiteral("Palune.mp4/shell/open/command/.")));
    QVERIFY(settings.contains(QStringLiteral(".mp4/OpenWithProgids/Palune.mp4")));
    QVERIFY(!settings.contains(QStringLiteral(".mkv/OpenWithProgids/Palune.mkv")));
    QVERIFY(!settings.contains(QStringLiteral("Palune.mkv")));

    // 换成只勾选 mkv：取消勾选的 mp4 必须撤销，用户已有默认值不受影响。
    {
        QSettings prefs = openRoot();
        prefs.setValue(QStringLiteral(".mp4/."), QStringLiteral("VLC.mp4"));
        prefs.sync();
    }
    QVERIFY(applyFileAssociations(exe, {QStringLiteral("mkv")}, m_root).ok());

    QSettings after = openRoot();
    QVERIFY(!after.contains(QStringLiteral(".mp4/OpenWithProgids/Palune.mp4")));
    QVERIFY(!after.contains(QStringLiteral("Palune.mp4")));
    QVERIFY(after.contains(QStringLiteral(".mkv/OpenWithProgids/Palune.mkv")));
    QCOMPARE(after.value(QStringLiteral(".mp4/.")).toString(), QStringLiteral("VLC.mp4"));
}

void TestFileAssociations::defaultIconPointsToMultiSizeIco()
{
#ifndef Q_OS_WIN
    // DefaultIcon 与 icons/<ext>.ico 是 Windows 注册表专属；macOS/Linux 不写该键，
    // 无头 CI 上必然拿到空值或 exe 路径，不是功能回归。
    QSKIP("文件关联图标为 Windows 专属，其它平台跳过 DefaultIcon 校验");
#endif
    // 用真实 exe 路径注册：DefaultIcon 应指向 <exe目录>/icons/<ext>.ico，
    // 且该 ico 必须是 16/24/32/48/64/128/256 七档多尺寸（不是退回 exe 图标）。
    const QString exe = QCoreApplication::applicationFilePath();
    QVERIFY(applyFileAssociations(exe, {QStringLiteral("mp4")}, m_root).ok());

    QSettings settings = openRoot();
    const QString iconValue =
        settings.value(QStringLiteral("Palune.mp4/DefaultIcon/.")).toString();
    QVERIFY2(iconValue.contains(QStringLiteral("icons")),
             qPrintable(QStringLiteral("DefaultIcon 未指向 icons/<ext>.ico：") + iconValue));
    QVERIFY(iconValue.endsWith(QStringLiteral("mp4.ico\",0")));

    // 剥掉引号与「,0」，确认文件真实存在。
    QString iconPath = iconValue;
    iconPath.remove(QLatin1Char('"'));
    iconPath = iconPath.left(iconPath.lastIndexOf(QLatin1Char(',')));
    QVERIFY2(QFileInfo::exists(iconPath), qPrintable(QStringLiteral("图标文件不存在：") + iconPath));

    // ICO 头：reserved=0, type=1, count=图像数。七档尺寸应 >= 7 条目录项。
    QFile file(iconPath);
    QVERIFY(file.open(QIODevice::ReadOnly));
    const QByteArray head = file.read(6);
    QCOMPARE(head.size(), 6);
    const quint16 reserved = quint8(head.at(0)) | (quint8(head.at(1)) << 8);
    const quint16 type = quint8(head.at(2)) | (quint8(head.at(3)) << 8);
    const quint16 count = quint8(head.at(4)) | (quint8(head.at(5)) << 8);
    QCOMPARE(reserved, quint16(0));
    QCOMPARE(type, quint16(1));
    QVERIFY2(count >= 7,
             qPrintable(QStringLiteral("ico 只有 %1 档尺寸，应为 16/24/32/48/64/128/256").arg(count)));
}

void TestFileAssociations::existingDefaultHandlerIsNotOverwritten()
{
    const QString exe = QStringLiteral("C:\\Palune\\Palune.exe");
    {
        QSettings settings = openRoot();
        settings.setValue(QStringLiteral(".mkv/."), QStringLiteral("VLC.mkv"));
        settings.sync();
    }

    QVERIFY(registerFileAssociations(exe, m_root).ok());

    QSettings settings = openRoot();
    // 已有默认处理程序必须保留；Palune 只进入「打开方式」候选，也不补写默认值。
    QCOMPARE(settings.value(QStringLiteral(".mkv/.")).toString(), QStringLiteral("VLC.mkv"));
    QCOMPARE(settings.value(QStringLiteral(".mkv/OpenWithProgids/Palune.mkv")).toString(),
             QString());
    QVERIFY(!settings.contains(QStringLiteral(".mp4/.")));
}

void TestFileAssociations::unregisterRemovesEverythingItWrote()
{
    const QString exe = QStringLiteral("C:\\Palune\\Palune.exe");
    QVERIFY(registerFileAssociations(exe, m_root).ok());
    QVERIFY(unregisterFileAssociations(m_root).ok());

    QSettings settings = openRoot();
    QVERIFY(!settings.contains(QStringLiteral("Palune.mp4/shell/open/command/.")));
    QVERIFY(!settings.contains(QStringLiteral(".mp4/OpenWithProgids/Palune.mp4")));
    QVERIFY(!settings.contains(QStringLiteral(".mkv/OpenWithProgids/Palune.mkv")));
    QVERIFY(!settings.contains(QStringLiteral("Applications/Palune.exe")));
    // 卸载后不留孤儿：RegisteredApplications 入口与 Capabilities 子树都必须消失。
    QVERIFY(!settings.contains(QStringLiteral("RegisteredApplications/Palune")));
    QSettings caps(QStringLiteral("HKEY_CURRENT_USER\\") + m_root
                       + QStringLiteral("\\Palune\\Capabilities"),
                   QSettings::NativeFormat);
    QVERIFY2(caps.allKeys().isEmpty(), "卸载后仍残留 Capabilities 键值");
}

QTEST_GUILESS_MAIN(TestFileAssociations)
#include "tst_file_associations.moc"
