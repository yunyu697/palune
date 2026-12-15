#pragma once

#include <QString>

namespace palune {

// 版本阶段：正式版 > RC > beta > alpha（预发布按阶段权重排序）。
enum class VersionStage {
    Release,
    Alpha,
    Beta,
    Rc,
};

// 版本号：MAJOR.MINOR.PATCH[-alphaN|-betaN|-RCn]
// 硬约束：MINOR / PATCH <= 10；alpha / beta 编号 <= 10，RC 编号不设上限。
// 正式版不再限定于 1.0.0，任何 MAJOR.MINOR.PATCH 都是合法正式版（1.0.1、1.1.0……）。
struct Version {
    int major = 0;
    int minor = 0;
    int patch = 0;
    VersionStage stage = VersionStage::Release;
    int stageNumber = 0;    // 仅预发布时有效
    bool valid = false;

    static Version parse(const QString &text, QString *error = nullptr);
    QString toString() const;
    bool isPrerelease() const { return stage != VersionStage::Release; }
    bool operator>(const Version &other) const;
    bool operator<(const Version &other) const { return other > *this; }
    bool operator==(const Version &other) const;
};

// 版本号规则校验（脚本与单元测试共用同一判定）。
bool validateVersionRule(const Version &v, QString *error);

} // namespace palune