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
// 统一的窗口轮廓。描边、外框带、阴影以及 KWin 自身的窗口圆角都遵循同一曲线，
// 其中 KWin 使用同一组半径。本模块只在这里确定轮廓，其他部分不单独推导圆角几何。

// The four corner radii a window ends up with, after clamping and after the
// state constraints have been applied. Continuous paths interpret these as
// tangent extents; cornerExtent() converts a requested visual radius. The
// order matches KWin::BorderRadius.
// 窗口半径经过范围限制和状态约束后得到的四个圆角半径。连续圆角路径将这些值
// 解释为沿边从角点到切点的距离，cornerExtent() 将请求的视觉半径转换为该距离。
// 顺序与 KWin::BorderRadius 一致。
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
// 该尺寸的窗口所能容纳的最大圆角半径为短边长度的一半。
qreal clampedRadius(const QSizeF &size, qreal radius);

// The superellipse exponent for a continuous amount in [0, 1]: 2 is the
// circle, higher values give zero curvature at the straight-edge joins. This mapping is shared
// by the contour paths (CPU) and the clip shader (GPU) so both draw the same
// curve; it is also the uniform the shader receives.
// 将 [0, 1] 范围的连续圆角平滑度映射为超椭圆指数。指数为 2 时是圆，
// 更高的指数使曲线与直边的接合处曲率为零。CPU 轮廓路径与 GPU 裁剪着色器
// 共用此映射以绘制相同的曲线，映射结果也作为 uniform 传给着色器。
qreal curveExponent(qreal smoothness);

// A continuous corner starts bending earlier, while keeping the same
// diagonal inset as an arc of the requested radius.
// 连续圆角更早开始弯曲，同时保持与所请求半径的圆弧相同的对角线内缩距离。
qreal cornerExtent(qreal radius, qreal smoothness);

// The contour path for one rectangle. `smoothness` is the continuous-corner
// amount in [0, 1]: 0 gives plain quarter arcs, higher values draw the
// corner as cubic segments of a superellipse quadrant. Whether this approximation or a
// richer one becomes the shipped curve is decided by the sample review; it
// must not be described as Apple's private curve either way.
// 单个矩形的轮廓路径。`smoothness` 表示 [0, 1] 范围的连续圆角平滑度，
// 0 对应普通四分之一圆弧，更高的值用分段三次曲线绘制超椭圆的一个象限。
// 发布时采用这一近似还是更精细的近似，由样例评审决定。无论采用哪一种，
// 都不得将其描述为 Apple 的私有曲线。
QPainterPath contourPath(const QRectF &rect, const CornerRadii &radii,
                         qreal smoothness);

// The contour path with one radius for all four corners.
// 四个角使用同一半径时的轮廓路径。
QPainterPath contourPath(const QRectF &rect, qreal radius, qreal smoothness);

// The inset that keeps an axis-aligned rectangle fully inside the curve: how
// far from each edge the largest inscribed rectangle must stop. This is the
// number the content-protection modes hang off (protect mode pads by at least
// this much; compact mode knowingly goes without it). The circular-arc value
// is used as a conservative bound even for smoother corners, where the curve
// bulges outward and actually needs less.
// 此内缩量可让与坐标轴平行的矩形完全位于轮廓内，即最大内接矩形的各边
// 到原矩形对应边的距离。内容保护模式以此为依据。保护模式至少预留这段距离，
// 紧凑模式有意省去这份留白。较平滑的圆角会向外鼓出，实际所需内缩更少，
// 因此即便在这种情况下也用圆弧值作为保守界限。
qreal safeCornerInset(qreal radius);

} // namespace KOS::WindowAppearance
