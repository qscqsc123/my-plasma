#pragma once

namespace KOS::WindowAppearance
{
// QVector4D in KWin's TL/TR/BR/BL order. Zero is intentional in continuous
// mode: a single final compositor mask owns the complete window contour.
// QVector4D 使用 KWin 的左上、右上、右下、左下顺序。连续圆角模式有意使用零值，由合成器最后应用的单一蒙版处理完整窗口轮廓。
inline constexpr char WindowRadiiProperty[] = "_kos_window_appearance_native_radii";
inline constexpr char VisualRadiiProperty[] = "_kos_window_appearance_visual_radii";
inline constexpr char CurveExponentProperty[] = "_kos_window_appearance_curve_exponent";
}
