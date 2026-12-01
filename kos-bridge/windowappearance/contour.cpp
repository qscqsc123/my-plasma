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
    // 指数为 2 时是圆，平滑度最大时映射为 4，属于常见的圆方形。Glass 对指数采用相同的约束。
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
// 用一段三次贝塞尔曲线近似四分之一圆时，控制点距离为 r * 4/3 * tan(pi/8)，即经典 kappa 系数乘以半径。
constexpr qreal CircleKappa = 0.5522847498307936;

// One corner, drawn from the end of the incoming straight edge to the start
// of the outgoing one. `corner` is the un-rounded corner point; `inDir`/
// `outDir` are the unit directions along the edges into and out of the corner
// (so the curve sits inside the rectangle).
// 从入边终点到出边起点绘制一个圆角。`corner` 为未倒圆的顶点，`inDir` 和 `outDir` 分别是沿边进入和离开角点的单位方向，使曲线落在矩形内。
void contourCorner(QPainterPath &path, const QPointF &corner, qreal radius,
                   qreal smoothness, const QPointF &inDir, const QPointF &outDir)
{
    if (radius <= 0.0) {
        // A square corner is the edge itself: no curve to add, the path just
        // passes through the corner point.
        // 直角无需添加曲线，路径直接经过顶点。
        path.lineTo(corner);
        return;
    }
    if (smoothness <= 0.0) {
        // The circular corner: one cubic with the classic kappa control
        // distance, which closely approximates the quarter arc.
        // 圆弧圆角由一段三次曲线绘成，使用经典 kappa 控制点距离来近似四分之一圆弧。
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
    // 用三次 Hermite 曲线段近似与 GPU 相同的超椭圆。每半段选取变化平稳的坐标作为参数，避开正弦和余弦参数化在端点处的导数奇异。当 n > 2 时，曲率在直边接合处趋于零。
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
    // 唯一的几何限制是短边两端的圆角不能重叠。它可防止很小或形似弹窗的窗口采用不合适的配置半径。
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
    // 从上边开始顺时针绘制。每条直边由前一个角发出的 lineTo 绘制，第一条由 moveTo 起笔。路径按手绘顺序恰好经过四条边和四个角。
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
    // 圆弧轮廓与角部对角线的交点距角点 r * (1 - 1/sqrt(2))。轴对齐内容矩形每边内缩该距离即可避开四条曲线。更平滑的圆角向外凸出，所需内缩量更小，因此圆弧值是保守上界。
    return radius * 0.2928932188134524;
}

} // namespace KOS::WindowAppearance
