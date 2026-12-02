#pragma once

#include <QColor>
#include <QHash>
#include <QImage>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QRectF>
#include <QSet>
#include <QSizeF>
#include <QString>
#include <chrono>
#include <map>
#include <memory>
#include <optional>

#include "adjustbar.h"
#include "buttonglyph.h"
#include "buttonconfig.h"
#include "titlebarmetrics.h"
#include "titlebargputint.h"
#include "titlebartint.h"
#include "tilemenu.h"
#include "painttransform.h"

namespace KWin
{
class EffectWindow;
class RenderTarget;
class RenderViewport;
class Region;
class GLTexture;
}

namespace KOS
{

// Draws an iPadOS-style rounded panel behind three traffic-light buttons,
// covering the window controls that a client-side decorated application drew
// for itself. The panel is opaque so it covers them rather than floating
// transparently above them.
// 在三个红黄绿按钮后绘制 iPadOS 风格的圆角面板，遮住使用客户端装饰的应用自行绘制的窗口控件。
// 面板是不透明的，可以完全盖住原控件。
//
// Where it goes is configured, not measured: see AppConfig::offset. Only its
// tint is read from the window, because a bar's colour is a property of the
// whole bar and a median over it is right even where nothing in it is
// understood -- see titlebarmetrics.h.
// 面板位置由配置指定，不从窗口测量，见 `AppConfig::offset`。只有面板颜色从窗口采样。
// 颜色是整条标题栏的属性。
// 即使无法识别栏内的具体内容，使用整条栏上的颜色中位数也能取得合适的颜色，见 `titlebarmetrics.h`。
class ButtonRenderer : public QObject
{
    Q_OBJECT
public:
    ButtonRenderer();
    ~ButtonRenderer() override;

    void paint(const KWin::RenderTarget &renderTarget,
               const KWin::RenderViewport &viewport,
               KWin::EffectWindow *window,
               const AppConfig &config,
               const KWin::Region &deviceRegion,
               const PaintTransform &transform, bool sourceCapture = false);

    enum class Action { None, Close, Minimize, Maximize };

    // Hit-test a global logical pointer position against the panels currently
    // on screen. Returns the action and, via `window`, the owning window.
    // `insidePanel` (optional) is set to true whenever the point is anywhere
    // the panel takes the pointer, even between the dots or in the margin
    // around it, so the caller can swallow the event instead of letting it
    // reach the application's own controls underneath.
    // 用指针的全局逻辑坐标对当前屏幕上的面板做命中测试，返回按钮动作，并通过 `window` 返回所属窗口。
    // 只要坐标落在面板接管指针的范围内，就将可选参数 `insidePanel` 设为 `true`，包括按钮间的空隙和
    // 面板周围的拦截边距。调用方据此消耗事件，防止它传到下方应用自带的控件。
    //
    // The point has to be over a part of the window that is not covered by
    // anything above it, and the topmost window wins where two panels overlap.
    // 坐标须落在窗口未被上层内容遮挡的部分。两个面板重叠时，以最上层的窗口为准。
    Action hitTest(const QPointF &logicalPos, KWin::EffectWindow **window,
                   bool *insidePanel = nullptr,
                   bool *nearLights = nullptr) const;

    // Update which dot is hovered. Repaints the affected window when it changes.
    // 更新当前悬停的按钮，发生变化时重绘受影响的窗口。
    void setHovered(KWin::EffectWindow *window, Action action,
                    bool insidePanel = false, bool nearLights = false);

    // Damage the panels of two windows: the one that just stopped being the
    // active window and the one that just became it (`b` may be `a`). The lights
    // are coloured by which window is active, and the focus moving damages
    // nothing on its own -- an application may redraw its own title bar and a
    // decoration may follow the state, but neither is promised -- so without
    // this a panel shows the colours of the window that used to be active until
    // something else happens to repaint it.
    // 将刚失去焦点的窗口 `a` 和刚获得焦点的窗口 `b` 的面板区域标记为待重绘，二者可以是同一窗口。
    // 按钮颜色取决于窗口是否活动，但焦点切换本身不会触发重绘。应用可能重绘自己的标题栏，装饰也可能
    // 更新状态，但两者都无保证。若不主动标记，面板会一直显示切换前的颜色，直到其他操作触发重绘。
    void repaintPanels(KWin::EffectWindow *a, KWin::EffectWindow *b);
    void contentChanged(KWin::EffectWindow *window);
    void captionChanged(KWin::EffectWindow *window, const AppConfig &config);

    // ---- the tiling menu --------------------------------------------------
    // 平铺菜单
    //
    // A menu of tiling presets that hangs from the panel's bottom edge, opened
    // by the input filter when the pointer is over the zoom light with Alt
    // held. Only one is open at a time, so the state below is a single menu
    // rather than one per window.
    // 平铺预设菜单挂在面板底边。按住 Alt 将指针移到最大化按钮上时，输入过滤器会打开它。
    // 同一时刻只打开一个菜单，因此下方只保存一份菜单状态。
    //
    // It is drawn in the same pass as the panel, clipped to the same region, so
    // it is inside the window it belongs to: a window stacked above covers the
    // menu exactly as it would cover the window's own content.
    // 菜单与面板在同一绘制阶段绘制，并裁剪到同一区域，因此它位于所属窗口内部。
    // 上层窗口会像遮挡窗口自身内容一样遮挡菜单。

    // Opens the menu under the window's zoom light -- the light whose action is
    // Action::Maximize, wherever the order puts it. False when the window has
    // no panel on screen this frame (nothing for the menu to hang from) or no
    // room under it, in which case nothing is drawn and nothing takes the
    // pointer.
    // 在窗口的最大化按钮下方打开菜单。无论按钮如何排序，都以执行 `Action::Maximize` 的按钮为准。
    // 如果当前帧没有显示面板，或面板下方空间不足，则返回 `false`，且不绘制菜单、不拦截指针事件。
    bool openTileMenu(KWin::EffectWindow *window);
    void closeTileMenu();
    // The window the open menu belongs to, or null when there is none.
    // 返回当前打开的菜单所属的窗口，菜单未打开时返回空指针。
    KWin::EffectWindow *tileMenuWindow() const;

    // Whether a point belongs to the open menu: the menu box, the panel it
    // hangs from, or the column of window between them. That region is what
    // keeps the walk from the light down into the menu unbroken -- it is wider
    // than the menu itself, because the menu is centred on the light and then
    // slid back inside the window, and the two ends of that walk do not always
    // line up.
    // 判断该点是否位于打开的菜单范围内，包括菜单框、挂载菜单的面板及两者之间的纵向通道。
    // 该区域保证指针可从按钮连续移入菜单。菜单先在按钮下方居中，再平移到窗口范围内，
    // 所以通道两端并不总对齐，整个区域也比菜单本身更宽。
    //
    // The region is where the menu *is*, worked out from the panel and the
    // window, and not from what the last frame happened to draw: a frame that
    // repaints the window's content damages none of the menu, and the menu is
    // still there. What is left is the one thing geometry cannot answer, whether
    // something is stacked over the menu, which is asked about the point the
    // same way the panel's own hit test asks it.
    // 菜单区域由面板和窗口的几何决定。即使上一帧只重绘窗口内容，菜单区域没有被标记为待重绘，
    // 菜单也依然存在。几何无法判断菜单是否被上层内容遮挡，因此对该点采用与面板命中测试相同的遮挡检查。
    bool tileMenuRegionContains(const QPointF &logicalPos) const;
    // The preset of the cell under a point, if it is in one.
    // 若该点落在菜单项内，返回该项对应的平铺预设。
    std::optional<TilePreset> tileMenuPresetAt(const QPointF &logicalPos) const;
    // Update which cell is highlighted, repainting the menu when it changes.
    // 更新高亮的菜单项，发生变化时重绘菜单。
    void setTileMenuHovered(const QPointF &logicalPos);

    // ---- the adjust draft -------------------------------------------------
    // 调整草稿
    //
    // A window being adjusted draws the draft geometry instead of the one the
    // configuration resolved to. It is kept here rather than in the session so
    // that everything downstream of the config in paint() -- the drawn panel,
    // the hit rects, the tint band, hitTest() -- follows it without knowing
    // about it.
    // 调整期间，窗口按草稿几何绘制面板。草稿保存在渲染器中，使 `paint()` 获取配置后的面板绘制、
    // 命中矩形、取色条带和 `hitTest()` 都能沿用该几何，无需知道调整会话的存在。

    // Draw the window's panel with this geometry from now on, and repaint both
    // the panel that is on screen and the one that will be. The two are
    // different rectangles and both have to be damaged, or the panel leaves a
    // copy of itself behind at every step of a drag.
    // 从此按传入的几何绘制该窗口的面板，并将当前面板矩形和下次绘制的矩形都标记为待重绘，
    // 否则拖动的每一步都会留下一个面板残影。
    void setPendingGeometry(KWin::EffectWindow *, const PanelGeometry &draft);
    // Back to the resolved configuration. `base` is the geometry the
    // configuration resolves to for this window, which is what the frame after
    // this one will draw -- this class does not know it, and the caller does.
    // 恢复按解析后的配置绘制。`base` 是该窗口解析得到的几何，由调用方提供，下一帧将用它绘制。
    void clearPendingGeometry(KWin::EffectWindow *, const PanelGeometry &base);
    bool hasPendingGeometry(KWin::EffectWindow *) const;
    PanelGeometry pendingGeometry(KWin::EffectWindow *) const;
    std::optional<PanelGeometry> correctedGeometry(KWin::EffectWindow *) const;

    // Whether the window is the one being adjusted, which draws the panel with
    // the adjust ring and suppresses the hover ring.
    // 标记该窗口是否正在调整。调整期间绘制调整描边，同时隐藏悬停描边。
    void setAdjusting(KWin::EffectWindow *, bool adjusting);
    bool adjusting(KWin::EffectWindow *) const;
    void setAdjustOptions(KWin::EffectWindow *, OverlayMode mode,
                          MatchScope scope, bool canToggleScope,
                          bool hasRole, bool hasExistingRule);
    bool adjustBarContains(const QPointF &logicalPos) const;
    std::optional<AdjustAction> adjustBarActionAt(const QPointF &logicalPos) const;
    void setAdjustBarHovered(const QPointF &logicalPos);

    // Drop cached geometry for a window that has gone away.
    // 清除已销毁窗口的几何缓存。
    void forget(KWin::EffectWindow *window);
    void dropSamplingCache(KWin::EffectWindow *window);

    // Drop the hit rects of a window whose panel is not on screen this frame,
    // keeping its cached tint. A panel that is not drawn must not take the
    // pointer: the window is being animated, or it is not one this effect
    // draws a panel for at all.
    // 当前帧未显示面板时，清除窗口的命中矩形并保留取色缓存。窗口可能正在播放动画，
    // 也可能本来就不使用此特效的面板。未绘制的面板不得拦截指针事件。
    void syncHits(KWin::EffectWindow *window);
    void clearHits(KWin::EffectWindow *window, bool clearSource = false);

    // Drop every cached tint. Called when the configuration changes, since the
    // configuration decides which band is sampled.
    // 清除所有取色缓存。配置决定采样的条带，因此配置变化时调用此函数。
    void invalidateAll();
    bool cooperativeControls(KWin::EffectWindow *) const;
    QJsonObject controlDiagnostics(KWin::EffectWindow *) const;
    int samplingWindowCount() const { return m_cache.size(); }

    // Whether this window carries any panel state that a caption change could
    // move: a sampled tint or published hit rects. A caption can change at
    // frame rate (a terminal's title), and the handler that reacts to it only
    // has to resolve the window's configuration when there is panel state to
    // repaint; otherwise the next paint resolves it anyway.
    // 判断窗口是否有可能随标题变化而改变的面板状态，包括取色样本或已发布的命中矩形。
    // 标题可能每帧都变，例如终端窗口。只有面板状态需要重绘时，标题变化处理器才需要立即解析配置，
    // 其余情况留到下次绘制时解析即可。
    bool tracksWindow(KWin::EffectWindow *window) const
    {
        return m_cache.contains(window) || m_hits.contains(window);
    }

private:
    // The light drawn in each of the three positions, left to right. `Type` is
    // what a light *is* -- its colour, its glyph, the action it performs -- and
    // where it sits is a separate decision, so the order lives in this one
    // function and nowhere else: the same three lights can be laid out in any
    // order without touching the colours, the glyphs, the hit-testing or the
    // actions. The lights themselves are drawn by buttonglyph.h, which owns
    // everything about one light and nothing about where it goes.
    // 返回从左到右三个位置各自对应的按钮类型。`Type` 决定按钮的颜色、符号和动作，
    // 而此函数统一决定排列顺序。重排这三个按钮无需改动配色、符号、命中测试或动作。
    // `buttonglyph.h` 负责单个按钮的绘制和属性，按钮位置由此处决定。
    static Type typeAt(int index);
    // The action a light performs. The inverse of nothing: `typeAt` says where a
    // light is, this says what it does.
    // 返回按钮类型对应的动作。`typeAt` 由位置查类型，此函数由类型查动作，二者并非反向映射。
    static Action actionFor(Type type);

    // Sample visible titlebars and preserve validated RGB between observations.
    // Returns false until two consistent usable readings confirm the first tint.
    // 从可见的标题栏采样，两次观测之间保留已验证的 RGB 值。
    // 首次取色需要两次一致的可用读数来确认，在此之前返回 `false`。
    //
    // Reading is easy; deciding when a reading is the bar rather than something
    // that happens to be under the panel for a moment is not, and is what most
    // of the state below is for.
    // 读取颜色本身很简单，难的是分辨读到的是标题栏，还是恰好短暂出现在面板下方的内容。
    // 下方的大部分状态用于作出这一判断。
    bool tintFor(const KWin::RenderTarget &renderTarget,
                 const KWin::RenderViewport &viewport,
                 KWin::EffectWindow *window,
                 const QRectF &panel,
                 const QRectF &cover,
                 const KWin::Region &deviceRegion,
                 qreal tintSampleY,
                 bool *dark,
                 QColor *color = nullptr);

    // Poll in-flight reads without repainting; request a fresh capture at the
    // next sampling deadline. The timer is
    // cancelled with this renderer. Inactive windows finish bounded refreshes
    // after focus/damage; deleted windows are always skipped.
    // 轮询尚未完成的读取，不触发重绘。到了下次采样时间再请求重新捕获。
    // 渲染器销毁时取消定时器。非活动窗口在焦点变更或收到重绘请求后完成有限次数的刷新，始终跳过已删除的窗口。
    void scheduleSample(KWin::EffectWindow *window);
    static void requestSample(KWin::EffectWindow *window, const QRectF &panel,
                              qreal tintSampleY, const QRectF &probe = {});

    // The geometry the window's panel is drawn with: the draft while one is
    // being adjusted, otherwise the configuration's.
    // 返回窗口面板实际用于绘制的几何。调整期间用草稿，其余时候用配置值。
    PanelGeometry effectiveGeometry(KWin::EffectWindow *window,
                                    const AppConfig &config) const;

    // The panel's rectangle on screen in global logical pixels for a given
    // geometry, exactly as paint() draws it.
    // 返回给定几何对应的屏幕面板矩形，使用全局逻辑像素，与 `paint()` 绘制的位置一致。
    QRectF panelRectFor(KWin::EffectWindow *, const PanelGeometry &) const;
    // The same for the geometry the panel currently has: the draft if there is
    // one, otherwise the rectangle it was last drawn at. Empty for a window
    // with no panel on screen.
    // 返回面板当前几何对应的屏幕矩形。有草稿时采用草稿，否则返回上次绘制的矩形。
    // 此窗口未显示面板时返回空矩形。
    QRectF currentRect(KWin::EffectWindow *) const;

    // Damage one rectangle of the composited frame. Everything here repaints
    // through this: EffectWindow::addRepaintFull() called from a pointer
    // handler has been crashing KWin, and a panel is a small fixed rectangle.
    // 将合成帧中的一个矩形区域标记为待重绘。这里的重绘请求都走此函数，因为在指针事件处理器中调用
    // `EffectWindow::addRepaintFull()` 曾导致 KWin 崩溃，而面板只占一小块固定的矩形区域。
    static void repaintRect(const QRectF &globalRect);

    KWin::GLTexture *backgroundTexture(const QSizeF &panelSize, qreal scale,
                                       const PanelGeometry &geometry, const PanelWindowContour &contour);
    KWin::GLTexture *panelTexture(const QSizeF &panelSize, qreal scale, bool active,
                                  bool dark, const PanelGeometry &geometry,
                                  Action hovered, bool adjusting, bool maximized, bool showGlyphs, const PanelWindowContour &contour);
    KWin::GLTexture *cooperativeTexture(const QSizeF &, qreal, Type, bool, bool, bool, bool);
    KWin::GLTexture *cacheTexture(const QString &key, QImage image);
    QImage buildPanel(const QSizeF &panelSize, qreal scale, bool active, bool dark,
                      const PanelGeometry &geometry, Action hovered,
                      bool adjusting, bool maximized, bool showGlyphs, const PanelWindowContour &contour) const;

    KWin::GLTexture *tileMenuTexture(qreal scale, bool dark, std::optional<TilePreset> hovered);
    QImage buildTileMenu(qreal scale, bool dark, std::optional<TilePreset> hovered) const;
    KWin::GLTexture *adjustBarTexture(qreal scale, const AdjustBarLayout &layout,
                                      const AdjustBarState &state);

    // Blit one of this effect's textures over a rectangle of the frame, clipped
    // to the part of the window that is actually being painted. The panel and
    // the tile menu both come through here, so the shader setup, the blend
    // state and its restoration exist once.
    // 将特效纹理绘制到帧中的指定矩形上，裁剪到窗口实际正在绘制的部分。
    // 面板与平铺菜单共用此函数，集中设置着色器和混合状态，并在绘制后恢复混合状态。
    void blit(const KWin::RenderViewport &viewport, const KWin::Region &clip,
              const QRectF &logicalRect, KWin::GLTexture *texture,
              const QColor &modulation = Qt::white,
              bool sameFrameTint = false, bool tintBackground = true,
              qreal opacity = 1.0, qreal brightness = 1.0);

    // The light that opens the tiling menu: the one that performs Action::Maximize.
    // Found through typeAt() so that reordering the panel moves the menu's
    // anchor with the light it belongs to.
    // 查找打开平铺菜单的按钮，即执行 `Action::Maximize` 的按钮。通过 `typeAt()` 查找，
    // 因此调整按钮顺序时，菜单的锚点会随该按钮一起移动。
    static int zoomDotIndex();

    std::map<QString, std::unique_ptr<KWin::GLTexture>> m_textures;
    qsizetype m_textureBytes = 0;
    TitlebarGpuTint m_gpuTint;

    // Times are read against this clock, which does not jump when the wall
    // clock does.
    // 使用单调时钟计时，系统时间跳变时它不会随之跳变。
    using Clock = std::chrono::steady_clock;

    struct CacheEntry : TitlebarTintState {
        std::shared_ptr<TitlebarSampler> sampler = std::make_shared<TitlebarSampler>();
        bool sampleScheduled = false;
        Clock::time_point sampleDue{};
        quint64 sampleToken = 0;
        // Latest geometry for the timer's repaint. A resize updates these
        // without restarting the fast sampling phase.
        // 供定时器请求重绘时使用的最新几何。尺寸变化时更新这些值，快速采样阶段继续进行。
        QSizeF windowSize;
        QRectF panel;
        QRectF cover;
        qreal tintSampleY = 2.0;
        bool resetReadback = false;
        bool sameFrameTint = false;
        qreal backgroundBottom = -1;
        qreal pendingBottom = -1;
        int bottomVotes = 0;
        int bottomAttempts = 0;
        bool needsFollowup() const {
            return TitlebarTintState::needsFollowup() || (bottomVotes == 1 && bottomAttempts < WarmupReads);
        }
        std::chrono::milliseconds interval() const {
            return bottomVotes == 1 && bottomAttempts < WarmupReads
                ? WarmupInterval : TitlebarTintState::interval();
        }
    };
    static bool consumeSample(CacheEntry &entry, Clock::time_point now);
    QHash<KWin::EffectWindow *, CacheEntry> m_cache;
    quint64 m_nextSampleToken = 0;

    struct HitRects {
        bool cooperative = false;
        std::optional<PanelGeometry> correction;
        // A transparent overlay draws no plate, so gaps between the lights
        // stay the application's drag area -- except while that window is
        // being adjusted, when the whole draft panel has to remain grabbable.
        // 透明叠加层不绘制底板，按钮之间的空隙通常保留为应用的拖动区域。
        // 调整该窗口时例外，草稿面板的整个区域都必须可抓取。
        OverlayMode overlayMode = OverlayMode::Cover;
        QPointF windowOrigin;
        // The drawn panel, and the pointer area it claims: the panel expanded
        // by the intercept margin, never beyond the window's own edge.
        // 分别保存实际绘制的面板矩形和它拦截指针事件的范围。后者向外扩展一个拦截边距，
        // 最多到窗口边缘。
        QRectF panelRect;
        QRectF interceptRect;
        // Bounding rectangle of the traffic light buttons cluster for hover feedback.
        // 红黄绿按钮组的外接矩形，用于悬停反馈。
        QRectF clusterRect;
        // The three lights, by position rather than by action: which action a
        // position means is typeAt()'s business, and asking it here is what
        // keeps a reordered panel clickable at the position it is drawn in.
        // 三个按钮的矩形按位置存放。用 `typeAt()` 根据位置确定动作，确保重排后绘制位置和点击位置仍一致。
        QRectF dots[TypeCount];
    };
    QHash<KWin::EffectWindow *, HitRects> m_hits;
    // Source geometry survives temporary suppression during transformed paints.
    // 应用变换的绘制过程中即使临时禁用命中区域，也保留源几何。
    QHash<KWin::EffectWindow *, HitRects> m_sourceHits;

    // The tiling menu, if one is open. Its rectangle is recomputed from the
    // current panel and window rectangles on every frame that draws the panel
    // and cleared on the frames that do not -- so a window that moves under an
    // open menu takes the menu with it instead of leaving it behind, and a
    // window whose panel goes away takes the menu with it too. It is what the
    // input filter hit-tests, and it is deliberately not a record of which
    // pixels the last frame painted: those are two different questions, and
    // answering the second one here is what once left the menu on screen taking
    // no clicks.
    // 保存打开的平铺菜单。每次绘制面板时，根据当前面板和窗口矩形重新计算菜单矩形，未绘制面板的帧则将其清空。
    // 窗口移动时菜单随之移动，面板消失时菜单也随之消失。输入过滤器用此矩形做命中测试。
    // 如果只记录上一帧实际绘制了哪些像素，就可能重现菜单仍在屏幕上却无法点击的问题。
    struct TileMenuState {
        KWin::EffectWindow *window = nullptr;
        QRectF rect;
        std::optional<TilePreset> hovered;
        bool dark = true;
    };
    TileMenuState m_menu;

    // The geometry an adjust session has dragged into place but not yet
    // committed. Survives invalidateAll(): it belongs to a session that is still
    // running, and a configuration reload is not a reason to throw away what
    // the user is in the middle of doing.
    // 调整会话已拖到目标位置、尚未提交的几何。调用 `invalidateAll()` 后仍会保留，
    // 以免重新加载配置时丢掉用户正在进行的调整。
    struct AdjustOptions {
        OverlayMode mode = OverlayMode::Cover;
        MatchScope scope = MatchScope::Window;
        bool canToggleScope = true;
        bool hasRole = false;
        bool hasExistingRule = false;
    };
    struct AdjustBarCache {
        KWin::EffectWindow *window = nullptr;
        AdjustBarLayout layout;
        AdjustBarState state;
        bool hasLayout = false;
    };

    QHash<KWin::EffectWindow *, PanelGeometry> m_pending;
    QSet<KWin::EffectWindow *> m_adjusting;
    QHash<KWin::EffectWindow *, AdjustOptions> m_adjustOptions;
    AdjustBarCache m_adjustBar;

    KWin::EffectWindow *m_hoverWindow = nullptr;
    Action m_hovered = Action::None;
    bool m_insidePanel = false;
    bool m_nearLights = false;
};

} // namespace KOS
