#include "buttonglyph.h"

#include <QPainter>
#include <QPainterPath>
#include <algorithm>

namespace KOS
{

QColor dotColor(Type type, bool active)
{
    if (!active) {
        return QColor(0x9a, 0x9a, 0x9e);
    }
    switch (type) {
    case Close: return QColor(0xff, 0x5f, 0x57);
    case Minimize: return QColor(0xfe, 0xbc, 0x2e);
    case Maximize: return QColor(0x28, 0xc8, 0x40);
    // Not a light, the sentinel the loops count to. Named rather than left to a
    // `default:` so that a fourth light is a warning here rather than a colour
    // nobody chose.
    // 这是循环计数用的哨兵值，本身不是按钮。显式列出它可以让新增第四个按钮时
    // 在这里收到编译警告，避免 `default:` 悄悄给它套用未经选择的颜色。
    case TypeCount: break;
    }
    return QColor(0x9a, 0x9a, 0x9e);
}

QColor dotBorderColor(Type type, bool active)
{
    if (!active) {
        return QColor(0x82, 0x82, 0x86);
    }
    switch (type) {
    case Close: return QColor(0xe0, 0x44, 0x3e);
    case Minimize: return QColor(0xde, 0xa1, 0x23);
    case Maximize: return QColor(0x1a, 0xab, 0x29);
    case TypeCount: break;
    }
    return QColor(0x82, 0x82, 0x86);
}

QImage renderCooperativeLight(const QSizeF &size, qreal scale, Type type,
                             bool active, bool hovered, bool maximized, bool glyphs)
{
    const QSizeF canvas = size + QSizeF(2*CooperativeLightPadding, 2*CooperativeLightPadding);
    const QSize pixels(std::max(1, qRound(canvas.width()*scale)),
                       std::max(1, qRound(canvas.height()*scale)));
    QImage image(pixels*4, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);
    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.scale(qreal(image.width())/canvas.width(), qreal(image.height())/canvas.height());
    const QRectF dot(QPointF(CooperativeLightPadding, CooperativeLightPadding), size);
    if (hovered) drawHoverRing(painter, dot, type, false);
    drawLight(painter, dot, type, active, maximized, glyphs);
    painter.end();
    return image.scaled(pixels, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}

void drawLight(QPainter &painter, const QRectF &dot, Type type, bool active,
               bool maximized, bool showGlyph)
{
    // The dot is square and is the button size, so its width is the one length
    // every proportion below is taken against.
    // 按钮圆点的外接矩形为正方形，其宽度就是按钮尺寸，下方的比例均以此为基准。
    const qreal size = dot.width();

    painter.setPen(QPen(dotBorderColor(type, active), 0.75));
    painter.setBrush(dotColor(type, active));
    painter.drawEllipse(dot);

    if (!showGlyph) {
        return;
    }

    // The two maximize states use different box sizes so their triangular
    // arrows have the same visible leg length, about 5.4 px in a 14 px dot.
    // The restore pair needs most of the disc to do that without its
    // inward-pointing arrows touching in the middle. Both boxes are smaller
    // than the disc by more than the other two marks are, which is what keeps
    // the pair reading as one mark rather than as two corners of the button.
    //
    // The restore box is what holds the leg length equal now that its arm is
    // larger: leg = arm * box, so a closer pair has to sit in a smaller box to
    // stay the same size. 0.72 * 0.54 = 0.48 * 0.81.
    //
    // The X and the bar take the default box. The X's is the one with a floor
    // under it -- its arms run corner to corner, so the four openings between
    // them survive only while the box stays wide enough for the stroke, and a
    // heavier pen pushes that floor up. At the weight below this is that floor.
    //
    // 最大化图标的两种状态使用尺寸不同的外接框，让三角箭头的可见直角边等长，
    // 在直径 14 px 的圆点中约为 5.4 px。还原状态的两个内向箭头需要占用圆面的大部分，
    // 才能在保持边长的同时避免在中心接触。两种外接框相对圆面都比另外两个符号
    // 缩得更多，让这对箭头看起来是一个符号，而不是按钮的两个角。
    //
    // 通过调整还原图形的外接框，即使 `arm` 的比例增大，也能保持实际边长一致。
    // 边长等于相对长度乘以外接框边长，所以更靠近的一对需要放进更小的框内，
    // 即 0.72 * 0.54 = 0.48 * 0.81。
    //
    // 叉号和横线使用默认外接框。叉号的笔画连接对角，外接框必须足够宽，
    // 才能保留笔画之间的四个空隙。笔画越粗，所需的最小宽度越大。
    // 按下面设置的线宽，这里采用的正是该下限。
    qreal inset = size * 0.28;
    if (type == Maximize) {
        inset = size * (maximized ? 0.095 : 0.23);
    }
    const QRectF glyph = dot.adjusted(inset, inset, -inset, -inset);

    // One weight for the X and the bar. The wedges do not consult it at all --
    // they are filled paths, not strokes -- so this is the whole of what the
    // pen decides. The two marks it does draw are both a single stroke, and at
    // one width they read as one weight: the bar is the shorter of the two, not
    // the lighter one.
    //
    // Black ink, and the alpha is the whole of the softening: the marks are
    // drawn over a saturated light rather than over a surface, so one at full
    // strength reads as a hole punched in the dot. White was tried here and
    // measured worse on every one of the three -- 2.0, 1.4 and 1.8 against the
    // red, yellow and green where these are 4.0, 5.3 and 6.4 -- and the yellow
    // light is the reason it cannot be rescued by tuning: white on #febc2e is
    // 1.7 even at full opacity, because the dot is as light as the mark.
    //
    // 叉号和横线使用同一线宽。三角箭头采用填充路径，完全不受线宽影响。
    // 两种线形符号都用相同宽度的单线笔画，视觉粗细一致，横线只是更短。
    //
    // 符号使用黑色，仅通过 Alpha 降低视觉强度。它们叠在饱和的彩色圆点上，
    // 完全不透明时会像在圆点上挖了个洞。白色在三种底色上的实测对比度都更低，
    // 红、黄、绿依次为 2.0、1.4、1.8，当前方案则为 4.0、5.3、6.4。
    // 黄色圆点底色与白色符号的明度相近，即使让白色完全不透明，在 #febc2e 上的
    // 对比度也只有 1.7，因此单靠调整透明度无法弥补。
    QPen pen(QColor(0, 0, 0, 0xA0));
    pen.setWidthF(size * 0.16);
    pen.setCapStyle(Qt::RoundCap);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);

    switch (type) {
    case Close:
        painter.drawLine(glyph.topLeft(), glyph.bottomRight());
        painter.drawLine(glyph.topRight(), glyph.bottomLeft());
        break;
    case Minimize:
        painter.drawLine(QPointF(glyph.left(), glyph.center().y()),
                          QPointF(glyph.right(), glyph.center().y()));
        break;
    case Maximize: {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(0, 0, 0, 0xC0));

        // The arm is a fraction of the glyph box, and the two states cannot
        // share one. Each wedge is a right triangle whose legs run along two
        // edges of the box: outward (not maximized) the right angle sits on
        // the corner and the wedge fills it, inward (maximized) the right
        // angle sits `arm` in from the corner and the wedge fills the part
        // nearer the centre instead.
        //
        // That puts the two states on opposite sides of the same inequality,
        // and only one of them stays disjoint across the whole range. Let
        // `side` be the box and take the diagonal x + y. Outward, the wedges
        // are x + y <= arm and x + y >= 2 * side - arm: they never meet, for
        // any arm at all. Inward they are x + y >= arm and x + y <=
        // 2 * side - arm, which meet the moment the arm passes the box's
        // centre -- and at the 0.72 the two states used to share, both
        // wedges covered the middle, overlapped by half their own ink, and
        // rendered as one solid mass with no readable shape. 0.48 leaves the
        // pair a gap of half a pixel at the shipped 14 px dot, which is as
        // close as they can come: at 0.50 the two tips meet and the pair reads
        // as one mark again, which is the bug this replaced.
        //
        // `arm` 是三角直角边的长度，取外接框边长的一定比例，两种状态使用不同的比例。
        // 每个箭头是一个直角三角形，两条直角边沿外接框的两条边延伸。箭头朝外时
        // （未最大化），直角顶点就在外接框的角上，三角形填满该角。箭头朝内时
        // （已最大化），直角顶点从外接框角点向内偏移 `arm`，三角形填充靠近中心的一侧。
        //
        // 两种状态对应同一不等式的两侧，只有一种在整个取值范围内都能保持两个箭头分离。
        // 设 `side` 为外接框边长，沿对角线考察 x + y。朝外的两个三角形分别满足
        // x + y <= arm 和 x + y >= 2 * side - arm，无论 `arm` 取何值都不会相交。
        // 朝内的两个三角形分别满足 x + y >= arm 和 x + y <= 2 * side - arm，
        // 直角边长度一旦超过外接框中心的位置，两者就会相交。旧版共用 0.72 时，
        // 两个三角形都盖住中心，重叠了约一半填充面积，连成难以辨认的一整块。
        // 在默认 14 px 的圆点中，0.48 让两箭头相隔半个像素，已接近可用的最小间距。
        // 到 0.50 时两个尖端就会接触，再次连成一个符号，这正是这次调整修复的问题。
        const qreal armX = glyph.width() * (maximized ? 0.48 : 0.72);
        const qreal armY = glyph.height() * (maximized ? 0.46 : 0.72);

        // Two wedges on the diagonal, and the two states are the two halves
        // of the same pair of squares: not maximized they fill the outer
        // corners and point out of the button, maximized they point at each
        // other instead. Which one is drawn is decided by what clicking the
        // dot would do, so the mark is the same statement the button makes
        // -- an "expand" arrow left on a window that is already maximized
        // would be pointing at a state the window is in.
        // 两个箭头沿对角线排列，两种状态分别取同一对正方形的两半。
        // 未最大化时，箭头填充外侧角并指向按钮外侧。已最大化时，两个箭头相向。
        // 图形根据点击按钮将执行的操作决定。如果已最大化的窗口仍显示“展开”箭头，
        // 它指向的就是窗口已经处于的状态。
        QPainterPath tl;
        QPainterPath br;
        if (maximized) {
            tl.moveTo(glyph.left() + armX, glyph.top());
            tl.lineTo(glyph.left(), glyph.top() + armY);
            tl.lineTo(glyph.left() + armX, glyph.top() + armY);

            br.moveTo(glyph.right() - armX, glyph.bottom());
            br.lineTo(glyph.right(), glyph.bottom() - armY);
            br.lineTo(glyph.right() - armX, glyph.bottom() - armY);
        } else {
            tl.moveTo(glyph.topLeft());
            tl.lineTo(glyph.left() + armX, glyph.top());
            tl.lineTo(glyph.left(), glyph.top() + armY);

            br.moveTo(glyph.bottomRight());
            br.lineTo(glyph.right() - armX, glyph.bottom());
            br.lineTo(glyph.right(), glyph.bottom() - armY);
        }
        tl.closeSubpath();
        br.closeSubpath();

        painter.drawPath(tl);
        painter.drawPath(br);
        break;
    }
    default:
        break;
    }
}

QColor dotHoverRingColor(Type type, bool dark)
{
    if (dark) {
        return QColor(255, 255, 255, 0x70);
    }
    switch (type) {
    case Close: return QColor(0xe0, 0x44, 0x3e, 0x90);
    case Minimize: return QColor(0xde, 0xa1, 0x23, 0xa0);
    case Maximize: return QColor(0x1a, 0xab, 0x29, 0x90);
    case TypeCount: break;
    }
    return QColor(0, 0, 0, 0x44);
}

void drawHoverRing(QPainter &painter, const QRectF &dot, Type type, bool dark)
{
    // A delicate, smooth focus halo hugging the light (gap 1.5px, width 1.2px)
    // with subpixel anti-aliasing feathering.
    // 沿按钮画一圈平滑的细光晕（间距 1.5 px，宽度 1.2 px），
    // 边缘使用亚像素抗锯齿羽化。
    constexpr qreal gap = 1.5;
    const QRectF ringRect = dot.adjusted(-gap, -gap, gap, gap);

    const QColor base = dotHoverRingColor(type, dark);

    // Core ring (1.2px)
    // 主光环（1.2 px）
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(base, 1.2));
    painter.drawEllipse(ringRect);

    // Soft outer feathering pass for silky subpixel transition
    // 绘制柔和的外侧羽化边缘，使亚像素过渡平滑。
    const QColor feather(base.red(), base.green(), base.blue(), base.alpha() / 3);
    painter.setPen(QPen(feather, 0.6));
    painter.drawEllipse(ringRect.adjusted(-0.35, -0.35, 0.35, 0.35));
    painter.drawEllipse(ringRect.adjusted(0.35, 0.35, -0.35, -0.35));
}

} // namespace KOS
