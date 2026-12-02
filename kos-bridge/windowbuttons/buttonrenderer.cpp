#include "buttonrenderer.h"
#include "buttonconfig.h"
#include "../windowappearance/geometryprotocol.h"

#include <effect/effectwindow.h>
#include <effect/effecthandler.h>
#include <window.h>
#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <opengl/gltexture.h>
#include <opengl/glshader.h>
#include <opengl/glshadermanager.h>
#include <opengl/glframebuffer.h>

#include <QPainter>
#include <QPainterPath>
#include <QPalette>
#include <QTimer>
#include <QJsonArray>
#include <QVector4D>

#include <epoxy/gl.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace KOS
{

namespace
{
// Supersampling factor used when rasterising the panel image.
// 中文：面板图像光栅化时使用的超采样倍率。
constexpr int Supersample = 4;
// Bound textures created by repeated panel size/spacing adjustments. These
// are GPU uploads kept for reuse, not per-window resources.
// 中文：限制反复调整面板尺寸或间距所产生的纹理占用。这些纹理上传到 GPU 后会保留供复用，不按窗口分配。
constexpr qsizetype MaxTextureCacheBytes = 16 * 1024 * 1024;
constexpr auto ReadbackTimeout = std::chrono::milliseconds(250);
// Window sizes are compared with this tolerance, in logical pixels. KWin's
// geometry is fractional -- a restored window reports a width like
// 1345.9999999999998 -- so comparing exactly re-reads the tint on sub-pixel
// jitter.
// 中文：窗口尺寸按逻辑像素比较，允许此误差。KWin 的几何尺寸有小数，恢复后的宽度可能是
// 1345.9999999999998；精确比较会因亚像素抖动而重新读取背景色。
constexpr qreal SizeTolerance = 0.5;

// `cooperativeButtons` slots are indexed by the protocol action -- 0 maximize,
// 1 minimize, 2 close -- not by the legacy panel's left-to-right position.
// Keep this mapping independent of typeAt(): reordering the overlay must not
// relabel the lights an application declared for its own window.
// 中文：`cooperativeButtons` 按协议动作编号索引：0 最大化、1 最小化、2 关闭，与旧面板的左右顺序无关。
// 此映射独立于 typeAt()，这样重排叠加面板也不会改变应用为自己窗口声明的按钮含义。
constexpr Type CooperativeSlotType[TypeCount] = {Maximize, Minimize, Close};

// Extra logical pixels around the panel in which pointer events are swallowed
// as well -- see AppConfig::interceptMargin. The controls an application draws
// are larger than the panel that covers them, and a pointer that reaches the
// difference makes them light up around the panel's edge.
// 中文：面板外围这几逻辑像素也会拦截指针事件，见 AppConfig::interceptMargin。
// 应用绘制的控件比遮盖它们的面板大，指针进入露出的部分会让这些控件在面板边缘亮起。
qreal interceptMargin(const AppConfig &config)
{
    return std::max(0.0, config.interceptMargin);
}

PanelWindowContour resolvedWindowContour(const KWin::EffectWindow *window)
{
    const QSizeF size = window ? window->frameGeometry().size() : QSizeF();
    const KWin::Window *w = window ? window->window() : nullptr;
    if (!w) {
        return {size, {}, 0.0};
    }
    const QVariant visualVar = w->property(WindowAppearance::VisualRadiiProperty);
    const bool hasVisualRadii = visualVar.isValid() && visualVar.canConvert<QVector4D>();
    const QVector4D radii = hasVisualRadii
        ? visualVar.value<QVector4D>()
        : w->borderRadius().toVector();
    qreal smoothness = 0.0;
    if (hasVisualRadii) {
        const QVariant expVar = w->property(WindowAppearance::CurveExponentProperty);
        if (expVar.isValid()) {
            bool ok = false;
            const qreal exponent = expVar.toReal(&ok);
            if (ok) {
                smoothness = std::clamp((exponent - 2.0) / 2.0, 0.0, 1.0);
            }
        }
    }
    return {size, {radii.x(), radii.y(), radii.z(), radii.w()}, smoothness};
}

bool sameSize(const QSizeF &a, const QSizeF &b)
{
    return std::abs(a.width() - b.width()) <= SizeTolerance
        && std::abs(a.height() - b.height()) <= SizeTolerance;
}

// Whether `point` (global logical) is available for this window's controls.
// Unlike the paint clip in BridgeEffect::visibleRegionFor, input must respect
// shell surfaces' actual input regions: a revealed Bar blocks its covered
// controls, while the transparent space outside its mask remains pass-through.
// Check at event time so a newly revealed surface cannot close a window below.
// 中文：判断窗口控件能否接收全局逻辑坐标 `point` 处的输入。与 BridgeEffect::visibleRegionFor
// 的绘制裁剪不同，输入须遵循 Shell 表面的实际输入区域：显现的 Bar 会挡住下方控件，遮罩外的透明区仍可穿透。
// 在事件到达时检查，以免刚显现的表面导致点击关闭下方窗口。
bool exposedAt(KWin::EffectWindow *window, const QPointF &point)
{
    if (!KWin::effects) {
        return true;
    }
    const QList<KWin::EffectWindow *> windows = KWin::effects->stackingOrder();
    const int index = windows.indexOf(window);
    if (index < 0) {
        return true;
    }
    for (int j = index + 1; j < windows.size(); ++j) {
        KWin::EffectWindow *above = windows[j];
        if (!above || !above->isVisible() || above->isDeleted() || above->isDesktop()) {
            continue;
        }
        const bool shellSurface = above->isSkipSwitcher() || above->isDock()
            || above->isOnScreenDisplay() || above->isNotification();
        if (KWin::Window *w = above->window()) {
            // A window that has been closed but is still stacked only because an
            // effect keeps it alive for its close animation is not an input target.
            // 中文：已关闭的窗口若仅为播放关闭动画而由特效保留在堆叠顺序中，就不再接收输入。
            if (w->isDeleted()) {
                continue;
            }
            // Internal windows (KRunner, OSDs, outlines, tab switchers) are owned by KWin.
            // When an internal window is being torn down, its QWindow handle may already
            // be destroyed while the InternalWindow object remains in the stacking order;
            // calling InternalWindow::hitTest() dereferences m_handle->mask() and segfaults.
            // 中文：KRunner、OSD、轮廓和任务切换器等内部窗口归 KWin 所有。销毁时 QWindow 句柄可能先失效，
            // InternalWindow 对象却仍在堆叠顺序中。此时调用 InternalWindow::hitTest() 访问 m_handle->mask() 会触发段错误。
            if (w->isInternal()) {
                // Preserve the internal shell-surface exemption: its frame
                // alone cannot describe transparent or output-only areas.
                // 中文：仍跳过内部 Shell 表面，仅靠其边框几何无法识别透明或仅用于输出的区域。
                if (shellSurface || !above->internalWindow()) {
                    continue;
                }
                if (above->frameGeometry().contains(point)) {
                    return false;
                }
                continue;
            }
            // Live client surfaces publish their input masks to KWin. Do not
            // exempt docks here: the Bar uses this path even in auto-hide mode.
            // 中文：仍有效的客户端表面会向 KWin 发布输入遮罩。这里也检查 Dock，因为 Bar 在自动隐藏模式下也走此路径。
            if (w->hitTest(point)) {
                return false;
            }
            continue;
        }
        // Without a backing window there is no input mask to consult. Keep
        // shell surfaces out of this coarse rectangle-only fallback.
        // 中文：没有底层窗口就无法查询输入遮罩。此处仅用矩形做粗略判断，仍应跳过 Shell 表面。
        if (shellSurface) {
            continue;
        }
        if (above->frameGeometry().contains(point)) {
            return false;
        }
    }
    return true;
}

// The part of a rectangle this effect draws for a window that the compositor
// has not already covered: `deviceRegion` is the region of this window that is
// actually being painted (KWin has subtracted every opaque window stacked
// above it), intersected with the rectangle itself.
// 中文：取矩形与窗口实际重绘区域 `deviceRegion` 的交集，得到特效要绘制且未被遮挡的部分。
// KWin 已从该区域扣除堆叠在窗口上方的所有不透明窗口。
KWin::Region clippedToWindow(const KWin::Region &deviceRegion,
                             const KWin::RenderViewport &viewport,
                             const QRectF &logicalRect)
{
    const QRect relRect =
        viewport.mapToDeviceCoordinates(logicalRect).toAlignedRect();
    return deviceRegion
        & KWin::Region(relRect.x(), relRect.y(), relRect.width(), relRect.height());
}

// The pictogram in one cell of the tiling menu: a screen with the part of it
// the preset gives the window drawn filled.
// 中文：平铺菜单的每格以屏幕图标表示布局，填充预设分给窗口的那部分。
//
// There are no words in the menu. The cells are 30 pixels square, so a label
// would be smaller than the picture it names, and the whole point of the
// pictogram is that the arrangement is what is being chosen -- the same way the
// three lights are read as colours rather than as the words close, minimize and
// zoom.
// 中文：单元格边长为 30 像素，文字标签会比图标还小，因此菜单只用图形直接表示可选布局，
// 就像三个按钮用颜色区分关闭、最小化和缩放一样。
void drawTilePictogram(QPainter &painter, const QRectF &cell, TilePreset preset,
                       bool dark)
{
    // The screen, inset from the cell so that the pictograms of two
    // neighbouring cells cannot come near each other.
    // 中文：屏幕图标向单元格内缩，让相邻两格的图标保持间距。
    const QRectF screen = cell.adjusted(4.5, 5.5, -4.5, -5.5);
    const QColor outline = dark ? QColor(255, 255, 255, 0x8C) : QColor(0, 0, 0, 0x66);

    painter.setPen(QPen(outline, 1.1));
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(screen, 2.5, 2.5);

    if (preset == TilePreset::Restore) {
        // An arrow turning back on itself. Every other cell is a part of the
        // screen, and this one is not a part of anything: it is the window
        // going back to the size it had before it was placed.
        // 中文：回转箭头表示将窗口恢复到平铺前的尺寸。其余图标都表示屏幕的一部分。
        const QPointF centre = screen.center();
        const qreal radius = std::min(screen.width(), screen.height()) / 2.0 - 1.0;
        const QRectF circle(centre.x() - radius, centre.y() - radius,
                            radius * 2.0, radius * 2.0);
        painter.setPen(QPen(outline, 1.3, Qt::SolidLine, Qt::RoundCap));
        // Three quarters of the way round, clockwise from the top and stopping
        // at the left: the quarter that is left out is where the head goes.
        // 中文：从顶部顺时针画四分之三圈，到左侧停止，留出四分之一圈放箭头尖。
        painter.drawArc(circle, 90 * 16, -270 * 16);

        // The head, at the end of the arc and pointing the way the arc was
        // travelling when it got there.
        // 中文：箭头尖位于圆弧末端，指向圆弧在该处的前进方向。
        QPainterPath head;
        head.moveTo(centre.x() - radius, centre.y() - 0.5);
        head.lineTo(centre.x() - radius - 2.8, centre.y() + 3.0);
        head.lineTo(centre.x() - radius + 2.8, centre.y() + 3.0);
        head.closeSubpath();
        painter.setPen(Qt::NoPen);
        painter.setBrush(outline);
        painter.drawPath(head);
        return;
    }

    // The region the preset gives the window. The thirds come from
    // tilePresetRect -- the same function the placements themselves are made
    // with, so a pictogram cannot promise somewhere the window would not go.
    // Its screen is the work area here, which is exactly the substitution the
    // picture is: the shape is the whole of what is being chosen.
    // 中文：填充预设分给窗口的区域。三等分由实际平铺也使用的 tilePresetRect 算出，确保图标与窗口落位一致。
    // 这里用图标里的屏幕代替工作区，填充形状就直接表示用户选择的布局。
    QRectF region = tilePresetRect(preset, screen);
    switch (preset) {
    case TilePreset::Fill:
        region = screen;
        break;
    case TilePreset::LeftHalf:
        region = QRectF(screen.left(), screen.top(), screen.width() / 2.0,
                        screen.height());
        break;
    case TilePreset::RightHalf:
        region = QRectF(screen.center().x(), screen.top(), screen.width() / 2.0,
                        screen.height());
        break;
    default:
        break;
    }
    if (region.isEmpty()) {
        return;
    }

    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(0x0A, 0x84, 0xFF));
    painter.drawRoundedRect(region, 2.0, 2.0);
}
}

ButtonRenderer::ButtonRenderer() = default;
ButtonRenderer::~ButtonRenderer() = default;

void ButtonRenderer::paint(const KWin::RenderTarget &renderTarget,
                            const KWin::RenderViewport &viewport,
                            KWin::EffectWindow *window,
                            const AppConfig &config,
                            const KWin::Region &deviceRegion,
                            const PaintTransform &transform, bool sourceCapture)
{
    if (!window) {
        return;
    }

    // The panel is reconsidered from scratch on every paint: the hit rects are
    // added back at the end of this function, so an early return below -- a
    // window being animated, one the panel is not drawn for, a window whose
    // panel is entirely covered -- leaves it with none, and a panel that is not
    // on screen never takes the pointer.
    // 中文：每次绘制都重新判定面板，并在函数末尾补回命中矩形。窗口正在播放动画、无需绘制面板或面板被完全遮挡时，
    // 提前返回会让命中矩形保持为空，屏幕上没有面板就不会拦截指针事件。
    m_hits.remove(window);
    if (sourceCapture) m_sourceHits.remove(window);

    // The same rule for the tiling menu, whose rectangle is what the input filter
    // hit-tests: cleared here and published again at the end of this function, so
    // that a frame which returns early -- a window with no panel for the menu to
    // hang from -- leaves it with none. It is published from the panel's and the
    // window's geometry and NOT from what this frame repaints, for the reason
    // spelled out where it is set.
    // 中文：平铺菜单的命中矩形也在这里清空，并在函数末尾重新发布。某一帧提前返回时，菜单失去依附的面板，
    // 因而没有命中区域。矩形按面板和窗口几何计算，与本帧重绘区域无关，原因见设置矩形的位置。
    if (m_menu.window == window) {
        m_menu.rect = QRectF();
    }

    if (window->isFullScreen()) {
        if (m_menu.window == window) {
            closeTileMenu();
        }
        return;
    }

    // Screen-space animation pixels are not the titlebar at its resting
    // coordinates: sampling them can confirm the black backdrop during an
    // opening animation. Raw source captures still sample and carry the panel
    // through offscreen animations; 2D screen-space animations reuse an
    // already confirmed tint without sampling or publishing input hits.
    // 中文：屏幕空间动画中的像素已偏离标题栏静止时的坐标，采样可能把开场动画的黑色背景误判为有效背景色。
    // 原始源画面捕获仍会采样，并在离屏动画中保留面板。二维屏幕空间动画复用已确认的背景色，跳过采样和输入命中区域发布。
    if (!sourceCapture && !transform.canPaintOverlay()) {
        return;
    }
    const bool liveOnScreen = window->isVisible() && !window->isDeleted();
    const bool canSample = sourceCapture || (liveOnScreen && transform.canSampleTitlebar());
    const bool canPublishHits = !sourceCapture && liveOnScreen && transform.canSampleTitlebar();

    // KWin's own user interface is not an application window. The OSD the
    // desktop-change script draws, the outline, the tab switcher, the tile
    // editor: those are internal windows, made in this process for a QWindow
    // that has no client behind it (see the QPA plugin), so there is no title
    // bar of its own to cover and no application the controls could belong to.
    // Nothing above catches them either -- an internal window reports itself as
    // a managed, undecorated normal window, which is how the desktop-change OSD
    // -- a 57x35 pill in the middle of the screen -- used to grow three
    // buttons.
    // 中文：切换桌面的脚本绘制的 OSD、窗口轮廓、任务切换器和平铺编辑器都是 KWin 的内部窗口。
    // 它们在本进程内为无客户端的 QWindow 创建（见 QPA 插件），没有要遮盖的标题栏，也没有可绑定控件的应用。
    // 这些窗口会把自己报告为受管理且无装饰的普通窗口，因而能通过前面的检查。此前屏幕中央 57×35 的胶囊形桌面切换 OSD 就因此多出了三个按钮。
    if (KWin::Window *w = window->window(); w && w->isInternal()) {
        return;
    }

    // Undecorated dialogs and other transients draw their own chrome: a GTK
    // header bar, an application footer or a frameless dialog already carries
    // the actions that belong there. A KOS panel pinned into a file chooser's
    // header covers its Cancel/Save instead of replacing a missing control.
    // The same goes for a fixed-size splash/loading surface (Electron's intro
    // animation, for one): KWin reports it as a normal toplevel, but it is
    // neither resizable nor maximizable and has no title bar to cover.
    // Cooperative apps declare their controls explicitly, so they stay; a
    // decorated transient still gets the panel only through the explicit
    // `decoratedWindows: "always"` override below.
    // 中文：无装饰对话框及其他临时窗口自行绘制界面，GTK 标题栏、应用页脚和无边框对话框已经包含所需操作。
    // 如果把 KOS 面板放到文件选择器的标题区，它会遮住“取消／保存”按钮。固定尺寸的启动或加载画面同理，
    // 例如 Electron 的开场动画虽被 KWin 报告为普通顶层窗口，却无法调整大小或最大化，也没有可遮盖的标题栏。
    // 协作应用显式声明控件，因此保留。带装饰的临时窗口只会通过下方显式设置 `decoratedWindows: "always"` 获得面板。
    if (!config.cooperativeControls && !window->hasDecoration()
        && (window->isDialog()
            || (window->window() && window->window()->isTransient())
            || (window->window() && (!window->window()->isResizable()
                || !window->window()->isMaximizable())))) {
        return;
    }

    // Only standalone normal application windows are candidates now.
    // 中文：此时只考虑独立的普通应用窗口。
    if (!window->isNormalWindow() && !window->isDialog()) {
        return;
    }

    // Unmanaged (override-redirect) windows are not real top-levels: this is
    // how many toolkits implement tooltips, menus and drop-downs, even though
    // they otherwise look like normal windows.
    // 中文：不受管理的窗口（override-redirect）并非真正的顶层窗口。许多工具包用它实现外观类似普通窗口的工具提示、菜单和下拉列表。
    if (!window->isManaged()) {
        return;
    }

    // Reject every popup-like role explicitly. Transient surfaces such as
    // tooltips, menus and combo boxes can otherwise slip through as "normal"
    // on some backends and end up with their own panel.
    // 中文：显式排除所有类似弹出窗口的角色，以防工具提示、菜单和组合框等临时表面在某些后端被当作普通窗口而获得面板。
    if (window->isSpecialWindow()
        || window->isPopupWindow()
        || window->isPopupMenu()
        || window->isDropdownMenu()
        || window->isComboBox()
        || window->isMenu()
        || window->isTooltip()
        || window->isAppletPopup()
        || window->isOnScreenDisplay()
        || window->isNotification()
        || window->isCriticalNotification()
        || window->isSplash()
        || window->isUtility()
        || window->isDock()
        || window->isDesktop()
        || window->isDNDIcon()) {
        return;
    }

    // Panels, docks and other shell surfaces (e.g. the Quickshell bar) claim to
    // be normal windows but are skipped by the task switcher.
    // 中文：面板、Dock 和 Quickshell 栏等 Shell 表面自称普通窗口，但会被任务切换器跳过。
    if (window->isSkipSwitcher()) {
        return;
    }

    const QString appId = window->windowClass();
    if (appId.contains(QStringLiteral("fcitx"), Qt::CaseInsensitive)
        || appId.contains(QStringLiteral("ibus"), Qt::CaseInsensitive)
        || appId.contains(QStringLiteral("inputmethod"), Qt::CaseInsensitive)) {
        return;
    }

    // The panel is the KOS decoration's window controls: the decoration draws a
    // title bar and a caption and nothing else, so the panel is where a window
    // wearing it gets its three lights. Selecting a different decoration in
    // System Settings therefore has to take the panel with it. It is not drawn
    // anywhere then -- not on a server-side window, where the other decoration
    // is painting controls of its own, and not on a client-side one either: an
    // application that draws its own title bar draws its own controls in it,
    // and a KOS panel in the corner of that is a panel nobody asked for. That
    // second half is why this is not just a rule about decorated windows.
    // 中文：面板提供 KOS 窗口装饰的三个按钮，因为装饰自身只绘制标题栏和标题。在系统设置中切换到其他装饰时，
    // 面板也应一并消失。服务端装饰会画自己的控件，客户端自行绘制的标题栏也有自己的控件，
    // 擅自在后者角落加一个 KOS 面板同样多余，因此此规则也适用于没有服务端装饰的窗口。
    //
    // `decoratedWindows: "always"` is the exception, and the only way to ask
    // for the panel without the decoration. It is an explicit choice in the
    // user's own hand-written file -- the rules this plugin writes never carry
    // it -- so it is honoured rather than filtered out here.
    // 中文：`decoratedWindows: "always"` 是例外，也是未选用 KOS 装饰时请求面板的唯一方式。
    // 该设置由用户在配置文件里手动指定，插件生成的规则从不带此项，因此这里尊重该显式选择。
    //
    // KWin does not tell an effect which decoration is in use, so the flag is
    // read out of kwinrc by the configuration and the redraw for a change comes
    // from its watcher (ButtonConfig::recheckDecoration).
    // 中文：KWin 不向特效提供当前使用的装饰，因此配置从 kwinrc 读取该标记，并由配置监听器
    // （ButtonConfig::recheckDecoration）在装饰变更时触发重绘。
    if (!config.cooperativeControls && !config.kosDecorationSelected
        && config.decoratedWindows != DecoratedWindows::Always) {
        return;
    }

    // Server-side decorations: KWin paints their controls itself, so the panel
    // would sit on top of Breeze's own buttons. `drawOnDecoratedWindows` is how
    // that is overridden, and it resolves to true by itself when the decoration
    // in use is ours -- a decoration draws its frame and no buttons at all, so
    // without the panel a KOS-decorated window would have none.
    // 中文：服务端装饰的控件由 KWin 绘制，面板会盖住 Breeze 自带的按钮。`drawOnDecoratedWindows` 可覆盖这一限制，
    // 选用 KOS 装饰时自动为 true。KOS 装饰只画边框而不画按钮，没有面板就没有窗口按钮。
    //
    // It is resolved here rather than by asking which decoration the window has,
    // because a decoration cannot be asked: `window->decoration()` is on the
    // decoration's side of the API, and an effect sees only whether KWin
    // decorated the window.
    // 中文：在这里解析设置，因为 `window->decoration()` 属于装饰侧 API。特效只能知道 KWin 是否为窗口添加了装饰，
    // 无法查询该窗口使用的是哪种装饰。
    if (window->hasDecoration() && !config.drawOnDecoratedWindows) {
        return;
    }

    // Everything below this line draws the window's panel with one geometry.
    // A window being adjusted uses the draft, and nothing else in this function
    // has to know which of the two it is: the drawn panel, the hit rects, the
    // tint band and hitTest() all follow from `geometry`.
    // 中文：下方用同一份几何绘制窗口面板。正在调整的窗口使用草稿，面板绘制、命中矩形、取色带和 hitTest()
    // 统一依据 `geometry`，无需分别判断使用的是草稿还是正式设置。
    const PanelGeometry geometry = config.cooperativeControls ? config.geometry : effectiveGeometry(window, config);

    // The panel uses the resolved rule or verified accessibility geometry, never pixel guesses.
    // 面板使用解析后的规则或已校验的无障碍几何，不靠像素猜测定位。
    const QPointF windowTopLeft = window->frameGeometry().topLeft();
    const QRectF local = config.cooperativeControls ? config.cooperativeRect
        : geometry.independentBackground ? panelRectUnclipped(geometry, window->frameGeometry().size())
                                         : panelRect(geometry, window->frameGeometry().size());
    // Growing the cover into application content must not move the title-bar
    // sampling band down into that content.
    // 中文：遮盖层向应用内容区扩展时，标题栏取样带仍留在标题栏内。
    auto tintGeometry = geometry;
    tintGeometry.coverage = {};
    const QRectF tintPanel = geometry.independentBackground
        ? panelRect(tintGeometry, window->frameGeometry().size()) : local;

    // A startup cover uses the current frame's GPU median, not a previous
    // asynchronous observation. CPU confirmation remains the fallback and
    // controls input publication; invalid GPU pixels never become black.
    // 中文：启动时的遮盖层使用 GPU 对当前帧采样得到的中位数，避免沿用先前异步采样的结果。
    // CPU 确认仍用于回退，并决定是否发布输入命中区域。无效的 GPU 像素不会被当成黑色。
    bool dark = false;
    bool tintKnown = true;
    bool sameFrameTint = false;
    QColor panelColor;
    if (!config.cooperativeControls) switch (config.background) {
    case PanelBackground::Dark:
        dark = true;
        panelColor = QColor(28, 28, 32);
        break;
    case PanelBackground::Light:
        dark = false;
        panelColor = QColor(242, 242, 245);
        break;
    case PanelBackground::Custom:
        panelColor = config.customBackground;
        dark = ((54 * panelColor.red() + 183 * panelColor.green()
                 + 19 * panelColor.blue()) >> 8) < 128;
        break;
    case PanelBackground::Auto: {
        const bool retiring = window->isMinimized() || window->isDeleted();
        if (canSample) {
            tintKnown = tintFor(renderTarget, viewport, window,
                                tintPanel, local, deviceRegion, config.tintSampleY, &dark, &panelColor);
            auto cached = m_cache.find(window);
            if (cached != m_cache.end()) {
                if (retiring && tintKnown) {
                    sameFrameTint = false;
                } else {
                    const QRect gutter = visibleTitlebarGutter(renderTarget, viewport,
                        window->frameGeometry(), deviceRegion, tintPanel, local, config.tintSampleY);
                    sameFrameTint = !gutter.isEmpty() && m_gpuTint.update(renderTarget, gutter);
                }
                cached->sameFrameTint = sameFrameTint;
            }
        } else {
            const auto cached = m_cache.constFind(window);
            tintKnown = cached != m_cache.constEnd() && cached->known;
            if (tintKnown) {
                dark = cached->dark;
                panelColor = cached->color;
            }
        }
        if (!tintKnown && config.fallbackBackground.isValid()) {
            // These clients can expose their own buttons when a partial or
            // first frame has no usable sample. A configured opaque tint
            // keeps the cover and its hit area present while sampling continues.
            // 中文：局部帧或首帧没有可用样本时，这些客户端可能露出自带按钮。使用配置的不透明背景色，取样期间仍可保留遮盖层及其命中区域。
            panelColor = config.fallbackBackground;
            dark = qGray(panelColor.rgb()) < 128;
            tintKnown = true;
        } else if (!tintKnown && sameFrameTint) {
            // The shader hides both layers if the current gutter is unusable.
            // Do not substitute a guessed palette for a new CSD window.
            // 中文：当前取样窄条不可用时，着色器会隐藏两层。对新出现的客户端装饰（CSD）窗口，不要用猜测的配色替代取样结果。
            panelColor = Qt::transparent;
        } else if (!tintKnown) {
            // Fallback while the title bar has not been sampled yet
            // 中文：尚未取得标题栏样本时使用的回退方案。
            if (config.kosDecorationSelected && window->hasDecoration()
                && window->window()) {
                panelColor = window->window()->palette().color(QPalette::Window);
                const int luma = (54 * panelColor.red() + 183 * panelColor.green()
                                  + 19 * panelColor.blue()) >> 8;
                dark = luma < 128;
            } else {
                // No panel this frame, so no click should land on one either.
                // 中文：本帧没有面板，也就不应拦截点击。
                m_hits.remove(window);
                return;
            }
        }
        break;
    }
    }
    // GPU alpha is not read synchronously. Without an opaque fallback, wait
    // for CPU confirmation before intercepting input over a possibly empty cover.
    // 中文：GPU 的 alpha 值通过异步读取取得。没有不透明的回退色时，先等待 CPU 确认，再在可能为空的遮盖区域拦截输入。
    const bool controlsReady = !sameFrameTint || tintKnown;

    QRectF drawnLocal = local;
    qreal confirmedBottom = -1;
    if (!config.cooperativeControls && config.background == PanelBackground::Auto) {
        const auto cached = m_cache.constFind(window);
        if (cached != m_cache.constEnd()) {
            confirmedBottom = cached->backgroundBottom;
        }
    }
    const bool adjustingNow = m_adjusting.contains(window);
    const OverlayMode overlayMode = adjustingNow
        ? m_adjustOptions.value(window).mode
        : config.overlayMode;
    if (!adjustingNow && !config.accessibilityCorrected && overlayMode == OverlayMode::Cover
        && !geometry.independentBackground && confirmedBottom > 0
        && drawnLocal.top() < confirmedBottom && drawnLocal.bottom() > confirmedBottom
        && confirmedBottom >= drawnLocal.top() + effectiveButtonSize(geometry) + 2.0) {
        drawnLocal.setBottom(confirmedBottom);
    }
    const QSizeF drawnPanelSize = drawnLocal.size();

    // Apply the window's animation transform: scale about the window's
    // top-left, then translate, matching what KWin does to the window itself.
    // 中文：应用窗口动画变换，先以窗口左上角为原点缩放，再平移，与 KWin 对窗口本身的处理一致。
    const QPointF origin = windowTopLeft
        + QPointF(transform.xTranslate, transform.yTranslate);
    const QPointF localScaled(drawnLocal.x() * transform.xScale,
                              drawnLocal.y() * transform.yScale);
    const QSizeF sizeScaled(drawnPanelSize.width() * transform.xScale,
                            drawnPanelSize.height() * transform.yScale);
    const QRectF logicalRect(origin + localScaled, sizeScaled);

    // Remember the panel and the three dots in global logical coordinates so
    // the input filter can hit-test clicks against them. The dots come from
    // the same layout buildPanel() draws, so the two cannot drift apart.
    // 中文：以全局逻辑坐标记录面板和三个按钮，供输入过滤器判定点击命中。按钮位置与 buildPanel() 的绘制共用布局，两者始终对齐。
    const QPointF panelOrigin = windowTopLeft + drawnLocal.topLeft();
    HitRects hit;
    hit.cooperative = config.cooperativeControls;
    if (config.accessibilityCorrected && !adjustingNow) hit.correction = geometry;
    hit.overlayMode = overlayMode;
    hit.windowOrigin = windowTopLeft;
    hit.panelRect = QRectF(panelOrigin, drawnPanelSize);
    // The margin is part of the panel as far as the pointer is concerned --
    // see AppConfig::interceptMargin -- but it is not allowed outside the
    // window: a margin hanging over the edge would swallow clicks aimed at
    // whatever is behind the window, which is not what the panel is for.
    // 中文：处理指针时，边距也算面板的一部分，见 AppConfig::interceptMargin。边距不得超出窗口，以免拦截发往窗口后方的点击。
    const qreal margin = interceptMargin(config);
    hit.interceptRect =
        hit.panelRect.adjusted(-margin, -margin, margin, margin)
            .intersected(QRectF(windowTopLeft, window->frameGeometry().size()));
    QRectF cluster;
    for (int i = 0; i < TypeCount; ++i) {
        hit.dots[i] = config.cooperativeControls
            ? config.cooperativeButtons[i].translated(windowTopLeft)
            : dotRect(drawnPanelSize, geometry, i).translated(panelOrigin);
        cluster = cluster.isEmpty() ? hit.dots[i] : cluster.united(hit.dots[i]);
    }
    hit.clusterRect = cluster.adjusted(-1.0, -1.0, 1.0, 1.0);

    // The tiling menu, if one is open on this window. It hangs from the panel
    // being drawn now -- the draft, while the panel is being positioned -- and
    // from the light that opens it, and it is drawn under the same transform
    // and the same clip as the panel: it belongs to this window, so a window
    // stacked above covers it exactly as it covers anything else here.
    // 中文：窗口若打开了平铺菜单，菜单就锚定在当前面板上打开它的按钮处，定位期间使用草稿面板。
    // 菜单沿用面板的变换和裁剪，作为本窗口的一部分，它与窗口其他内容一样会被上层窗口遮挡。
    //
    // Where it is, though, is a question about the panel and the window and
    // nothing else -- not about which pixels this frame happens to repaint. It
    // is set here on every frame that gets this far, and the menu's rectangle is
    // the one the input filter hit-tests, so a frame that repaints the panel and
    // not the menu (the hover ring going out under the light, say) must leave it
    // exactly where it is. Making it depend on the frame's damage instead is how
    // a menu ends up on screen taking no clicks: damaged once at the moment it
    // opened, then never again while its pixels sit there undisturbed.
    // 中文：菜单位置只由面板和窗口几何决定。每帧执行到这里都会设置输入过滤器使用的菜单命中矩形。
    // 即使本帧只重绘面板（例如按钮下的悬停环消失），菜单的位置也应保持不变。若命中矩形依赖重绘区域，
    // 菜单打开时重绘一次，之后像素一直没变，就会出现菜单仍显示却收不到点击的情况。
    //
    // Empty when the menu has nowhere to go -- the window was made shorter under
    // it -- and the input filter closes it on the next event.
    // 中文：窗口变矮、放不下菜单时，菜单矩形为空，输入过滤器会在下一次事件时关闭菜单。
    QRectF menuRect;
    QRectF menuLogical;
    KWin::Region menuClip;
    if (m_menu.window == window && controlsReady && canPublishHits) {
        const auto menu = tileMenuRect(hit.panelRect, window->frameGeometry(),
                                       hit.dots[zoomDotIndex()].center());
        m_menu.rect = menu.value_or(QRectF());
        m_menu.dark = dark;
        if (menu) {
            menuRect = *menu;
            const QRectF menuLocal = menuRect.translated(-windowTopLeft);
            menuLogical = QRectF(origin
                                     + QPointF(menuLocal.x() * transform.xScale,
                                               menuLocal.y() * transform.yScale),
                                 QSizeF(menuLocal.width() * transform.xScale,
                                        menuLocal.height() * transform.yScale));
            menuClip = clippedToWindow(deviceRegion, viewport, menuLogical);
        }
    }
    QRectF adjustBarLogical;
    KWin::Region adjustBarClip;
    if (adjustingNow && !config.cooperativeControls && controlsReady) {
        const AdjustOptions opts = m_adjustOptions.value(window);
        const AdjustBarLayout layout = adjustBarLayout(
            hit.panelRect, window->frameGeometry(),
            opts.canToggleScope, opts.hasExistingRule);
        m_adjustBar.window = window;
        m_adjustBar.layout = layout;
        m_adjustBar.state.mode = opts.mode;
        m_adjustBar.state.scope = opts.scope;
        m_adjustBar.state.canToggleScope = opts.canToggleScope;
        m_adjustBar.state.hasRole = opts.hasRole;
        m_adjustBar.state.hasExistingRule = opts.hasExistingRule;
        m_adjustBar.state.dark = dark;
        m_adjustBar.hasLayout = !layout.isEmpty();
        if (!layout.isEmpty()) {
            const QRectF barLocal = layout.rect.translated(-windowTopLeft);
            adjustBarLogical = QRectF(
                origin + QPointF(barLocal.x() * transform.xScale,
                                 barLocal.y() * transform.yScale),
                QSizeF(barLocal.width() * transform.xScale,
                       barLocal.height() * transform.yScale));
            adjustBarClip = clippedToWindow(deviceRegion, viewport, adjustBarLogical);
        }
    } else if (m_adjustBar.window == window) {
        m_adjustBar = AdjustBarCache{};
    }
    if (controlsReady) {
        if (canPublishHits) m_hits[window] = hit;
        if (sourceCapture) m_sourceHits[window] = hit;
    }

    // What this frame has to draw: the panel, and then the menu under it if one
    // is open. `deviceRegion` is this frame's damage, not a statement about
    // where either of the two is -- and the two are different rectangles, the
    // menu hanging below the panel, so it is ordinary for one of them to have
    // nothing to paint while the other has plenty. An application repainting
    // its content under an open menu damages the menu and not the panel, and
    // that is the normal case whenever the pointer is anywhere over the window.
    // 中文：本帧先绘制面板，再绘制其下方已打开的菜单。`deviceRegion` 表示本帧的重绘区域，与二者的位置无关。
    // 它们是两个不同的矩形，一个需要重绘而另一个无需重绘很常见。只要指针还在窗口上方，
    // 应用重绘菜单下方的内容、仅使菜单需要重绘而不影响面板，就是正常情况。
    //
    // So neither is allowed to decide whether the other is drawn. A single early
    // return on the panel's clip used to: the menu's pixels were then left for
    // the window's own content to paint over -- the menu flicking out and
    // patches of the application showing through it, once per repaint
    // underneath, until something damaged the menu again.
    // 中文：因此要独立判断两者是否需要绘制。此前面板裁剪后为空就提前返回，导致窗口内容覆盖菜单像素。
    // 下方每重绘一次，菜单就会短暂消失并露出部分应用内容，直到菜单再次被标记为需要重绘。
    //
    // Both are asked after the hit rects are published rather than before, so
    // that a frame with nothing to paint still ends with the panel and the menu
    // where they are, and taking the pointer with them.
    // 中文：先发布命中矩形，再判断二者是否需要绘制。即使本帧没有任何像素要画，面板和菜单也会保留原位置并继续响应指针。
    const QRectF paintBounds = config.cooperativeControls
        ? logicalRect.adjusted(-CooperativeLightPadding*transform.xScale, -CooperativeLightPadding*transform.yScale,
                               CooperativeLightPadding*transform.xScale, CooperativeLightPadding*transform.yScale)
        : logicalRect;
    // The independent cover can extend beyond an edge. Crop its painting,
    // without re-centering or clipping the layout used by the button hit rects.
    // 中文：独立遮盖层可能越过窗口边缘。只裁剪绘制结果，按钮命中矩形所用的布局无需重新居中或裁剪。
    const QRectF transformedFrame(origin, QSizeF(window->frameGeometry().width() * transform.xScale,
                                                window->frameGeometry().height() * transform.yScale));
    const auto panelRegion = geometry.independentBackground && !config.cooperativeControls
        ? clippedToWindow(deviceRegion, viewport, transformedFrame) : deviceRegion;
    const KWin::Region clip = clippedToWindow(panelRegion, viewport, paintBounds);
    if (!clip.isEmpty()) {
        const bool retiring = window->isMinimized() || window->isDeleted();
        const bool active = !retiring && (KWin::effects->activeWindow() == window);
        // The hover ring is not drawn while the window is being adjusted: the
        // panel is being positioned, and a ring following the pointer across it
        // says nothing about that. Minimizing/closing windows also drop hover.
        // 中文：调整窗口面板位置时不画悬停环，因为随指针移动的环对定位没有帮助。最小化或关闭中的窗口也不显示悬停效果。
        const bool adjusting = !retiring && adjustingNow;
        const bool interactiveHover = !retiring && !adjusting && m_hoverWindow == window;
        const Action hovered = interactiveHover ? m_hovered : Action::None;
        const bool lightsHovered =
            interactiveHover && (m_hovered != Action::None || m_nearLights);
        const bool showGlyphs = (config.glyphMode == GlyphMode::Always) || lightsHovered;
        // What the green dot's glyph is drawn from. `performAction` toggles on
        // exactly this test, so the mark and the click agree by construction
        // rather than by two conditions that happen to match today.
        // 中文：用该条件确定绿色按钮的图标。`performAction` 也据此切换动作，确保图标与点击行为始终一致。
        const KWin::Window *w = window->window();
        const bool maximized =
            w && w->maximizeMode() == KWin::MaximizeFull;
        // RGB changes only a uniform, not three supersampled button textures.
        // 中文：RGB 变更只需更新一个 uniform，无需重建三个超采样按钮纹理。
        const qreal scale = viewport.scale();
        const PanelWindowContour contour = resolvedWindowContour(window);
        if (!config.cooperativeControls && overlayMode != OverlayMode::Transparent) {
            auto backgroundClip = clip;
            // Where the Auto background plate may reach this frame. For the
            // independent cover the plate extends to the sampled title-bar
            // bottom and needs the cache's own confirmation; otherwise
            // drawnLocal has already been clipped to that bottom. The crop is
            // painting only -- the layout the hit rects keep is unchanged.
            // 中文：确定本帧 Auto 背景底板的绘制范围。独立遮盖层的底板延伸到取样所得的标题栏底边，需要取样缓存确认该边界。
            // 其他情况下 drawnLocal 已裁剪到该底边。裁剪只影响绘制，命中矩形沿用原布局。
            if (!adjustingNow && overlayMode == OverlayMode::Cover
                && (geometry.independentBackground
                    ? confirmedBottom >= tintPanel.bottom()
                    : confirmedBottom > drawnLocal.top())) {
                QRectF backgroundBounds = transformedFrame;
                backgroundBounds.setHeight(confirmedBottom * transform.yScale);
                backgroundClip = clippedToWindow(backgroundClip, viewport, backgroundBounds);
            }
            if (KWin::GLTexture *background = backgroundTexture(drawnPanelSize, scale, geometry, contour))
                blit(viewport, backgroundClip, logicalRect, background, panelColor,
                     sameFrameTint, true, transform.opacity, transform.brightness);
        }
        if (config.cooperativeControls) {
            for (int i = 0; i < TypeCount; ++i) {
                const auto dot = config.cooperativeButtons[i];
                if (dot.isEmpty()) continue;
                const QRectF padded = dot.adjusted(-CooperativeLightPadding, -CooperativeLightPadding,
                                                   CooperativeLightPadding, CooperativeLightPadding);
                const QRectF drawn(origin + QPointF(padded.x()*transform.xScale, padded.y()*transform.yScale),
                                   QSizeF(padded.width()*transform.xScale, padded.height()*transform.yScale));
                const auto dotClip = clippedToWindow(deviceRegion, viewport, drawn);
                if (dotClip.isEmpty()) continue;
                if (auto *texture = cooperativeTexture(dot.size(), scale, CooperativeSlotType[i], active,
                        hovered == actionFor(CooperativeSlotType[i]), maximized, showGlyphs))
                    blit(viewport, dotClip, drawn, texture, Qt::white, false, true,
                         transform.opacity, transform.brightness);
            }
        } else if (KWin::GLTexture *tex = panelTexture(drawnPanelSize, scale, active, dark,
                                                geometry, hovered, adjusting,
                                                maximized, showGlyphs, contour)) {
            blit(viewport, clip, logicalRect, tex, sameFrameTint ? panelColor : QColor(Qt::white),
                 sameFrameTint, false, transform.opacity, transform.brightness);
        }
    }

    // The menu, over the panel. The two do not overlap -- the menu's top edge
    // is the panel's bottom edge, and the panel is a rounded chip inside its
    // own rectangle -- so the order between them does not matter; drawing it
    // second is simply the order they are stacked in if that ever changes.
    // 中文：菜单在面板之后绘制。菜单顶边与面板底边相接，面板本身是其矩形内的圆角块，目前两者并不重叠，
    // 绘制顺序不影响效果。把菜单放在后面，是为了日后发生重叠时仍按堆叠顺序绘制。
    //
    // Its clip is its own, and it is drawn whether or not the panel was: the
    // clip is the part of the menu this frame repaints, and nothing to draw
    // there is the only reason not to draw it.
    // 中文：菜单单独计算本帧重绘区域，是否绘制面板与它无关。只有裁剪后没有内容时才跳过菜单绘制。
    if (!menuClip.isEmpty()) {
        const qreal scale = viewport.scale();
        if (KWin::GLTexture *menu = tileMenuTexture(scale, m_menu.dark, m_menu.hovered)) {
            blit(viewport, menuClip, menuLogical, menu, Qt::white, false, true,
                 transform.opacity, transform.brightness);
        }
    }
    if (!adjustBarClip.isEmpty() && m_adjustBar.hasLayout) {
        const qreal scale = viewport.scale();
        if (KWin::GLTexture *bar = adjustBarTexture(scale, m_adjustBar.layout, m_adjustBar.state)) {
            blit(viewport, adjustBarClip, adjustBarLogical, bar);
        }
    }
}

void ButtonRenderer::blit(const KWin::RenderViewport &viewport,
                          const KWin::Region &clip, const QRectF &logicalRect,
                          KWin::GLTexture *texture, const QColor &modulation,
                          bool sameFrameTint, bool tintBackground,
                          qreal opacity, qreal brightness)
{
    if (!texture || clip.isEmpty()) {
        return;
    }

    // The projection matrix takes scaled global coordinates, while damage and
    // visible regions are in viewport device coordinates. Keep both origins so
    // a visible piece can be positioned and sampled from the same panel image.
    // 中文：投影矩阵使用缩放后的全局坐标，重绘区域和可见区域使用视口设备坐标。保留两个原点，以便定位可见片段并从同一张面板图像取样。
    const qreal scale = viewport.scale();
    const QRectF deviceAbs(logicalRect.topLeft() * scale, logicalRect.size() * scale);
    const QRectF panelDevice = viewport.mapToDeviceCoordinates(logicalRect);
    if (panelDevice.isEmpty()) {
        return;
    }
    const KWin::Rect panelBounds = panelDevice.toAlignedRect();
    const KWin::Region visiblePieces = clip & KWin::Region(panelBounds);
    if (visiblePieces.isEmpty()) {
        return;
    }

    auto *shaderManager = KWin::ShaderManager::instance();
    // Explicit premultiplied modulation, including alpha; never inherit an
    // unset/stale uniform that would make transparent corners render black.
    // 中文：显式设置预乘调制值，包括 alpha，避免沿用未设置或过期的 uniform 导致透明圆角变黑。
    GLint previousActiveTexture = 0, previousTintTexture = 0;
    if (sameFrameTint) {
        glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActiveTexture);
        glActiveTexture(GL_TEXTURE1);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTintTexture);
        m_gpuTint.texture()->bind();
        glActiveTexture(GL_TEXTURE0);
        shaderManager->pushShader(m_gpuTint.panelShader());
    } else {
        shaderManager->pushShader(KWin::ShaderTrait::MapTexture | KWin::ShaderTrait::Modulate);
    }
    KWin::GLShader *shader = shaderManager->getBoundShader();
    if (sameFrameTint) {
        shader->setUniform("sampler", 0);
        shader->setUniform("tintSampler", 1);
        shader->setUniform("tintBackground", int(tintBackground));
    }
    const float effectiveOpacity = std::clamp(float(opacity), 0.0f, 1.0f);
    const float effectiveBrightness = std::clamp(float(brightness), 0.0f, 1.0f);
    const float alpha = modulation.alphaF() * effectiveOpacity;
    shader->setUniform(KWin::GLShader::Vec4Uniform::ModulationConstant,
                       QVector4D(modulation.redF() * effectiveBrightness * alpha,
                                 modulation.greenF() * effectiveBrightness * alpha,
                                 modulation.blueF() * effectiveBrightness * alpha,
                                 alpha));
    shader->setUniform(KWin::GLShader::IntUniform::TextureWidth, texture->width());
    shader->setUniform(KWin::GLShader::IntUniform::TextureHeight, texture->height());

    // These textures are premultiplied ARGB with transparent rounded corners.
    // Without an explicit blend the corners would be written straight into the
    // framebuffer as alpha 0 (which shows up as opaque black), so blend them
    // properly and restore the previous state afterwards.
    // 中文：纹理采用带透明圆角的预乘 ARGB。若不显式启用混合，圆角会以 alpha 为 0 的像素直接写入帧缓冲，
    // 显示为不透明黑色。因此要正确混合，并在绘制后恢复先前状态。
    const GLboolean blendWasEnabled = glIsEnabled(GL_BLEND);
    GLint prevSrcRgb = 0;
    GLint prevDstRgb = 0;
    GLint prevSrcAlpha = 0;
    GLint prevDstAlpha = 0;
    glGetIntegerv(GL_BLEND_SRC_RGB, &prevSrcRgb);
    glGetIntegerv(GL_BLEND_DST_RGB, &prevDstRgb);
    glGetIntegerv(GL_BLEND_SRC_ALPHA, &prevSrcAlpha);
    glGetIntegerv(GL_BLEND_DST_ALPHA, &prevDstAlpha);

    glEnable(GL_BLEND);
    glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA,
                        GL_ONE, GL_ONE_MINUS_SRC_ALPHA);

    // GLTexture's hardware-clipping path needs framebuffer-local scissor
    // coordinates. The effect's region is in viewport device coordinates, so
    // feeding it to that path can either ignore the cover or hide the whole
    // panel. Draw only the visible geometry instead: each rectangle maps to
    // the corresponding source slice of the cached panel texture.
    // 中文：GLTexture 的硬件裁剪使用帧缓冲局部的剪裁坐标。传入特效所用的视口设备坐标可能导致遮盖层未被裁剪，
    // 或整个面板消失。因此只绘制可见的几何区域，每个矩形对应缓存面板纹理中的一个源切片。
    if (visiblePieces.contains(panelBounds)) {
        QMatrix4x4 mvp = viewport.projectionMatrix();
        mvp.translate(deviceAbs.x(), deviceAbs.y());
        shader->setUniform(KWin::GLShader::Mat4Uniform::ModelViewProjectionMatrix,
                           mvp);
        texture->render(deviceAbs.size());
    } else {
        const qreal sourceScaleX = texture->width() / panelDevice.width();
        const qreal sourceScaleY = texture->height() / panelDevice.height();
        for (const KWin::Rect &piece : visiblePieces.rects()) {
            const qreal dx = piece.x() - panelDevice.x();
            const qreal dy = piece.y() - panelDevice.y();
            const QRectF source(dx * sourceScaleX, dy * sourceScaleY,
                                piece.width() * sourceScaleX,
                                piece.height() * sourceScaleY);
            QMatrix4x4 mvp = viewport.projectionMatrix();
            mvp.translate(deviceAbs.x() + dx, deviceAbs.y() + dy);
            shader->setUniform(KWin::GLShader::Mat4Uniform::ModelViewProjectionMatrix,
                               mvp);
            texture->render(source, KWin::Region::infinite(), piece.size());
        }
    }

    glBlendFuncSeparate(prevSrcRgb, prevDstRgb, prevSrcAlpha, prevDstAlpha);
    if (!blendWasEnabled) {
        glDisable(GL_BLEND);
    }

    shaderManager->popShader();
    if (sameFrameTint) {
        glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, previousTintTexture);
        glActiveTexture(previousActiveTexture);
    }
}

bool ButtonRenderer::tintFor(const KWin::RenderTarget &renderTarget,
                              const KWin::RenderViewport &viewport,
                              KWin::EffectWindow *window,
                              const QRectF &panel,
                              const QRectF &cover,
                              const KWin::Region &deviceRegion,
                              qreal tintSampleY,
                              bool *dark,
                              QColor *color)
{
    if (window->isMinimized() || window->isDeleted()) {
        const auto existing = m_cache.constFind(window);
        if (existing != m_cache.constEnd() && existing->known) {
            *dark = existing->dark;
            if (color) *color = existing->color;
            return true;
        }
    }
    const bool isActive = (KWin::effects && KWin::effects->activeWindow() == window);
    const QSizeF windowSize = window->frameGeometry().size();
    const Clock::time_point now = Clock::now();

    auto it = m_cache.find(window);
    if (it == m_cache.end()) {
        it = m_cache.insert(window, CacheEntry{});
        it->sampleToken = ++m_nextSampleToken;
    } else if (it->resetReadback || it->tintSampleY != tintSampleY || !sameSize(it->windowSize, windowSize)
               || !sameSize(it->panel.size(), panel.size())
               || std::abs(it->panel.x() - panel.x()) > SizeTolerance
               || std::abs(it->panel.y() - panel.y()) > SizeTolerance
               || !sameSize(it->cover.size(), cover.size())
               || std::abs(it->cover.x() - cover.x()) > SizeTolerance
               || std::abs(it->cover.y() - cover.y()) > SizeTolerance) {
        // A completed transfer belongs to the geometry at enqueue time.
        // 中文：已完成的传输对应入队时的几何信息。
        it->sampler->discard();
        it->requestRefresh();
        it->backgroundBottom = -1;
        it->bottomVotes = 0;
        it->bottomAttempts = 0;
        it->resetReadback = false;
    }
    it->windowSize = windowSize;
    it->panel = panel;
    it->cover = cover;
    it->tintSampleY = tintSampleY;

    // This paint will use the accepted tint immediately; invalidating its
    // source here would only force another full-window capture.
    // 中文：本次绘制会立即使用已接受的背景色。在此将源画面标为失效只会迫使系统再次捕获整个窗口。
    if (consumeSample(*it, now)) {
        const QRectF frame = window->frameGeometry();
        repaintRect(it->cover.translated(frame.topLeft()).intersected(frame));
    }
    if (!it->sampler->pending()
        && (it->lastRead == Clock::time_point{} || now - it->lastRead >= it->interval())) {
        // Failed/occluded attempts also consume the cadence budget.
        // 中文：失败或被遮挡的尝试也计入采样频率的限制。
        it->attempted(now);
        if (!it->sampler->enqueue(renderTarget, viewport, window, deviceRegion, panel, cover, tintSampleY))
            it->rejectSample();
    }

    if (isActive || it->sampler->pending() || it->needsFollowup()) scheduleSample(window);
    if (!it->known) return false;
    *dark = it->dark;
    if (color) *color = it->color;
    return true;
}

bool ButtonRenderer::consumeSample(CacheEntry &entry, Clock::time_point now)
{
    const bool wasPending = entry.sampler->pending();
    bool sampledDark = false;
    QColor sampledColor;
    if (entry.sampler->take(&sampledDark, &sampledColor)) {
        // Confirmation measures separation between captures, not variable GPU
        // completion/poll times; otherwise two valid frames can need a third.
        // 中文：确认以两次捕获的间隔为准，避免用波动的 GPU 完成或轮询时间衡量，否则已有两帧有效样本时仍可能需要第三帧。
        const bool changed = entry.accept(sampledDark, sampledColor, entry.lastRead);
        // Publish the boundary only with a confirmed background color.
        // 中文：只有背景色得到确认后才发布边界。
        if (entry.known && !entry.pending) {
            const qreal bottom = entry.sampler->backgroundBottom();
            entry.bottomAttempts = std::min(entry.bottomAttempts + 1, TitlebarTintState::WarmupReads);
            if (entry.bottomVotes == 0 || std::abs(bottom - entry.pendingBottom) > 0.5) {
                entry.pendingBottom = bottom;
                entry.bottomVotes = 1;
            } else {
                entry.bottomVotes = 2;
                entry.bottomAttempts = 0;
                if (std::abs(bottom - entry.backgroundBottom) > 0.5) {
                    entry.backgroundBottom = bottom;
                    return true;
                }
            }
        }
        return changed;
    }
    if (entry.sampler->pending() && now - entry.lastRead >= ReadbackTimeout) {
        entry.sampler->discard();
    }
    if (wasPending && !entry.sampler->pending()) {
        entry.rejectSample();
        entry.bottomVotes = 0;
    }
    return false;
}

void ButtonRenderer::scheduleSample(KWin::EffectWindow *window)
{
    auto it = m_cache.find(window);
    if (it == m_cache.end()) return;
    const auto now = Clock::now();
    const auto due = it->sampler->pending() ? now + it->readbackPollInterval(now)
                                          : it->lastRead + it->interval();
    // A natural paint may queue a read before the idle timer fires. Replace
    // that timer with the earlier GPU poll; its old callback is token-guarded.
    // 中文：正常绘制可能在空闲计时器触发前把读取请求入队。改为安排更早的 GPU 轮询，旧计时器的回调由令牌校验保护。
    if (it->sampleScheduled && it->sampleDue <= due) return;
    const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(due - now);
    const int delay = std::max(1, int(remaining.count()) + 1);
    const quint64 token = it->sampleToken = ++m_nextSampleToken;
    it->sampleScheduled = true;
    it->sampleDue = due;
    QTimer::singleShot(delay, this,
                       [this, guarded = QPointer<KWin::EffectWindow>(window), token]() {
        if (!guarded) return;
        auto entry = m_cache.find(guarded);
        if (entry == m_cache.end() || entry->sampleToken != token) return;
        entry->sampleScheduled = false;
        if (!KWin::effects) return;
        if (guarded->isMinimized()) return; // Delayed eviction preserves the animation capture. 中文：延后清理缓存可保留动画所用的捕获画面。
        const bool active = KWin::effects->activeWindow() == guarded;
        if (entry->resetReadback) {
            // Focus callbacks only mark CPU state. Retire the old GPU read in
            // the next paint, where the correct context is already current.
            // 中文：焦点回调只标记 CPU 端状态。等下一次绘制时再清理旧的 GPU 读取请求，此时正确的上下文已设为当前上下文。
            requestSample(guarded, entry->panel.united(entry->cover), entry->tintSampleY);
            return;
        }
        if (entry->sampler->pending()) {
            // Fence polling and mapping need a context, but no scene repaint.
            // A source repaint invalidates ContinuousClip's whole-window FBO.
            // 中文：轮询同步栅栏和映射缓冲区需要图形上下文，无需重绘场景。重绘源画面会使 ContinuousClip 的整窗 FBO 失效。
            KWin::effects->makeOpenGLContextCurrent();
            if (!sameSize(entry->windowSize, guarded->frameGeometry().size())) {
                entry->sampler->discard();
                entry->requestRefresh();
            } else if (consumeSample(*entry, Clock::now())) {
                const QRectF frame = guarded->frameGeometry();
                // The initial confirmed tint has no published hit rect yet.
                // Repaint the cached cover, including its expanded margins.
                // 中文：首次确认背景色时还没有已发布的命中矩形。重绘缓存中的遮盖区域，并包含扩展的边距。
                repaintRect(entry->cover.translated(frame.topLeft()).intersected(frame));
            }
            if (active || entry->sampler->pending() || entry->needsFollowup()) scheduleSample(guarded);
        } else if (active || entry->needsFollowup()) {
            requestSample(guarded, entry->panel.united(entry->cover), entry->tintSampleY,
                          entry->sampler->probeRect());
        }
    });
}

void ButtonRenderer::requestSample(KWin::EffectWindow *window, const QRectF &panel,
                                   qreal tintSampleY, const QRectF &probe)
{
    if (!KWin::effects || !window) {
        return;
    }
    const QRectF frame = window->frameGeometry();
    // Include both the RGB sampling row and the vertical boundary probe.
    // 中文：同时纳入 RGB 取样行和沿竖直方向探测边界的区域。
    const QRectF band = probe.isEmpty()
        ? QRectF(frame.x(), frame.y(), frame.width(), std::min(frame.height(), std::max(panel.bottom(), tintSampleY) + 4))
        : probe.translated(frame.topLeft()).adjusted(-1, -1, 1, 1).intersected(frame);
    repaintRect(band);
}

void ButtonRenderer::repaintRect(const QRectF &globalRect)
{
    if (!KWin::effects || globalRect.isEmpty()) {
        return;
    }
    KWin::effects->addRepaint(KWin::RectF(globalRect.x(), globalRect.y(),
                                          globalRect.width(),
                                          globalRect.height()));
}

PanelGeometry ButtonRenderer::effectiveGeometry(KWin::EffectWindow *window,
                                                const AppConfig &config) const
{
    const auto it = m_pending.constFind(window);
    return it == m_pending.constEnd() ? config.geometry : it.value();
}

QRectF ButtonRenderer::panelRectFor(KWin::EffectWindow *window,
                                    const PanelGeometry &geometry) const
{
    if (!window) {
        return {};
    }
    const QRectF frame = window->frameGeometry();
    return panelRect(geometry, frame.size()).translated(frame.topLeft());
}

QRectF ButtonRenderer::currentRect(KWin::EffectWindow *window) const
{
    const auto pending = m_pending.constFind(window);
    if (pending != m_pending.constEnd()) {
        return panelRectFor(window, pending.value());
    }
    // No draft: the rectangle the panel was last drawn at, which is what is on
    // screen. Absent for a window whose panel is not drawn at all -- a window
    // being animated, or one the guards reject -- and then there is nothing to
    // damage.
    // 中文：没有调整草稿时，使用面板上次绘制的矩形，即屏幕上显示的位置。窗口正在播放动画或未通过前置检查时，
    // 根本没有绘制面板，相应地也没有区域需要重绘。
    const auto hit = m_hits.constFind(window);
    if (hit == m_hits.constEnd()) return {};
    return hit->cooperative ? hit->panelRect.adjusted(-CooperativeLightPadding, -CooperativeLightPadding,
                                                     CooperativeLightPadding, CooperativeLightPadding)
                            : hit->panelRect;
}

PanelGeometry ButtonRenderer::pendingGeometry(KWin::EffectWindow *window) const
{
    return m_pending.value(window);
}

std::optional<PanelGeometry> ButtonRenderer::correctedGeometry(KWin::EffectWindow *window) const
{
    const auto hit = m_hits.constFind(window);
    return hit == m_hits.cend() ? std::nullopt : hit->correction;
}

bool ButtonRenderer::hasPendingGeometry(KWin::EffectWindow *window) const
{
    return m_pending.contains(window);
}

void ButtonRenderer::setPendingGeometry(KWin::EffectWindow *window,
                                        const PanelGeometry &draft)
{
    if (!window) {
        return;
    }
    const auto existing = m_pending.constFind(window);
    if (existing != m_pending.constEnd()
        && sameGeometry(existing.value(), draft)) {
        return;
    }

    // The panel that is on screen now has to be repainted as well as the one
    // that is about to be, or the draft leaves a copy of itself behind at every
    // step of a drag.
    // 中文：既要重绘面板当前显示的位置，也要重绘它即将到达的位置，否则拖动每一步都会在原处留下草稿残影。
    if (m_adjustBar.window == window && m_adjustBar.hasLayout) {
        repaintRect(m_adjustBar.layout.rect);
    }
    repaintRect(currentRect(window));
    m_pending[window] = draft;
    const QRectF nextPanel = panelRectFor(window, draft);
    repaintRect(nextPanel);
    if (m_adjusting.contains(window)) {
        const AdjustOptions opts = m_adjustOptions.value(window);
        repaintRect(adjustBarLayout(nextPanel, window->frameGeometry(),
                                    opts.canToggleScope, opts.hasExistingRule).rect);
    }
}

void ButtonRenderer::clearPendingGeometry(KWin::EffectWindow *window,
                                          const PanelGeometry &base)
{
    if (!window || !m_pending.contains(window)) {
        return;
    }
    if (m_adjustBar.window == window && m_adjustBar.hasLayout) {
        repaintRect(m_adjustBar.layout.rect);
    }
    repaintRect(panelRectFor(window, m_pending.value(window)));
    m_pending.remove(window);
    // `base` rather than currentRect(): after the removal the hit rects still
    // hold the draft, because that is what the last frame was painted with. The
    // geometry the configuration resolves to is the one the next frame draws,
    // and only the caller knows it.
    // 中文：使用 `base`，因为移除草稿后，currentRect() 对应的命中矩形仍保留上一帧绘制草稿时的几何。
    // 下一帧按配置解析出的几何绘制，只有调用方知道该几何。
    repaintRect(panelRectFor(window, base));
}

void ButtonRenderer::setAdjusting(KWin::EffectWindow *window, bool adjusting)
{
    if (!window) {
        return;
    }
    const bool was = m_adjusting.contains(window);
    if (was == adjusting) {
        return;
    }
    const QRectF rect = currentRect(window);
    if (adjusting) {
        m_adjusting.insert(window);
        // The hover ring goes away with the adjust ring.
        // 中文：退出调整时，悬停环与调整环一同消失。
        if (m_hoverWindow == window) {
            m_hovered = Action::None;
            m_insidePanel = false;
            m_nearLights = false;
        }
    } else {
        m_adjusting.remove(window);
        m_adjustOptions.remove(window);
        if (m_adjustBar.window == window) {
            if (m_adjustBar.hasLayout) {
                repaintRect(m_adjustBar.layout.rect);
            }
            m_adjustBar = AdjustBarCache{};
        }
    }
    // The panel is drawn differently either way, and the texture is keyed on
    // which, so the whole rectangle has to be redrawn.
    // 中文：两种状态的面板绘制方式不同，纹理缓存键也区分状态，因此需要重绘整个矩形。
    repaintRect(rect);
}

bool ButtonRenderer::adjusting(KWin::EffectWindow *window) const
{
    return m_adjusting.contains(window);
}

void ButtonRenderer::setAdjustOptions(KWin::EffectWindow *window,
                                      OverlayMode mode,
                                      MatchScope scope,
                                      bool canToggleScope,
                                      bool hasRole,
                                      bool hasExistingRule)
{
    if (!window) {
        return;
    }
    m_adjustOptions[window] = AdjustOptions{
        mode, scope, canToggleScope, hasRole, hasExistingRule
    };
    if (m_adjustBar.window == window) {
        m_adjustBar.state.mode = mode;
        m_adjustBar.state.scope = scope;
        m_adjustBar.state.canToggleScope = canToggleScope;
        m_adjustBar.state.hasRole = hasRole;
        m_adjustBar.state.hasExistingRule = hasExistingRule;
        if (m_adjustBar.hasLayout) {
            repaintRect(m_adjustBar.layout.rect);
        }
    } else {
        const QRectF panel = currentRect(window);
        if (!panel.isEmpty()) {
            repaintRect(adjustBarLayout(panel, window->frameGeometry(),
                                        canToggleScope, hasExistingRule).rect);
        }
    }
    repaintRect(currentRect(window));
}

bool ButtonRenderer::adjustBarContains(const QPointF &logicalPos) const
{
    if (!m_adjustBar.window || !m_adjustBar.hasLayout
        || !m_adjustBar.layout.rect.contains(logicalPos)) {
        return false;
    }
    return exposedAt(m_adjustBar.window, logicalPos);
}

std::optional<AdjustAction> ButtonRenderer::adjustBarActionAt(const QPointF &logicalPos) const
{
    if (!adjustBarContains(logicalPos)) {
        return std::nullopt;
    }
    return KOS::adjustBarActionAt(m_adjustBar.layout, logicalPos);
}

void ButtonRenderer::setAdjustBarHovered(const QPointF &logicalPos)
{
    if (!m_adjustBar.window || !m_adjustBar.hasLayout) {
        return;
    }
    const std::optional<AdjustAction> hovered = adjustBarActionAt(logicalPos);
    if (hovered == m_adjustBar.state.hovered) {
        return;
    }
    m_adjustBar.state.hovered = hovered;
    repaintRect(m_adjustBar.layout.rect);
}

KWin::GLTexture *ButtonRenderer::adjustBarTexture(qreal scale,
                                                  const AdjustBarLayout &layout,
                                                  const AdjustBarState &state)
{
    const QString key = adjustBarTextureKey(scale, layout, state);
    const auto it = m_textures.find(key);
    if (it != m_textures.end()) {
        return it->second.get();
    }
    return cacheTexture(key, buildAdjustBar(scale, layout, state));
}

KWin::GLTexture *ButtonRenderer::backgroundTexture(const QSizeF &panelSize, qreal scale,
                                                   const PanelGeometry &geometry, const PanelWindowContour &contour)
{
    const QSize deviceSize(std::max(1, qRound(panelSize.width() * scale)),
                           std::max(1, qRound(panelSize.height() * scale)));
    const QString key = QStringLiteral("background_%1x%2@%3_f%4")
                            .arg(deviceSize.width())
                            .arg(deviceSize.height())
                            .arg(qRound(scale * 100))
                            .arg(panelBackgroundKey(geometry, contour));
    const auto found = m_textures.find(key);
    if (found != m_textures.end()) return found->second.get();

    const QSize superSize(deviceSize.width() * Supersample,
                          deviceSize.height() * Supersample);
    QImage superImage(superSize, QImage::Format_ARGB32_Premultiplied);
    superImage.fill(Qt::transparent);

    QPainter painter(&superImage);
    painter.setRenderHint(QPainter::Antialiasing);
    const qreal sx = qreal(superSize.width()) / panelSize.width();
    const qreal sy = qreal(superSize.height()) / panelSize.height();
    painter.scale(sx, sy);
    painter.setPen(Qt::NoPen);
    painter.setBrush(Qt::white);
    painter.drawPath(panelBackgroundPath(QRectF(QPointF(), panelSize), geometry, contour));
    painter.end();

    QImage image = superImage.scaled(deviceSize, Qt::IgnoreAspectRatio,
                                     Qt::SmoothTransformation);
    return cacheTexture(key, std::move(image));
}

KWin::GLTexture *ButtonRenderer::panelTexture(const QSizeF &panelSize, qreal scale,
                                               bool active, bool dark,
                                               const PanelGeometry &geometry,
                                               Action hovered, bool adjusting,
                                               bool maximized, bool showGlyphs, const PanelWindowContour &contour)
{
    // The device size and scale are part of the key so each output scale gets
    // pixel-perfect rasterisation. The maximized flag is part of it for the same
    // reason: it is the same panel with the restore glyph on its green dot.
    // 中文：缓存键包含设备像素尺寸和缩放倍率，以确保每种输出缩放倍率下都能按像素准确光栅化。
    // 同理也纳入最大化标记，因为最大化后同一面板的绿色按钮会改用恢复图标。
    const QSize deviceSize(std::max(1, qRound(panelSize.width() * scale)),
                           std::max(1, qRound(panelSize.height() * scale)));
    const QString shapeKey = adjusting ? panelBackgroundKey(geometry, contour) : QStringLiteral("none");
    const QString key = QStringLiteral("%1x%2@%3_%4_%5_%6_%7_%8_%9_%10_%11_%12_%13_f%14")
                            .arg(deviceSize.width())
                            .arg(deviceSize.height())
                            .arg(qRound(scale * 100))
                            .arg(active ? 1 : 0)
                            .arg(dark ? 1 : 0)
                            .arg(geometry.buttonSize)
                            .arg(geometry.buttonSpacing)
                            .arg(static_cast<int>(hovered))
                            .arg(qRound(geometry.panelPadding))
                            // Horizontal padding, which is not the panel's
                            // height: two panels can agree on every rounded
                            // value above and still be different widths.
                            // 中文：还须纳入水平内边距，它与面板高度是两个量。即使上面所有取整值都相同，两个面板仍可能宽度不同。
                            .arg(qRound(effectivePanelPaddingX(geometry) * 4))
                            .arg(adjusting ? 1 : 0)
                            .arg(maximized ? 1 : 0)
                            .arg(showGlyphs ? 1 : 0)
                            .arg(shapeKey)
        + QStringLiteral("_%1_%2_%3_%4_%5").arg(geometry.independentBackground)
            .arg(geometry.coverage.left()).arg(geometry.coverage.top())
            .arg(geometry.coverage.right()).arg(geometry.coverage.bottom());
    auto it = m_textures.find(key);
    if (it == m_textures.end()) {
        return cacheTexture(key, buildPanel(panelSize, scale, active, dark,
                                            geometry, hovered, adjusting,
                                            maximized, showGlyphs, contour));
    }
    return it->second.get();
}

KWin::GLTexture *ButtonRenderer::cooperativeTexture(const QSizeF &size, qreal scale,
    Type type, bool active, bool hovered, bool maximized, bool glyphs)
{
    const QString key = QStringLiteral("cooperative:%1:%2:%3:%4:%5:%6:%7:%8")
        .arg(size.width()).arg(size.height()).arg(scale).arg(int(type)).arg(active).arg(hovered).arg(maximized).arg(glyphs);
    if (auto found = m_textures.find(key); found != m_textures.end()) return found->second.get();
    return cacheTexture(key, renderCooperativeLight(size, scale, type, active, hovered, maximized, glyphs));
}

KWin::GLTexture *ButtonRenderer::cacheTexture(const QString &key, QImage image)
{
    const qsizetype bytes = image.sizeInBytes();
    if (m_textureBytes + bytes > MaxTextureCacheBytes) {
        m_textures.clear();
        m_textureBytes = 0;
    }
    auto texture = KWin::GLTexture::upload(image);
    if (!texture) {
        return nullptr;
    }
    // Sliced draws can sample just beyond an outer texel at a fractional-scale
    // edge. Repeating would pull pixels from the opposite side of the panel.
    // 中文：按切片绘制时，非整数缩放下的边界采样可能略微超出最外侧纹素。若启用纹理重复，会从面板另一侧取到像素。
    texture->setWrapMode(GL_CLAMP_TO_EDGE);
    texture->setFilter(GL_LINEAR);
    m_textureBytes += bytes;
    return m_textures.emplace(key, std::move(texture)).first->second.get();
}

void ButtonRenderer::setHovered(KWin::EffectWindow *window, Action action, bool insidePanel, bool nearLights)
{
    const bool panelIn = (window != nullptr && insidePanel);
    const bool lightsIn = (window != nullptr && (action != Action::None || nearLights));
    if (m_hoverWindow == window && m_hovered == action && m_insidePanel == panelIn && m_nearLights == lightsIn) {
        return;
    }

    // Through the compositor rather than through the window:
    // EffectWindow::addRepaintFull() called from a pointer-motion handler has
    // been crashing KWin, and only the panel rectangle changes anyway.
    // 中文：通过合成器请求重绘，因为在指针移动处理函数中调用 EffectWindow::addRepaintFull() 曾导致 KWin 崩溃。
    // 实际发生变化的也只有面板矩形。
    repaintRect(currentRect(m_hoverWindow));
    m_hoverWindow = window;
    m_hovered = action;
    m_insidePanel = panelIn;
    m_nearLights = lightsIn;
    repaintRect(currentRect(window));
}

void ButtonRenderer::repaintPanels(KWin::EffectWindow *a, KWin::EffectWindow *b)
{
    for (auto *window : {a, b}) {
        const auto entry = m_cache.find(window);
        if (entry == m_cache.end()) continue;
        entry->requestRefresh();
        entry->resetReadback = true;
        // Updating only the chip would leave the adjacent sampling strip out
        // of this frame's damage, delaying the new focus color again.
        // 中文：只更新面板块会漏掉相邻的取样窄条，使它不在本帧的重绘区域内，进一步延迟取得焦点变化后的新颜色。
        requestSample(window, entry->panel.united(entry->cover), entry->tintSampleY);
    }
    // Through the compositor, for the reason setHovered() gives. Only the panels
    // that are on screen: currentRect() is the rectangle a panel was last drawn
    // at, and empty for a window that has none.
    // 中文：通过合成器请求重绘，原因见 setHovered()。这里只处理屏幕上的面板，currentRect() 返回面板上次绘制的矩形，
    // 没有面板的窗口返回空矩形。
    repaintRect(currentRect(a));
    if (b != a) {
        const QRectF panel = currentRect(b);
        // An inactive CSD window may have no cached tint and therefore no
        // panel yet. Give it one paint on activation so its first read runs.
        // 中文：非活动的 CSD 窗口可能还没有缓存背景色，因而没有面板。激活时安排一次绘制，以触发首次读取。
        repaintRect(panel.isEmpty() && b ? QRectF(b->frameGeometry()) : panel);
    }
}

void ButtonRenderer::contentChanged(KWin::EffectWindow *window)
{
    const auto entry = m_cache.find(window);
    if (entry == m_cache.end()) return;
    if (window->isMinimized()) return;
    entry->contentChanged();
    // Client damage requests one refresh even for an inactive window. Keep
    // the last attempt time so video/scroll damage cannot bypass the budget.
    // 中文：即使窗口未激活，客户端内容变动也会请求刷新一次。保留上次尝试时间，避免视频或滚动引发的重绘绕过频率限制。
    scheduleSample(window);
}

void ButtonRenderer::captionChanged(KWin::EffectWindow *window, const AppConfig &config)
{
    if (!window || m_adjusting.contains(window) || config.cooperativeControls) {
        return;
    }
    const QRectF previous = currentRect(window).intersected(window->frameGeometry());
    const QRectF next = config.showButtons ? panelRectFor(window, config.geometry) : QRectF();
    if (sameSize(previous.size(), next.size())
        && std::abs(previous.x() - next.x()) <= SizeTolerance
        && std::abs(previous.y() - next.y()) <= SizeTolerance) {
        return;
    }
    repaintRect(previous);
    repaintRect(next);
}

int ButtonRenderer::zoomDotIndex()
{
    // The light the tiling menu hangs from: the one that performs the action
    // the menu is about. Asked through the order table rather than written down
    // as a number, so that reordering the panel moves the anchor with the light
    // it belongs to -- the same reason hitTest() asks.
    // 中文：平铺菜单锚定在执行该菜单相关动作的按钮上。与 hitTest() 一样，按顺序表查询按钮位置，
    // 避免写死编号，这样重排面板时锚点会随对应按钮移动。
    for (int i = 0; i < TypeCount; ++i) {
        if (actionFor(typeAt(i)) == Action::Maximize) {
            return i;
        }
    }
    return 0;
}

bool ButtonRenderer::openTileMenu(KWin::EffectWindow *window)
{
    if (!window) {
        return false;
    }
    if (m_menu.window == window) {
        return true;
    }

    // A window that cannot be resized has nothing to choose here: every cell but
    // Restore is a size the window takes on, and KWin's own tiling refuses a
    // window without a resize -- as does maximizing it. Offering eight cells of
    // which seven do nothing is worse than offering none, so there is no menu to
    // open.
    // 中文：无法调整大小的窗口不打开菜单。除“恢复”外，各选项都要改变窗口尺寸，KWin 的平铺和最大化也都要求窗口可调整大小。
    // 菜单有八格，其中七格无效时，直接不提供菜单。
    if (KWin::Window *w = window->window(); !w || !w->isResizable()) {
        return false;
    }

    // The menu hangs from a panel that is on screen. A window whose panel was
    // not drawn this frame -- one being animated, one that is covered, one
    // whose tint has not been read yet -- has nothing for it to hang from, and
    // m_hits holds nothing for it either.
    // 中文：菜单须依附于屏幕上可见的面板。若窗口正在播放动画、被遮挡或尚未读取背景色，导致本帧没有绘制面板，
    // 菜单就没有可依附的位置，m_hits 里也没有该窗口的记录。
    const auto hit = m_hits.constFind(window);
    if (hit == m_hits.constEnd()) {
        return false;
    }
    const QRectF panelRect = hit.value().panelRect;
    const std::optional<QRectF> menu =
        tileMenuRect(panelRect, window->frameGeometry(),
                     hit.value().dots[zoomDotIndex()].center());
    if (!menu) {
        return false;
    }

    // One at a time. Opening a second one is what the input filter does when
    // the pointer moves from one window's panel to another's.
    // 中文：一次只打开一个菜单。指针从一个窗口的面板移到另一个窗口的面板时，输入过滤器会打开后者的菜单。
    closeTileMenu();
    m_menu.window = window;
    m_menu.hovered = std::nullopt;
    // Where it is, known before the frame that draws it: the motion that is
    // already on its way must find the menu where it is about to be, or it
    // would arrive outside it and close it again. Every later frame recomputes
    // this from where the panel and the window are then.
    // 中文：在绘制前就要确定菜单位置，让即将到来的指针移动事件命中菜单即将出现的位置，否则事件会落在菜单外并立即关闭它。
    // 后续每一帧都会根据当时的面板和窗口位置重新计算。
    m_menu.rect = *menu;
    repaintRect(panelRect);
    repaintRect(*menu);
    return true;
}

void ButtonRenderer::closeTileMenu()
{
    if (!m_menu.window) {
        return;
    }
    const QRectF rect = m_menu.rect;
    m_menu = TileMenuState{};
    // The menu is not there any more, so the pixels it was drawn over have to
    // be painted again.
    // 中文：菜单已关闭，需要重绘它原先盖住的像素。
    repaintRect(rect);
}

KWin::EffectWindow *ButtonRenderer::tileMenuWindow() const
{
    return m_menu.window;
}

bool ButtonRenderer::tileMenuRegionContains(const QPointF &logicalPos) const
{
    // The menu's rectangle is set from the panel's and the window's geometry on
    // every frame the panel is drawn, and cleared on the frames it is not: empty
    // means there is no menu, wherever the pointer is.
    // 中文：每帧绘制面板时，按面板和窗口几何设置菜单矩形。没有绘制面板的帧会清空矩形，
    // 此时无论指针在哪里，都视为没有菜单。
    if (!m_menu.window || m_menu.rect.isEmpty()) {
        return false;
    }
    const auto hit = m_hits.constFind(m_menu.window);
    if (hit == m_hits.constEnd()) {
        return false;
    }

    // And, as for the panel itself, a part of the window that something is
    // stacked above belongs to that window rather than to this one. That is what
    // the drawing's clip used to stand in for -- and no longer can, now that the
    // clip is the frame's damage rather than the window's visible region.
    // 中文：和面板一样，被堆叠在上方的窗口盖住的区域归上层窗口接收输入。过去可以借用绘制裁剪区做此判断，
    // 现在裁剪区代表本帧的重绘区域，无法反映窗口实际可见范围。
    if (!exposedAt(m_menu.window, logicalPos)) {
        return false;
    }
    if (m_menu.rect.contains(logicalPos)) {
        return true;
    }

    const HitRects &rects = hit.value();
    if (rects.interceptRect.contains(logicalPos)) {
        return true;
    }

    // The column between the panel and the menu, as wide as the panel. The
    // menu's top edge is the panel's bottom edge, so in the ordinary case this
    // is a column of no height and the walk from the light down into the menu
    // passes from one straight into the other. It has height when the menu was
    // slid sideways to fit inside the window: then the pointer can leave the
    // panel's columns above the menu's, and this is what keeps the two ends of
    // that walk joined.
    // 中文：面板与菜单之间的通道与面板等宽。通常菜单顶边和面板底边相接，通道高度为零，指针可从按钮直接进入菜单。
    // 菜单为适应窗口宽度而横向移位时，通道就有了高度，让指针在离开面板的横向范围后仍能连续移入菜单。
    const QRectF column(rects.panelRect.left(), rects.panelRect.bottom(),
                        rects.panelRect.width(),
                        m_menu.rect.bottom() - rects.panelRect.bottom());
    return column.contains(logicalPos);
}

std::optional<TilePreset> ButtonRenderer::tileMenuPresetAt(
    const QPointF &logicalPos) const
{
    return KOS::tileMenuPresetAt(m_menu.rect, logicalPos);
}

void ButtonRenderer::setTileMenuHovered(const QPointF &logicalPos)
{
    if (!m_menu.window) {
        return;
    }
    const std::optional<TilePreset> preset =
        KOS::tileMenuPresetAt(m_menu.rect, logicalPos);
    if (preset == m_menu.hovered) {
        return;
    }
    // The whole box rather than the two cells: it is 139x73, and a highlight
    // that moved from one cell to the next would otherwise have to be drawn out
    // of one rectangle and into another on the same frame.
    // 中文：重绘整个 139×73 的菜单矩形，省得在同一帧分别清除原单元格的高亮并绘制新单元格的高亮。
    repaintRect(m_menu.rect);
    m_menu.hovered = preset;
}

QImage ButtonRenderer::buildPanel(const QSizeF &panelSize, qreal scale, bool active,
                                   bool dark, const PanelGeometry &geometry,
                                   Action hovered, bool adjusting,
                                   bool maximized, bool showGlyphs, const PanelWindowContour &contour) const
{
    const QSize deviceSize(std::max(1, qRound(panelSize.width() * scale)),
                           std::max(1, qRound(panelSize.height() * scale)));
    const QSize superSize(deviceSize.width() * Supersample,
                          deviceSize.height() * Supersample);

    QImage superImage(superSize, QImage::Format_ARGB32_Premultiplied);
    superImage.fill(Qt::transparent);

    QPainter painter(&superImage);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal sx = qreal(superSize.width()) / panelSize.width();
    const qreal sy = qreal(superSize.height()) / panelSize.height();
    painter.scale(sx, sy);

    const qreal w = panelSize.width();
    const qreal h = panelSize.height();

    if (adjusting) {
        // The panel is being positioned. A ring says which panel is being
        // positioned without covering any of it -- and without a numeric
        // readout, which would need a second texture over the thing whose
        // position is the whole point of the exercise. The file the commit
        // writes is the readout.
        // 中文：定位面板时，用环标出正在调整的面板，且不遮挡面板。若显示数字，就得在正要定位的面板上再叠一张纹理。
        // 确认调整后写入的文件会记录具体数值。
        constexpr qreal RingWidth = 1.5;
        painter.setPen(QPen(QColor(0x0A, 0x84, 0xFF), RingWidth));
        painter.setBrush(Qt::NoBrush);
        const QRectF ringRect = QRectF(0, 0, w, h).adjusted(
            RingWidth / 2.0, RingWidth / 2.0, -RingWidth / 2.0, -RingWidth / 2.0);
        painter.drawPath(panelBackgroundPath(ringRect, geometry, contour));

        // The grips, one bar on each edge. They are what makes the width and the
        // height adjustable on their own rather than through the dot size, and
        // they are drawn from gripRect() -- the same rects the session
        // hit-tests -- so the handle that is under the pointer is always the
        // handle that moves.
        // 中文：每条边各有一根拖动手柄，宽度和高度可各自调整，无需改动按钮尺寸。绘制与调整会话的命中测试共用
        // gripRect() 返回的矩形，确保指针指向的手柄就是实际被拖动的手柄。
        painter.setPen(QPen(dark ? QColor(255, 255, 255, 0x90)
                                 : QColor(0, 0, 0, 0x30),
                            0.75));
        painter.setBrush(QColor(0x0A, 0x84, 0xFF));
        for (const PanelEdge edge : {PanelEdge::Left, PanelEdge::Right,
                                     PanelEdge::Top, PanelEdge::Bottom}) {
            painter.drawRect(gripRect(geometry, edge));
        }
    }

    for (int i = 0; i < TypeCount; ++i) {
        const Type type = typeAt(i);
        const QRectF disc = dotRect(panelSize, geometry, i);

        // Hover: a delicate, smooth focus halo around the hovered dot.
        // 中文：悬停时，在指针下的按钮周围画一圈柔和细腻的光晕。
        if (actionFor(type) == hovered) {
            drawHoverRing(painter, disc, type, dark);
        }

        drawLight(painter, disc, type, active, maximized, showGlyphs);
    }

    painter.end();
    return superImage.scaled(deviceSize, Qt::IgnoreAspectRatio,
                             Qt::SmoothTransformation);
}

KWin::GLTexture *ButtonRenderer::tileMenuTexture(qreal scale, bool dark,
                                                 std::optional<TilePreset> hovered)
{
    const QSizeF size = tileMenuSize();
    const QSize deviceSize(std::max(1, qRound(size.width() * scale)),
                           std::max(1, qRound(size.height() * scale)));
    const QString key = QStringLiteral("menu_%1x%2@%3_%4_%5")
                            .arg(deviceSize.width())
                            .arg(deviceSize.height())
                            .arg(qRound(scale * 100))
                            .arg(dark ? 1 : 0)
                            .arg(hovered ? static_cast<int>(*hovered) : -1);
    auto it = m_textures.find(key);
    if (it == m_textures.end()) {
        return cacheTexture(key, buildTileMenu(scale, dark, hovered));
    }
    return it->second.get();
}

QImage ButtonRenderer::buildTileMenu(qreal scale, bool dark,
                                     std::optional<TilePreset> hovered) const
{
    const QSizeF size = tileMenuSize();
    const QSize deviceSize(std::max(1, qRound(size.width() * scale)),
                           std::max(1, qRound(size.height() * scale)));
    const QSize superSize(deviceSize.width() * Supersample,
                          deviceSize.height() * Supersample);

    QImage superImage(superSize, QImage::Format_ARGB32_Premultiplied);
    superImage.fill(Qt::transparent);

    QPainter painter(&superImage);
    painter.setRenderHint(QPainter::Antialiasing, true);
    const qreal sx = qreal(superSize.width()) / size.width();
    const qreal sy = qreal(superSize.height()) / size.height();
    painter.scale(sx, sy);

    // Opaque, like the panel, and with a hairline of its own: the menu hangs
    // over the window's own content rather than over its title bar, and a menu
    // that happened to match what is behind it would have no edge at all.
    // 中文：菜单和面板一样不透明，并带有自己的细边框。菜单盖在窗口内容上，若颜色刚好与底下的内容相同，
    // 没有细边框就看不出边界。
    const QRectF box(QPointF(0, 0), size);
    painter.setPen(QPen(dark ? QColor(255, 255, 255, 0x1A) : QColor(0, 0, 0, 0x1A),
                        0.75));
    painter.setBrush(dark ? QColor(28, 28, 32) : QColor(242, 242, 245));
    painter.drawRoundedRect(box, TileMenuRadius, TileMenuRadius);

    const TileMenuCells cells = tileMenuCells(box);
    for (int i = 0; i < TilePresetCount; ++i) {
        const TilePreset preset = tilePresetAt(i);

        if (hovered && *hovered == preset) {
            painter.setPen(Qt::NoPen);
            painter.setBrush(dark ? QColor(255, 255, 255, 0x1F)
                                  : QColor(0, 0, 0, 0x16));
            painter.drawRoundedRect(cells[i], 6.0, 6.0);
        }

        drawTilePictogram(painter, cells[i], preset, dark);
    }

    painter.end();
    return superImage.scaled(deviceSize, Qt::IgnoreAspectRatio,
                             Qt::SmoothTransformation);
}

Type ButtonRenderer::typeAt(int index)
{
    // Which light sits in each of the three positions of the legacy panel,
    // left to right. The colours, the glyphs, the hit-testing and the actions
    // all follow this, so reordering the panel is this line and nothing else.
    // Matches KDE's default decoration layout (IAX = minimize, maximize,
    // close). Cooperative buttons use CooperativeSlotType instead: their slots
    // are protocol action indices, not panel positions.
    // 中文：此处定义旧面板从左到右的三个按钮。颜色、图标、命中测试和动作都遵循这张表，因此重排只需修改这一行。
    // 默认顺序与 KDE 窗口装饰布局一致（IAX = 最小化、最大化、关闭）。协作按钮使用 CooperativeSlotType，
    // 槽位由协议动作编号决定，与面板位置无关。
    constexpr Type Order[TypeCount] = {Minimize, Maximize, Close};

    if (index < 0 || index >= TypeCount) {
        return Close;
    }
    return Order[index];
}

ButtonRenderer::Action ButtonRenderer::actionFor(Type type)
{
    switch (type) {
    case Close: return Action::Close;
    case Minimize: return Action::Minimize;
    case Maximize: return Action::Maximize;
    case TypeCount: break;
    }
    return Action::None;
}

ButtonRenderer::Action ButtonRenderer::hitTest(const QPointF &logicalPos,
                                               KWin::EffectWindow **window,
                                               bool *insidePanel,
                                               bool *nearLights) const
{
    if (window) {
        *window = nullptr;
    }
    if (insidePanel) {
        *insidePanel = false;
    }
    if (nearLights) {
        *nearLights = false;
    }

    // Most motion events land nowhere near a panel, and the stacking order is
    // only needed for the ones that do.
    // 中文：大多数指针移动事件离面板很远，只有落在面板附近的事件才需查询窗口堆叠顺序。
    bool nearPanel = false;
    for (auto it = m_hits.constBegin(); it != m_hits.constEnd(); ++it) {
        if (it.value().interceptRect.contains(logicalPos)) {
            nearPanel = true;
            break;
        }
    }
    if (!nearPanel || !KWin::effects) {
        return Action::None;
    }

    // Topmost first. Two windows can have their panels over the same pixels --
    // a stacked pair sharing a top-left corner, say -- and only the one on top
    // is on screen; taking the other would act on a window the pointer is not
    // even pointing at.
    // 中文：从最上层窗口开始检查。两个窗口的面板可能盖住同一批像素，例如两个窗口左上角重合时，
    // 只有最上层的面板可见。若命中下层面板，就会操作指针并未指向的窗口。
    const QList<KWin::EffectWindow *> windows = KWin::effects->stackingOrder();
    for (int i = windows.size() - 1; i >= 0; --i) {
        KWin::EffectWindow *w = windows[i];
        if (!w || !w->isVisible() || w->isDeleted() || w->isFullScreen()) {
            continue;
        }
        const auto found = m_hits.constFind(w);
        if (found == m_hits.constEnd()) {
            continue;
        }
        const HitRects &hit = found.value();
        if (!hit.interceptRect.contains(logicalPos)) {
            continue;
        }
        if (!exposedAt(w, logicalPos)) {
            continue;
        }

        if (hit.cooperative) {
            bool onButton = false;
            for (const auto &dot : hit.dots) onButton = onButton || dot.contains(logicalPos);
            if (!onButton) continue; // Transparent gaps remain the application's drag area. 中文：透明间隙仍是应用的拖动区域。
        } else if (hit.overlayMode == OverlayMode::Transparent
                   && !m_adjusting.contains(w)) {
            // Same principle for a transparent overlay without a plate: gaps
            // between the lights stay the application's drag area. While the
            // window is being adjusted the whole draft panel must stay
            // grabbable, so the adjust session keeps the full interception.
            // 中文：没有底板的透明叠加层也遵循同一原则，按钮之间的间隙仍是应用的拖动区域。
            // 调整窗口面板时，整个草稿面板都必须可拖动，所以调整会话会继续拦截面板内的所有指针事件。
            bool onButton = false;
            for (const auto &dot : hit.dots) onButton = onButton || dot.contains(logicalPos);
            if (!onButton) continue;
        }

        if (window) {
            *window = w;
        }
        if (insidePanel) {
            *insidePanel = true;
        }
        if (nearLights) {
            *nearLights = hit.clusterRect.contains(logicalPos);
        }

        for (int i = 0; i < TypeCount; ++i) {
            if (hit.dots[i].contains(logicalPos)) {
                return actionFor(hit.cooperative ? CooperativeSlotType[i] : typeAt(i));
            }
        }
        // Inside the panel but not on a dot: swallow the click, no action.
        // 中文：点击落在面板内但没有命中按钮时，拦截点击，不执行动作。
        return Action::None;
    }

    return Action::None;
}

void ButtonRenderer::syncHits(KWin::EffectWindow *window)
{
    if (!m_hits.contains(window)) {
        const auto source = m_sourceHits.constFind(window);
        if (source == m_sourceHits.cend()) return;
        m_hits.insert(window, source.value());
    }
    auto it = m_hits.find(window);
    if (it == m_hits.end()) return;
    const QPointF origin = window->frameGeometry().topLeft();
    const QPointF delta = origin - it->windowOrigin;
    it->windowOrigin = origin;
    it->panelRect.translate(delta);
    it->interceptRect.translate(delta);
    it->clusterRect.translate(delta);
    for (auto &dot : it->dots) dot.translate(delta);
    if (m_menu.window == window) {
        m_menu.rect = tileMenuRect(it->panelRect, window->frameGeometry(),
            it->dots[zoomDotIndex()].center()).value_or(QRectF());
    }
    if (m_adjustBar.window == window && m_adjustBar.hasLayout) {
        m_adjustBar.layout.rect.translate(delta);
        for (auto &button : m_adjustBar.layout.buttons) {
            button.rect.translate(delta);
        }
    }
}

void ButtonRenderer::clearHits(KWin::EffectWindow *window, bool clearSource)
{
    m_hits.remove(window);
    if (clearSource) m_sourceHits.remove(window);
    if (m_menu.window == window) {
        if (window->isFullScreen()) {
            closeTileMenu();
        } else {
            m_menu.rect = QRectF();
        }
    }
}

void ButtonRenderer::dropSamplingCache(KWin::EffectWindow *window)
{
    m_cache.remove(window); // Destructor retires the PBO in a current GL context. 中文：析构函数在当前 GL 上下文中释放 PBO。
}

void ButtonRenderer::forget(KWin::EffectWindow *window)
{
    m_hits.remove(window);
    m_sourceHits.remove(window);
    m_cache.remove(window);
    // A draft and an adjust ring belong to a window that has gone away. The
    // session that was holding them is told separately by AdjustSession, which
    // is the only thing that could still be pointing at the pointer.
    // 中文：草稿和调整环都属于已消失的窗口。AdjustSession 会单独通知持有它们的调整会话，
    // 因为只有该会话还可能跟踪指针。
    m_pending.remove(window);
    m_adjusting.remove(window);
    m_adjustOptions.remove(window);

    // The menu hangs from this window's panel, so it goes with it. Nothing is
    // repainted -- there is no window to repaint -- and the hit rects it was
    // tested against are gone with m_hits above.
    // 中文：菜单依附于该窗口的面板，随窗口一同移除。窗口消失后无需重绘，菜单测试所用的命中矩形也已随上面的 m_hits 记录清除。
    if (m_menu.window == window) {
        m_menu = TileMenuState{};
    }
    if (m_adjustBar.window == window) {
        m_adjustBar = AdjustBarCache{};
    }

    // Critical: drop the hover reference too. Otherwise the next mouse move
    // would call addRepaintFull() on a window that has already been destroyed.
    // 中文：务必同时清除悬停窗口的引用，否则下一次鼠标移动会在已销毁的窗口上调用 addRepaintFull()。
    if (m_hoverWindow == window) {
        m_hoverWindow = nullptr;
        m_hovered = Action::None;
        m_insidePanel = false;
        m_nearLights = false;
    }
}

void ButtonRenderer::invalidateAll()
{
    m_cache.clear();
    m_hits.clear();
    m_sourceHits.clear();
    m_hoverWindow = nullptr;
    m_hovered = Action::None;
    m_insidePanel = false;
    m_nearLights = false;
    if (m_adjustBar.window && m_adjustBar.hasLayout) {
        repaintRect(m_adjustBar.layout.rect);
    }
    m_adjustBar.hasLayout = false;
    // m_pending and m_adjusting are deliberately kept: they belong to a session
    // that is still running, and reloading the configuration is not a reason to
    // throw away the panel the user is in the middle of positioning.
    // 中文：特意保留 m_pending 和 m_adjusting，因为它们属于仍在进行的调整会话。重新加载配置时应保留用户正在定位的面板。
}

bool ButtonRenderer::cooperativeControls(KWin::EffectWindow *window) const
{
    const auto it = m_hits.constFind(window);
    return it != m_hits.constEnd() && it->cooperative;
}

QJsonObject ButtonRenderer::controlDiagnostics(KWin::EffectWindow *window) const
{
    QJsonObject result{{"sampling", m_cache.contains(window)}};
    const auto cached = m_cache.constFind(window);
    if (cached != m_cache.constEnd()) {
        result.insert("tintKnown", cached->known);
        result.insert("tintColor", cached->color.name());
        result.insert("tintSameFrame", cached->sameFrameTint);
        result.insert("tintStartingUp", cached->startingUp(Clock::now()));
        result.insert("tintIntervalMs", int(cached->interval().count()));
        result.insert("tintReadbackPending", cached->sampler->pending());
        result.insert("tintChangePending", cached->pending);
        result.insert("backgroundBottom", cached->backgroundBottom);
    }
    const auto it = m_hits.constFind(window);
    if (it == m_hits.constEnd()) { result.insert("painted", false); return result; }
    const auto rectJson = [](const QRectF &rect) {
        return QJsonArray{rect.x(), rect.y(), rect.width(), rect.height()};
    };
    result.insert("painted", true);
    result.insert("cooperative", it->cooperative);
    result.insert("accessibilityCorrected", it->correction.has_value());
    result.insert("background", !it->cooperative);
    result.insert("localRect", rectJson(it->panelRect.translated(-window->frameGeometry().topLeft())));
    QJsonArray buttons;
    for (const auto &rect : it->dots) buttons.append(rectJson(rect));
    result.insert("buttons", buttons);
    return result;
}

} // namespace KOS
