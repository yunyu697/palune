#include "subtitle/SubtitleSearch.h"

#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QRegularExpression>
#include <QStringList>

namespace palune {
namespace {

// 片名后面常见的噪音标记。命中即从该处截断——「星际穿越.2014.2160p」里
// 只有前半截是片名，后半截是编码信息，拿它当查询词一条字幕也搜不到。
bool isNoiseToken(const QString &token)
{
    static const QStringList kNoise = {
        QStringLiteral("2160p"), QStringLiteral("1080p"), QStringLiteral("1080i"),
        QStringLiteral("720p"), QStringLiteral("576p"), QStringLiteral("480p"),
        QStringLiteral("4k"), QStringLiteral("8k"), QStringLiteral("uhd"),
        QStringLiteral("web"), QStringLiteral("webdl"), QStringLiteral("webrip"),
        QStringLiteral("web-dl"), QStringLiteral("bluray"), QStringLiteral("blu-ray"),
        QStringLiteral("bdrip"), QStringLiteral("brrip"), QStringLiteral("dvdrip"),
        QStringLiteral("hdrip"), QStringLiteral("hdtv"), QStringLiteral("remux"),
        QStringLiteral("x264"), QStringLiteral("x265"), QStringLiteral("h264"),
        QStringLiteral("h265"), QStringLiteral("hevc"), QStringLiteral("avc"),
        QStringLiteral("10bit"), QStringLiteral("8bit"), QStringLiteral("hdr"),
        QStringLiteral("hdr10"), QStringLiteral("dolby"), QStringLiteral("dv"),
        QStringLiteral("ddp"), QStringLiteral("dd"), QStringLiteral("ac3"),
        QStringLiteral("aac"), QStringLiteral("dts"), QStringLiteral("flac"),
        QStringLiteral("atmos"), QStringLiteral("truehd"),
        QStringLiteral("proper"), QStringLiteral("repack"), QStringLiteral("extended"),
        QStringLiteral("internal"), QStringLiteral("complete"),
        // 中文发布组常用的标记：这些字眼出现在片名里就等于观众看不到字幕，
        // 只有「中字/简繁」这种标签会带它们，所以一并当噪音。
        QStringLiteral("中字"), QStringLiteral("简繁"), QStringLiteral("简体"),
        QStringLiteral("繁体"), QStringLiteral("双语"), QStringLiteral("字幕"),
        QStringLiteral("国语"), QStringLiteral("粤语"), QStringLiteral("国粤"),
    };
    return kNoise.contains(token.toLower());
}

// 去掉方括号/圆括号/【】里的内容：`[GROUP]`、`(1080p)`、`【中字】` 基本都是发行标记。
QString stripBrackets(QString text)
{
    static const QRegularExpression kRound(QStringLiteral(R"(\([^)]*\))"));
    static const QRegularExpression kSquare(QStringLiteral(R"(\[[^\]]*\])"));
    static const QRegularExpression kCjk(QStringLiteral(R"(【[^】]*】)"));
    text.remove(kRound);
    text.remove(kSquare);
    text.remove(kCjk);
    return text;
}

QString normalizeSpaces(QString text)
{
    static const QRegularExpression kDots(QStringLiteral(R"([._]+)"));
    text.replace(kDots, QStringLiteral(" "));
    text.replace(QChar(0x3000), QChar(' '));
    static const QRegularExpression kMulti(QStringLiteral(R"(\s+)"));
    text.replace(kMulti, QStringLiteral(" "));
    return text.trimmed();
}

// 按噪音词截断：逐个 token 看，第一个噪音词之前的部分才是片名。
QString cutAtNoise(const QString &text)
{
    const QStringList tokens = text.split(QChar(' '), Qt::SkipEmptyParts);
    QStringList kept;
    for (const QString &token : tokens) {
        if (isNoiseToken(token))
            break;
        kept << token;
    }
    return kept.join(QChar(' '));
}

QString stripTrailingSeparators(QString text)
{
    while (!text.isEmpty()) {
        const QChar last = text.back();
        if (last == QChar('-') || last == QChar('_') || last == QChar('.')
            || last.isSpace()) {
            text.chop(1);
            continue;
        }
        break;
    }
    return text;
}

} // namespace

MediaName parseMediaName(const QString &path)
{
    MediaName out;
    const QString stem = QFileInfo(path).completeBaseName();
    if (stem.isEmpty())
        return out;

    QString work = stripBrackets(stem);
    work = normalizeSpaces(work);

    // 季集：S01E02 / 1x02 / 第 2 季 第 3 集（含「第 3 话」）
    static const QRegularExpression kSe(QStringLiteral(R"(\bS(\d{1,2})\s*E(\d{1,3})\b)"),
                                        QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression kX(QStringLiteral(R"(\b(\d{1,2})\s*x\s*(\d{1,3})\b)"));
    static const QRegularExpression kCjkSeason(QStringLiteral(R"(第\s*(\d{1,2})\s*季)"));
    static const QRegularExpression kCjkEpisode(QStringLiteral(R"(第\s*(\d{1,3})\s*[集话話])"));

    QString titlePart = work;
    QRegularExpressionMatch m = kSe.match(work);
    if (m.hasMatch()) {
        out.season = m.captured(1).toInt();
        out.episode = m.captured(2).toInt();
        out.episodic = true;
        titlePart = work.left(m.capturedStart());
    } else if ((m = kX.match(work)).hasMatch()) {
        out.season = m.captured(1).toInt();
        out.episode = m.captured(2).toInt();
        out.episodic = true;
        titlePart = work.left(m.capturedStart());
    } else {
        const QRegularExpressionMatch seasonMatch = kCjkSeason.match(work);
        const QRegularExpressionMatch episodeMatch = kCjkEpisode.match(work);
        if (seasonMatch.hasMatch() || episodeMatch.hasMatch()) {
            out.episodic = true;
            if (seasonMatch.hasMatch())
                out.season = seasonMatch.captured(1).toInt();
            if (episodeMatch.hasMatch())
                out.episode = episodeMatch.captured(1).toInt();
            const int cut = seasonMatch.hasMatch() && episodeMatch.hasMatch()
                                ? qMin(seasonMatch.capturedStart(), episodeMatch.capturedStart())
                                : (seasonMatch.hasMatch() ? seasonMatch.capturedStart()
                                                          : episodeMatch.capturedStart());
            titlePart = work.left(cut);
        }
    }

    // 没有季集标记、但形如「剧名 - 02」的国产剧/番剧命名：把尾巴上的小数字当集号。
    if (!out.episodic) {
        static const QRegularExpression kDashEpisode(
            QStringLiteral(R"(^(.*\S)\s*[-–—]\s*(\d{1,3})(?!\d)\s*$)"));
        const QRegularExpressionMatch dash = kDashEpisode.match(titlePart);
        if (dash.hasMatch() && !dash.captured(1).contains(QRegularExpression(QStringLiteral(R"(\d{4})")))) {
            titlePart = dash.captured(1);
            out.episode = dash.captured(2).toInt();
            out.episodic = true;
        }
    }

    // 年份：4 位数，排除已经被当成集号的情况。只在片名之后的尾巴里找，
    // 避免把「2012」「1917」这种纯数字片名当年份；找到后片名从年份处截断，
    // 否则「Interstellar.2014.2160p」会带着 2014 去搜。
    static const QRegularExpression kYear(QStringLiteral(R"(\b(19\d{2}|20\d{2})\b)"));
    // 剧集从「季集标记之后」开始找（前面可能已有集号）；电影从 0 开始找。
    const QRegularExpressionMatch yearMatch = kYear.match(work, out.episodic ? titlePart.length() : 0);
    if (yearMatch.hasMatch()) {
        if (yearMatch.capturedStart() == 0) {
            // 「2012」「1917」这类纯数字片名：开头这个数字是片名本体，不是年份。
            out.year = 0;
        } else {
            out.year = yearMatch.captured(1).toInt();
            titlePart = work.left(yearMatch.capturedStart());
        }
    }

    QString title = cutAtNoise(stripTrailingSeparators(normalizeSpaces(titlePart)));
    if (title.isEmpty()) {
        // 整个文件名都是噪音（例如「1080p.mkv」）：退回未截断的主干，
        // 空查询词会让在线接口直接 400，宁可搜个不精确的也不能空着。
        title = stripTrailingSeparators(normalizeSpaces(stripBrackets(stem)));
    }
    out.title = title;
    return out;
}

QString subtitleQuery(const QString &title)
{
    QString query = normalizeSpaces(title);
    // 查询词里的 `&`、`+`、`#` 会被当成 URL 结构，换空格。
    query.replace(QChar('&'), QChar(' '));
    query.replace(QChar('+'), QChar(' '));
    query.replace(QChar('#'), QChar(' '));
    return normalizeSpaces(query);
}

int scoreSubtitleCandidate(const QString &candidateName, const QString &query,
                           int season, int episode)
{
    if (candidateName.isEmpty() || query.isEmpty())
        return -1;

    const QString candidate = candidateName.toLower();
    const QString needle = query.toLower();

    int score = 0;
    if (candidate.contains(needle))
        score += 6; // 整串命中：最可信

    // 逐词命中：中文片名通常只有一个「词」，英文片名则按空格拆。
    const QStringList words = needle.split(QChar(' '), Qt::SkipEmptyParts);
    int hits = 0;
    for (const QString &word : words) {
        if (word.size() < 2 && words.size() > 1)
            continue;
        if (candidate.contains(word))
            ++hits;
    }
    score += hits * 2;

    if (hits == 0 && score == 0)
        return -1; // 一个词都不沾，说明是别的片

    if (episode > 0) {
        // 集号在文件名里可以是 E02 / 02 / 第2集，三种都认。
        const QString padded = QStringLiteral("%1").arg(episode, 2, 10, QChar('0'));
        const bool sameEpisode = candidate.contains(QStringLiteral("e%1").arg(padded))
                                 || candidate.contains(QStringLiteral("e%1").arg(episode))
                                 || candidate.contains(QStringLiteral("%1x").arg(season > 0 ? season : 1))
                                 || candidate.contains(QStringLiteral("第%1集").arg(episode))
                                 || candidate.contains(QStringLiteral("第%1话").arg(episode))
                                 || candidate.contains(QStringLiteral(" %1 ").arg(padded));
        score += sameEpisode ? 5 : -3;
    }
    if (season > 0) {
        const QString padded = QStringLiteral("%1").arg(season, 2, 10, QChar('0'));
        if (candidate.contains(QStringLiteral("s%1").arg(padded))
            || candidate.contains(QStringLiteral("第%1季").arg(season)))
            score += 2;
    }
    return score;
}

QString subtitleFileName(const QString &title, int season, int episode,
                         const QString &language, const QString &extension)
{
    static const QRegularExpression kBad(QStringLiteral(R"([\\/:*?"<>|])"));
    static const QRegularExpression kSpace(QStringLiteral(R"(\s+)"));

    QString base = title;
    base.remove(kBad);
    base.replace(kSpace, QStringLiteral("."));
    // 片名整段都是非法字符时先兜一个底，否则后面只拼出「.E03.srt」这种隐藏文件式名字。
    if (base.isEmpty())
        base = QStringLiteral("subtitle");

    if (season > 0 && episode > 0)
        base += QStringLiteral(".S%1E%2").arg(season, 2, 10, QChar('0'))
                    .arg(episode, 2, 10, QChar('0'));
    else if (episode > 0)
        base += QStringLiteral(".E%1").arg(episode, 2, 10, QChar('0'));

    QString lang = language;
    lang = lang.trimmed();
    lang.remove(kBad);
    if (!lang.isEmpty())
        base += QLatin1Char('.') + lang;

    if (base.isEmpty())
        base = QStringLiteral("subtitle");

    // Windows 上文件名不能以点或空格结尾。
    while (base.endsWith(QChar('.')) || base.endsWith(QChar(' ')))
        base.chop(1);

    QString ext = extension;
    if (ext.isEmpty())
        ext = QStringLiteral("srt");
    if (!ext.startsWith(QChar('.')))
        ext.prepend(QChar('.'));
    return base + ext.toLower();
}

QString subtitleExtension(const QString &path)
{
    static const QStringList kExt = {
        QStringLiteral(".srt"), QStringLiteral(".ass"), QStringLiteral(".ssa"),
        QStringLiteral(".vtt"), QStringLiteral(".sub"), QStringLiteral(".sup"),
        QStringLiteral(".idx"),
    };
    const QString lower = path.toLower();
    for (const QString &ext : kExt) {
        if (lower.endsWith(ext))
            return ext;
    }
    return QString();
}

bool isSubtitlePath(const QString &path)
{
    return !subtitleExtension(path).isEmpty();
}

QVariantList parseOpenSubtitlesSearch(const QByteArray &json)
{
    QVariantList out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject())
        return out;

    const QJsonArray items = doc.object().value(QStringLiteral("data")).toArray();
    for (const QJsonValue &value : items) {
        const QJsonObject attributes = value.toObject().value(QStringLiteral("attributes")).toObject();
        const QJsonArray files = attributes.value(QStringLiteral("files")).toArray();
        if (files.isEmpty())
            continue;
        const QJsonObject file = files.first().toObject();
        const QJsonObject feature =
            attributes.value(QStringLiteral("feature_details")).toObject();

        QVariantMap row;
        row.insert(QStringLiteral("source"), QStringLiteral("online"));
        row.insert(QStringLiteral("fileId"), file.value(QStringLiteral("file_id")).toInt());
        row.insert(QStringLiteral("fileName"), file.value(QStringLiteral("file_name")).toString());
        row.insert(QStringLiteral("language"), attributes.value(QStringLiteral("language")).toString());
        row.insert(QStringLiteral("release"), attributes.value(QStringLiteral("release")).toString());
        row.insert(QStringLiteral("title"), feature.value(QStringLiteral("title")).toString());
        row.insert(QStringLiteral("year"), feature.value(QStringLiteral("year")).toInt());
        row.insert(QStringLiteral("season"), feature.value(QStringLiteral("season_number")).toInt());
        row.insert(QStringLiteral("episode"), feature.value(QStringLiteral("episode_number")).toInt());
        row.insert(QStringLiteral("downloads"),
                   attributes.value(QStringLiteral("download_count")).toInt());
        row.insert(QStringLiteral("zip"),
                   row.value(QStringLiteral("fileName")).toString().endsWith(
                       QStringLiteral(".zip"), Qt::CaseInsensitive));
        out.append(row);
    }
    return out;
}

QVariantMap parseOpenSubtitlesDownload(const QByteArray &json)
{
    QVariantMap out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject())
        return out;
    const QJsonObject obj = doc.object();
    const QString link = obj.value(QStringLiteral("link")).toString();
    if (link.isEmpty())
        return out;
    out.insert(QStringLiteral("link"), link);
    out.insert(QStringLiteral("fileName"), obj.value(QStringLiteral("file_name")).toString());
    return out;
}

} // namespace palune