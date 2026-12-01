#pragma once

#include <QPainterPath>
#include <QRectF>
#include <QSizeF>
#include <QVector4D>

namespace KOS::WindowAppearance
{

// The unified window contour: one geometry definition shared by everything
// that has to follow the same curve -- the stroke, the outer frame band, the
// shadow and (through the same radius numbers) KWin's own window rounding.
// Nothing else in this module derives corner geometry independently; the
// contour is decided here and nowhere else.
// 统一窗口轮廓为描边、外边框带、阴影及使用相同圆角半径的 KWin 原生圆角提供共同的几何定义。本模块只在这里计算圆角几何。

// The four corner radii a window ends up with, after clamping and after the
// state constraints have been applied. Continuous paths interpret these as
// tangent extents; cornerExtent() converts a requested visual radius. The
// order matches KWin::BorderRadius.
// 应用尺寸限制和状态约束后的四个窗口圆角半径。连续圆角路径将它们视为切点距离，由 cornerExtent() 从所需的视觉半径换算。顺序与 KWin::BorderRadius 一致。
struct CornerRadii
{
    qreal topLeft = 0.0;
    qreal topRight = 0.0;
    qreal bottomRight = 0.0;
    qreal bottomLeft = 0.0;

    bool isZero() const;
    QVector4D toVector() const;
};

// Largest radius a window of this size can carry: half the shorter edge.
// 此尺寸窗口允许的最大圆角半径为短边的一半。
qreal clampedRadius(const QSizeF &size, qreal radius);

// The superellipse exponent for a continuous amount in [0, 1]: 2 is the
// circle, higher values give zero curvature at the straight-edge joins. This mapping is shared
// by the contour paths (CPU) and the clip shader (GPU) so both draw the same
// curve; it is also the uniform the shader receives.
// 将 [0, 1] 内的连续圆角程度映射为超椭圆指数。指数为 2 时是圆，更大的指数使直边接合处曲率为零。CPU 的轮廓路径和 GPU 的裁剪着色器共享此映射，着色器通过 uniform 接收该指数，从而绘出同一条曲线。
qreal curveExponent(qreal smoothness);

// A continuous corner starts bending earlier, while keeping the same
// diagonal inset as an arc of the requested radius.
// 连续圆角更早开始弯曲，同时保持与所需半径的圆弧相同的对角线内缩量。
qreal cornerExtent(qreal radius, qreal smoothness);

// The contour path for one rectangle. `smoothness` is the continuous-corner
// amount in [0, 1]: 0 gives plain quarter arcs, higher values draw the
// corner as cubic segments of a superellipse quadrant. Whether this approximation or a
// richer one becomes the shipped curve is decided by the sample review; it
// must not be described as Apple's private curve either way.
// 生成矩形轮廓路径。`smoothness` 为 [0, 1] 内的连续圆角程度，0 表示标准四分之一圆弧，更大的值用三次曲线段绘制超椭圆的一个象限。采用当前近似还是更精细的近似由样例评审决定，两种情况均不可称为 Apple 的私有曲线。
QPainterPath contourPath(const QRectF &rect, const CornerRadii &radii,
                         qreal smoothness);

// The contour path with one radius for all four corners.
// 使用同一半径绘制四个角的轮廓路径。
QPainterPath contourPath(const QRectF &rect, qreal radius, qreal smoothness);

// The inset that keeps an axis-aligned rectangle fully inside the curve: how
// far from each edge the largest inscribed rectangle must stop. This is the
// number the content-protection modes hang off (protect mode pads by at least
// this much; compact mode knowingly goes without it). The circular-arc value
// is used as a conservative bound even for smoother corners, where the curve
// bulges outward and actually needs less.
// 让轴对齐矩形完全落在曲线内所需的内缩量，即最大内接矩形距各边至少留出的距离。内容保护模式至少按此值留出内边距，紧凑模式则有意省略。较平滑的圆角向外鼓出，所需内缩量更小，因此圆弧值仍可作为保守上界。
qreal safeCornerInset(qreal radius);

} // namespace KOS::WindowAppearance
