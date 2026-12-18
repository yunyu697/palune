#pragma once

#include <QByteArray>
#include <QString>
#include <QVariantList>

namespace palune {

// 从片源文件名里读出来的「这片叫什么、第几季第几集」。
// 在线字幕站的检索是纯文本的，节目名给错就一条也搜不到，所以这一步必须是可测的纯函数：
// 解析规则散在 UI 层里，任何人改一次排序就会悄悄搜出别的东西。
struct MediaName {
    QString title;          // 清洗后的片名（保留中文、日文假名、拉丁字母与数字）
    int season = 0;         // 0 表示不是剧集或没写季
    int episode = 0;        // 0 表示没有集号
    int year = 0;           // 0 表示没写年份
    bool episodic = false;  // 命中了季集模式
};

// 片名解析：
//   Show.S01E02.1080p.WEB-DL.DDP5.1.x264-GROUP.mkv   → {Show, 1, 2, episodic}
//   Show - 1x02 [1080p].mkv                          → {Show, 1, 2, episodic}
//   [GROUP] 剧名 - 02 [1080p].mkv                    → {剧名, 0, 2, episodic}
//   电影.Title.2014.2160p.mkv                        → {电影 Title, 0, 0, 2014}
MediaName parseMediaName(const QString &path);

// 把片名压成可直接拼进 URL 的查询词：去括号集团名、保留内部空格。
QString subtitleQuery(const QString &title);

// 候选排序：同季同集 > 同片名 > 关键词命中；语言与格式只作加权，不参与筛选。
// 返回 -1 表示与查询词完全无关（片名一个词都不沾），这类结果不该出现在列表里。
int scoreSubtitleCandidate(const QString &candidateName, const QString &query,
                           int season, int episode);

// 落盘文件名：片名 + 季集 + 语言 + 扩展名，去掉 Windows 不允许的字符与结尾空格/点。
QString subtitleFileName(const QString &title, int season, int episode,
                         const QString &language, const QString &extension);

// 字幕扩展名（含点，小写）；不是字幕返回空串。
QString subtitleExtension(const QString &path);
bool isSubtitlePath(const QString &path);

// OpenSubtitles REST v1 的搜索结果解析。单独抽出来是为了能在没有网络和 key 的情况下单测：
// 返回项字段 {source="online", fileId, fileName, language, release, title, year,
//             season, episode, downloads, zip}
QVariantList parseOpenSubtitlesSearch(const QByteArray &json);

// /download 接口返回的临时下载地址与文件名：{link, fileName}；失败返回空 map。
QVariantMap parseOpenSubtitlesDownload(const QByteArray &json);

} // namespace palune