#pragma once

#include <QString>
#include <QVariantList>
#include <QVariantMap>

namespace palune {

// 音轨 / 字幕循环切换的纯逻辑：只决定「下一条选哪条、给用户提示什么」，
// 不直接调用播放器。WindowController 负责把结果写回 mpv 并弹出 OSD。
// 抽成纯函数是为了让「切轨有没有反馈、切到第几条」能被单元测试断言。
namespace trackcycle {

struct TrackSwitch {
    int trackId = -1;   // -1 表示关闭字幕；changed=false 时无意义
    bool changed = false;
    QString notice;     // 用户可见提示（走既有 toast 通道）
};

// 「标题 · 语言 · 编码」，字段都缺省时退回「轨道 N」。
QString describeTrack(const QVariantMap &track);

TrackSwitch cycleAudio(const QVariantList &tracks);
TrackSwitch cycleSubtitle(const QVariantList &tracks);
TrackSwitch toggleSubtitle(const QVariantList &tracks);

} // namespace trackcycle
} // namespace palune
