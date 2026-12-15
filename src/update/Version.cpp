#include "update/Version.h"

#include <QRegularExpression>

namespace palune {

namespace {

// MAJOR.MINOR.PATCH 之后可选阶段后缀：alphaN / betaN / RCn（大小写都接受，Rc 归一化为 RC）。
const QRegularExpression kPattern(
    QStringLiteral("^(?<major>0|[1-9]\\d*)\\.(?<minor>0|[1-9]\\d*)\\.(?<patch>0|[1-9]\\d*)"
                   "(?:-(?<stage>alpha|beta|rc|RC)(?<num>[1-9]\\d*))?$"));

int stageRank(VersionStage s)
{
    switch (s) {
    case VersionStage::Release:
        return 4;
    case VersionStage::Rc:
        return 3;
    case VersionStage::Beta:
        return 2;
    case VersionStage::Alpha:
        return 1;
    }
    return 0;
}

VersionStage stageFromTag(const QString &tag)
{
    const QString lower = tag.toLower();
    if (lower == QStringLiteral("alpha"))
        return VersionStage::Alpha;
    if (lower == QStringLiteral("beta"))
        return VersionStage::Beta;
    return VersionStage::Rc;
}

QString stageTag(VersionStage s)
{
    switch (s) {
    case VersionStage::Alpha:
        return QStringLiteral("alpha");
    case VersionStage::Beta:
        return QStringLiteral("beta");
    case VersionStage::Rc:
        return QStringLiteral("RC");
    case VersionStage::Release:
        break;
    }
    return QString();
}

} // namespace

Version Version::parse(const QString &text, QString *error)
{
    Version v;
    const QString trimmed = text.trimmed();
    const auto m = kPattern.match(trimmed);
    if (!m.hasMatch()) {
        if (error)
            *error = QStringLiteral("版本号格式不合法：%1（应为 MAJOR.MINOR.PATCH 或 "
                                    "MAJOR.MINOR.PATCH-alphaN/betaN/RCn）")
                         .arg(trimmed);
        return v;
    }
    v.major = m.captured("major").toInt();
    v.minor = m.captured("minor").toInt();
    v.patch = m.captured("patch").toInt();
    if (m.captured("stage").isEmpty()) {
        v.stage = VersionStage::Release;
        v.stageNumber = 0;
    } else {
        v.stage = stageFromTag(m.captured("stage"));
        v.stageNumber = m.captured("num").toInt();
    }
    v.valid = true;
    if (error)
        validateVersionRule(v, error);
    return v;
}

QString Version::toString() const
{
    QString s = QStringLiteral("%1.%2.%3").arg(major).arg(minor).arg(patch);
    if (isPrerelease())
        s += QStringLiteral("-%1%2").arg(stageTag(stage)).arg(stageNumber);
    return s;
}

bool Version::operator==(const Version &o) const
{
    return major == o.major && minor == o.minor && patch == o.patch
        && stage == o.stage && stageNumber == o.stageNumber;
}

bool Version::operator>(const Version &o) const
{
    if (major != o.major) return major > o.major;
    if (minor != o.minor) return minor > o.minor;
    if (patch != o.patch) return patch > o.patch;
    // 同号版本按阶段推进：alpha < beta < RC < 正式版
    if (stageRank(stage) != stageRank(o.stage))
        return stageRank(stage) > stageRank(o.stage);
    if (stage == VersionStage::Release)
        return false;
    return stageNumber > o.stageNumber;
}

bool validateVersionRule(const Version &v, QString *error)
{
    auto fail = [&](const QString &msg) {
        if (error) *error = msg;
        return false;
    };
    if (!v.valid)
        return fail(QStringLiteral("版本号无法解析"));
    if (v.minor > 10)
        return fail(QStringLiteral("MINOR 段不得超过 10：%1").arg(v.minor));
    if (v.patch > 10)
        return fail(QStringLiteral("PATCH 段不得超过 10：%1").arg(v.patch));
    if (v.stage == VersionStage::Alpha || v.stage == VersionStage::Beta) {
        if (v.stageNumber < 1 || v.stageNumber > 10)
            return fail(QStringLiteral("%1 编号必须在 1..10：%2")
                            .arg(stageTag(v.stage))
                            .arg(v.stageNumber));
    }
    // RC 序号不设上限，正则已保证是 >= 1 的正整数。
    return true;
}

} // namespace palune