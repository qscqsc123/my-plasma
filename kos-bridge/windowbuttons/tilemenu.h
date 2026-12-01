#pragma once

#include <QPointF>
#include <QRectF>
#include <QSizeF>

#include <array>
#include <optional>

namespace KOS
{

// The tiling menu that the zoom light opens under the panel.
//
// What one cell does to the window, in the order the cells are laid out: two
// rows of four, reading order. `tilePresetAt` is the only place that order
// lives -- the pictograms, the hit testing and the actions all follow it, the
// same way ButtonRenderer::typeAt is the only place the three lights' order
// lives.
//
// Which of them is native and which is not is the difference the menu has to
// live with: KWin tiles halves and maximizes, and has no notion of a third at
// all, so those four are placements this effect makes itself. See
// tilePresetRect.
// 缩放信号灯按钮在面板下方打开的平铺菜单。每个单元格对应一种窗口操作，
// 布局为两行各四项，按阅读顺序排列。顺序只由 `tilePresetAt` 决定，图示、命中测试和动作均遵循它，
// 就像三个信号灯按钮的顺序只由 ButtonRenderer::typeAt 决定一样。
// KWin 原生支持半屏平铺和最大化。四种按三分之一划分的布局由此特效自行放置，见 tilePresetRect。
enum class TilePreset {
    Fill,  // the whole work area | 占满整个工作区
    LeftHalf,
    RightHalf,
    Restore,  // leave whatever whole-window state the window is in | 退出窗口当前的整窗布局状态
    LeftThird,
    LeftTwoThirds,
    RightTwoThirds,
    RightThird,
    Count,
};

inline constexpr int TilePresetCount = static_cast<int>(TilePreset::Count);

// Which preset the cell at `index` (reading order) holds.
// 按阅读顺序查找索引 `index` 处单元格对应的预设。
TilePreset tilePresetAt(int index);

// The menu's geometry, in logical pixels. The cells are square so that the
// pictograms in them are the same size whichever way round they are, and the
// gap is what separates them -- there is no separator line, the cells are
// simply apart from each other.
// 菜单几何以逻辑像素计。单元格采用正方形，图示无论朝向如何都保持相同大小。
// 单元格靠间隙分开，无需分隔线。
inline constexpr int TileMenuColumns = 4;
inline constexpr int TileMenuRows = 2;
inline constexpr qreal TileMenuCell = 30.0;
inline constexpr qreal TileMenuPadding = 5.0;
inline constexpr qreal TileMenuGap = 3.0;
// How far the menu stays from the window's own edges.
// 菜单与窗口边缘的间距。
inline constexpr qreal TileMenuInset = 6.0;
inline constexpr qreal TileMenuRadius = 10.0;

QSizeF tileMenuSize();
using TileMenuCells = std::array<QRectF, TilePresetCount>;

// Where the menu goes, or nothing when it does not fit.
//
// Its top edge is on the panel's bottom edge -- not a few pixels below it -- so
// that the walk from the light that opened it down into the menu never leaves
// the menu and the panel between them. `anchor` is the light's centre: the menu
// is centred on it and then slid back inside the window, so the anchor stays
// within the menu's columns wherever the menu had to end up.
//
// Nothing is returned when the menu would be wider than the window or would not
// fit between the panel and the bottom of the window: a menu that opens clipped
// is worse than one that does not open, and a window that short has no room for
// any of the placements anyway.
// 计算菜单位置，空间不足时返回空值。菜单上沿紧贴面板下沿，使指针从打开菜单的信号灯按钮移入菜单时，
// 沿途始终在面板或菜单内。`anchor` 是该按钮的中心。菜单先以它为中心，再平移至窗口内，
// 无论平移到哪里，锚点仍在菜单的列范围内。菜单比窗口宽，或面板与窗口底部之间放不下菜单时，不打开菜单。
// 被裁剪的菜单体验更差，且这么矮的窗口也没有空间应用任何布局。
std::optional<QRectF> tileMenuRect(const QRectF &panelRect,
                                  const QRectF &windowRect, const QPointF &anchor);

// The cells of a menu box, in reading order.
// 按阅读顺序返回菜单框中的单元格。
TileMenuCells tileMenuCells(const QRectF &menuRect);
// The preset of the cell under a point, if it is in one: the padding and the
// gaps between the cells are not part of any cell.
// 返回指定点所在单元格的预设，内边距和单元格间隙不命中任何单元格。
std::optional<TilePreset> tileMenuPresetAt(const QRectF &menuRect,
                                           const QPointF &point);

// The rectangle a preset puts the window in, within the work area the window
// may occupy -- **only for the four thirds**, which are the presets this effect
// places itself. Everything else comes back empty, because it is not a
// rectangle: the halves and the whole area are KWin's own tiling and
// maximizing, and Restore puts back a rectangle that was remembered rather than
// computed. An empty answer is how a preset that has no placement cannot
// accidentally be given one.
//
// The thirds are rounded to whole logical pixels and the two that complement
// each other are derived from the same rounding -- the second is the remainder
// -- so a third and its complement tile the work area exactly: two windows
// placed that way meet with no seam and no overlap.
// 计算可用工作区内的窗口矩形，仅用于由此特效自行放置的四种三分之一布局。
// 半屏和整区由 KWin 原生平铺或最大化，恢复则使用之前保存的矩形，因此这些预设返回空矩形，避免被误用于定位。
// 三分之一宽度取整为逻辑像素，互补宽度以同一次取整的结果求余，两扇窗口因此恰好铺满工作区，无缝也不重叠。
QRectF tilePresetRect(TilePreset, const QRectF &workArea);

} // namespace KOS
