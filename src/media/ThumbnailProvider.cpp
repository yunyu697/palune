#include "media/ThumbnailProvider.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QStandardPaths>
#include <QTemporaryFile>

#if defined(Q_OS_WIN)
#include <windows.h>
#include <shobjidl.h>
#include <shellapi.h>
#endif

namespace palune {

QImage ThumbnailProvider::load(const QString &path, const QSize &size)
{
#if defined(Q_OS_WIN)
    if (!QFileInfo::exists(path))
        return {};

    const bool initialized = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
    IShellItemImageFactory *factory = nullptr;
    QImage image;
    const std::wstring native = QDir::toNativeSeparators(path).toStdWString();
    HRESULT hr = SHCreateItemFromParsingName(native.c_str(), nullptr,
                                             IID_PPV_ARGS(&factory));
    if (SUCCEEDED(hr) && factory) {
        HBITMAP bitmap = nullptr;
        SIZE requested = {size.width(), size.height()};
        hr = factory->GetImage(requested, SIIGBF_THUMBNAILONLY | SIIGBF_BIGGERSIZEOK,
                               &bitmap);
        if (SUCCEEDED(hr) && bitmap) {
            image = QImage::fromHBITMAP(bitmap);
            DeleteObject(bitmap);
        }
        factory->Release();
    }
    if (initialized)
        CoUninitialize();
    return image;
#else
    if (!QFileInfo::exists(path))
        return {};

    // macOS/Linux 没有统一的 shell 缩略图接口：优先用 ffmpeg 抽一帧。
    // ffmpeg 不在 PATH 时再找应用目录（发布包可自带），都没有就回退占位图。
    QString ffmpeg = QStandardPaths::findExecutable(QStringLiteral("ffmpeg"));
    if (ffmpeg.isEmpty()) {
        const QString bundled = QCoreApplication::applicationDirPath()
                              + QStringLiteral("/ffmpeg");
        if (QFileInfo::exists(bundled))
            ffmpeg = bundled;
    }
    if (ffmpeg.isEmpty())
        return {};

    QTemporaryFile temp(QDir::tempPath() + QStringLiteral("/palune-thumb-XXXXXX.jpg"));
    temp.setAutoRemove(false);
    if (!temp.open())
        return {};
    const QString target = temp.fileName();
    temp.close();

    auto extract = [&](const QString &seek) {
        QProcess process;
        process.start(ffmpeg, {QStringLiteral("-hide_banner"), QStringLiteral("-loglevel"),
                               QStringLiteral("error"), QStringLiteral("-ss"), seek,
                               QStringLiteral("-i"), path, QStringLiteral("-frames:v"),
                               QStringLiteral("1"), QStringLiteral("-vf"),
                               QStringLiteral("scale=%1:-2").arg(qMax(64, size.width())),
                               QStringLiteral("-y"), target});
        return process.waitForFinished(15000) && process.exitStatus() == QProcess::NormalExit
            && process.exitCode() == 0;
    };
    bool ok = extract(QStringLiteral("1"));
    if (!ok)
        ok = extract(QStringLiteral("0"));

    QImage image;
    if (ok)
        image.load(target);
    QFile::remove(target);
    return image;
#endif
}

bool ThumbnailProvider::save(const QString &sourcePath, const QString &targetFile, const QSize &size)
{
    QImage image = load(sourcePath, size);
    if (image.isNull())
        return false;
    // 等比铺满目标框后居中裁切，保证海报墙网格整齐。
    const QImage scaled = image.scaled(size, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
    const QRect crop((scaled.width() - size.width()) / 2, (scaled.height() - size.height()) / 2,
                     size.width(), size.height());
    QDir().mkpath(QFileInfo(targetFile).absolutePath());
    return scaled.copy(crop).save(targetFile, "JPG", 86);
}

} // namespace palune
