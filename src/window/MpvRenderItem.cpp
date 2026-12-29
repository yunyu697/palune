#include "window/MpvRenderItem.h"

#include "diag/Log.h"
#include "mpv/MpvClient.h"

#include <QOpenGLContext>
#include <QOpenGLFramebufferObject>

#include <cstring>

namespace palune {

namespace {

// mpv 要的是「按名字取 GL 过程地址」的回调：Qt 的 RHI OpenGL 后端已经处在正确的
// 上下文里（QQuickFramebufferObject 的 render() 就是在渲染线程的当前上下文里跑的）。
void *paluneGlProcAddress(void *, const char *name)
{
    QOpenGLContext *current = QOpenGLContext::currentContext();
    if (!current)
        return nullptr;
    // 函数指针不能直接 reinterpret_cast 成 void*：MSVC 放过，GCC 报 invalid conversion。
    // mpv 的 ABI 要的是 void*，所以按位搬过去；尺寸不等时编译期就红，不留静默截断。
    const QFunctionPointer fn = current->getProcAddress(name);
    void *address = nullptr;
    static_assert(sizeof(address) == sizeof(fn), "GL 过程地址与 void* 尺寸不一致，不能按位搬");
    std::memcpy(&address, &fn, sizeof(address));
    return address;
}

} // namespace

class MpvRenderItemRenderer : public QQuickFramebufferObject::Renderer
{
public:
    void synchronize(QQuickFramebufferObject *item) override
    {
        m_item = static_cast<MpvRenderItem *>(item);
    }

    void render() override
    {
        if (!m_item)
            return;
        MpvClient *player = m_item->player();
        if (!m_entered) {
            m_entered = true;
            Log::info(QStringLiteral("渲染项已进入渲染：player=%1 available=%2")
                          .arg(player ? 1 : 0)
                          .arg(player && player->available() ? 1 : 0));
        }
        // mpv 还没 initialize 时建不起渲染上下文：这不是错误，等初始化完再来。
        if (!player || !player->available() || !player->initialized())
            return;
        if (!player->hasRenderContext()) {
            QString error;
            if (!player->ensureRenderContext(&paluneGlProcAddress, &error)) {
                // 只报一次：每帧一条会把日志刷满。
                if (!m_reported) {
                    m_reported = true;
                    Log::error(QStringLiteral("单窗渲染管线建立失败：%1").arg(error));
                }
                return;
            }
            if (!m_reported) {
                m_reported = true;
                Log::info(QStringLiteral("单窗渲染管线已就绪"));
            }
        }
        QOpenGLFramebufferObject *fbo = framebufferObject();
        if (!fbo)
            return;
        const QSize size = fbo->size();
        // 每一帧都让 mpv 重画：窗口移动/缩放之后 Qt 会重绘整个场景，
        // 这时 mpv 手上没有「新帧」，但画面上必须还是当前这一帧，不能留空。
        player->renderFrame(static_cast<int>(fbo->handle()), size.width(), size.height());
    }

private:
    QPointer<MpvRenderItem> m_item;
    bool m_reported = false;
    bool m_entered = false;
};

MpvRenderItem::MpvRenderItem(QQuickItem *parent)
    : QQuickFramebufferObject(parent)
{
    setObjectName(QStringLiteral("mpvRenderItem"));
    // 纹理方向按 GL 原生（左下原点）取：mpv 也按这个方向出画（见 MpvClient::renderFrame），
    // 两级都翻转等于没翻，实机就是画面上下颠倒。
    setMirrorVertically(false);
    setFlag(ItemHasContents, true);
}

QObject *MpvRenderItem::playerObject() const
{
    return m_player.data();
}

void MpvRenderItem::setPlayerObject(QObject *player)
{
    auto *client = qobject_cast<MpvClient *>(player);
    if (m_player == client)
        return;
    if (m_player)
        disconnect(m_player, nullptr, this, nullptr);
    m_player = client;
    if (m_player) {
        // mpv 有新帧 → 让场景图重画这一块。信号在 GUI 线程发出（见 renderUpdateThunk）。
        connect(m_player, &MpvClient::renderFrameReady, this, [this]() { update(); });
    }
    emit playerChanged();
    update();
}

QQuickFramebufferObject::Renderer *MpvRenderItem::createRenderer() const
{
    return new MpvRenderItemRenderer;
}

} // namespace palune