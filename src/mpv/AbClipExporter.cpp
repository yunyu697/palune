#include "mpv/AbClipExporter.h"

#include "diag/Log.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLibrary>
#include <QMetaObject>
#include <QPointer>

#include <cstdint>

namespace palune {
namespace {

// 只用到 encode 需要的几个符号：建实例、设选项、起播、等事件、销毁。
struct Api {
    void *(*create)() = nullptr;
    int (*initialize)(void *) = nullptr;
    int (*setOptionString)(void *, const char *, const char *) = nullptr;
    int (*command)(void *, const char **) = nullptr;
    void *(*waitEvent)(void *, double) = nullptr;
    void (*terminateDestroy)(void *) = nullptr;
    const char *(*errorString)(int) = nullptr;
};

// mpv 的事件编号（mpv/event.h），这里只关心「文件放完了」和「实例关了」。
constexpr int kEventShutdown = 1;
constexpr int kEventEndFile = 7;

template <typename Fn>
bool resolve(Fn &slot, QLibrary &lib, const char *name)
{
    slot = reinterpret_cast<Fn>(lib.resolve(name));
    return slot != nullptr;
}

bool loadApi(QLibrary &lib, Api &api)
{
    const QString appDir = QCoreApplication::applicationDirPath();
    QStringList names;
    names << appDir + QStringLiteral("/libmpv-2.dll")
          << QStringLiteral("libmpv-2")
          << QStringLiteral("libmpv.so.2")
          << QStringLiteral("libmpv.2.dylib")
          << QStringLiteral("libmpv.so");
    bool loaded = false;
    for (const QString &name : names) {
        lib.setFileName(name);
        if (lib.load()) {
            loaded = true;
            break;
        }
    }
    if (!loaded)
        return false;
    bool ok = true;
    ok &= resolve(api.create, lib, "mpv_create");
    ok &= resolve(api.initialize, lib, "mpv_initialize");
    ok &= resolve(api.setOptionString, lib, "mpv_set_option_string");
    ok &= resolve(api.command, lib, "mpv_command");
    ok &= resolve(api.waitEvent, lib, "mpv_wait_event");
    ok &= resolve(api.terminateDestroy, lib, "mpv_terminate_destroy");
    ok &= resolve(api.errorString, lib, "mpv_error_string");
    return ok;
}

} // namespace

AbClipExporter::AbClipExporter(QObject *parent)
    : QObject(parent)
{
}

AbClipExporter::~AbClipExporter()
{
    // 线程里持有的是副本参数，唯一的共享状态是 m_busy；等它跑完再退，避免销毁半途的实例。
    if (m_thread.joinable())
        m_thread.join();
}

void AbClipExporter::start(const QString &source, double a, double b, const QString &target)
{
    if (m_busy.exchange(true)) {
        emit finished(false, tr("已经有一个片段在导出"), 0);
        return;
    }
    if (m_thread.joinable())
        m_thread.join();
    m_thread = std::thread([this, source, a, b, target]() { run(source, a, b, target); });
}

void AbClipExporter::run(QString source, double a, double b, QString target)
{
    const auto finish = [this](bool ok, const QString &message, qint64 bytes) {
        m_busy.store(false);
        QMetaObject::invokeMethod(
            this, [this, ok, message, bytes]() { emit finished(ok, message, bytes); },
            Qt::QueuedConnection);
    };

    QLibrary lib;
    Api api;
    if (!loadApi(lib, api)) {
        finish(false, tr("找不到 libmpv 动态库"), 0);
        return;
    }

    void *ctx = api.create();
    if (!ctx) {
        finish(false, tr("导出内核创建失败"), 0);
        return;
    }
    const auto setOpt = [&api, ctx](const char *key, const QByteArray &value) {
        return api.setOptionString(ctx, key, value.constData());
    };
    // 与播放实例完全隔离：不读配置、不出窗口、不进终端，只把区间编码到文件。
    setOpt("terminal", "no");
    setOpt("msg-level", "all=error");
    setOpt("o", QDir::toNativeSeparators(target).toUtf8());
    setOpt("ovc", "libx264");
    setOpt("oac", "aac");
    setOpt("start", QByteArray::number(a, 'f', 3));
    setOpt("end", QByteArray::number(b, 'f', 3));
    setOpt("keep-open", "no");

    if (api.initialize(ctx) < 0) {
        api.terminateDestroy(ctx);
        finish(false, tr("导出内核初始化失败"), 0);
        return;
    }

    const QByteArray src = QDir::toNativeSeparators(source).toUtf8();
    const char *loadArgs[] = {"loadfile", src.constData(), nullptr};
    if (api.command(ctx, loadArgs) < 0) {
        api.terminateDestroy(ctx);
        finish(false, tr("导出内核打不开源文件"), 0);
        return;
    }

    // 等文件放完。给一个硬上限：编码再慢也不该超过「片段时长 × 20 秒」，卡住就报失败，
    // 不让界面一直显示「导出中」。
    const int limitSeconds = int((b - a) * 20.0) + 30;
    bool done = false;
    for (int elapsed = 0; elapsed < limitSeconds * 5; ++elapsed) {
        auto *ev = static_cast<int *>(api.waitEvent(ctx, 0.2));
        if (!ev)
            continue;
        if (ev[0] == kEventEndFile || ev[0] == kEventShutdown) {
            done = true;
            break;
        }
    }
    api.terminateDestroy(ctx);

    const qint64 bytes = QFileInfo(target).size();
    if (!done) {
        finish(false, tr("导出超时（片段可能过长）"), 0);
        return;
    }
    if (bytes <= 0) {
        finish(false, tr("导出没有写出内容"), 0);
        return;
    }
    Log::info(QStringLiteral("A-B 片段导出完成：%1（%2 B）").arg(target).arg(bytes));
    finish(true, QString(), bytes);
}

} // namespace palune