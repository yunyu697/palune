// 进度条缩略图（4.9.0 / T-113）。
//
// 为什么不拿正在播放的那个内核去截帧：
//  · 主渲染是 libmpv 渲染 API 单窗一条管线，QML 层拿不到视频像素；
//  · screenshot-to-file 与 seek 都落在主内核上，鼠标每挪一格就打断播放一次（2.2.3 已量过：
//    一次同步截图能把界面线程按住 294–645ms）。
// 所以另起一个独立的 libmpv 实例（vo=null，只解码不出窗口、不出声），按需 seek 到整秒 →
// screenshot-raw 拿 BGRA/BGR0 原始帧 → 缩放成档位宽 → 落缓存 jpg，再通知 QML 换图。
// 探针实测（本机 v0.42、60 秒样本）：首帧加载 13ms，落点 6–83ms，取帧 4–7ms。
//
// 线程模型沿用 AbClipExporter：一个 std::thread 全程持有内核实例，GUI 线程只投递
// 「最新一条」请求（拖动时连发几十个也只处理最新的），结果用 QueuedConnection 回 GUI。

#pragma once

#include <QObject>
#include <QString>

#include <condition_variable>
#include <mutex>
#include <thread>

namespace palune {

class SeekThumbService : public QObject
{
    Q_OBJECT
public:
    explicit SeekThumbService(QObject *parent = nullptr);
    ~SeekThumbService() override;

    // 档位 → 出图像素宽：逻辑宽（小 160 / 中 240 / 大 360）的 2 倍，缩放屏不糊。
    // 未知档位一律中档。
    static int pixelWidthForTier(const QString &tier);
    // 秒 → 整秒桶：与气泡里 mm:ss 的显示对齐（显示的是向下取整的秒）。
    static int bucketFor(double seconds);
    // 某个片子的缩略图缓存目录：<configDir>/seek-thumbs/<sha1(路径)>。
    static QString cacheDir(const QString &filePath);
    // 缩略图缓存上限（字节）。
    static constexpr qint64 kCacheLimitBytes = 64 * 1024 * 1024;
    // 把 root 下最旧的文件删到总量不超上限；返回删掉的文件数。
    static int pruneCache(const QString &root, qint64 limitBytes);

    // GUI 线程调用：命中缓存直接回 URL；没命中就排进后台（只留最新一条）并回空串。
    // 有结果时发 thumbReady(url, bucket)，同一桶只发一次。
    QString thumbFor(const QString &filePath, double seconds, const QString &tier,
                     double durationSec = 0.0);

    // 文件打开后提前让后台内核把片载好（不取帧、不发信号）；首次悬停时只剩定位取帧。
    void prepare(const QString &filePath);

signals:
    void thumbReady(const QString &url, int bucket);

private:
    struct Request {
        QString filePath;
        QString outFile;
        QString url;
        int bucket = 0;
        int width = 0;
        double durationSec = 0.0;
        bool prefetch = false;
        bool preview = false;
    };
    void run();
    void submitLatest(const Request &request);

    std::thread m_thread;
    std::mutex m_mutex;
    std::condition_variable m_cv;
    bool m_hasRequest = false;
    bool m_quit = false;
    Request m_pending;
    QString m_activeKey; // 后台手上那一条的 outFile；重复请求不重复排
    QString m_lastPath;
    int m_lastBucket = -1;
    int m_prefetchDir = 1;
};

} // namespace palune
