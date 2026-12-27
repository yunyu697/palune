#pragma once

#include <QObject>

class QWindow;

namespace palune {

// Windows 任务栏缩略图上的三个按钮：上一集 / 播放暂停 / 下一集。
//
// 为什么是这三个：缩略图按钮的用途是「窗口被别的窗口压住时不做任何切换就继续控制播放」。
// 上一集 / 播放暂停 / 下一集是这条路径上唯一天天用到的三件东西，而它们恰好等价于键盘
// 的 P / Space / N，所以点按钮与按键必须走同一个命令入口，不能各写一条播放逻辑。
//
// 非 Windows 平台 install() 返回 false：不装假按钮、界面也不报错，能力表里这条仍然是
// 平台可选而不是「说了能做却没做」。
class TaskbarThumbs : public QObject
{
    Q_OBJECT
public:
    // 按钮 id 直接取自窗口消息 LOWORD(wParam)，必须固定——改号等于改了已发布的点击协议。
    enum ButtonId { PrevEpisode = 1, PlayPause = 2, NextEpisode = 3 };

    explicit TaskbarThumbs(QObject *parent = nullptr);
    ~TaskbarThumbs() override;

    // 挂到应用主窗上。重复调用幂等；失败只记日志并返回 false，不抛异常、不弹窗。
    bool install(QWindow *window);
    bool installed() const { return m_installed; }

    // 播放/暂停图标互换。窗口还没挂上或系统不支持时是空操作。
    void setPlaying(bool playing);

    // 主窗子类过程收到 WM_COMMAND 后原样转进来；不是本类的按钮就返回 false。
    bool handleCommand(unsigned int id, unsigned int code);

    // 三键的固定序（门禁与单测读它，界面上不许按皮肤/主题重排）。
    static const int *buttonOrder();

signals:
    void buttonClicked(int id);

private:
    void release();

    bool m_installed = false;
    bool m_playing = false;
#if defined(Q_OS_WIN)
    void *m_taskbar = nullptr;   // ITaskbarList3*，用 void* 挡住头文件
    void *m_hwnd = nullptr;      // HWND
    void *m_prevIcon = nullptr;  // HICON
    void *m_playIcon = nullptr;
    void *m_pauseIcon = nullptr;
    void *m_nextIcon = nullptr;
    bool m_comInitialized = false;
#endif
};

} // namespace palune