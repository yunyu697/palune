#pragma once

#include "mpv/MpvClient.h"

#include <QPointer>
#include <QQuickItem>
#include <QSize>

class QSGTexture;

#if defined(Q_OS_WIN)
struct ID3D11Texture2D;
#endif

namespace palune {

// Windows 单窗零拷贝渲染项（T-128）：
// Qt Quick 走 D3D11 RHI，mpv 用同一个 ID3D11Device 建 D3D11 渲染上下文，
// 每帧直接渲染进一张调用方持有的 ID3D11Texture2D（d3d11va 零拷贝），
// 再包成 QRhiTexture / QSGTexture 交给场景图采样。整窗仍是一个表面，
// 不回到双顶层窗，保留圆角、面板、输入与截图链路。
class MpvD3D11Item : public QQuickItem
{
    Q_OBJECT
    Q_PROPERTY(QObject *player READ playerObject WRITE setPlayerObject NOTIFY playerChanged)

public:
    explicit MpvD3D11Item(QQuickItem *parent = nullptr);
    ~MpvD3D11Item() override;

    QObject *playerObject() const;
    void setPlayerObject(QObject *player);
    MpvClient *player() const { return m_player; }

    QSGNode *updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *data) override;

signals:
    void playerChanged();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;

private:
    QPointer<MpvClient> m_player;
    QSGTexture *m_nodeTexture = nullptr;
    QSize m_textureSize;
    bool m_reportedFailure = false;
#if defined(Q_OS_WIN)
    ID3D11Texture2D *m_nativeTexture = nullptr;
#endif
};

} // namespace palune
