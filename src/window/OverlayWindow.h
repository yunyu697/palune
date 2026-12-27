#pragma once

#include <QQuickView>

#if defined(Q_OS_WIN)
#include <windows.h>
#endif

class TaskbarThumbs;

namespace palune {

class TaskbarThumbs;

// UI 覆盖窗口：应用窗口身份（任务栏、Alt-Tab、焦点），透明背景，
// 视频由下方的独立 VideoWindow 呈现，两窗几何严格同步。
class OverlayWindow : public QQuickView
{
    Q_OBJECT
public:
    explicit OverlayWindow(QObject *parent = nullptr);

    // 立即请求一帧完整重绘（供 WindowController 在重新分层后调用）。
    void requestRepaint() { scheduleRepaint(); }

    // 任务栏缩略图三键：窗口首次出现在任务栏之后才挂得上，所以由 WindowController
    // 在 show 之后调用一次。失败返回 false（系统不支持/任务栏不在），界面不提示。
    bool setupTaskbarThumbs();
    void setTaskbarPlaying(bool playing);

signals:
    void closed();
    // 任务栏缩略图按钮被点：id 取自 TaskbarThumbs::ButtonId（上一集 / 播放暂停 / 下一集）。
    void taskbarThumbClicked(int id);
    // 覆盖窗的原生状态发生可能影响合成结果的变化（遮挡、DPI、屏幕切换、休眠唤醒、
    // 全屏/最大化几何变化）。WindowController 收到后重新锁定双窗 z 序。
    void nativeStateChanged();

protected:
    void showEvent(QShowEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

private:
    void applyNativeStyles();
    // 激活/显示状态变化后强制一帧完整重绘：透明覆盖窗被其它窗口遮挡时，
    // DWM 会保留遮挡前的合成快照；若不在重获焦点时重新提交帧，暂停态下
    // 上一窗口的画面会残留在播放器上（alpha10 问题 3）。
    void forceRepaint();
    void scheduleRepaint();

    TaskbarThumbs *m_thumbs = nullptr;

#if defined(Q_OS_WIN)
    static LRESULT CALLBACK nativeEventProc(HWND hwnd, UINT msg, WPARAM wParam,
                                            LPARAM lParam, UINT_PTR id, DWORD_PTR ref);
    bool m_subclassInstalled = false;
#endif
};

} // namespace palune
