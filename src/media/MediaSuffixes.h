#pragma once

#include <QStringList>

namespace palune {

// 媒体扩展名唯一来源：媒体库扫描、拖放识别、文件关联注册共用一份，避免三处漂移。
inline const QStringList &mediaSuffixes()
{
    static const QStringList list = {
        QStringLiteral("mp4"), QStringLiteral("mkv"), QStringLiteral("mov"), QStringLiteral("webm"),
        QStringLiteral("avi"), QStringLiteral("ts"), QStringLiteral("m2ts"), QStringLiteral("flv"),
        QStringLiteral("wmv"), QStringLiteral("mpg"), QStringLiteral("mpeg"), QStringLiteral("ogv"),
        QStringLiteral("m4a"), QStringLiteral("mp3"), QStringLiteral("flac"), QStringLiteral("wav"),
        QStringLiteral("aac"), QStringLiteral("opus")
    };
    return list;
}

} // namespace palune
