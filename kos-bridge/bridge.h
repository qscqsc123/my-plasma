#pragma once

#include <effect/effect.h>
#include "windowappearance/sharedwindowsource.h"
#include <memory>
#include <QSet>
#include <QHash>
#include <QPointer>
#include <QSizeF>

class QTimer;

namespace KWin
{
class GLFramebuffer;
}

namespace KOS
{

class ButtonRenderer;
class ButtonConfig;
class ButtonInput;
class AccessibilityReader;
struct AppConfig;
struct PanelGeometry;
class CooperativeControls;
class WindowAppearanceManager;
namespace WindowAppearance { class ContinuousClip; }

// Simple KWin effect that draws window buttons on top of CSD windows, and
// owns the unified window appearance: corner rounding, the frame band and
// outline around every managed window, and the dynamic stacked shadow.
// 这个 KWin 特效在 CSD 窗口上方绘制窗口按钮，同时负责统一窗口外观，包括受管理窗口的圆角、边框带、轮廓线及动态叠层阴影。
class BridgeEffect final : public KWin::Effect, public SharedWindowSource
{
    Q_OBJECT
    Q_INTERFACES(KOS::SharedWindowSource)

public:
    BridgeEffect();
    ~BridgeEffect() override;

    void reconfigure(ReconfigureFlags flags) override;
    bool isActive() const override;
    QString debug(const QString &parameter) const override;
    // Draw-chain wrappers run from lower to higher positions. Dock (50) asks
    // this provider to draw the shared source with its own mesh deformation.
    // Stage retains its legacy outer capture. Keep Bridge inside both wrappers
    // so ordinary source captures cannot cache their animated output.
    // 绘制链的包装层按位置从低到高运行。Dock（50）请求此提供方使用它的网格变形来绘制共享源，Stage 保留原有的外层捕获。让 Bridge 位于两者内侧，避免普通源捕获缓存它们的动画输出。
    int requestedEffectChainPosition() const override { return 100; }

    void prePaintWindow(KWin::RenderView *view, KWin::EffectWindow *window,
                        KWin::WindowPrePaintData &data
#ifdef KOS_KWIN_PAINT_TIME_API
                        , std::chrono::milliseconds presentTime
#endif
                        ) override;

#ifdef KOS_KWIN_PAINT_RESULT_API
    bool
#else
    void
#endif
    paintWindow(const KWin::RenderTarget &renderTarget,
                const KWin::RenderViewport &viewport,
                KWin::EffectWindow *window, int mask,
                const KWin::Region &deviceRegion,
                KWin::WindowPaintData &data) override;

#ifdef KOS_KWIN_PAINT_RESULT_API
    bool
#else
    void
#endif
    drawWindow(const KWin::RenderTarget &renderTarget,
                    const KWin::RenderViewport &viewport,
                    KWin::EffectWindow *window, int mask,
                    const KWin::Region &deviceRegion,
                    KWin::WindowPaintData &data) override;

    bool drawSharedWindow(const KWin::RenderTarget &, const KWin::RenderViewport &,
                          KWin::EffectWindow *, int, const KWin::Region &,
                          KWin::WindowPaintData &, const WindowSourceMorph &) override;

private:
    void preserveDesktopStack();
    void updateNativeThumbnails();
    void refreshGtkNativeControls(KWin::EffectWindow *);
    QSet<KWin::EffectWindow *> m_gtkNativeWindows;
    uint32_t m_gtkNativeAtom = 0;
    bool mayCorrectLayout(KWin::EffectWindow *, const AppConfig &) const;
    void requestLayoutProbe(KWin::EffectWindow *);
    void probeActiveLayout();
    void forgetLayoutProbe(KWin::EffectWindow *);
    void applyLayoutCorrection(KWin::EffectWindow *, AppConfig &) const;
    struct LayoutProbe {
        QSizeF size;
        qreal scale = 1;
        QString caption;
        int maximizeMode = 0;
        std::shared_ptr<const PanelGeometry> result;
    };
    QHash<KWin::EffectWindow *, LayoutProbe> m_layoutProbes;
    std::unique_ptr<AccessibilityReader> m_accessibilityReader;
    QPointer<QObject> m_layoutQuery;
    QPointer<KWin::EffectWindow> m_queryWindow;
    QTimer *m_layoutTimer = nullptr;
    void paintButtons(const KWin::RenderTarget &, const KWin::RenderViewport &,
                      KWin::EffectWindow *, int mask, const KWin::Region &,
                      const KWin::WindowPaintData &, bool sourceCapture);
    KWin::Region visibleRegionFor(KWin::EffectWindow *window,
                                  const KWin::RenderViewport &viewport,
                                  const KWin::Region &deviceRegion) const;
    bool fullyOccluded(KWin::EffectWindow *window,
                       const KWin::RenderViewport &viewport) const;

    std::unique_ptr<ButtonRenderer> m_renderer;
    std::unique_ptr<ButtonConfig> m_config;
    std::unique_ptr<ButtonInput> m_input;
    std::unique_ptr<CooperativeControls> m_cooperative;
    std::unique_ptr<WindowAppearanceManager> m_appearance;
    std::unique_ptr<WindowAppearance::ContinuousClip> m_continuousClip;
    bool m_nativeThumbnails = false;

    // The window that was active last, so that the panel it had can be repainted
    // along with the one the focus moved to -- see the windowActivated connection
    // in the constructor. Cleared when that window is deleted, which is the only
    // way an EffectWindow pointer here could stop meaning anything.
    // 保存上一个活动窗口，以便焦点切换时同时重绘它与新活动窗口的面板，见构造函数中的 windowActivated 连接。只有删除窗口时这里的 EffectWindow 指针才会失效，届时清空指针。
    KWin::EffectWindow *m_lastActive = nullptr;
    KWin::GLFramebuffer *m_screenFramebuffer = nullptr;
};

} // namespace KOS
