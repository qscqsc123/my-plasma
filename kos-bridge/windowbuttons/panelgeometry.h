#pragma once

#include <QPainterPath>
#include "../windowappearance/contour.h"
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QMarginsF>

#include <optional>

namespace KOS
{

enum class ButtonPosition {
    Right,  // panel sits against the window's right edge | 面板以窗口右边缘为锚点
    Left,
};

// Distance from the window's edges to the panel, in logical pixels. `x` is
// measured from the edge named by `position`.
// 面板与窗口边缘的距离，以逻辑像素计。`x` 从 `position` 指定的一侧量起。
struct AppOffset {
    qreal x = 10.0;
    qreal y = 6.0;
};

// Everything about where the panel is and how big it is -- and nothing else.
// 仅描述面板的位置与尺寸。
//
// The persistent values below are what the adjust gesture changes and the
// whole of what a machine-written rule stores (see WindowRuleStore): a window
// whose panel has been dragged keeps the geometry that was dragged into place,
// and a hand-written offset in window-buttons.json stops reaching it. Everything
// else about the panel -- whether it is drawn at all, its tint, how far around
// it takes the pointer -- is a preference that is written rather than dragged,
// and stays the user's to write.
// 以下持久化字段是调整手势修改的内容，也是自动生成的规则保存的全部几何数据（见 `WindowRuleStore`）。
// 拖动过的面板沿用拖动后的几何，`window-buttons.json` 中手写的偏移不再对它生效。
// 是否绘制、如何取色、拦截指针事件的范围等其余选项仍由用户在配置中设置。
struct PanelGeometry {
    ButtonPosition position = ButtonPosition::Right;
    AppOffset offset;
    qreal buttonSize = 14.0;
    qreal buttonSpacing = 14.0;
    qreal panelPadding = 4.5;
    // Horizontal padding. Negative means "same as panelPadding".
    // 水平内边距。负值表示沿用 `panelPadding`。
    qreal panelPaddingX = -1.0;
    // Saved independently of the legacy button geometry. Ignored when the
    // global switch is off, so disabling it restores the user's old layout.
    // 与原有按钮几何分开保存。关闭全局开关后忽略此值，恢复用户原来的布局。
    QMarginsF coverage;
    bool independentBackground = false; // runtime policy, never saved in a rule | 仅用于运行时策略，规则不保存此值
};

// Settings, Calendar, Weather and native KOS decoration use 14 px circles
// with a 28 px center-to-center pitch.
// 设置、日历、天气及原生 KOS 装饰都使用直径 14 像素的圆形按钮，圆心间距为 28 像素。
inline constexpr qreal StandardButtonSize = 14.0;
inline constexpr qreal StandardButtonSpacing = 14.0;
inline constexpr qreal MaxCoverage = 200.0;
qreal effectiveButtonSize(const PanelGeometry &);
qreal effectiveButtonSpacing(const PanelGeometry &);

// Bounds for the values above. They are enforced by the gesture and again on
// every read, because the rules file is a text file a user may edit, and an
// edit must not be able to produce a ten-thousand-pixel panel.
// 上述数值的取值范围。手势调整和每次读取时都执行限制，防止手工编辑文本规则文件时产生上万像素的面板。
inline constexpr qreal MinButtonSize = 6.0;
inline constexpr qreal MaxButtonSize = 40.0;
inline constexpr qreal MaxButtonSpacing = 40.0;
// The vertical padding is bounded tightly because it sets how tall the panel is
// on every window -- past this the panel is a bar rather than a chip. The
// horizontal one is bounded loosely because it is the value an application's own
// controls are fitted with: a GTK header bar's controls are wide, a Qt one's are
// narrow, and the panel has to be able to cover either.
// 垂直内边距上限较低，因为它决定所有窗口上的面板高度，太高就会呈条状。
// 水平内边距上限较宽松，用于适配应用自己的控件。GTK 标题栏控件较宽，Qt 控件较窄，面板要能盖住两种。
inline constexpr qreal MaxPanelPadding = 20.0;
inline constexpr qreal MaxPanelPaddingX = 60.0;
// A bound on nonsense rather than a layout rule: past this the panel is off the
// window and is clipped away anyway.
// 此上限用于过滤离谱的偏移值。超过该值的面板反正也会落在窗口之外，被完全裁掉。
inline constexpr qreal MaxOffset = 4000.0;

// The horizontal padding, with the "same as panelPadding" sentinel resolved.
// 返回实际水平内边距，遇到表示沿用 `panelPadding` 的特殊值时使用 `panelPadding`。
qreal effectivePanelPaddingX(const PanelGeometry &);

// The panel's rect in window-local logical pixels, before it is cut down to the
// window. The gesture derives `offset` from this, and the intersection in
// panelRect() below would make that derivation lossy.
// 窗口局部坐标中的未裁剪面板矩形，以逻辑像素计。调整手势从这里反推 `offset`，
// 使用下方 `panelRect()` 与窗口求交后的矩形会丢失所需信息。
QRectF panelRectUnclipped(const PanelGeometry &, const QSizeF &windowSize);
// The rect that is actually drawn: the above, kept inside the window.
// 实际绘制的矩形，即上述矩形与窗口的交集。
QRectF panelRect(const PanelGeometry &, const QSizeF &windowSize);
// The panel's top-left inside the window, unclipped.
// 面板左上角在窗口坐标中的位置，未经裁剪。
QPointF panelOrigin(const PanelGeometry &, const QSizeF &windowSize);
// Where one of the three lights sits inside a panel of this size, in
// panel-local logical pixels. drawPanel() and hitTest() both go through this, so
// the two cannot drift apart.
// 返回给定尺寸面板中指定按钮的矩形，以面板局部逻辑像素计。
// `drawPanel()` 和 `hitTest()` 都用此函数，确保绘制与命中区域一致。
QRectF dotRect(const QSizeF &panelSize, const PanelGeometry &, int index);

// One edge of the panel. Dragging one moves that edge and leaves the opposite
// one where it is -- see resizedByEdge().
// 面板的一条边。拖动时只移动该边，对侧边保持原位，见 `resizedByEdge()`。
enum class PanelEdge { Left, Right, Top, Bottom };

// The resize grips: one on each edge, in panel-local logical pixels. They are
// what makes the panel's width and height adjustable on their own. The renderer
// draws them while a panel is being adjusted and the adjust session hit-tests
// them through gripAt(); both go through these rects, so what is drawn and what
// is dragged cannot drift apart.
// 面板每条边各有一个调整手柄，使用面板局部逻辑像素，可分别调整面板宽度和高度。
// 调整期间渲染器绘制手柄，会话通过 `gripAt()` 做命中测试。二者共用这些矩形，确保画在哪里就能拖哪里。
//
// Each is a bar hugging its edge rather than a handle centred on it: the panel is
// only as tall as its lights, so a centred handle would be half outside the rect
// the renderer draws into, and a bar along the edge reads as "this edge moves"
// without any of that.
// 手柄做成贴着边缘的短条。面板高度仅够容纳按钮，若让手柄横跨边线，一半就会落在绘制矩形外。
// 贴边的短条完全位于绘制区域内，也能提示用户该边可以移动。
inline constexpr qreal GripLength = 9.0;
inline constexpr qreal GripThickness = 3.0;
// Grips are hit with a little slack: a drag aimed at an edge should not have to
// land on the bar exactly. The slack stays inside the panel's intercept margin,
// so a grip can never take a press the panel would not have taken anyway.
// 手柄的命中范围略大于绘制的短条，拖边时无需精确按在短条上。
// 扩出的范围仍在面板的拦截边距内，因此手柄只会接收面板原本就会拦截的按下事件。
inline constexpr qreal GripSlack = 3.5;
QRectF gripRect(const PanelGeometry &, PanelEdge);
QRectF gripHitRect(const PanelGeometry &, PanelEdge);
// The grip under a point in panel-local coordinates, if any.
// 若给定的面板局部坐标命中手柄，返回该手柄对应的边。
std::optional<PanelEdge> gripAt(const PanelGeometry &, const QPointF &localPos);

// The geometry that puts the panel's top-left here, as far as the window allows.
// 计算可将面板左上角放到指定位置的几何，超出窗口允许范围时限制在边界内。
//
// `position` is derived rather than dragged. The panel's width is fixed by the
// other five values, so there is only one free horizontal coordinate, and
// choosing the side the panel's centre falls on is continuous through the flip
// -- both branches meet at x = (windowWidth - panelWidth) / 2 -- so dragging
// across the middle of a window changes the side without a jump.
// `position` 由位置推算。面板宽度已由其余五个值确定，水平方向只有一个自由坐标。
// 按面板中心落在哪一侧选择锚定边，两个分支在 `x = (windowWidth - panelWidth) / 2` 处相接，
// 所以拖过窗口中线时切换锚定边也不会跳动。
PanelGeometry panelGeometryFromTopLeft(PanelGeometry, const QSizeF &windowSize,
                                       const QPointF &topLeft);
// The same geometry moved by `delta`, as far as the window allows.
// 将原有几何按 `delta` 平移，移动范围受窗口边界限制。
PanelGeometry nudged(const PanelGeometry &, const QSizeF &windowSize,
                     const QPointF &delta);

// Which of the panel's measurements a wheel step changes.
// 指定滚轮每滚一格时修改面板的哪项尺寸。
enum class GeometryField { DotSize, Spacing, Padding };

PanelGeometry resized(const PanelGeometry &, GeometryField, qreal steps);
// The geometry with one edge dragged by `delta` (window coordinates, logical
// pixels), as far as the bounds allow.
// 返回将一条边拖动 `delta` 后得到的几何。`delta` 使用窗口坐标中的逻辑像素，移动量受边界限制。
//
// The dragged edge follows the pointer and the opposite edge stays where it is,
// whichever of the two the panel is pinned by: on a right-pinned panel that
// makes the right edge the offset and the left edge the width, and on a
// left-pinned panel the other way round. Height is `panelPadding` and width is
// `panelPaddingX`, so neither the lights nor the gaps between them move -- and a
// width that was still following `panelPadding` is pinned to the value it
// currently resolves to, so that only the edge that was dragged moves.
// 拖动边跟随指针，对侧边保持原位。右侧锚定时右边对应偏移、左边对应宽度，左侧锚定时正好相反。
// 高度由 `panelPadding` 调整，宽度由 `panelPaddingX` 调整，按钮尺寸和间距都不变。
// 若水平内边距仍随 `panelPadding` 变化，先将其固定为当前实际值，确保只移动被拖动的边。
//
// A pinned edge dragged outwards stops at the edge of the window, and the
// movement stops with it: the panel does not go on widening past a pointer that
// can no longer move the edge it is holding.
// 向外拖动锚定边时，到达窗口边缘即停止。指针无法继续移动所抓住的边时，面板也停止变宽。
PanelGeometry resizedByEdge(const PanelGeometry &, PanelEdge, const QPointF &delta);
// Every value inside the bounds above, with panelPaddingX's sentinel left as it
// is.
// 将各数值限制在上述范围内，保留 `panelPaddingX` 表示沿用垂直内边距的特殊值。
PanelGeometry clamped(const PanelGeometry &);

// Whether two geometries draw the same panel. The sentinel in `panelPaddingX` is
// resolved first and the values are compared with a tolerance, because they
// arrive from JSON and from pointer motion and a hundredth of a pixel is not a
// difference anyone can see.
// 判断两组几何是否绘制同样的面板。先将 `panelPaddingX` 的特殊值换算为实际值，再容差比较。
// 数值来自 JSON 和指针移动，百分之一像素的差异肉眼无法分辨。
bool sameGeometry(const PanelGeometry &, const PanelGeometry &);

// Actual touched edges, independent of the panel's pinning direction.
// 表示面板实际贴到哪些窗口边缘，与面板的锚定方向无关。
inline constexpr int PanelFlushTop = 1;
inline constexpr int PanelFlushLeft = 2;
inline constexpr int PanelFlushRight = 4;
int panelFlushMask(const PanelGeometry &);

// Visual window contour used to clip edge-attached panels and adjust rings.
// Continuous corners zero native borderRadius() and expose their visual radii
// and curve exponent on the window, so both circular and continuous contours
// pass through here.
// 裁剪贴边面板和调整描边时使用的窗口可见轮廓。连续圆角将原生 `borderRadius()` 置零，
// 并在窗口上提供可见圆角半径和曲线指数，因此圆弧圆角和连续圆角都可以通过此结构传入。
struct PanelWindowContour {
    QSizeF size;
    WindowAppearance::CornerRadii radii;
    qreal smoothness = 0.0;
};

// Floating panels remain pills. Edge-attached panels cover the control box
// with a rectangle, clipped only by the real window contour at that location.
// 悬浮面板保持胶囊形。贴边面板以矩形盖住控件区域，只按该处实际的窗口轮廓裁剪。
QPainterPath panelBackgroundPath(const QRectF &rect, const PanelGeometry &geometry,
                                 const PanelWindowContour &window = {});
QString panelBackgroundKey(const PanelGeometry &, const PanelWindowContour &);

} // namespace KOS
