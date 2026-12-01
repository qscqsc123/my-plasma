#pragma once

#include "titlebarreadback.h"
#include <QColor>
#include <QRectF>
#include <QRegion>

namespace KWin
{
class EffectWindow;
class RenderTarget;
class RenderViewport;
class Region;
}

namespace KOS
{

// Asynchronous counterpart of the upstream readTitlebarPixels helper. Enqueue
// accepts untransformed, top-down texture coordinates; take normalizes the
// captured FBO's flip/rotation back to that same orientation. The GL context
// must be current throughout this object's lifetime, including destruction.
// 上游 readTitlebarPixels 辅助函数的异步版本。入队使用未经变换、自上而下的纹理坐标，
// 取回时将捕获的 FBO 翻转或旋转回同一方向。对象的整个生命周期（包括析构）中，GL 上下文都须为当前上下文。
class TitlebarPixelReadback
{
public:
    bool enqueue(const KWin::RenderTarget &target, const QRect &rect);
    bool take(QByteArray &pixels);
    bool pending() const { return m_readback.pending(); }
    void discard() { m_readback.discard(); }
    QRect rect() const { return m_rect; }

private:
    TitlebarReadback m_readback;
    QRect m_rect;
    QRect m_bufferRect;
    QPoint m_origin, m_stepX, m_stepY;
    QByteArray m_rawPixels;
};

// Fully visible, top-down target coordinates for same-frame GPU tinting. Empty
// when neither gutter can be copied without including occlusion/undrawn damage.
// 返回完全可见、自上而下的目标坐标，供同帧 GPU 取色。
// 两条采样带的复制都无法避开遮挡或尚未重绘的区域时，返回空矩形。
QRect visibleTitlebarGutter(const KWin::RenderTarget &, const KWin::RenderViewport &,
                            const QRectF &frame, const KWin::Region &deviceClip,
                            const QRectF &panel, const QRectF &cover, qreal tintSampleY = 2.0);

// Per-window, bounded asynchronous readback. The panel's position remains
// configuration-driven; only its tint is measured, never inferred controls.
// 对每个窗口执行范围受限的异步回读。面板位置仍由配置决定，只采样颜色，不推断控件位置。
class TitlebarSampler
{
public:
    ~TitlebarSampler();
    bool enqueue(const KWin::RenderTarget &renderTarget,
                 const KWin::RenderViewport &viewport,
                 KWin::EffectWindow *window, const KWin::Region &deviceClip,
                 const QRectF &panel, const QRectF &cover, qreal tintSampleY);
    bool take(bool *dark, QColor *color);
    bool pending() const { return m_readback.pending(); }
    void discard() { m_readback.discard(); }
    qreal backgroundBottom() const { return m_backgroundBottom; }
    QRectF probeRect() const { return m_probeRect; }

private:
    TitlebarPixelReadback m_readback;
    QRect m_rect;
    QRegion m_visible;
    bool m_fallback = false;
    bool m_usedFallback = false;
    QRect m_tintRect;
    qreal m_deviceScale = 1;
    qreal m_probeTop = 0;
    qreal m_panelBottom = 0;
    qreal m_backgroundBottom = -1;
    QRectF m_probeRect;
    QByteArray m_pixels;
};

} // namespace KOS
