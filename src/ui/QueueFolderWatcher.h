#pragma once

#include <QObject>
#include <QStringList>
#include <QVariantMap>

class QTimer;

namespace palune {

class PlayQueue;
class Preferences;

// 播放队列的「监控播放文件夹」：
// - 监控清单与开关存在 Preferences（queue.watchEnabled / queue.watchFolders）；
// - 扫描是"幂等对齐"而不是"记账增量"：每次把监控目录里的媒体文件与队列求差集，
//   少的新文件补进去、多出来的失效条目删掉。这样即使 queue.json 被手工改过、
//   或程序中途退出漏了一次扫描，下一次也能自愈；
// - 只动"位于监控目录内、且本地文件已不存在"的条目，网络地址与目录外的条目一律不碰。
class QueueFolderWatcher : public QObject
{
    Q_OBJECT

public:
    QueueFolderWatcher(PlayQueue *queue, Preferences *prefs, QObject *parent = nullptr);

    // 递归扫描一个目录里的媒体文件（绝对路径，自然序）。测试直接调它，不依赖 Preferences。
    static QStringList scanFolder(const QString &folder, int maxFiles = 5000);

    // 立即对齐一次，返回 {enabled, added, removed, folders}。
    Q_INVOKABLE QVariantMap syncNow();

signals:
    void synced(const QVariantMap &result);

private:
    void restartTimer();

    PlayQueue *m_queue = nullptr;
    Preferences *m_prefs = nullptr;
    QTimer *m_timer = nullptr;
};

} // namespace palune