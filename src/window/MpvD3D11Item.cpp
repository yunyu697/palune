#include "window/MpvD3D11Item.h"

#include "diag/Log.h"

#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QSGTexture>

#if defined(Q_OS_WIN)
#include <d3d11.h>
#include <rhi/qrhi.h>
#include <rhi/qrhi_platform.h>
#endif

namespace palune {

MpvD3D11Item::MpvD3D11Item(QQuickItem *parent)
    : QQuickItem(parent)
{
    setObjectName(QStringLiteral("mpvD3D11Item"));
    setFlag(ItemHasContents, true);
}

MpvD3D11Item::~MpvD3D11Item()
{
#if defined(Q_OS_WIN)
    if (m_nativeTexture) {
        m_nativeTexture->Release();
        m_nativeTexture = nullptr;
    }
#endif
}

QObject *MpvD3D11Item::playerObject() const
{
    return m_player.data();
}

void MpvD3D11Item::setPlayerObject(QObject *player)
{
    auto *client = qobject_cast<MpvClient *>(player);
    if (m_player == client)
        return;
    if (m_player)
        disconnect(m_player, nullptr, this, nullptr);
    m_player = client;
    if (m_player) {
        // mpv 有新帧 → 让场景图重画这一块。信号在 GUI 线程发出。
        connect(m_player, &MpvClient::renderFrameReady, this, [this]() { update(); });
    }
    emit playerChanged();
    update();
}

void MpvD3D11Item::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size())
        update();
}

QSGNode *MpvD3D11Item::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
#if defined(Q_OS_WIN)
    if (!m_player || !m_player->initialized() || !window())
        return oldNode;
    QRhi *rhi = window()->rhi();
    if (!rhi)
        return oldNode;
    const auto *nh = static_cast<const QRhiD3D11NativeHandles *>(rhi->nativeHandles());
    if (!nh || !nh->dev)
        return oldNode;
    if (!m_player->hasRenderContext()) {
        QString error;
        if (!m_player->ensureD3D11RenderContext(nh->dev, &error)) {
            if (!m_reportedFailure) {
                m_reportedFailure = true;
                Log::error(QStringLiteral("D3D11 零拷贝渲染管线建立失败：%1").arg(error));
            }
            return oldNode;
        }
        Log::info(QStringLiteral("D3D11 零拷贝渲染管线已就绪"));
    }

    const qreal dpr = window()->effectiveDevicePixelRatio();
    const QSize px(qMax(1, qRound(width() * dpr)), qMax(1, qRound(height() * dpr)));
    if (!oldNode) {
        // 场景图重建：旧 QSGTexture 已随旧节点销毁，清掉本侧的缓存指针。
        if (m_nativeTexture) {
            m_nativeTexture->Release();
            m_nativeTexture = nullptr;
        }
        m_nodeTexture = nullptr;
        m_textureSize = QSize();
    }

    QSGSimpleTextureNode *node = static_cast<QSGSimpleTextureNode *>(oldNode);
    if (!node || !m_nativeTexture || !m_nodeTexture || m_textureSize != px) {
        if (m_nativeTexture) {
            m_nativeTexture->Release();
            m_nativeTexture = nullptr;
        }
        m_nodeTexture = nullptr;

        auto *device = static_cast<ID3D11Device *>(nh->dev);
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = UINT(px.width());
        desc.Height = UINT(px.height());
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
        ID3D11Texture2D *native = nullptr;
        const HRESULT hr = device->CreateTexture2D(&desc, nullptr, &native);
        if (FAILED(hr) || !native) {
            if (!m_reportedFailure) {
                m_reportedFailure = true;
                Log::error(QStringLiteral("D3D11 输出纹理创建失败：hr=0x%1 %2x%3")
                               .arg(quint32(hr), 8, 16, QLatin1Char('0'))
                               .arg(px.width())
                               .arg(px.height()));
            }
            return oldNode;
        }
        QRhiTexture *rhiTex = rhi->newTexture(QRhiTexture::BGRA8, px, 1, {});
        if (!rhiTex || !rhiTex->createFrom({ reinterpret_cast<quint64>(native), 0 })) {
            if (!m_reportedFailure) {
                m_reportedFailure = true;
                Log::error(QStringLiteral("QRhiTexture 包装 D3D11 纹理失败"));
            }
            delete rhiTex;
            native->Release();
            return oldNode;
        }
        QSGTexture *sgTex = window()->createTextureFromRhiTexture(rhiTex);
        if (!sgTex) {
            if (!m_reportedFailure) {
                m_reportedFailure = true;
                Log::error(QStringLiteral("QSGTexture 创建失败"));
            }
            delete rhiTex;
            native->Release();
            return oldNode;
        }
        sgTex->setFiltering(QSGTexture::Linear);
        m_nativeTexture = native;
        m_nodeTexture = sgTex;
        m_textureSize = px;

        auto *fresh = new QSGSimpleTextureNode();
        fresh->setTexture(sgTex);
        fresh->setOwnsTexture(true);
        fresh->setFiltering(QSGTexture::Linear);
        fresh->setTextureCoordinatesTransform(QSGSimpleTextureNode::NoTransform);
        node = fresh;
    }

    node->setRect(QRectF(0, 0, width(), height()));
    m_player->renderD3D11Frame(m_nativeTexture, px.width(), px.height());
    return node;
#else
    Q_UNUSED(oldNode);
    return nullptr;
#endif
}

} // namespace palune
