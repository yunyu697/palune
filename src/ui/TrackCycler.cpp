#include "ui/TrackCycler.h"

#include <QCoreApplication>
#include <QStringList>

namespace palune {
namespace trackcycle {

namespace {

int selectedIndex(const QVariantList &tracks)
{
    for (int i = 0; i < tracks.size(); ++i) {
        if (tracks.at(i).toMap().value(QStringLiteral("selected")).toBool())
            return i;
    }
    return -1;
}

QString noAudio() { return QCoreApplication::translate("Palune", "没有音轨"); }
QString noSubtitle() { return QCoreApplication::translate("Palune", "没有字幕轨"); }
QString subtitleOff() { return QCoreApplication::translate("Palune", "字幕已关闭"); }

} // namespace

QString describeTrack(const QVariantMap &track)
{
    QStringList parts;
    const QString title = track.value(QStringLiteral("title")).toString();
    const QString lang = track.value(QStringLiteral("lang")).toString();
    const QString codec = track.value(QStringLiteral("codec")).toString();
    if (!title.isEmpty())
        parts << title;
    if (!lang.isEmpty())
        parts << lang;
    if (!codec.isEmpty())
        parts << codec;
    if (parts.isEmpty()) {
        return QCoreApplication::translate("Palune", "轨道 %1")
            .arg(track.value(QStringLiteral("id")).toInt());
    }
    return parts.join(QStringLiteral(" · "));
}

TrackSwitch cycleAudio(const QVariantList &tracks)
{
    TrackSwitch result;
    if (tracks.isEmpty()) {
        result.notice = noAudio();
        return result;
    }
    if (tracks.size() == 1) {
        result.notice = QCoreApplication::translate("Palune", "仅 1 条音轨：%1")
                            .arg(describeTrack(tracks.first().toMap()));
        return result;
    }
    const int current = selectedIndex(tracks);
    const int next = (current + 1) % tracks.size();
    const QVariantMap track = tracks.at(next).toMap();
    result.trackId = track.value(QStringLiteral("id")).toInt();
    result.changed = result.trackId > 0;
    result.notice = QCoreApplication::translate("Palune", "音轨 %1/%2 · %3")
                        .arg(next + 1)
                        .arg(tracks.size())
                        .arg(describeTrack(track));
    return result;
}

TrackSwitch cycleSubtitle(const QVariantList &tracks)
{
    TrackSwitch result;
    if (tracks.isEmpty()) {
        result.notice = noSubtitle();
        return result;
    }
    const int current = selectedIndex(tracks);
    // 未选中 → 选第一条；已是最后一条 → 关闭；否则下一条。
    const int next = current < 0 ? 0 : current + 1;
    if (next >= tracks.size()) {
        result.trackId = -1;
        result.changed = true;
        result.notice = subtitleOff();
        return result;
    }
    const QVariantMap track = tracks.at(next).toMap();
    result.trackId = track.value(QStringLiteral("id")).toInt();
    result.changed = result.trackId > 0;
    result.notice = QCoreApplication::translate("Palune", "字幕 %1/%2 · %3")
                        .arg(next + 1)
                        .arg(tracks.size())
                        .arg(describeTrack(track));
    return result;
}

TrackSwitch toggleSubtitle(const QVariantList &tracks)
{
    TrackSwitch result;
    if (tracks.isEmpty()) {
        result.notice = noSubtitle();
        return result;
    }
    if (selectedIndex(tracks) >= 0) {
        result.trackId = -1;
        result.changed = true;
        result.notice = subtitleOff();
        return result;
    }
    const QVariantMap track = tracks.first().toMap();
    result.trackId = track.value(QStringLiteral("id")).toInt();
    result.changed = result.trackId > 0;
    result.notice = QCoreApplication::translate("Palune", "字幕已开启：%1")
                        .arg(describeTrack(track));
    return result;
}

} // namespace trackcycle
} // namespace palune
