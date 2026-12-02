#include "bridge.h"
#include "windowbuttons/cooperativecontrols.h"
#include "windowbuttons/accessibilityquery.h"
#include <wayland_server.h>
#include <wayland/surface.h>
#ifdef KOS_KWIN_PAINT_RESULT_API
#include <opengl/eglcontext.h>
#endif
#include "windowbuttons/buttonrenderer.h"
#include "windowbuttons/buttonconfig.h"
#include "windowbuttons/buttoninput.h"
#include "windowbuttons/windowquery.h"
#include "windowappearance/windowappearance.h"
#include "windowappearance/appearanceprotocol.h"
#include <KDecoration3/Decoration>

#include <effect/effecthandler.h>
#include <effect/effectwindow.h>
#include <core/rendertarget.h>
#include <core/renderviewport.h>
#include <core/output.h>
#include <scene/windowitem.h>
#include <input.h>
#include <window.h>
#include <scene/decorationitem.h>
#include <scene/surfaceitem.h>
#include <scene/windowitem.h>
#include <algorithm>
#include <cmath>
#include <type_traits>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTimer>
#include <xcb/xcb.h>
#include <cstring>

namespace KOS
{

namespace
{

// The window types the unified appearance applies to. The same filter the
// button panels use -- shell surfaces, docks, popups and notifications are
// other systems' surfaces and keep their own look.
// 统一外观沿用按钮面板的窗口类型筛选。Shell 表面、Dock、弹出窗口和通知由各自的系统负责外观。
bool appearanceEligible(const KWin::EffectWindow *window)
{
    if (!window || !window->isVisible() || !window->isManaged()) {
        return false;
    }
    if (!window->isNormalWindow() && !window->isDialog()) {
        return false;
    }
    if (window->isSkipSwitcher() || window->isSpecialWindow()) {
        return false;
    }
    // Reject every popup-like role explicitly. Transient surfaces such as
    // tooltips, menus and combo boxes can otherwise slip through as "normal"
    // on some backends and end up with their own shadow and outline.
    // 显式排除所有类似弹窗的角色。部分后端会将工具提示、菜单和组合框等临时表面报告为普通窗口，使它们意外获得阴影和轮廓线。
    if (window->isPopupWindow() || window->isPopupMenu()
        || window->isDropdownMenu() || window->isComboBox()
        || window->isMenu() || window->isTooltip() || window->isAppletPopup()
        || window->isOnScreenDisplay() || window->isNotification()
        || window->isCriticalNotification() || window->isSplash()
        || window->isUtility() || window->isDock() || window->isDesktop()
        || window->isDNDIcon()) {
        return false;
    }
    // KWin's own user interface is not an application window. The OSD the
    // desktop-change script draws, the outline, the tab switcher: those are
    // internal windows that report themselves as managed, undecorated normal
    // windows -- without this they grow a shadow of their own.
    // KWin 自身的界面不属于应用窗口。桌面切换脚本的 OSD、轮廓提示和任务切换器都会将自身报告为受管理、无装饰的普通窗口，因此需要排除以避免获得阴影。
    if (const KWin::Window *native = window->window();
        native && native->isInternal()) {
        return false;
    }
    // Input-method candidate windows behave like popups without declaring it.
    // 输入法候选窗口具有弹窗行为，但没有声明相应角色。
    const QString appId = window->windowClass();
    if (appId.contains(QStringLiteral("fcitx"), Qt::CaseInsensitive)
        || appId.contains(QStringLiteral("ibus"), Qt::CaseInsensitive)
        || appId.contains(QStringLiteral("inputmethod"), Qt::CaseInsensitive)) {
        return false;
    }
    return true;
}

// KWin 6.7 changed scene regions from integer to floating point. Keep the
// mapping inside a template so each build only compiles its own overload.
// KWin 6.7 将场景区域从整数改为浮点数。把坐标映射放在模板中，使每次构建只编译对应的重载。
template<typename RegionT>
KWin::Region mapOpaqueToDevice(KWin::Item *item, const RegionT &opaque,
                               const KWin::RenderViewport &viewport)
{
    if constexpr (std::is_same_v<RegionT, KWin::Region>) {
        return viewport.mapToDeviceCoordinatesAligned(item->mapToScene(opaque));
    } else {
        return viewport.mapToDeviceCoordinatesAligned(item->mapToScene(opaque).rounded());
    }
}

// Device-coordinate region a window's own content actually paints solid.
// Client surfaces and server-side decorations each expose their opaque
// region; shadow and outline items expose nothing, which is what we want:
// only an opaque pixel of the upper window may replace a lower one.
// 窗口自身实际绘制为不透明的设备坐标区域。客户端表面和服务端装饰各自提供不透明区域，阴影和轮廓线图元则不提供。只有上层窗口的不透明像素能遮挡下层窗口。
KWin::Region opaqueContentDeviceRegion(KWin::EffectWindow *window,
                                       const KWin::RenderViewport &viewport)
{
    auto *item = window->windowItem();
    if (!item) {
        return {};
    }
    KWin::Region region;
    const auto add = [&](KWin::Item *child) {
        if (!child || !child->isVisible()) {
            return;
        }
        const auto opaque = child->opaque();
        // Clients are free to declare a huge number of opaque rectangles.
        // Mapping all of them on the paint path is not worth it; such a
        // window simply does not occlude for us.
        // 客户端可以声明大量不透明矩形。在绘制路径中逐个转换坐标的开销太大，因此这里不把这类窗口计入遮挡。
        if (opaque.isEmpty() || opaque.rects().size() > 128) {
            return;
        }
        region |= mapOpaqueToDevice(child, opaque, viewport);
    };
    add(item->surfaceItem());
    add(item->decorationItem());
    return region;
}

bool sameContour(const WindowAppearance::ContinuousStyle &a,
                 const WindowAppearance::ContinuousStyle &b)
{
    return qFuzzyCompare(a.radius + 1.0, b.radius + 1.0)
        && qFuzzyCompare(a.smoothness + 1.0, b.smoothness + 1.0)
        && qFuzzyCompare(a.size.width() + 1.0, b.size.width() + 1.0)
        && qFuzzyCompare(a.size.height() + 1.0, b.size.height() + 1.0);
}

} // namespace

BridgeEffect::BridgeEffect()
    : Effect()
    , m_renderer(std::make_unique<ButtonRenderer>())
    , m_config(std::make_unique<ButtonConfig>())
    , m_input(std::make_unique<ButtonInput>(m_renderer.get(), m_config.get()))
    , m_appearance(std::make_unique<WindowAppearanceManager>())
    , m_continuousClip(std::make_unique<WindowAppearance::ContinuousClip>())
{
    KWin::effects->setProperty(SharedWindowSourceProperty,
        QVariant::fromValue(static_cast<QObject *>(this)));
    connect(KWin::effects, &KWin::EffectsHandler::windowDataChanged, this,
        [this](KWin::EffectWindow *window, int role) {
            if (role == DockSourceAnimationRole) {
                m_renderer->clearHits(window);
                m_continuousClip->invalidate(window);
            }
        });
    connect(m_appearance.get(), &WindowAppearanceManager::configurationChanged,
            this, [this] { m_continuousClip->clear(); });
    if (KWin::input()) {
        KWin::input()->installInputEventFilter(m_input.get());
    }
#if KWIN_BUILD_X11
    const auto registerGtk = [this] {
        m_gtkNativeAtom = KWin::effects->announceSupportProperty("_KOS_GTK_NATIVE_CONTROLS_V1", this);
        for (auto *window : KWin::effects->stackingOrder()) refreshGtkNativeControls(window);
    };
    connect(KWin::effects, &KWin::EffectsHandler::xcbConnectionChanged, this, registerGtk);
    connect(KWin::effects, &KWin::EffectsHandler::propertyNotify, this,
        [this](KWin::EffectWindow *window, long atom) {
            if (atom == m_gtkNativeAtom) refreshGtkNativeControls(window);
        });
    connect(KWin::effects, &KWin::EffectsHandler::windowAdded, this,
        [this](KWin::EffectWindow *window) { refreshGtkNativeControls(window); });
    connect(KWin::effects, &KWin::EffectsHandler::windowDeleted, this,
        [this](KWin::EffectWindow *window) { m_gtkNativeWindows.remove(window); });
    if (KWin::effects->xcbConnection()) registerGtk();
#endif
    m_cooperative = std::make_unique<CooperativeControls>(
        KWin::waylandServer() ? KWin::waylandServer()->display() : nullptr,
        [this](KWin::EffectWindow *window) {
            return m_input ? m_input->configForWindow(window)
                           : m_config->getAppConfig(windowQueryFor(window));
        },
        this);
    connect(m_cooperative.get(), &CooperativeControls::changed, this, [this](KWin::SurfaceInterface *surface) {
        for (auto *window : KWin::effects->stackingOrder()) {
            if (!window->window() || (surface && window->window()->surface() != surface)) continue;
            forgetLayoutProbe(window);
            m_input->forgetWindow(window);
            m_renderer->forget(window); // Drops pending tint timers/readbacks on handoff. 交接时丢弃待处理的取色定时器和回读。
            m_continuousClip->invalidate(window);
            window->addRepaintFull();
        }
    });

    // Probe only the active window after its layout settles; paint never makes a D-Bus call.
    // 仅在活动窗口布局稳定后查询，绘制流程从不调用 D-Bus。
    m_layoutTimer = new QTimer(this);
    m_layoutTimer->setSingleShot(true);
    m_layoutTimer->setInterval(220);
    connect(m_layoutTimer, &QTimer::timeout, this, &BridgeEffect::probeActiveLayout);
    const auto watchWindowState = [this](KWin::EffectWindow *window) {
        if (m_input) {
            m_input->trackWindow(window);
        }
        connect(window, &KWin::EffectWindow::windowDamaged, this,
                [this, window] { m_renderer->contentChanged(window); });
        if (auto *native = window->window()) {
            const QPointer<KWin::EffectWindow> guarded(window);
            connect(native, &KWin::Window::captionChanged, this,
                    [this, guarded] {
                        if (guarded && m_input) {
                            m_input->captionChanged(guarded);
                            forgetLayoutProbe(guarded);
                            requestLayoutProbe(guarded);
                        }
                        // Captions change at frame rate in a terminal, and
                        // resolving a configuration walks the rule lists. Only
                        // a window the renderer has panel state for can need
                        // anything from that walk: for the rest, the paint
                        // path resolves the configuration when it draws.
                        // 终端标题可能每帧变化，而解析配置需要遍历规则列表。只有渲染器已保存面板状态的窗口才需要在这里查规则，其余窗口在绘制时解析配置。
                        if (guarded && m_renderer && m_input
                            && m_renderer->tracksWindow(guarded)) {
                            m_renderer->captionChanged(guarded, m_input->configForWindow(guarded));
                        }
                    });
            connect(native, &KWin::Window::outputChanged, this, [this, guarded] {
                if (!guarded) return;
                forgetLayoutProbe(guarded);
                requestLayoutProbe(guarded);
            });
        }
        connect(window, &KWin::EffectWindow::windowFrameGeometryChanged, this,
            [this](KWin::EffectWindow *changed, const auto &old) {
                if (old.size() == changed->frameGeometry().size()) return;
                forgetLayoutProbe(changed);
                requestLayoutProbe(changed);
            });
        connect(window, &KWin::EffectWindow::windowMaximizedStateChanged, this,
            [this](KWin::EffectWindow *changed) {
                forgetLayoutProbe(changed);
                requestLayoutProbe(changed);
            });
        connect(window, &KWin::EffectWindow::windowFinishUserMovedResized,
            this, &BridgeEffect::requestLayoutProbe);
        if (window->windowItem()) {
            const QPointer<KWin::EffectWindow> guarded(window);
            connect(window->windowItem(), &KWin::Item::visibleChanged, this,
                    [this, guarded] {
                        if (guarded && guarded->isMinimized()
                            && (!guarded->windowItem() || !guarded->windowItem()->isVisible())) {
                            m_renderer->dropSamplingCache(guarded);
                        }
                    }, Qt::QueuedConnection);
        }
        connect(window, &KWin::EffectWindow::minimizedChanged, this,
                [this, window] {
                    // Let the minimize animation keep its validated controls until
                    // all animation visibility references end, then release sample buffers.
                    // 最小化动画保留已验证的控件，直到所有动画可见性引用释放，再释放采样缓冲区。
                    QTimer::singleShot(500, this, [this, guarded = QPointer<KWin::EffectWindow>(window)] {
                        if (guarded && guarded->isMinimized()
                            && (!guarded->windowItem() || !guarded->windowItem()->isVisible())) {
                            m_renderer->dropSamplingCache(guarded);
                        }
                    });
                });
        connect(window, &KWin::EffectWindow::windowFullScreenChanged,
                this, [this](KWin::EffectWindow *changed) {
                    m_input->fullscreenChanged(changed);
                    forgetLayoutProbe(changed);
                    requestLayoutProbe(changed);
                });
    };
    connect(KWin::effects, &KWin::EffectsHandler::windowAdded,
            this, watchWindowState);
    for (auto *window : KWin::effects->stackingOrder()) {
        watchWindowState(window);
    }

    connect(KWin::effects, &KWin::EffectsHandler::windowDeleted, this,
            [this](KWin::EffectWindow *window) {
                forgetLayoutProbe(window);
                // The session first: it is the only one that could still be
                // holding the pointer, and it drops it without calling back
                // into the renderer, which is about to forget the window
                // anyway.
                // 先处理调整会话，它可能仍持有窗口指针。它会释放指针且不回调渲染器，渲染器随后也会清除该窗口。
                if (m_input) {
                    m_input->forgetWindow(window);
                }
                if (m_renderer) {
                    m_renderer->forget(window);
                }
                if (m_appearance) {
                    m_continuousClip->forget(window);
                    m_appearance->forget(window);
                }
                if (m_lastActive == window) {
                    m_lastActive = nullptr;
                }
            });

    // A panel's lights are coloured by whether their window is the active one,
    // so the focus moving between two windows leaves two panels wrong: the one
    // that lost it and the one that gained it. Nothing damages a window for
    // that -- an application may redraw its own title bar and a decoration may
    // follow the state, but neither is promised, and an idle window repaints
    // for no reason at all. So the two panel rectangles are damaged here.
    // The window appearance has the same dependency in the other direction:
    // the shadow tier and outline opacity follow the focus, and both move
    // animated, so the two windows are retargeted and damaged here as well.
    // 按钮灯的颜色取决于窗口是否活动。焦点切换后，失去和获得焦点的两个面板都需要更新。应用或装饰不一定会重绘标题栏，空闲窗口也不会自行重绘，因此这里显式标记两个面板矩形需要重绘。
    // 窗口外观同样依赖焦点，阴影层级和轮廓线不透明度会随焦点以动画方式变化，因此也在这里更新两个窗口的动画目标并标记重绘。
    connect(KWin::effects, &KWin::EffectsHandler::windowActivated, this,
            [this](KWin::EffectWindow *window) {
            requestLayoutProbe(window);
                if (m_appearance) {
                    m_appearance->focusChanged(window);
                }
                if (!m_renderer) {
                    return;
                }
                KWin::EffectWindow *previous = m_lastActive;
                m_lastActive = window;
                m_renderer->repaintPanels(previous, window);
            });

    // KWin does not tell effects that the decoration changed. Selecting a
    // different one changes which windows have a decoration at all, and
    // therefore which of them get a panel -- so the whole screen is repainted
    // and every cached decision dropped.
    // KWin 不会通知特效装饰已更改。更换装饰会影响哪些窗口带装饰，从而影响哪些窗口应绘制面板，因此这里重绘整屏并清除缓存中的判断结果。
    m_config->setOnDecorationChanged([this]() {
        if (m_renderer) {
            m_renderer->invalidateAll();
            m_continuousClip->invalidateAll();
        }
        if (KWin::effects) {
            KWin::effects->addRepaintFull();
        }
    });
    connect(KWin::effects, &KWin::EffectsHandler::activeFullScreenEffectChanged,
            this, &BridgeEffect::updateNativeThumbnails);
    connect(KWin::effects, &KWin::EffectsHandler::activeFullScreenEffectChanged,
            this, &BridgeEffect::preserveDesktopStack);
    // Slide elevates all Dock windows while preparing a switch. Run after
    // its signal handlers too: another output, a gesture, or a newly mapped
    // surface can be elevated without changing the active effect.
    // Slide 在准备切换时会抬升所有 Dock 窗口。这里也在其信号处理之后执行，因为其他输出、手势或新映射的表面都可能在活动特效不变时触发抬升。
    connect(KWin::effects, &KWin::EffectsHandler::desktopChanged,
            this, &BridgeEffect::preserveDesktopStack, Qt::QueuedConnection);
    connect(KWin::effects, &KWin::EffectsHandler::desktopChanging,
            this, &BridgeEffect::preserveDesktopStack, Qt::QueuedConnection);
    connect(KWin::effects, &KWin::EffectsHandler::windowAdded,
            this, &BridgeEffect::preserveDesktopStack, Qt::QueuedConnection);
    updateNativeThumbnails();
    preserveDesktopStack();
    requestLayoutProbe(KWin::effects->activeWindow());
}

BridgeEffect::~BridgeEffect()
{
    m_layoutTimer->stop();
    delete m_layoutQuery.data();
    if (m_cooperative) disconnect(m_cooperative.get(), nullptr, this, nullptr);
    m_cooperative.reset();
    if (KWin::effects->property(SharedWindowSourceProperty).value<QObject *>() == this)
        KWin::effects->setProperty(SharedWindowSourceProperty, QVariant());
    // QObject disconnects receiver connections only after members have been
    // destroyed. Appearance restoration can emit scene signals synchronously;
    // stop our callbacks first and restore while all sibling members are live.
    // QObject 会在成员析构后才断开接收端连接。恢复外观可能同步发出场景信号，因此先停用回调，再趁其他成员仍有效时恢复外观。
    disconnect(KWin::effects, nullptr, this, nullptr);
    disconnect(m_renderer.get(), nullptr, this, nullptr);
    disconnect(m_appearance.get(), nullptr, this, nullptr);
    m_appearance->restoreAll();
}

void BridgeEffect::reconfigure(ReconfigureFlags flags)
{
    Q_UNUSED(flags)
    // An in-flight draft must not retain the previous geometry policy.
    // 正在编辑的草稿不能沿用旧的几何策略。
    if (m_input) m_input->reconfigured();
    if (m_config) {
        m_config->load();
    }
    delete m_layoutQuery.data();
    m_queryWindow = nullptr;
    m_layoutProbes.clear();
    requestLayoutProbe(KWin::effects->activeWindow());
    if (m_cooperative) m_cooperative->refresh();
    // The configuration feeds the title-bar scan (position, padding, tint
    // override), so every cached measurement is stale now.
    // 标题栏扫描依赖配置的位置、内边距和取色覆盖值，因此缓存的测量结果全部失效。
    if (m_renderer) {
        m_renderer->invalidateAll();
        m_continuousClip->invalidateAll();
    }
    if (m_appearance) {
        m_appearance->reconfigure();
    }
    // Repaint everything so a hot-reloaded config is visible immediately
    // instead of waiting for each window's next unrelated repaint.
    // 立即重绘所有窗口，以便热重载的配置马上生效，无需等待各窗口因其他原因重绘。
    if (KWin::effects) {
        KWin::effects->addRepaintFull();
    }
}

bool BridgeEffect::isActive() const
{
    return true;
}

QString BridgeEffect::debug(const QString &parameter) const
{
    if (parameter != QLatin1String("window-controls")) return {};
    QJsonArray windows;
    for (auto *window : KWin::effects->stackingOrder()) {
        if (!window->window()) continue;
        AppConfig config = m_input ? m_input->configForWindow(window)
                                   : m_config->getAppConfig(windowQueryFor(window));
        const bool declared = m_cooperative && m_cooperative->configureWindow(window, config);
        auto entry = m_renderer->controlDiagnostics(window);
        entry.insert("accessibilityEligible", !declared && mayCorrectLayout(window, config));
        entry.insert("accessibilityQueried", m_layoutProbes.contains(window));
        entry.insert("declared", declared);
        entry.insert("nativeControls", config.usesClientControls(window->hasDecoration())
            || (!window->hasDecoration() && !config.cooperativeControls && m_gtkNativeWindows.contains(window)));
        entry.insert("windowClass", window->windowClass());
        entry.insert("decorated", window->hasDecoration());
        auto *decoration = window->window()->decoration();
        const bool nativeDecoration = decoration && decoration->property(WindowAppearance::DecorationControlsProperty).toBool();
        entry.insert("decorationControls", nativeDecoration);
        QJsonArray nativeButtons;
        if (nativeDecoration) for (auto *button : decoration->findChildren<QObject *>()) {
            if (!button->inherits("KDecoration3::DecorationButton") || !button->property("visible").toBool()) continue;
            const QRectF rect = button->property("geometry").toRectF().translated(window->frameGeometry().topLeft());
            nativeButtons.append(QJsonObject{{"action",button->objectName()}, {"rect",QJsonArray{rect.x(),rect.y(),rect.width(),rect.height()}}});
        }
        entry.insert("decorationButtons", nativeButtons);
        entry.insert("maximized", window->window()->maximizeMode() == KWin::MaximizeFull);
        entry.insert("active", config.cooperativeControls);
        entry.insert("id", window->window()->internalId().toString());
        entry.insert("minimized", window->isMinimized());
        entry.insert("caption", window->caption());
        entry.insert("role", window->windowRole());
        entry.insert("type", window->windowTypeInt());
        windows.append(entry);
    }
    return QString::fromUtf8(QJsonDocument(QJsonObject{{"windows", windows},
        {"samplingWindows", m_renderer->samplingWindowCount()},
        {"cursor", QJsonArray{KWin::effects->cursorPos().x(), KWin::effects->cursorPos().y()}}}).toJson(QJsonDocument::Compact));
}

void BridgeEffect::preserveDesktopStack()
{
    const auto *effect = KWin::effects->activeFullScreenEffect();
    if (!effect || !effect->inherits("KWin::SlideEffect")) return;
    for (auto *window : KWin::effects->stackingOrder()) {
        const auto *native = window->window();
        if (native && native->isDock() && native->layer() == KWin::BelowLayer
            && (native->resourceClass() == QLatin1String("quickshell")
                || native->resourceClass() == QLatin1String("org.quickshell"))) {
            // DeskCenter is a Dock for Overview/shortcut protection, but it
            // remains desktop content even while Slide elevates real panels.
            // DeskCenter 为获得概览和快捷键保护而声明为 Dock。即使 Slide 抬升实际面板，它仍属于桌面内容。
            KWin::effects->setElevatedWindow(window, false);
        }
    }
}

void BridgeEffect::updateNativeThumbnails()
{
    const auto *effect = KWin::effects->activeFullScreenEffect();
    const bool nativeThumbnails = effect && (effect->inherits("KWin::OverviewEffect")
        || effect->inherits("KWin::WindowViewEffect"));
    if (m_nativeThumbnails == nativeThumbnails) {
        return;
    }
    m_nativeThumbnails = nativeThumbnails;
    if (nativeThumbnails) {
        // KWin thumbnails render scene items directly, bypassing drawWindow.
        // Restore native rounding before their first capture, including hidden windows.
        // KWin 缩略图直接渲染场景图元，会绕过 drawWindow。首次捕获前要恢复原生圆角，隐藏窗口也一样。
        m_continuousClip->clear();
        for (auto *window : KWin::effects->stackingOrder()) {
            if (appearanceEligible(window) || m_appearance->continuousStyle(window)) {
                m_appearance->prepare(window, false);
            }
        }
    }
    KWin::effects->addRepaintFull();
}

void BridgeEffect::prePaintWindow(KWin::RenderView *view,
                                 KWin::EffectWindow *window,
                                 KWin::WindowPrePaintData &data
#ifdef KOS_KWIN_PAINT_TIME_API
                                 , std::chrono::milliseconds presentTime
#endif
                                 )
{
    // Radius and appearance bounds must exist before the scene computes its
    // opaque region and culls windows against the current damage.
    // 场景计算不透明区域并按本帧的损伤区域剔除窗口之前，必须先确定圆角半径和外观边界。
    if (m_appearance && appearanceEligible(window)) {
        m_appearance->prepare(window, !m_nativeThumbnails && m_continuousClip->availableFor(window));
        const auto style = m_appearance->continuousStyle(window);
        if (m_continuousClip->configure(window, style)) {
            // The mask opens the corners. The scene must paint the actual
            // background under them before drawing this cached window.
            // 蒙版使角部透明。场景必须先绘制这些角下面的实际背景，再绘制缓存中的窗口。
            data.setTranslucent();
        } else if (style) {
            m_appearance->prepare(window, false);
        }
    } else if (m_continuousClip) {
        // Closing/minimizing animations can keep painting a window after
        // isVisible becomes false. Keep its existing contour for that time.
        // 关闭或最小化动画可在 isVisible 变为 false 后继续绘制窗口，在此期间保留原有轮廓。
        if (m_continuousClip->configure(window, m_appearance->continuousStyle(window))) {
            data.setTranslucent();
        }
    }
    Effect::prePaintWindow(view, window, data
#ifdef KOS_KWIN_PAINT_TIME_API
                           , presentTime
#endif
                           );
}

#ifdef KOS_KWIN_PAINT_RESULT_API
bool
#else
void
#endif
BridgeEffect::paintWindow(const KWin::RenderTarget &renderTarget,
                          const KWin::RenderViewport &viewport,
                          KWin::EffectWindow *window, int mask,
                          const KWin::Region &deviceRegion,
                          KWin::WindowPaintData &data)
{
    auto *previousScreenFramebuffer = m_screenFramebuffer;
    m_screenFramebuffer = renderTarget.framebuffer();
#ifdef KOS_KWIN_PAINT_RESULT_API
    const bool painted = Effect::paintWindow(renderTarget, viewport, window, mask, deviceRegion, data);
    m_screenFramebuffer = previousScreenFramebuffer;
    return painted;
#else
    Effect::paintWindow(renderTarget, viewport, window, mask, deviceRegion, data);
    m_screenFramebuffer = previousScreenFramebuffer;
#endif
}

#ifdef KOS_KWIN_PAINT_RESULT_API
bool
#else
void
#endif
BridgeEffect::drawWindow(const KWin::RenderTarget &renderTarget,
                        const KWin::RenderViewport &viewport,
                        KWin::EffectWindow *window, int mask,
                        const KWin::Region &deviceRegion,
                        KWin::WindowPaintData &data)
{
    if (window->data(WindowSourceCaptureRole).toBool()) {
        return Effect::drawWindow(renderTarget, viewport, window, mask, deviceRegion, data);
    }
    const bool legacyCapture = window->data(LegacyWindowSourceCaptureRole).toBool();
    // A continuous window is marked translucent so the scene paints the
    // background under its clipped corners. That also disables KWin's own
    // occlusion culling for it, so windows completely behind other opaque
    // windows keep being captured and drawn. Skip those here instead: the
    // covering windows paint later in this same pass, so their pixels are
    // still written. Anything transformed (morphs, animations, slide) keeps
    // the normal path, because its geometry no longer describes the screen.
    // 连续圆角窗口标为半透明，让场景先绘制裁角下的背景。这也禁用了 KWin 针对该窗口的遮挡剔除，导致完全被不透明窗口盖住的窗口仍会被捕获和绘制。这里跳过这类窗口，上方窗口稍后仍会在同一遍中绘制。发生变形、动画或滑动时沿用正常路径，因为窗口几何已无法表示屏幕覆盖范围。
    if (!legacyCapture && !(mask & PAINT_WINDOW_TRANSFORMED)
        && !window->data(DockSourceAnimationRole).toBool()
        && fullyOccluded(window, viewport)) {
        m_renderer->clearHits(window);
#ifdef KOS_KWIN_PAINT_RESULT_API
        return true;
#else
        return;
#endif
    }
    if (!legacyCapture && drawSharedWindow(renderTarget, viewport, window, mask, deviceRegion, data, {})) {
#ifdef KOS_KWIN_PAINT_RESULT_API
        return true;
#else
        return;
#endif
    }
    const PaintTransform neutralCheck{
        .xScale = data.xScale(),
        .yScale = data.yScale(),
        .zScale = data.zScale(),
        .xTranslate = data.xTranslation(),
        .yTranslate = data.yTranslation(),
        .zTranslate = data.zTranslation(),
        .rotationAngle = data.rotationAngle(),
        .opacity = data.opacity(),
        .brightness = data.brightness(),
        .saturation = data.saturation(),
    };
    // Built-in KWin OffscreenEffects (such as Magic Lamp) redirect windows into
    // their own FBO with infinite region and neutral WindowPaintData without
    // setting LegacyWindowSourceCaptureRole. Include KOS controls in those
    // captures even when continuous corners are disabled (e.g. square maximized).
    // KWin 内置的 OffscreenEffect（如 Magic Lamp）会以无限区域和无变换的 WindowPaintData 重定向窗口到自己的 FBO，且不设置 LegacyWindowSourceCaptureRole。即使禁用了连续圆角（例如最大化直角窗口），这类捕获也应包含 KOS 控件。
    const bool offscreenCapture = renderTarget.framebuffer()
        && renderTarget.framebuffer() != m_screenFramebuffer
        && deviceRegion == KWin::Region::infinite()
        && neutralCheck.isNeutral();
    const bool capture = legacyCapture || offscreenCapture;
#ifdef KOS_KWIN_PAINT_RESULT_API
    if (KWin::EglContext::currentContext() != KWin::effects->openglContext())
        return false;
    const bool painted = Effect::drawWindow(renderTarget, viewport, window, mask, deviceRegion, data);
    if (!painted)
        return false;
#else
    Effect::drawWindow(renderTarget, viewport, window, mask, deviceRegion, data);
#endif
    paintButtons(renderTarget, viewport, window, mask, deviceRegion, data, capture);
    if (capture)
        m_renderer->clearHits(window);
#ifdef KOS_KWIN_PAINT_RESULT_API
    return painted;
#endif
}

bool BridgeEffect::drawSharedWindow(const KWin::RenderTarget &target,
    const KWin::RenderViewport &viewport, KWin::EffectWindow *window, int mask,
    const KWin::Region &region, KWin::WindowPaintData &data, const WindowSourceMorph &morph)
{
    if (m_nativeThumbnails) return false;
    const auto style = m_appearance->continuousStyle(window);
    if (!style) return false;
    if (!m_continuousClip->configure(window, style)) {
        m_appearance->prepare(window, false);
        return false;
    }
    // An animated consumer deforms the captured texture, so its controls have
    // to be part of the source. A stationary frame keeps them out: the panel
    // and its tint are then drawn as an overlay above the finished window.
    // Hover, menu and tint changes repaint only the panel instead of
    // invalidating the whole-window source, and the source itself changes only
    // when the window content is damaged.
    // 动画使用方会变形捕获纹理，因此控件必须随源纹理一起捕获。静止时则在绘制好的窗口上叠加面板和取色。悬停、菜单或取色变化只重绘面板，窗口内容受损时才刷新整窗源纹理。
    const bool morphing = static_cast<bool>(morph);
    const bool result = m_continuousClip->paint(target, viewport, window, mask, region, data,
        *style, [this, window, morphing](const auto &sourceTarget, const auto &sourceViewport,
                                        const auto &sourceRegion) {
            const QVariant previous = window->data(WindowSourceCaptureRole);
            window->setData(WindowSourceCaptureRole, true);
            KWin::WindowPaintData sourceData;
            sourceData.setOpacity(1.0);
#ifdef KOS_KWIN_PAINT_RESULT_API
            const bool painted =
#endif
            KWin::effects->drawWindow(sourceTarget, sourceViewport, window,
                PAINT_WINDOW_TRANSFORMED | PAINT_WINDOW_TRANSLUCENT,
                sourceRegion, sourceData);
#ifdef KOS_KWIN_PAINT_RESULT_API
            if (painted && morphing)
#else
            if (morphing)
#endif
                paintButtons(sourceTarget, sourceViewport, window, 0, KWin::Region::infinite(), sourceData, true);
            window->setData(WindowSourceCaptureRole, previous);
#ifdef KOS_KWIN_PAINT_RESULT_API
            return painted;
#else
            return true;
#endif
        }, morph);
    if (!result) {
        // The source could not be allocated/uploaded. Restore native rounding
        // before the downstream scene (or legacy Dock capture) paints it,
        // which also paints the controls through the ordinary path.
        // 源纹理分配或上传失败时，在后续场景或旧版 Dock 捕获绘制之前恢复原生圆角。后续流程会照常绘制控件。
        m_appearance->prepare(window, false);
    } else if (!morphing) {
        // The window is on screen now; draw its controls above it, clipped to
        // the part of the panel this frame repaints.
        // 窗口已绘制到屏幕上，在其上方绘制控件，并裁到本帧需要重绘的面板区域。
        paintButtons(target, viewport, window, mask, region, data, false);
    }
    if (window->data(DockSourceAnimationRole).toBool() || (mask & PAINT_WINDOW_TRANSFORMED)
        || !window->isVisible() || window->isDeleted())
        m_renderer->clearHits(window);
    else if (result)
        m_renderer->syncHits(window);
    return result;
}

void BridgeEffect::refreshGtkNativeControls(KWin::EffectWindow *window)
{
#if KWIN_BUILD_X11
    if (!window) return;
    bool native = false;
    auto *connection = KWin::effects->xcbConnection();
    if (connection && m_gtkNativeAtom && window->windowId()) {
        const auto cookie = xcb_get_property(connection, false, window->windowId(),
            m_gtkNativeAtom, XCB_ATOM_CARDINAL, 0, 1);
        auto *reply = xcb_get_property_reply(connection, cookie, nullptr);
        if (reply && reply->type == XCB_ATOM_CARDINAL && reply->format == 32
            && reply->value_len == 1 && reply->bytes_after == 0) {
            uint32_t value = 0;
            std::memcpy(&value, xcb_get_property_value(reply), sizeof(value));
            native = value == 1;
        }
        free(reply);
    }
    const bool previous = m_gtkNativeWindows.contains(window);
    if (native) m_gtkNativeWindows.insert(window); else m_gtkNativeWindows.remove(window);
    if (previous != native) {
        m_input->forgetWindow(window);
        m_renderer->forget(window);
        m_continuousClip->invalidate(window);
        window->addRepaintFull();
    }
#endif
}

bool BridgeEffect::mayCorrectLayout(KWin::EffectWindow *window, const AppConfig &config) const
{
    return config.allowAccessibilityCorrection && config.showButtons && !config.cooperativeControls
        && (config.kosDecorationSelected || config.decoratedWindows == DecoratedWindows::Always)
        && config.overlayMode == OverlayMode::Cover && appearanceEligible(window) && window->window()
        && !window->hasDecoration() && !window->isFullScreen() && !window->isMinimized()
        && !window->isDeleted() && !config.usesClientControls(false) && !m_gtkNativeWindows.contains(window);
}

void BridgeEffect::requestLayoutProbe(KWin::EffectWindow *window)
{
    if (m_layoutTimer && window && window == KWin::effects->activeWindow()) m_layoutTimer->start();
}

void BridgeEffect::forgetLayoutProbe(KWin::EffectWindow *window)
{
    if (m_queryWindow == window && m_layoutQuery) {
        delete m_layoutQuery.data();
        m_queryWindow = nullptr;
    }
    if (m_layoutProbes.take(window).result && !window->isDeleted()) {
        m_renderer->clearHits(window);
        m_continuousClip->invalidate(window);
        window->addRepaintFull();
    }
}

void BridgeEffect::probeActiveLayout()
{
    auto *window = KWin::effects->activeWindow();
    if (!window || !window->window() || !window->screen() || window->pid() <= 0
        || window->isUserMove() || window->isUserResize() || m_renderer->adjusting(window)) return;
    if (m_layoutQuery) {
        // One in-flight query across the compositor. | 整个合成器同一时间最多进行一次查询。
        if (m_queryWindow != window) m_layoutTimer->start();
        return;
    }
    const auto caption = window->caption();
    if (caption.isEmpty() || caption.size() > 512) return;
    auto config = m_input->configForWindow(window);
    if (m_cooperative->configureWindow(window, config) || !mayCorrectLayout(window, config)) return;
    const QSizeF size = window->frameGeometry().size();
    const qreal scale = window->screen()->scale();
    const int mode = window->window()->maximizeMode();
    const auto previous = m_layoutProbes.constFind(window);
    if (previous != m_layoutProbes.cend() && previous->size == size && previous->scale == scale
        && previous->caption == caption && previous->maximizeMode == mode) return;

    m_layoutProbes.insert(window, {size, scale, caption, mode, {}});
    m_queryWindow = window;
    if (!m_accessibilityReader) m_accessibilityReader = std::make_unique<AccessibilityReader>(this);
    m_layoutQuery = m_accessibilityReader->query(window->pid(), caption,
        [this, guard = QPointer<KWin::EffectWindow>(window), size, scale, caption, mode](auto layout) {
            m_layoutQuery = nullptr;
            m_queryWindow = nullptr;
            if (!layout || !guard || !guard->window() || !guard->screen() || guard->caption() != caption
                || guard->isUserMove() || guard->isUserResize() || m_renderer->adjusting(guard)
                || guard->frameGeometry().size() != size || guard->screen()->scale() != scale
                || guard->window()->maximizeMode() != mode) return;
            auto config = m_input->configForWindow(guard);
            if (m_cooperative->configureWindow(guard, config) || !mayCorrectLayout(guard, config)) return;
            const QRectF client = QRectF(guard->clientGeometry()).translated(-guard->frameGeometry().topLeft());
            const auto fit = fitAccessibleTitlebar(*layout, config.geometry, client, size, scale);
            auto found = m_layoutProbes.find(guard);
            if (!fit || found == m_layoutProbes.end()) return;
            found->result = std::make_shared<PanelGeometry>(*fit);
            m_renderer->clearHits(guard);
            m_continuousClip->invalidate(guard);
            guard->addRepaintFull();
        });
}

void BridgeEffect::applyLayoutCorrection(KWin::EffectWindow *window, AppConfig &config) const
{
    const auto found = m_layoutProbes.constFind(window);
    if (found == m_layoutProbes.cend() || !found->result || !mayCorrectLayout(window, config)
        || !window->screen() || found->size != window->frameGeometry().size()
        || found->scale != window->screen()->scale() || found->caption != window->caption()
        || found->maximizeMode != window->window()->maximizeMode()) return;
    config.geometry = *found->result;
    config.interceptMargin = 0;
    config.accessibilityCorrected = true;
}

void BridgeEffect::paintButtons(const KWin::RenderTarget &renderTarget,
    const KWin::RenderViewport &viewport, KWin::EffectWindow *window, int mask,
    const KWin::Region &deviceRegion, const KWin::WindowPaintData &data, bool sourceCapture)
{
    if (!window || !m_config || !m_renderer) {
        return;
    }

    // A native decoration owns both pixels and input. Never sample or cover
    // its controls, even when a legacy per-app rule forces overlay rendering.
    // 原生装饰同时负责像素和输入。即使旧版应用规则强制叠加绘制，也不能对其控件取样或加以覆盖。
    if (auto *native = window->window(); native && native->decoration()
        && native->decoration()->property(WindowAppearance::DecorationControlsProperty).toBool()) {
        m_input->forgetWindow(window);
        m_renderer->forget(window); // Also stop tint timers inherited from an older decoration. 同时停止从旧装饰继承的取色定时器。
        return;
    }

    // Animated controls belong to the source capture, never a stationary
    // screen overlay. Only the capture may paint them during a Dock morph.
    // 动画控件绘制在窗口源纹理中。Dock 变形期间仅捕获流程绘制控件，屏幕上的静态叠加层不绘制。
    if (!sourceCapture && window->data(DockSourceAnimationRole).toBool()) {
        m_renderer->clearHits(window, sourceCapture);
        return;
    }

    // These are already rejected by ButtonRenderer::paint. Skip the rule
    // lookup and stacking-order walk for them as well; shell and popup
    // surfaces can repaint frequently while never having a button panel.
    // Hidden/minimized windows only enter drawWindow while an animation holds
    // a visibility or deleted reference; let them keep their cached controls.
    // ButtonRenderer::paint 已排除这些窗口，这里也跳过规则查询和堆叠顺序遍历。Shell 表面和弹窗可能频繁重绘，但从不带按钮面板。
    // 隐藏或最小化的窗口只有在动画持有可见性引用或已删除窗口引用时才进入 drawWindow，此时保留缓存的控件。
    if (window->isFullScreen() || !window->isManaged()
        || (!window->isNormalWindow() && !window->isDialog())
        || window->isSkipSwitcher() || window->isSpecialWindow()) {
        m_renderer->clearHits(window, sourceCapture);
        return;
    }

    // `deviceRegion` is the part of this window that is actually visible: the
    // compositor has already subtracted every opaque window stacked above it
    // (see WorkspaceScene::paintSimpleScreen). Drawing the panel clipped to
    // that region is what keeps a lower window's panel from showing through an
    // upper window.
    // What this window is, for the rule list to be matched against: the class,
    // the caption, the role and the type. Read here rather than inside the
    // configuration so that the configuration stays a lookup and does not have
    // to know what an effect window is.
    // `deviceRegion` 是窗口实际可见的部分。合成器已扣除堆叠在上方的不透明窗口（见 WorkspaceScene::paintSimpleScreen）。将面板裁到该区域可避免下层窗口的面板穿透上层窗口。
    // 在这里读取匹配规则所需的窗口类别、标题、角色和类型，使配置模块只负责查表，无需了解特效窗口。
    AppConfig config = m_input ? m_input->configForWindow(window)
                               : m_config->getAppConfig(windowQueryFor(window));
    const bool declared = m_cooperative && m_cooperative->configureWindow(window, config);
    if (!declared) applyLayoutCorrection(window, config);
    if (config.usesClientControls(window->hasDecoration())
        || (!window->hasDecoration() && !config.cooperativeControls && m_gtkNativeWindows.contains(window))) {
        // A previous overlay rule may still have live input/tint state. Give
        // ownership back completely, including the sampling timer and PBO.
        // 之前的叠加规则可能遗留活跃的输入或取色状态。完整交还控制权，同时清理采样定时器和 PBO。
        m_input->forgetWindow(window);
        m_renderer->forget(window);
        return;
    }
    if (!config.showButtons) {
        m_renderer->clearHits(window, sourceCapture);
        return;
    }

    const PaintTransform transform{
        .xScale = data.xScale(),
        .yScale = data.yScale(),
        .zScale = data.zScale(),
        .xTranslate = data.xTranslation(),
        .yTranslate = data.yTranslation(),
        .zTranslate = data.zTranslation(),
        .rotationAngle = data.rotationAngle(),
        .opacity = data.opacity(),
        .brightness = data.brightness(),
        .saturation = data.saturation(),
        // Captures deliberately set TRANSFORMED to draw the
        // raw source; their actual paint data must stay neutral.
        // 捕获时刻意设置 TRANSFORMED 来绘制原始源内容，实际绘制数据仍须保持无变换。
        .transformed = !sourceCapture && (mask & PAINT_WINDOW_TRANSFORMED),
    };

    // Always intersect with our own occlusion-culled region for resting
    // windows. Offscreen source captures and geometrically moving windows use
    // deviceRegion directly (generic screen painting runs bottom-to-top).
    // 静止窗口始终与本特效按遮挡剔除后的区域求交。离屏捕获和发生几何移动的窗口直接使用 deviceRegion，通用屏幕绘制会自底向顶处理。
    const KWin::Region clip = (sourceCapture || !transform.isIdentityGeometry())
        ? deviceRegion
        : visibleRegionFor(window, viewport, deviceRegion);
    if (clip.isEmpty()) {
        // Nothing of this window is on screen, so nothing of its panel is
        // either.
        // 窗口在屏幕上完全不可见，面板也一样。
        m_renderer->clearHits(window, sourceCapture);
        return;
    }

    m_renderer->paint(renderTarget, viewport, window, config, clip,
                      transform, sourceCapture);
}

KWin::Region BridgeEffect::visibleRegionFor(KWin::EffectWindow *window,
                                            const KWin::RenderViewport &viewport,
                                            const KWin::Region &deviceRegion) const
{
    const auto toRegion = [&](KWin::EffectWindow *w) {
        const KWin::Rect r = viewport.mapToDeviceCoordinatesAligned(w->frameGeometry());
        return KWin::Region(r.x(), r.y(), r.width(), r.height());
    };

    KWin::Region visible = toRegion(window);
    if (deviceRegion != KWin::Region::infinite()) {
        visible &= deviceRegion;
    }
    if (visible.isEmpty()) {
        return visible;
    }

    const auto windows = KWin::effects->stackingOrder();
    const int index = windows.indexOf(window);
    if (index < 0) {
        return KWin::Region();
    }
    for (int j = index + 1; j < windows.size() && !visible.isEmpty(); ++j) {
        KWin::EffectWindow *above = windows[j];
        if (!above || !above->isVisible()) {
            continue;
        }
        // Skip-switcher shell surfaces can have a large transparent frame.
        // Treating that whole frame as opaque hides every panel underneath.
        // Ordinary translucent application windows still occlude the panel.
        // 不出现在任务切换器里的 Shell 表面可能有很大的透明边框。若把整个边框视为不透明，就会遮住下方所有面板。普通半透明应用窗口仍会遮挡面板。
        if (above->isSkipSwitcher() || above->isDesktop() || above->isDock()
            || above->isOnScreenDisplay() || above->isNotification()) {
            continue;
        }
        visible = visible.subtracted(toRegion(above));
    }
    return visible;
}

bool BridgeEffect::fullyOccluded(KWin::EffectWindow *window,
                                 const KWin::RenderViewport &viewport) const
{
    if (!window || !window->windowItem() || !window->isVisible() || !m_appearance) {
        return false;
    }
    // Native-rounded windows are not marked translucent, so KWin computes
    // their opaque region and culls this window itself. Only the continuous
    // path lost that and needs the check.
    // 原生圆角窗口未标为半透明，KWin 会计算其不透明区域并自行剔除被遮挡的窗口。只有连续圆角路径失去了这项能力，需要执行此检查。
    const auto style = m_appearance->continuousStyle(window);
    if (!style) {
        return false;
    }
    // Fullscreen effects paint bottom-to-top with an infinite deviceRegion,
    // so geometry no longer says which pixels this pass covers.
    // 全屏特效以无限 deviceRegion 自底向顶绘制，因此无法从几何信息判断本遍绘制会覆盖哪些像素。
    if (KWin::effects->activeFullScreenEffect()) {
        return false;
    }
    if (window->opacity() < 1.0 || window->windowItem()->opacity() < 1.0) {
        return false;
    }

    const auto windows = KWin::effects->stackingOrder();
    const int index = windows.indexOf(window);
    if (index < 0 || index + 1 >= windows.size()) {
        return false;
    }

    const KWin::Rect output = viewport.deviceRect();
    // Everything this window can paint: the shader quad is exactly
    // expandedGeometry, and both shadow layers live inside it. Clipping to
    // the output keeps off-screen shadow from demanding coverage.
    // 这是窗口能绘制的全部范围。着色器四边形恰好是 expandedGeometry，两层阴影均在其中。裁到输出范围后，无需检查屏幕外阴影是否被遮挡。
    const KWin::Rect target =
        viewport.mapToDeviceCoordinatesAligned(window->expandedGeometry()) & output;
    if (target.isEmpty()) {
        return false;
    }
    const KWin::Rect targetFrame =
        viewport.mapToDeviceCoordinatesAligned(window->frameGeometry());
    const qreal scale = viewport.scale();
    const bool targetFillsOutput = targetFrame.x() <= output.x()
        && targetFrame.y() <= output.y() && targetFrame.right() >= output.right()
        && targetFrame.bottom() >= output.bottom();

    KWin::Region covered;
    for (int i = index + 1; i < windows.size(); ++i) {
        KWin::EffectWindow *above = windows[i];
        if (!above || !above->isVisible() || above->isMinimized()
            || !above->isOnCurrentDesktop() || !above->isOnCurrentActivity()
            || above->data(DockSourceAnimationRole).toBool()
            || above->opacity() < 1.0 || !above->windowItem()
            || above->windowItem()->opacity() < 1.0) {
            continue;
        }
        const auto aboveStyle = m_appearance->continuousStyle(above);
        if (!aboveStyle) {
            continue;
        }
        const KWin::Rect frame =
            viewport.mapToDeviceCoordinatesAligned(above->frameGeometry());
        // A window whose frame misses the target contributes nothing to the
        // coverage union; skip mapping its opaque regions.
        // 边框与目标不相交的窗口不会扩大遮挡范围，可跳过其不透明区域的坐标映射。
        if (!frame.intersects(target)) {
            continue;
        }
        KWin::Region content = opaqueContentDeviceRegion(above, viewport);
        content &= KWin::Region(frame);
        if (content.isEmpty()) {
            continue;
        }
        // The contour paints every pixel of the frame except the corner
        // regions. Subtracting the whole corner squares under-approximates
        // that, which is the safe direction: never claim coverage the shader
        // does not actually provide.
        // 轮廓会绘制边框中除角部外的所有像素。扣除整个角部方块可得到实际覆盖范围的保守估计，避免把着色器没有绘制的像素算入覆盖范围。
        //
        // Two windows with the same frame and the same contour are the one
        // case where the corner slivers match exactly, so the upper window
        // paints every pixel the lower one would. That is the stacked
        // maximized/fullscreen case, where no shadow reaches the screen.
        // 只有两个窗口的边框和轮廓完全相同，角部剩余的窄区域才会完全重合，上层窗口才会覆盖下层窗口的每个像素。这对应于最大化或全屏窗口堆叠的情况，阴影不会出现在屏幕上。
        const bool sameOutputContour = targetFillsOutput
            && frame == targetFrame && sameContour(*style, *aboveStyle);
        if (!sameOutputContour) {
            const int cut = qCeil(std::max<qreal>(0.0, aboveStyle->radius) * scale);
            if (cut > 0 && cut * 2 < frame.width() && cut * 2 < frame.height()) {
                content -= KWin::Region(frame.x(), frame.y(), cut, cut);
                content -= KWin::Region(frame.right() - cut, frame.y(), cut, cut);
                content -= KWin::Region(frame.x(), frame.bottom() - cut, cut, cut);
                content -= KWin::Region(frame.right() - cut, frame.bottom() - cut, cut, cut);
            }
        }
        covered |= content;
        if (covered.contains(target)) {
            return true;
        }
    }
    return false;
}

} // namespace KOS
