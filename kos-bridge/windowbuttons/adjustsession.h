#pragma once

#include <QPointF>
#include <QSizeF>
#include <QString>

#include <functional>
#include <optional>

#include "adjustbar.h"
#include "panelgeometry.h"
#include "windowrules.h"

namespace KWin
{
class EffectWindow;
}

namespace KOS
{

class ButtonRenderer;

// One window's panel being positioned by hand.
//
// The session *is* the draft: it holds the geometry the panel is being dragged
// into and pushes it to the renderer, which draws it in place of the geometry
// the configuration resolves to. Committing turns the draft into a rule,
// cancelling drops it, and either way the panel is back on the configuration
// immediately afterwards.
//
// Nothing here reads the configuration or the compositor beyond the window's
// own frame geometry. All of the arithmetic is in panelgeometry.h, which the
// tests exercise without a compositor or a session.
// 手动定位一个窗口的面板。调整会话本身就是草稿，持有拖动中的几何并推送给渲染器，
// 由渲染器临时代替配置解析出的几何绘制。提交将草稿保存为规则，取消则丢弃草稿，
// 两种情况下，面板都会立即恢复由配置驱动。这里不读取配置，只从合成器读取窗口自身的框架几何。
// 计算集中在 panelgeometry.h，测试无需合成器或会话即可验证。
class AdjustSession
{
public:
    // Writes a committed geometry and overlay mode. False when the file could
    // not be written.
    // 写入已提交的几何和叠加模式，文件无法写入时返回 false。
    using Commit = std::function<bool(const WindowMatcher &previous,
                                      const WindowMatcher &target,
                                      const PanelGeometry &, OverlayMode)>;
    using Remove = std::function<bool(const WindowMatcher &)>;
    // Collects open-sibling and caption-history context for a window. Used
    // when starting a session to choose the initial adjust scope and to
    // generalize structured title matchers without colliding with siblings.
    // 收集已打开的同类窗口及标题历史，用于选择初始调整范围，
    // 并在避免误匹配同类窗口的前提下泛化结构化标题匹配条件。
    using ScopeContextProbe =
        std::function<WindowScopeContext(KWin::EffectWindow *, const WindowQuery &)>;

    AdjustSession(ButtonRenderer *renderer, Commit commit, Remove remove = {},
                  ScopeContextProbe scopeContextProbe = {});

    bool active() const { return m_window != nullptr; }
    KWin::EffectWindow *window() const { return m_window; }
    // The class a commit would be written against. For the log line that says
    // what was saved, which is the only readout of a commit there is.
    // 提交时用于写入规则的窗口类。记录保存内容的日志用到它，该日志是提交结果的唯一输出。
    QString windowClass() const { return m_query.windowClass; }
    bool dragging() const { return m_dragging; }

    // Starts a session with the panel where it already is. False -- with
    // nothing changed -- for a window that cannot be keyed by a rule, or one
    // with no area to put a panel in.
    // 从面板当前位置开始会话。窗口无法用规则标识或没有放置面板的空间时，直接返回 false。
    bool begin(KWin::EffectWindow *, const WindowQuery &,
               const PanelGeometry &base,
               std::optional<GeometryRule> existingRule = std::nullopt);

    // The panel follows the pointer, keeping the point that was grabbed under
    // it. `globalPos` is in global logical pixels.
    // 面板随指针移动，抓住的点始终在指针下方。`globalPos` 的单位是全局逻辑像素。
    void beginDrag(const QPointF &globalPos);
    // One edge of the panel follows the pointer instead, and the opposite edge
    // stays where it is: the width grip changes how wide the panel is, the
    // height grip how tall, and neither touches the lights.
    // 拖动一条边时，该边跟随指针，对边固定。宽度和高度拖柄分别改变对应尺寸，均不影响信号灯按钮。
    void beginResize(const QPointF &globalPos, PanelEdge);
    void dragTo(const QPointF &globalPos);
    void endDrag();

    // The resize grip under a global position, if any. A press inside a panel
    // picks between moving it and sizing it with this.
    // 查找全局位置下的尺寸拖柄。按下面板时，根据结果选择移动或缩放。
    std::optional<PanelEdge> edgeAt(const QPointF &globalPos) const;

    // Wheel steps: one call is one notch, positive towards a larger value.
    // 滚轮步进，每次调用对应一格，正方向增大数值。
    void resize(GeometryField, qreal steps);
    // Arrow keys, in logical pixels.
    // 方向键位移，单位为逻辑像素。
    void nudge(const QPointF &delta);

    OverlayMode overlayMode() const { return m_overlayMode; }
    void setOverlayMode(OverlayMode mode);
    MatchScope matchScope() const { return m_scope; }
    void setMatchScope(MatchScope scope);
    bool canToggleScope() const;

    // Writes the draft as a rule. False when the write failed -- the draft is
    // dropped either way, so a failed commit leaves the panel visibly back where
    // the configuration puts it rather than looking saved and not being.
    // 将草稿写成规则，失败时返回 false。无论结果如何都会丢弃草稿，
    // 因此失败时面板会明显回到配置位置，避免看起来已经保存。
    bool commit();
    // Removes the saved rule for this window and ends the session.
    // 删除此窗口已保存的规则并结束会话。
    bool reset();
    // Drops the draft. The panel returns to the configuration's geometry.
    // 丢弃草稿，面板恢复配置指定的几何。
    void cancel();

    // The window is going away. Ends the session without touching the renderer,
    // which has already dropped everything it held for the window.
    // 窗口即将销毁。渲染器已清理该窗口的所有状态，直接结束会话即可。
    void forgetWindow(KWin::EffectWindow *);

private:
    void apply(const PanelGeometry &);
    void syncOptions();
    WindowMatcher targetMatcher() const;
    void endSession();

    ButtonRenderer *m_renderer;
    Commit m_commit;
    Remove m_remove;
    ScopeContextProbe m_scopeContextProbe;

    KWin::EffectWindow *m_window = nullptr;
    WindowQuery m_query;
    WindowScopeContext m_scopeContext;
    // The geometry the configuration resolved to when the session started, for
    // the repaint when the draft is dropped and for deciding whether the draft
    // is worth writing at all.
    // 会话开始时由配置解析出的几何，用于丢弃草稿时重绘，以及判断草稿是否值得写入。
    PanelGeometry m_base;
    PanelGeometry m_geometry;
    OverlayMode m_baseOverlayMode = OverlayMode::Cover;
    OverlayMode m_overlayMode = OverlayMode::Cover;
    MatchScope m_baseScope = MatchScope::Window;
    MatchScope m_scope = MatchScope::Window;
    WindowMatcher m_existingMatcher;
    bool m_hasExistingRule = false;
    // A drag of either kind is in progress. Which kind it is hangs on
    // `m_resizeEdge`: no edge means the panel as a whole is following the
    // pointer.
    // 两种拖动之一正在进行，由 `m_resizeEdge` 区分。没有指定边时，整个面板跟随指针。
    bool m_dragging = false;
    std::optional<PanelEdge> m_resizeEdge;
    // The geometry the resize started from, and where the pointer was then.
    // Deltas are measured against these rather than accumulated per event, so a
    // drag that runs into one of the bounds and comes back out resumes from
    // where the pointer is instead of drifting away from it.
    // 记录尺寸调整开始时的几何和指针位置。每次都相对起点计算偏移，避免逐事件累加，
    // 这样拖动碰到边界再拉回来时，面板会从指针当前所在处继续，避免漂移。
    PanelGeometry m_resizeBase;
    QPointF m_dragStart;
    // Pointer position minus the panel's top-left at the moment of the grab, so
    // the panel does not jump to centre itself under the pointer.
    // 抓取瞬间的指针位置减去面板左上角的位置，避免面板突然跳到以指针为中心的位置。
    QPointF m_grabOffset;
};

} // namespace KOS
