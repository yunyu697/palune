#include "ui/TrackCycler.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QHash>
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

QString languageName(const QString &lang)
{
    const QString code = lang.trimmed().toLower();
    if (code.isEmpty())
        return {};
    // 语言名是给人看的，取值走 translate()，英文界面才不会出现「英语 · SRT」这种混排。
    static const QHash<QString, const char *> names{
        {QStringLiteral("zh"), "中文"},
        {QStringLiteral("chi"), "中文"},
        {QStringLiteral("zho"), "中文"},
        {QStringLiteral("cmn"), "中文"},
        {QStringLiteral("zh-cn"), "简体中文"},
        {QStringLiteral("zh-tw"), "繁体中文"},
        {QStringLiteral("zh-hk"), "繁体中文"},
        {QStringLiteral("yue"), "粤语"},
        {QStringLiteral("en"), "英语"},
        {QStringLiteral("eng"), "英语"},
        {QStringLiteral("ja"), "日语"},
        {QStringLiteral("jpn"), "日语"},
        {QStringLiteral("ko"), "韩语"},
        {QStringLiteral("kor"), "韩语"},
        {QStringLiteral("fr"), "法语"},
        {QStringLiteral("fre"), "法语"},
        {QStringLiteral("fra"), "法语"},
        {QStringLiteral("de"), "德语"},
        {QStringLiteral("ger"), "德语"},
        {QStringLiteral("deu"), "德语"},
        {QStringLiteral("es"), "西班牙语"},
        {QStringLiteral("spa"), "西班牙语"},
        {QStringLiteral("ru"), "俄语"},
        {QStringLiteral("rus"), "俄语"},
        {QStringLiteral("it"), "意大利语"},
        {QStringLiteral("ita"), "意大利语"},
        {QStringLiteral("pt"), "葡萄牙语"},
        {QStringLiteral("por"), "葡萄牙语"},
        {QStringLiteral("th"), "泰语"},
        {QStringLiteral("tha"), "泰语"},
        {QStringLiteral("vi"), "越南语"},
        {QStringLiteral("vie"), "越南语"},
    };
    const auto it = names.constFind(code);
    if (it == names.constEnd())
        return code.toUpper(); // 未知语言码原样大写（und → UND），比留空更有辨识度。
    return QCoreApplication::translate("Palune", it.value());
}

QString codecName(const QString &codec)
{
    const QString code = codec.trimmed().toLower();
    if (code.isEmpty())
        return {};
    static const QHash<QString, QString> names{
        {QStringLiteral("subrip"), QStringLiteral("SRT")},
        {QStringLiteral("srt"), QStringLiteral("SRT")},
        {QStringLiteral("ass"), QStringLiteral("ASS")},
        {QStringLiteral("ssa"), QStringLiteral("ASS")},
        {QStringLiteral("webvtt"), QStringLiteral("VTT")},
        {QStringLiteral("mov_text"), QStringLiteral("TXT")},
        {QStringLiteral("hdmv_pgs_subtitle"), QStringLiteral("PGS")},
        {QStringLiteral("dvd_subtitle"), QStringLiteral("VOBSUB")},
        {QStringLiteral("dvb_subtitle"), QStringLiteral("DVB")},
        {QStringLiteral("aac"), QStringLiteral("AAC")},
        {QStringLiteral("ac3"), QStringLiteral("AC3")},
        {QStringLiteral("eac3"), QStringLiteral("EAC3")},
        {QStringLiteral("dts"), QStringLiteral("DTS")},
        {QStringLiteral("truehd"), QStringLiteral("TrueHD")},
        {QStringLiteral("flac"), QStringLiteral("FLAC")},
        {QStringLiteral("opus"), QStringLiteral("Opus")},
        {QStringLiteral("mp3"), QStringLiteral("MP3")},
        {QStringLiteral("vorbis"), QStringLiteral("Vorbis")},
    };
    return names.value(code, code);
}

QString labelFor(const QVariantMap &track)
{
    const bool isAudio = track.value(QStringLiteral("type")).toString() == QLatin1String("audio");
    const bool external = track.value(QStringLiteral("external")).toBool();
    const QString title = track.value(QStringLiteral("title")).toString().trimmed();
    QString primary = title;
    // 外挂字幕没有内嵌元数据，最有用的名字就是文件名（去掉目录）。
    if (primary.isEmpty() && external) {
        const QString file = track.value(QStringLiteral("externalFile")).toString();
        if (!file.isEmpty()) {
            const QString name = QFileInfo(file).completeBaseName();
            if (!name.isEmpty())
                primary = name;
        }
    }
    const QString lang = languageName(track.value(QStringLiteral("lang")).toString());
    const QString codec = codecName(track.value(QStringLiteral("codec")).toString());

    QStringList parts;
    if (!primary.isEmpty())
        parts << primary;
    if (!lang.isEmpty() && !primary.contains(lang, Qt::CaseInsensitive))
        parts << lang;
    if (!codec.isEmpty())
        parts << codec;
    if (parts.isEmpty()) {
        // 什么元数据都没有（常见于自己压的样片）：至少说清是内嵌还是外挂。
        if (isAudio)
            parts << QCoreApplication::translate("Palune", "内嵌音轨");
        else if (external)
            parts << QCoreApplication::translate("Palune", "外挂字幕");
        else
            parts << QCoreApplication::translate("Palune", "内嵌字幕");
        parts << QCoreApplication::translate("Palune", "第 %1 条")
                     .arg(track.value(QStringLiteral("id")).toInt());
    }
    if (track.value(QStringLiteral("forced")).toBool())
        parts << QCoreApplication::translate("Palune", "强制");
    return parts.join(QStringLiteral(" · "));
}

QString describeTrack(const QVariantMap &track)
{
    return labelFor(track);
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

namespace {

// 第二字幕的候选：排除主字幕正在用的那条，别的都能挂。
QList<int> secondaryCandidates(const QVariantList &tracks, int primaryId)
{
    QList<int> ids;
    for (const QVariant &value : tracks) {
        const int id = value.toMap().value(QStringLiteral("id")).toInt();
        if (id > 0 && id != primaryId)
            ids << id;
    }
    return ids;
}

QString secondaryOff() { return QCoreApplication::translate("Palune", "第二字幕已关闭"); }

} // namespace

TrackSwitch cycleSecondarySubtitle(const QVariantList &tracks, int currentId, int primaryId)
{
    TrackSwitch result;
    if (tracks.isEmpty()) {
        result.notice = noSubtitle();
        return result;
    }
    const QList<int> ids = secondaryCandidates(tracks, primaryId);
    if (ids.isEmpty()) {
        // 只有一条字幕：它已经在主字幕位置上，再挂第二字幕没有意义。
        result.notice = QCoreApplication::translate("Palune", "只有一条字幕，没有可作第二字幕的轨道");
        return result;
    }
    // 关 → 第一条候选；最后一条 → 关；否则下一条。
    int next = 0;
    const int pos = ids.indexOf(currentId);
    if (pos >= 0)
        next = pos + 1;
    if (next >= ids.size()) {
        result.trackId = -1;
        result.changed = true;
        result.notice = secondaryOff();
        return result;
    }
    const int id = ids.at(next);
    for (const QVariant &value : tracks) {
        const QVariantMap track = value.toMap();
        if (track.value(QStringLiteral("id")).toInt() != id)
            continue;
        result.trackId = id;
        result.changed = true;
        result.notice = QCoreApplication::translate("Palune", "第二字幕 %1/%2 · %3")
                            .arg(next + 1)
                            .arg(ids.size())
                            .arg(describeTrack(track));
        break;
    }
    return result;
}

TrackSwitch toggleSecondarySubtitle(const QVariantList &tracks, int currentId, int primaryId)
{
    TrackSwitch result;
    if (tracks.isEmpty()) {
        result.notice = noSubtitle();
        return result;
    }
    if (currentId >= 0) {
        result.trackId = -1;
        result.changed = true;
        result.notice = secondaryOff();
        return result;
    }
    const QList<int> ids = secondaryCandidates(tracks, primaryId);
    if (ids.isEmpty()) {
        result.notice = QCoreApplication::translate("Palune", "只有一条字幕，没有可作第二字幕的轨道");
        return result;
    }
    const int id = ids.first();
    for (const QVariant &value : tracks) {
        const QVariantMap track = value.toMap();
        if (track.value(QStringLiteral("id")).toInt() != id)
            continue;
        result.trackId = id;
        result.changed = true;
        result.notice = QCoreApplication::translate("Palune", "第二字幕已开启：%1")
                            .arg(describeTrack(track));
        break;
    }
    return result;
}

} // namespace trackcycle
} // namespace palune
