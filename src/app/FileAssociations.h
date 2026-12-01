#pragma once

#include <QString>
#include <QStringList>

namespace palune {

struct FileAssociationResult {
    int written = 0;
    QStringList errors;
    bool ok() const { return errors.isEmpty(); }
};

// 双击视频直接用 Palune 打开所需的 HKCU 注册（只写「打开方式」级别，从不改默认值/UserChoice）：
//   <root>\Palune.<ext>\{DefaultIcon,shell\open\command}
//   <root>\.<ext>\OpenWithProgids\Palune.<ext>
//   <root>\Applications\Palune.exe\{shell\open\command,SupportedTypes}
//   以及 RegisteredApplications + Capabilities（Windows「默认应用」候选）。
// classesRoot 默认 Software\Classes；测试可传隔离子键，避免污染真实文件关联。
FileAssociationResult registerFileAssociations(
    const QString &exePath,
    const QString &classesRoot = QStringLiteral("Software\\Classes"));

// 按用户勾选的格式写关联；未勾选的格式会撤销已写键（不动默认程序）。
FileAssociationResult applyFileAssociations(
    const QString &exePath,
    const QStringList &suffixes,
    const QString &classesRoot = QStringLiteral("Software\\Classes"));

// 卸载时整组清理：所有格式 ProgID、Applications 入口、Capabilities 与 RegisteredApplications。
FileAssociationResult unregisterFileAssociations(
    const QString &classesRoot = QStringLiteral("Software\\Classes"));

// 查询某扩展名当前默认处理程序（UserChoice 优先，其次 Classes 默认值）。
QString currentDefaultHandler(const QString &suffix);

} // namespace palune
