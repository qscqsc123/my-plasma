#pragma once

#include <QHash>
#include <QSet>
#include <QRectF>

#include <memory>
#include <optional>

#include <input.h>

#include "buttonconfig.h"
#include "buttonrenderer.h"
#include "tilemenu.h"

namespace KWin
{
struct KeyboardKeyEvent;
struct PointerAxisEvent;
struct PointerButtonEvent;
struct PointerMotionEvent;
class EffectWindow;
}

namespace KOS
{

class AdjustSession;

// Intercepts pointer and key events that belong to one of our panels: the press
// performs the window action and is consumed so it never reaches the
// application's own buttons underneath, and motion is consumed so those buttons
// are not hovered either -- a panel that covered the controls but let the
// pointer through would have them light up around its edge.
// 拦截属于本面板的指针和按键事件。按下按钮时执行窗口动作并消耗事件，避免传给下面应用自带的按钮。
// 指针移动事件也会被消耗，防止底下的按钮因悬停而高亮，并从面板边缘露出来。
//
// It is also where the adjust gesture lives: a right press on a panel starts an
// adjust session, and while one is running the presses, motion, wheel and keys
// that the session needs are taken here before anything else can see them.
// 调整手势也在这里处理。在面板上按下右键会启动调整会话。会话期间，此过滤器优先接收会话所需的
// 鼠标按下、指针移动、滚轮和键盘事件。
//
// This filter is installed at InputFilterOrder::Decoration, and KWin installs
// its own DecorationEventFilter at the same weight. A later install at equal
// weight runs first (InputRedirection::installInputEventFilter inserts by
// std::lower_bound over ascending weight), so this one sees these events before
// the decoration does and returning true swallows them for good.
// 此过滤器安装在 `InputFilterOrder::Decoration`，与 KWin 自带的 `DecorationEventFilter` 权重相同。
// 同权重下，后安装者先执行，因为 `InputRedirection::installInputEventFilter` 用 `std::lower_bound` 按权重升序插入。
// 因此此过滤器先于装饰收到这些事件，返回 `true` 即终止该事件的传递。
class ButtonInput final : public KWin::InputEventFilter
{
public:
    ButtonInput(ButtonRenderer *renderer, ButtonConfig *config);
    ~ButtonInput() override;
    void cancelAdjustment();

    bool pointerButton(KWin::PointerButtonEvent *event) override;
    bool pointerMotion(KWin::PointerMotionEvent *event) override;
    bool pointerAxis(KWin::PointerAxisEvent *event) override;
    bool keyboardKey(KWin::KeyboardKeyEvent *event) override;

    // The window is going away: an adjust session on it is over.
    // 窗口即将销毁，该窗口上的调整会话随之结束。
    void forgetWindow(KWin::EffectWindow *window);
    // Track live window creation order and captions for scope/adaptation.
    // 跟踪现存窗口的创建顺序和标题，用于确定规则作用范围及适应标题变化。
    void trackWindow(KWin::EffectWindow *window);
    void captionChanged(KWin::EffectWindow *window);
    void reconfigured();
    AppConfig configForWindow(KWin::EffectWindow *window) const;
    // Fullscreen has no controls: drop transient input state immediately.
    // 全屏时没有窗口控件，立即清除临时输入状态。
    void fullscreenChanged(KWin::EffectWindow *window);

private:
    void clearFullscreenState();
    void performAction(KWin::EffectWindow *window, ButtonRenderer::Action action);
    // Applies one cell of the tiling menu: KWin's own tiling and maximizing for
    // the halves and the whole area, and a placement this effect makes for the
    // thirds, which KWin has no notion of.
    // 应用一个平铺菜单项。左右半屏和整个可用区域分别使用 KWin 原生平铺和最大化，
    // KWin 不支持的三分布局则由此特效直接放置窗口。
    void performTilePreset(KWin::EffectWindow *window, TilePreset preset);

    // Starts an adjust session on a window. A window that cannot be keyed by a
    // rule is refused, with a warning: the adjustment could not be saved.
    // 为窗口启动调整会话。若无法用规则匹配该窗口，就发出警告并拒绝启动，因为调整结果无法保存。
    void startSession(KWin::EffectWindow *window);
    // Ends the running session, writing what was adjusted.
    // 结束当前会话并写入调整结果。
    void finishSession();
    void resetSession();
    WindowScopeContext scopeContextFor(KWin::EffectWindow *window,
                                       const WindowQuery &query) const;
    // A press while a session is running.
    // 处理调整会话期间的鼠标按下事件。
    bool sessionPress(KWin::PointerButtonEvent *event, KWin::EffectWindow *window,
                      bool insidePanel);

    struct WindowTrackState {
        quint64 order = 0;
        QString lastCaption;
        bool dynamicCaption = false;
        std::optional<GeometryRule> pinnedRule;
    };

    ButtonRenderer *m_renderer;
    ButtonConfig *m_config;
    std::unique_ptr<AdjustSession> m_session;
    quint64 m_windowOrderSeq = 0;
    QHash<KWin::EffectWindow *, WindowTrackState> m_windowStates;
    KWin::EffectWindow *m_pendingActionWindow = nullptr;

    // The buttons whose presses were swallowed, and whose releases therefore have to
    // be swallowed too: an application that receives a button-up for a
    // button-down it never saw is left with a stuck button.
    // 记录按下事件已被消耗的鼠标按键，相应的释放事件也必须消耗。
    // 若应用只收到释放事件，没收到对应的按下事件，按键状态可能会卡住。
    Qt::MouseButtons m_consumedButtons = Qt::NoButton;
    // The keys whose press was consumed while adjusting, for the same reason.
    // 同理，记录调整期间已消耗按下事件的键盘按键。
    QSet<int> m_consumedKeys;

    // What a third replaced, for the one preset that has to put it back.
    // 记录三分布局替换前的窗口几何，供恢复预设使用。
    //
    // A half is a KWin tile and the whole area is a maximize, so KWin itself
    // remembers the geometry to return to and Restore only has to take the
    // window out of that state. A third is a placement this effect made, so
    // there is nobody else to remember: this is that memory, and it is used
    // only while the window is still where the placement left it -- a window
    // the user has moved or resized since is a window whose previous geometry
    // is no longer what "back to how it was" means.
    // 半屏采用 KWin 平铺，填满可用区域采用 KWin 最大化，KWin 都会记住原几何，恢复时只需退出对应状态。
    // 三分布局由此特效放置窗口，因此需要自行记录。只有窗口仍位于放置后的位置且尺寸未变时才使用这份记录，
    // 以免恢复动作撤销用户之后的移动或缩放。
    struct PlacementUndo {
        QRectF before;
        QRectF placed;
    };
    QHash<KWin::EffectWindow *, PlacementUndo> m_placements;
};

} // namespace KOS
