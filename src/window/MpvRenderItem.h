#pragma once

#include "mpv/MpvClient.h"

#include <QPointer>
#include <QQuickFramebufferObject>

namespace palune {

// T-74：把 mpv 的画面画进 Qt Quick 场景里的一个 FBO。
//
// 为什么不用原生子窗：QML 的界面（控制条、面板）必须画在画面**之上**，而 Win32 的
// 子窗永远盖在父窗客户区之上——这就是旧模型被迫用「透明覆盖窗 + 另一个顶层视频窗」的
// 原因，也是拖窗撕裂（两个 HWND 各自跟手）与面板透底（透明像素没有东西可透）的根。
// 画面进场景图之后，整窗只有一个表面：窗口一动，画面与界面是同一帧搬的。
class MpvRenderItem : public QQuickFramebufferObject
{
    Q_OBJECT
    Q_PROPERTY(QObject *player READ playerObject WRITE setPlayerObject NOTIFY playerChanged)

public:
    explicit MpvRenderItem(QQuickItem *parent = nullptr);

    QObject *playerObject() const;
    void setPlayerObject(QObject *player);
    MpvClient *player() const { return m_player; }

    Renderer *createRenderer() const override;

signals:
    void playerChanged();

private:
    QPointer<MpvClient> m_player;
};

} // namespace palune