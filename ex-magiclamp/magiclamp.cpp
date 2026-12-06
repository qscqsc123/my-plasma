// SPDX-License-Identifier: GPL-2.0-or-later

#include "magiclampsettings.h"

#include <effect/effecthandler.h>
#include <effect/effectwindow.h>
#include <effect/offscreeneffect.h>
#include <effect/timeline.h>
#include <input.h>
#include <input_event.h>
#include <input_event_spy.h>
#include <pointer_input.h>
#include <wayland/clientconnection.h>
#include <wayland/plasmawindowmanagement.h>
#include <wayland/surface.h>
#include <wayland_server.h>
#include <window.h>
#include <wayland-server-core.h>

#include <QDBusConnection>
#include <QDBusConnectionInterface>
#include <QDBusContext>
#include <QDBusMetaType>
#include <QDBusServiceWatcher>
#include <QElapsedTimer>
#include <QPointer>
#include <KSharedConfig>
#include <algorithm>
#include <limits>
#include <optional>

using namespace std::chrono_literals;

namespace KWin
{

// 接收 Plasma Shell 当前的面板清单。清单负责识别面板，具体图标的位置由各任务项通过 Wayland 发布。
class TaskPanels : public QObject, protected QDBusContext
{
    Q_OBJECT
    Q_CLASSINFO("D-Bus Interface", "org.plasma_desktop.MagicLamp.TaskPanels")

public:
    enum Role { Unavailable, TaskManager, Dock };

    explicit TaskPanels(QObject *parent)
        : QObject(parent)
        , m_shellWatcher(QStringLiteral("org.kde.plasmashell"), QDBusConnection::sessionBus(),
                         QDBusServiceWatcher::WatchForUnregistration, this)
    {
        qDBusRegisterMetaType<QList<uint>>();
        auto bus = QDBusConnection::sessionBus();
        if (bus.registerObject(QStringLiteral("/TaskPanels"), this, QDBusConnection::ExportScriptableSlots)) {
            m_registered = bus.registerService(QStringLiteral("org.plasma_desktop.MagicLamp"));
            if (!m_registered) {
                bus.unregisterObject(QStringLiteral("/TaskPanels"));
            }
        }
        // Shell 退出后作废整份清单，新进程的 Wayland 对象 ID 可能与旧进程重复。
        connect(&m_shellWatcher, &QDBusServiceWatcher::serviceUnregistered, this, [this] {
            m_shellOwner.clear();
            m_shellPid = 0;
            m_taskManagers.clear();
            m_docks.clear();
        });
    }

    ~TaskPanels() override
    {
        if (m_registered) {
            auto bus = QDBusConnection::sessionBus();
            bus.unregisterService(QStringLiteral("org.plasma_desktop.MagicLamp"));
            bus.unregisterObject(QStringLiteral("/TaskPanels"));
        }
    }

    Role roleFor(const SurfaceInterface *surface) const
    {
        if (!m_shellPid) {
            // 单独安装特效时可能没有面板清单，此时仍可使用任务面板发布的图标位置。
            return TaskManager;
        }
        // Wayland 对象 ID 只在所属客户端连接中有效，先确认面板来自登记清单的 Shell 进程。
        if (uint(surface->client()->processId()) != m_shellPid) {
            return Unavailable;
        }
        const auto id = wl_resource_get_id(surface->resource());
        if (m_taskManagers.contains(id)) {
            return TaskManager;
        }
        return m_docks.contains(id) ? Dock : Unavailable;
    }

public Q_SLOTS:
    Q_SCRIPTABLE void setPanels(const QList<uint> &taskManagers, const QList<uint> &docks)
    {
        if (!calledFromDBus()) {
            return;
        }
        const QString sender = message().service();
        if (sender != m_shellOwner) {
            // 用会话总线查验发送方的服务所有权与进程身份。
            auto *bus = connection().interface();
            if (sender != bus->serviceOwner(QStringLiteral("org.kde.plasmashell")).value()) {
                return;
            }
            const auto pid = bus->servicePid(sender);
            if (!pid.isValid() || !pid.value()) {
                return;
            }
            m_shellOwner = sender;
            m_shellPid = pid.value();
        }
        // 每次替换整份清单，让已移除的任务管理器立即退出候选。
        m_taskManagers = QSet<uint>(taskManagers.begin(), taskManagers.end());
        m_docks = QSet<uint>(docks.begin(), docks.end());
    }

private:
    QString m_shellOwner;
    uint m_shellPid = 0;
    QSet<uint> m_taskManagers;
    QSet<uint> m_docks;
    QDBusServiceWatcher m_shellWatcher;
    bool m_registered = false;
};

// 将窗口绘制到离屏纹理，再拉伸纹理网格，让靠近图标的一侧先收拢。
class TaskMagicLamp : public OffscreenEffect, private InputEventSpy
{
    Q_OBJECT

public:
    TaskMagicLamp()
        : m_panels(this)
    {
        reconfigure(ReconfigureAll);
        input()->installInputEventSpy(this);
        // 特效可能在会话途中启用，需要同时监听现有窗口和之后打开的窗口。
        for (EffectWindow *window : effects->stackingOrder()) {
            watchWindow(window);
        }
        connect(effects, &EffectsHandler::windowAdded, this, &TaskMagicLamp::watchWindow);
        connect(effects, &EffectsHandler::windowDeleted, this, [this](EffectWindow *window) {
            m_animations.remove(window);
        });
        // 网格顶点保留小数坐标，避免动画在分数缩放下逐像素跳动。
        setVertexSnappingMode(RenderGeometry::VertexSnappingMode::None);
    }

    bool isActive() const override { return !m_animations.isEmpty(); }
    int requestedEffectChainPosition() const override { return 50; }
    QString debug(const QString &) const override { return m_lastAnimation; }

    void reconfigure(ReconfigureFlags) override
    {
        const KConfigGroup settings(effects->config(), QString::fromLatin1(MagicLampSettings::Group));
        m_duration = std::chrono::milliseconds(MagicLampSettings::readDuration(settings));
    }

    void prePaintScreen(ScreenPrePaintData &data) override
    {
        // 变形后的窗口会超出原来的绘制范围，请求 KWin 按变形窗口处理这一帧。
        data.mask |= PAINT_SCREEN_WITH_TRANSFORMED_WINDOWS;
        effects->prePaintScreen(data);
    }

    void prePaintWindow(RenderView *view, EffectWindow *window, WindowPrePaintData &data
#ifdef MAGICLAMP_KWIN_PAINT_TIME_API
                        , std::chrono::milliseconds presentTime
#endif
                        ) override
    {
        auto animation = m_animations.find(window);
        if (animation != m_animations.end()) {
            // KWin 6.6 使用呈现时间推进动画，较新版本用渲染视图提供时钟。
#ifdef MAGICLAMP_KWIN_PAINT_TIME_API
            animation->timeLine.advance(presentTime);
#else
            animation->timeLine.advance(view);
#endif
            data.setTransformed();
        }
        effects->prePaintWindow(view, window, data
#ifdef MAGICLAMP_KWIN_PAINT_TIME_API
                                , presentTime
#endif
                                );
    }

    void postPaintScreen() override
    {
        for (auto it = m_animations.begin(); it != m_animations.end();) {
            if (it->timeLine.done()) {
                // 最后一帧画完后撤销离屏重定向，删除动画时一并释放窗口可见引用。
                unredirect(it.key());
                it = m_animations.erase(it);
            } else {
                ++it;
            }
        }
        effects->addRepaintFull();
        effects->postPaintScreen();
    }

protected:
    void apply(EffectWindow *window, int, WindowPaintData &data, WindowQuadList &quads) override
    {
        const auto animation = m_animations.constFind(window);
        if (animation == m_animations.cend()) {
            return;
        }
        // 进度为 0 时保留完整窗口，为 1 时收至图标。恢复时沿反方向运行。
        const qreal progress = animation->timeLine.value();
        const RectF frame = window->frameGeometry();
        if (!frame.isValid()) {
            return;
        }
        // 图标位置以桌面为原点，网格顶点以窗口为原点，插值前先统一坐标系。
        const RectF icon = animation->target.geometry.translated(-frame.topLeft());
        const bool horizontal = animation->target.horizontal;
        const bool nearStart = animation->target.nearStart;
        quads = quads.makeGrid(32);
        for (WindowQuad &quad : quads) {
            for (int i = 0; i < 4; ++i) {
                auto &vertex = quad[i];
                const qreal x = std::clamp(vertex.x() / frame.width(), 0.0, 1.0);
                const qreal y = std::clamp(vertex.y() / frame.height(), 0.0, 1.0);
                const qreal axis = horizontal ? y : x;
                // 沿垂直于面板的方向衡量顶点深度，靠图标的一侧为 0，远侧为 1。
                const qreal depth = nearStart ? axis : 1 - axis;
                // 近端顶点先收拢，动画结束时所有顶点都映射到图标矩形内。
                const qreal taper = 1 - depth * (1 - progress);
                const qreal pull = progress * (0.25 + 0.75 * taper * taper * taper);
                vertex.setX(std::lerp(vertex.x(), icon.x() + x * icon.width(), pull));
                vertex.setY(std::lerp(vertex.y(), icon.y() + y * icon.height(), pull));
            }
        }
        // 在收缩的最后 15% 淡出窗口，反向播放时在展开初段淡入。
        data.multiplyOpacity(std::clamp((1 - progress) / 0.15, 0.0, 1.0));
    }

private:
    // 保存动画开始时的目标矩形及面板方向，避免面板布局在动画中途改变轨迹。
    struct Target {
        RectF geometry;
        bool dock;
        bool horizontal;
        bool nearStart;
    };
    struct Animation {
        Target target;
        // 窗口已经进入最小化状态时，仍保留它用于绘制收缩动画。
        EffectWindowVisibleRef visibleRef;
        TimeLine timeLine;
    };

    void pointerButton(PointerButtonEvent *event) override
    {
        if (event->button != Qt::LeftButton) {
            m_clickTime.invalidate();
            return;
        }
        // 用实际接收点击的窗口定位入口。若点击落在面板弹窗中，沿父窗口找到面板。
        auto *panel = input()->pointer()->focus();
        while (panel && panel->isPopupWindow()) {
            panel = panel->transientFor();
        }
        m_clickedPanel = panel && panel->isDock() ? panel : nullptr;
        m_clickTime.start();
    }

    // 键盘触发的恢复沿用默认优先级，清除此前记录的鼠标入口。
    void keyboardKey(KeyboardKeyEvent *) override { m_clickTime.invalidate(); }

    std::optional<Target> targetFor(EffectWindow *effectWindow) const
    {
        Window *window = effectWindow->window();
        const auto *management = window->windowManagementInterface();
        if (!management) {
            return std::nullopt;
        }
        const auto geometries = management->minimizedGeometries();
        // 只有恢复窗口时才参考最近 400 毫秒内的左键事件。
        const bool fromClick = !effectWindow->isMinimized() && m_clickTime.isValid() && m_clickTime.elapsed() < 400;
        const QPointF center = window->frameGeometry().center();
        std::optional<Target> selected;
        int bestPriority = std::numeric_limits<int>::max();
        qreal bestDistance = std::numeric_limits<qreal>::max();
        for (auto it = geometries.cbegin(); it != geometries.cend(); ++it) {
            auto *panel = waylandServer()->findWindow(it.key());
            if (!panel || !panel->isDock() || !panel->effectWindow() || !it.value().isValid()) {
                continue;
            }
            // 面板可能还保留已移除小组件的旧坐标，用当前清单筛掉这类候选。
            const auto role = m_panels.roleFor(it.key());
            if (role == TaskPanels::Unavailable) {
                continue;
            }
            // Wayland 发布的是面板局部坐标，加上面板位置得到桌面坐标。
            const RectF geometry = RectF(it.value()).translated(panel->pos());
            const bool dock = role == TaskPanels::Dock;
            const bool clicked = fromClick && panel == m_clickedPanel;
            // 点击来源优先，其次任务管理器，再次 Dock。同类入口优先同屏，再比较距离。
            const int priority = clicked ? 0 : (dock ? 3 : 1) + (panel->output() != window->output());
            const qreal distance = (geometry.center() - center).manhattanLength();
            if (priority > bestPriority || (priority == bestPriority && distance >= bestDistance)) {
                continue;
            }
            const bool horizontal = panel->width() >= panel->height();
            const RectF screen = effects->clientArea(ScreenArea, panel->effectWindow());
            // 按所在屏幕判断图标靠上或靠左，让曲面从对应一侧开始收拢。
            const bool nearStart = horizontal ? geometry.center().y() <= screen.center().y()
                                              : geometry.center().x() <= screen.center().x();
            selected = Target{geometry, dock, horizontal, nearStart};
            bestPriority = priority;
            bestDistance = distance;
        }
        return selected;
    }

    void watchWindow(EffectWindow *window)
    {
        connect(window, &EffectWindow::minimizedChanged, this, [this, window] {
            if (effects->activeFullScreenEffect() || !window->isOnCurrentDesktop()) {
                return;
            }
            const auto target = targetFor(window);
            // 缺少有效图标位置时，交给 KWin 正常切换窗口状态。
            if (!target) {
                return;
            }
            const bool minimized = window->isMinimized();
            const auto direction = minimized ? TimeLine::Forward : TimeLine::Backward;
            auto current = m_animations.find(window);
            // 同一端点快速切换时，从当前进度反向播放。端点变化时，按新位置启动动画。
            if (current != m_animations.end() && current->target.geometry == target->geometry) {
                current->timeLine.setDirection(direction);
            } else {
                // 使用配置中的基础时长，并遵循系统全局动画速度。
#ifdef MAGICLAMP_KWIN_PAINT_TIME_API
                const auto duration = std::chrono::milliseconds(static_cast<int>(animationTime(m_duration)));
#else
                const auto duration = animationTime(m_duration);
#endif
                Animation animation{*target, EffectWindowVisibleRef(window, EffectWindow::PAINT_DISABLED_BY_MINIMIZE),
                                    TimeLine(std::max(1ms, duration), direction)};
                m_animations.insert(window, std::move(animation));
            }
            // 记录最近一次动画的方向及目标坐标，供 KWin 调试接口查询。
            m_lastAnimation = QStringLiteral("%1 %2 %3 %4 %5 %6")
                .arg(minimized ? QStringLiteral("minimize") : QStringLiteral("restore"),
                     target->dock ? QStringLiteral("dock") : QStringLiteral("task-manager"))
                .arg(target->geometry.x()).arg(target->geometry.y())
                .arg(target->geometry.width()).arg(target->geometry.height());
            redirect(window);
            effects->addRepaintFull();
        });
    }

    TaskPanels m_panels;
    QHash<EffectWindow *, Animation> m_animations;
    QElapsedTimer m_clickTime;
    QPointer<Window> m_clickedPanel;
    QString m_lastAnimation;
    std::chrono::milliseconds m_duration{MagicLampSettings::DefaultDuration};
};

// 在支持离屏动画的 Wayland 会话中提供此特效，由用户在桌面特效中选用。
KWIN_EFFECT_FACTORY_SUPPORTED_ENABLED(TaskMagicLamp, "magiclamp.json",
                                      return waylandServer() && OffscreenEffect::supported() && effects->animationsSupported();,
                                      return false;)

} // namespace KWin

#include "magiclamp.moc"