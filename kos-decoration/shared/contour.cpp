#include "contour.h"

#include <QVector4D>

#include <algorithm>
#include <cmath>
#include <utility>

namespace KOS::WindowAppearance
{

qreal curveExponent(qreal smoothness)
{
    // 2 is the circle; the mapping gives 4 at full smoothness, the usual
    // squircle territory. Glass clamps the exponent the same way.
    // 指数为 2 时是圆。平滑度最大时映射为 4，属于典型的圆角方形。
    // Glass 以同样的方式限制指数范围。
    const qreal clamped = std::min(std::max(smoothness, 0.0), 1.0);
    return 2.0 + 2.0 * clamped;
}

qreal cornerExtent(qreal radius, qreal smoothness)
{
    return radius * (1.0 - std::sqrt(0.5))
        / (1.0 - std::pow(0.5, 1.0 / curveExponent(smoothness)));
}

namespace
{

// Control-point distance of a quarter-circle approximated by one cubic
// Bézier: r * 4/3 * tan(pi/8), the classic kappa.
// 用一段三次贝塞尔曲线逼近四分之一圆弧时，端点到控制点的距离为
// r * 4/3 * tan(pi/8)，也就是将半径乘以经典的 kappa 系数。
constexpr qreal CircleKappa = 0.5522847498307936;

// One corner, drawn from the end of the incoming straight edge to the start
// of the outgoing one. `corner` is the un-rounded corner point; `inDir`/
// `outDir` are the unit directions along the edges into and out of the corner
// (so the curve sits inside the rectangle).
// 从入边的终点到出边的起点绘制一个圆角。`corner` 是倒圆前的角点，
// `inDir` 和 `outDir` 是沿直边进入和离开该角的单位方向向量，
// 因而曲线位于矩形内部。
void contourCorner(QPainterPath &path, const QPointF &corner, qreal radius,
                   qreal smoothness, const QPointF &inDir, const QPointF &outDir)
{
    if (radius <= 0.0) {
        // A square corner is the edge itself: no curve to add, the path just
        // passes through the corner point.
        // 直角处直接沿直边经过角点，无需添加曲线。
        path.lineTo(corner);
        return;
    }
    if (smoothness <= 0.0) {
        // The circular corner: one cubic with the classic kappa control
        // distance, which closely approximates the quarter arc.
        // 圆弧角使用一段三次贝塞尔曲线，按经典 kappa 系数设置控制点距离，
        // 以逼近四分之一圆弧。
        const QPointF start = corner - inDir * radius;
        const QPointF end = corner + outDir * radius;
        path.lineTo(start);
        path.cubicTo(start + inDir * (radius * CircleKappa),
                     end - outDir * (radius * CircleKappa), end);
        return;
    }

    // Cubic Hermite segments of the same superellipse used by the GPU.
    // Parameterize each half by its well-behaved coordinate, avoiding the
    // singular derivatives of the sin/cos parameterization at the endpoints.
    // For n > 2 curvature tends to zero at the straight-edge joins.
    // 将 GPU 所用的同一条超椭圆曲线表示为分段三次埃尔米特曲线。
    // 每一半都选用导数表现良好的坐标作为参数，避免正弦和余弦参数化在端点处
    // 产生奇异导数。当 n > 2 时，曲率在与直边的接合处趋于零。
    const QPointF origin = corner - inDir * radius + outDir * radius;
    const qreal n = curveExponent(smoothness);
    path.lineTo(corner - inDir * radius);
    const qreal diagonal = std::pow(0.5, 1.0 / n);
    constexpr int segments = 8;
    const qreal step = diagonal / segments;
    for (int half = 0; half < 2; ++half) {
        auto pointAndTangent = [&](qreal t) {
            const qreal a = half == 0 ? t : diagonal - t;
            const qreal b = std::pow(std::max(0.0, 1.0 - std::pow(a, n)), 1.0 / n);
            const qreal slope = std::pow(a / b, n - 1.0);
            const qreal x = half == 0 ? a : b;
            const qreal y = half == 0 ? b : a;
            return std::pair{origin + radius * (inDir * x - outDir * y),
                radius * (half == 0 ? inDir + outDir * slope : inDir * slope + outDir)};
        };
        for (int k = 0; k < segments; ++k) {
            const auto [p0, tangent0] = pointAndTangent(k * step);
            const auto [p1, tangent1] = pointAndTangent((k + 1) * step);
            path.cubicTo(p0 + tangent0 * (step / 3.0),
                         p1 - tangent1 * (step / 3.0), p1);
        }
    }
}

} // namespace

bool CornerRadii::isZero() const
{
    return topLeft <= 0.0 && topRight <= 0.0 && bottomRight <= 0.0
        && bottomLeft <= 0.0;
}

QVector4D CornerRadii::toVector() const
{
    return QVector4D(topLeft, topRight, bottomRight, bottomLeft);
}

qreal clampedRadius(const QSizeF &size, qreal radius)
{
    if (radius <= 0.0 || size.isEmpty()) {
        return 0.0;
    }
    // Two corners meeting on the shorter edge must not overlap; that is the
    // only geometric limit there is. Covers the very small windows (and the
    // popup-shaped ones) where the configured radius would be nonsense.
    // 唯一的几何限制是短边两端的圆角不能重叠。这也适用于尺寸很小的窗口和
    // 外形类似弹出窗口的窗口，因为配置的半径在这些窗口上可能过大。
    return std::min(radius, std::min(size.width(), size.height()) / 2.0);
}

QPainterPath contourPath(const QRectF &rect, const CornerRadii &radii,
                         qreal smoothness)
{
    QPainterPath path;
    if (rect.isEmpty()) {
        return path;
    }

    // Clockwise from the top edge. Every straight edge is a lineTo issued by
    // the corner before it (or by the moveTo for the first one), so the path
    // is exactly four edges and four corners in the order a pen would draw
    // them.
    // 从顶边开始顺时针绘制。每条直边在处理前一个角时通过 lineTo 写入，
    // 第一条边的起点则由 moveTo 设置。路径按画笔行进顺序包含四条边和四个角。
    path.moveTo(rect.left() + radii.topLeft, rect.top());
    contourCorner(path, rect.topRight(), radii.topRight, smoothness,
                QPointF(1, 0), QPointF(0, 1));
    contourCorner(path, rect.bottomRight(), radii.bottomRight, smoothness,
                QPointF(0, 1), QPointF(-1, 0));
    contourCorner(path, rect.bottomLeft(), radii.bottomLeft, smoothness,
                QPointF(-1, 0), QPointF(0, -1));
    contourCorner(path, rect.topLeft(), radii.topLeft, smoothness,
                QPointF(0, -1), QPointF(1, 0));
    path.closeSubpath();
    return path;
}

QPainterPath contourPath(const QRectF &rect, qreal radius, qreal smoothness)
{
    CornerRadii radii;
    radii.topLeft = radius;
    radii.topRight = radius;
    radii.bottomRight = radius;
    radii.bottomLeft = radius;
    return contourPath(rect, radii, smoothness);
}

qreal safeCornerInset(qreal radius)
{
    if (radius <= 0.0) {
        return 0.0;
    }
    // For a circular corner the contour on the corner diagonal sits
    // r * (1 - 1/sqrt(2)) from the corner point, so an axis-aligned content
    // rectangle inset by that much on every side stays clear of all four
    // curves. Smoother corners bulge outward and need less, so the circular
    // value is the safe bound to promise.
    // 圆弧角在角平分线上的轮廓点距角点 r * (1 - 1/sqrt(2))。
    // 与坐标轴平行的内容矩形在四边各内缩这段距离，即可避开四条圆角曲线。
    // 更平滑的圆角向外鼓出，所需内缩量更小，因此圆弧的内缩量可作为保守值。
    return radius * 0.2928932188134524;
}

} // namespace KOS::WindowAppearance
