#include "app/FileAssociations.h"

#include "diag/Log.h"
#include "media/MediaSuffixes.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace palune {

namespace {

const QString kAppFile = QStringLiteral("Palune.exe");
const QString kAppName = QStringLiteral("Palune");

QString settingsPath(const QString &classesRoot)
{
    return QStringLiteral("HKEY_CURRENT_USER\\") + classesRoot;
}

QString openCommand(const QString &exePath)
{
    return QStringLiteral("\"%1\" \"%2\"")
        .arg(QDir::toNativeSeparators(exePath), QStringLiteral("%1"));
}

// 每种关联格式一个 ProgID：图标、命令各自独立，卸载时可逐个清理。
QString progIdFor(const QString &suffix)
{
    return QStringLiteral("Palune.") + suffix.toLower();
}

// 关联图标随程序分发到 <exe目录>/icons/<suffix>.ico；缺失时退回应用图标。
QString iconPathFor(const QString &exePath, const QString &suffix)
{
    const QString candidate =
        QDir(QCoreApplication::applicationDirPath()).filePath(QStringLiteral("icons/%1.ico").arg(suffix));
    if (QFileInfo::exists(candidate))
        return candidate;
    return exePath;
}

// RegisteredApplications 必须在 HKCU\Software 下（Windows「默认应用」靠它发现应用）；
// Capabilities 放在自家厂商键 Software\Palune\Capabilities。
// 测试传入隔离子键时，两者都收在该子键下，避免污染真实系统设置。
struct AssocPaths {
    QString registeredRoot;
    QString capabilitiesRoot;
};

AssocPaths assocPaths(const QString &classesRoot)
{
    if (classesRoot.compare(QStringLiteral("Software\\Classes"), Qt::CaseInsensitive) == 0)
        return {QStringLiteral("Software"), QStringLiteral("Software\\Palune\\Capabilities")};
    return {classesRoot, classesRoot + QStringLiteral("\\Palune\\Capabilities")};
}

QStringList normalizedSuffixes(const QStringList &suffixes)
{
    QStringList normalized;
    for (const QString &suffix : suffixes) {
        const QString lower = suffix.toLower();
        if (mediaSuffixes().contains(lower) && !normalized.contains(lower))
            normalized << lower;
    }
    normalized.sort();
    return normalized;
}

// 只写「打开方式」级别的键：OpenWithProgids / Applications / Capabilities。
// 绝不写 .ext 的默认值，也不碰 UserChoice —— 默认程序永远由用户自己选。
void writeSuffix(const QString &exePath, const QString &classesRoot, const QString &suffix)
{
    const QString progId = progIdFor(suffix);
    QSettings settings(settingsPath(classesRoot), QSettings::NativeFormat);
    const QString command = openCommand(exePath);

    settings.setValue(progId + QStringLiteral("/."), QStringLiteral("Palune 媒体文件"));
    settings.setValue(progId + QStringLiteral("/DefaultIcon/."),
                      QStringLiteral("\"%1\",0").arg(QDir::toNativeSeparators(iconPathFor(exePath, suffix))));
    settings.setValue(progId + QStringLiteral("/shell/open/command/."), command);
    settings.setValue(QStringLiteral("Applications/") + kAppFile
                          + QStringLiteral("/shell/open/command/."),
                      command);

    const QString extKey = QLatin1Char('.') + suffix;
    settings.setValue(extKey + QStringLiteral("/OpenWithProgids/") + progId, QString());
    settings.setValue(QStringLiteral("Applications/") + kAppFile
                          + QStringLiteral("/SupportedTypes/") + extKey,
                      QString());
    settings.sync();

    const AssocPaths paths = assocPaths(classesRoot);
    QSettings caps(settingsPath(paths.capabilitiesRoot), QSettings::NativeFormat);
    caps.setValue(QStringLiteral("."), kAppName);
    caps.setValue(QStringLiteral("ApplicationName"), kAppName);
    caps.setValue(QStringLiteral("ApplicationDescription"),
                  QCoreApplication::translate("Palune", "Palune 媒体播放器"));
    caps.setValue(QStringLiteral("ApplicationIcon"),
                  QStringLiteral("\"%1\",0").arg(QDir::toNativeSeparators(iconPathFor(exePath, suffix))));
    caps.setValue(QStringLiteral("FileAssociations/") + extKey, progId);
    caps.sync();
}

void removeSuffix(const QString &classesRoot, const QString &suffix)
{
    const QString progId = progIdFor(suffix);
    QSettings settings(settingsPath(classesRoot), QSettings::NativeFormat);
    settings.remove(progId);
    const QString extKey = QLatin1Char('.') + suffix;
    settings.remove(extKey + QStringLiteral("/OpenWithProgids/") + progId);
    settings.remove(QStringLiteral("Applications/") + kAppFile
                    + QStringLiteral("/SupportedTypes/") + extKey);
    settings.sync();

    const AssocPaths paths = assocPaths(classesRoot);
    QSettings caps(settingsPath(paths.capabilitiesRoot), QSettings::NativeFormat);
    caps.remove(QStringLiteral("FileAssociations/") + extKey);
    caps.sync();
}

} // namespace

FileAssociationResult registerFileAssociations(const QString &exePath,
                                               const QString &classesRoot)
{
    // 全量注册等价于「所有支持的格式都勾选」。
    return applyFileAssociations(exePath, mediaSuffixes(), classesRoot);
}

FileAssociationResult applyFileAssociations(const QString &exePath,
                                            const QStringList &suffixes,
                                            const QString &classesRoot)
{
    FileAssociationResult result;
    if (exePath.isEmpty()) {
        result.errors << QStringLiteral("可执行文件路径为空");
        return result;
    }
    const QStringList selected = normalizedSuffixes(suffixes);
    // 允许一个都不选：等价于撤销所有关联（卸载/收窄范围）。
    if (selected.isEmpty()) {
        for (const QString &suffix : mediaSuffixes())
            removeSuffix(classesRoot, suffix);
        QSettings registered(settingsPath(assocPaths(classesRoot).registeredRoot),
                             QSettings::NativeFormat);
        registered.remove(QStringLiteral("RegisteredApplications/") + kAppName);
        registered.sync();
        Log::info(QStringLiteral("文件关联已全部撤销（%1）").arg(classesRoot));
        return result;
    }

    for (const QString &suffix : selected) {
        writeSuffix(exePath, classesRoot, suffix);
        result.written += 3;
    }
    // 取消勾选的格式：撤销已经写过的键，但不动任何默认程序设置。
    for (const QString &suffix : mediaSuffixes()) {
        if (!selected.contains(suffix))
            removeSuffix(classesRoot, suffix);
    }

    const AssocPaths paths = assocPaths(classesRoot);
    QSettings registered(settingsPath(paths.registeredRoot), QSettings::NativeFormat);
    registered.setValue(QStringLiteral("RegisteredApplications/") + kAppName,
                        paths.capabilitiesRoot);
    registered.sync();
    if (registered.status() != QSettings::NoError) {
        result.errors << QStringLiteral("写默认应用注册信息失败：%1").arg(paths.capabilitiesRoot);
        Log::error(QStringLiteral("默认应用注册失败：%1").arg(paths.capabilitiesRoot));
        return result;
    }
    result.written += 1;

    Log::info(QStringLiteral("文件关联已应用：%1 项（%2）")
                  .arg(result.written).arg(classesRoot));
    return result;
}

FileAssociationResult unregisterFileAssociations(const QString &classesRoot)
{
    FileAssociationResult result;
    QSettings settings(settingsPath(classesRoot), QSettings::NativeFormat);

    for (const QString &suffix : mediaSuffixes())
        removeSuffix(classesRoot, suffix);
    settings.remove(QStringLiteral("Applications/") + kAppFile);
    result.written += 2;

    settings.sync();
    if (settings.status() != QSettings::NoError) {
        result.errors << QStringLiteral("清理注册表失败：%1").arg(classesRoot);
        Log::error(QStringLiteral("文件关联清理失败：%1").arg(classesRoot));
        return result;
    }

    // 清理默认应用入口：RegisteredApplications 值 + Capabilities 整棵子树，
    // 不留孤儿 ProgID（各格式 ProgID 已在上面的循环里删除）。
    const AssocPaths paths = assocPaths(classesRoot);
    QSettings registered(settingsPath(paths.registeredRoot), QSettings::NativeFormat);
    registered.remove(QStringLiteral("RegisteredApplications/") + kAppName);
    registered.remove(kAppName);
    registered.sync();
    QSettings caps(settingsPath(paths.capabilitiesRoot), QSettings::NativeFormat);
    caps.clear();
    caps.sync();
    result.written += 2;

    if (registered.status() != QSettings::NoError) {
        result.errors << QStringLiteral("清理默认应用注册信息失败：%1").arg(paths.registeredRoot);
        Log::error(QStringLiteral("默认应用清理失败：%1").arg(paths.registeredRoot));
        return result;
    }

    Log::info(QStringLiteral("文件关联已清理（%1）").arg(classesRoot));
    return result;
}

QString currentDefaultHandler(const QString &suffix)
{
#if defined(Q_OS_WIN)
    const QString ext = QLatin1Char('.') + suffix.toLower();
    // 优先 UserChoice（用户在「默认应用」里的显式选择）；没有再退回 Classes 里的默认值。
    QSettings userChoice(
        QStringLiteral("HKEY_CURRENT_USER\\Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\")
            + ext + QStringLiteral("\\UserChoice"),
        QSettings::NativeFormat);
    const QString choice = userChoice.value(QStringLiteral("ProgId")).toString();
    if (!choice.isEmpty())
        return choice;
    QSettings classes(QStringLiteral("HKEY_CURRENT_USER\\Software\\Classes"), QSettings::NativeFormat);
    return classes.value(ext + QStringLiteral("/.")).toString();
#else
    Q_UNUSED(suffix)
    return QString();
#endif
}

} // namespace palune
