#pragma once

#include <QString>
#include <QStringList>
#include <QVariantList>

namespace palune {

// 一次拖放 / 粘贴的展开结果。
// 之所以单独成模块：拖入与粘贴走同一套「文本或地址 → 可播放项」的规则，
// 而这套规则（递归、自然序、上限、去重）必须有单测，不能躲在 WindowController 的匿名命名空间里。
struct DropExpansion {
    QStringList media;      // 去重后的可播放项：本地绝对路径或网络地址
    QStringList subtitles;  // 顺带拖进来的外挂字幕
    int directories = 0;    // 实际读过的目录数（含子目录），用于提示「从 N 个文件夹收进 M 个文件」
    int skipped = 0;        // 因数量上限被丢弃的媒体文件数
};

// 带 scheme 且不是 file: 的地址（http/rtsp/rtmp…），入队后直接交给后端。
bool isRemoteUrl(const QString &path);

// 拖入语义（4.6.1）：设置项 + 按住 Shift 的修饰键 → 是否「只入队、不打断当前播放」。
// 抽成纯函数是为了让这条判定能被单测一次走完四种组合；写在 WindowController 里
// 就只能靠人手拖四次，而"Shift 取反"这种逻辑一旦写错，肉眼很难发现。
bool dropAppendOnly(const QString &preference, bool shiftHeld);

// 目录会递归展开：最多 kMaxDepth 层、最多 kMaxFiles 个媒体文件。
// 同一个目录里先按自然序取文件，再按自然序进子目录——这样「E02 排在 E10 前面」，
// 而整棵树的前后顺序也符合用户对文件夹的直觉。
DropExpansion expandDropUrls(const QVariantList &urls);

// 粘贴文本 → 地址列表：按行拆、剥掉资源管理器「复制为路径」加的引号。
// 只做拆分，不做存在性校验（校验在展开阶段统一做）。
QStringList splitPastedPaths(const QString &text);

} // namespace palune