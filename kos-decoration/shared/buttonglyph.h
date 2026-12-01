#pragma once

#include <QColor>
#include <QImage>
#include <QRectF>

class QPainter;

namespace KOS
{

// One of the three lights. `Type` is what a light *is* -- its colour, its mark,
// the action it performs -- and where it sits is a separate decision, which
// lives in ButtonRenderer::typeAt and nowhere else, so the same three lights can
// be laid out in any order without touching any of this.
// 三个彩色按钮之一。`Type` 定义按钮的颜色、符号和操作，位置由
// ButtonRenderer::typeAt 单独决定，因此三个按钮可以任意排列，无需改动这里。
enum Type { Close = 0, Minimize = 1, Maximize = 2, TypeCount = 3 };

// The dot's fill. `active` is whether the panel's window is the active window;
// the lights of an inactive one are all the same grey, so which light is which
// has to be read from its position rather than from its colour.
// 圆点的填充色。`active` 表示按钮面板所在的窗口是否激活。未激活时三个按钮
// 都是同一种灰色，只能通过位置区分。
QColor dotColor(Type type, bool active);

// The dot's border outline. Uses tone-on-tone colors matching macOS traffic light
// styling rather than translucent black, preventing muddy edge halos.
// 圆点边框的颜色。采用与 macOS 窗口按钮风格一致的同色系描边，避免半透明黑色
// 造成边缘发灰。
QColor dotBorderColor(Type type, bool active);

// Draw one light -- the dot and the mark inside it -- filling `dot`.
//
// `maximized` selects the green light's mark and is ignored by the other two: a
// window that is maximized offers to restore, so the mark is what clicking the
// dot would do.
//
// Deliberately free of KWin headers, like panelgeometry.h and windowrules.h.
// The mark inside a light is pure QPainter geometry over a rectangle, and being
// able to draw it without a compositor is the point of it being a unit of its
// own: preview/glyph_preview.cpp renders these lights to a PNG in about a
// second, with no effect to build, install, or restart a compositor for. That
// loop is the reason the code lives here rather than inline in buildPanel() --
// a mark that can only be looked at by installing the effect is a mark that
// gets tuned blind.
//
// 绘制一个按钮，包括圆点及其内部符号，填满 `dot`。
//
// `maximized` 只决定绿色按钮的符号。窗口已经最大化时，绿色按钮提供还原操作，
// 因此符号表达的是点击后将执行的操作。
//
// 与 panelgeometry.h 和 windowrules.h 一样，这里有意不引入 KWin 头文件。
// 按钮内部的符号完全由矩形内的 QPainter 几何图形组成，单独成模块后就能脱离
// 合成器绘制。preview/glyph_preview.cpp 大约一秒就能将这些按钮渲染为 PNG，
// 无需构建或安装特效，也无需重启合成器。这就是把代码放在这里而非内联在
// buildPanel() 中的原因。只有安装特效才能看到符号，会让每次调节都无法即时预览。
void drawLight(QPainter &painter, const QRectF &dot, Type type, bool active,
               bool maximized, bool showGlyph = true);

// Transparent sampling gutter includes the outer hover halo and its AA edge.
// 透明采样留白容纳悬停光晕的外缘及其抗锯齿过渡。
inline constexpr qreal CooperativeLightPadding = 4;
QImage renderCooperativeLight(const QSizeF &size, qreal scale, Type type,
                             bool active, bool hovered, bool maximized, bool glyphs);

// Tone-matched or luminous hover halo color for the selected button.
// 所选按钮的悬停光晕颜色，使用同色系色调或亮色。
QColor dotHoverRingColor(Type type, bool dark);

// Draw the smooth hover halo/ring around the hovered button.
// 在指针悬停的按钮周围绘制平滑的光环。
void drawHoverRing(QPainter &painter, const QRectF &dot, Type type, bool dark);

} // namespace KOS
