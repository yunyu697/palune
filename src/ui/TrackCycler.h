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

// 「标题 · 语言 · 编码」，字段都缺省时退回「内嵌字幕 · 第 N 条」。
// 轨道列表、切轨提示、设置页都用它，避免同一个字幕在三个地方有三种叫法。
QString describeTrack(const QVariantMap &track);

// 语言代码 → 中文名（zh/chi/zho→中文、en→英语…），认不出时原样大写返回。
QString languageName(const QString &lang);
// 编解码器 → 人话（subrip→SRT、hdmv_pgs_subtitle→PGS…），认不出时原样返回。
QString codecName(const QString &codec);
// 一条轨道的可读名：标题 / 外挂文件名 / 语言名 / 编码，最后补「强制」标记。
QString labelFor(const QVariantMap &track);

TrackSwitch cycleAudio(const QVariantList &tracks);
TrackSwitch cycleSubtitle(const QVariantList &tracks);
TrackSwitch toggleSubtitle(const QVariantList &tracks);
// 第二字幕：-1 关闭。主字幕轨占着的那条不再重复选（同一个 sid 挂两次等于没双字幕）。
TrackSwitch cycleSecondarySubtitle(const QVariantList &tracks, int currentId, int primaryId);
TrackSwitch toggleSecondarySubtitle(const QVariantList &tracks, int currentId, int primaryId);

} // namespace trackcycle
} // namespace palune
