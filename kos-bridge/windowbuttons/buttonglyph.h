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
// 三个信号灯按钮之一。`Type` 决定按钮的颜色、符号及执行的动作。
// 按钮位置只由 ButtonRenderer::typeAt 决定，因此可任意调整排列顺序而无需改动这里。
enum Type { Close = 0, Minimize = 1, Maximize = 2, TypeCount = 3 };

// The dot's fill. `active` is whether the panel's window is the active window;
// the lights of an inactive one are all the same grey, so which light is which
// has to be read from its position rather than from its colour.
// 圆点填充色。`active` 表示面板所属窗口是否活动。非活动窗口的按钮都是同一种灰色，只能按位置区分。
QColor dotColor(Type type, bool active);

// The dot's border outline. Uses tone-on-tone colors matching macOS traffic light
// styling rather than translucent black, preventing muddy edge halos.
// 圆点描边使用与 macOS 信号灯样式相符的同色系颜色，避免半透明黑色造成边缘色晕发浑。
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
// 绘制一个信号灯按钮，将圆点及其内部符号画满 `dot`。`maximized` 只决定绿灯的符号，
// 其余两个按钮忽略此参数。窗口已最大化时，点击会恢复，符号表达的正是这个动作。
// 与 panelgeometry.h 和 windowrules.h 一样，这里刻意不依赖 KWin 头文件。
// 符号只是在矩形内用 QPainter 绘制的几何图形，独立成模块是为了脱离合成器也能绘制。
// preview/glyph_preview.cpp 约一秒即可将按钮渲染到 PNG，无需构建、安装特效或重启合成器。
// 因此这段代码单独放在这里，方便迭代预览，无需等 buildPanel() 随特效安装后才能看到效果。
void drawLight(QPainter &painter, const QRectF &dot, Type type, bool active,
               bool maximized, bool showGlyph = true);

// Transparent sampling gutter includes the outer hover halo and its AA edge.
// 透明采样边距涵盖悬停光环外缘及其抗锯齿边缘。
inline constexpr qreal CooperativeLightPadding = 4;
QImage renderCooperativeLight(const QSizeF &size, qreal scale, Type type,
                             bool active, bool hovered, bool maximized, bool glyphs);

// Tone-matched or luminous hover halo color for the selected button.
// 指定按钮的悬停光环颜色，使用同色系或发光色。
QColor dotHoverRingColor(Type type, bool dark);

// Draw the smooth hover halo/ring around the hovered button.
// 在指针悬停的按钮周围绘制平滑光环。
void drawHoverRing(QPainter &painter, const QRectF &dot, Type type, bool dark);

} // namespace KOS
