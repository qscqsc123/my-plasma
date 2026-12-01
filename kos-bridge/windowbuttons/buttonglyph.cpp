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
    // 这是循环计数的哨兵值，不代表按钮。显式列出它而非交给 `default:`，
    // 可让第四个信号灯按钮在新增时触发警告，避免悄悄采用未指定的颜色。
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
    // 圆点的外接矩形是正方形，与按钮同尺寸。下文的所有比例都以其宽度为基准。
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
    // 两种最大化状态使用不同的图形框尺寸，使三角箭头的可见直角边等长，在 14 px 圆点内约为 5.4 px。
    // 恢复图形须占用圆面的大部分空间，才能保持该长度并避免向内的箭头在中间相碰。
    // 两个框比圆面缩进去的幅度都大于另外两个符号，因此两支箭头看起来像同一个符号，而不像按钮上的两个角。
    // 直角边长度等于臂长比例乘以框宽。较靠近的一对要等长，较大的臂长比例必须配较小的框，
    // 即 0.72 * 0.54 = 0.48 * 0.81。
    // X 和横杠使用默认框。X 的笔画连接对角，框须足够宽才能留下四个开口。笔画越粗，最小宽度越大。
    // 当前框宽正好是下方笔画粗细所允许的下限。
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
    // X 和横杠使用相同笔宽。三角箭头通过路径填充，笔宽只影响前两个符号。它们的笔画宽度相同，
    // 视觉粗细一致，横杠只是较短。符号用黑色绘制，完全靠 alpha 柔化。
    // 在高饱和度的圆点上，全不透明的符号像在圆点里打了个洞。对白色的测试中，
    // 红、黄、绿上的对比度分别为 2.0、1.4、1.8，低于当前的 4.0、5.3、6.4。
    // 黄色圆点 #febc2e 本身就很亮，白色在其上即使完全不透明也只有 1.7，无法靠调 alpha 弥补。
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
        // `arm` 是图形框边长的一定比例，两种状态所用比例不同。每个箭头都是直角三角形，
        // 两条直角边沿图形框的两个边方向。未最大化时，直角在框角，三角形填在外角并向外指。
        // 最大化时，直角从框角内移 `arm`，三角形填在更靠中心的一侧并向内指。
        // 设 `side` 为框边长，沿对角线考察 x + y。外向三角形的范围是 x + y <= arm 和
        // x + y >= 2 * side - arm，任何臂长下都互不相交。内向时则是 x + y >= arm 和
        // x + y <= 2 * side - arm，臂长一越过框中心就会相交。原先共用 0.72 时，
        // 两个三角形都盖住中间，各有一半色块重叠，连成无法辨形的实块。现用 0.48，
        // 在默认 14 px 圆点中留出半个像素的间隙，已经是可用的最近距离。到 0.50 时两尖端相接，
        // 又会看成一个符号，正是这里修复的问题。
        const qreal armX = glyph.width() * (maximized ? 0.48 : 0.72);
        const qreal armY = glyph.height() * (maximized ? 0.46 : 0.72);

        // Two wedges on the diagonal, and the two states are the two halves
        // of the same pair of squares: not maximized they fill the outer
        // corners and point out of the button, maximized they point at each
        // other instead. Which one is drawn is decided by what clicking the
        // dot would do, so the mark is the same statement the button makes
        // -- an "expand" arrow left on a window that is already maximized
        // would be pointing at a state the window is in.
        // 两个三角形沿对角线放置，两种状态各取同一对正方形的不同半边。
        // 未最大化时填在外角，箭头朝按钮外指。最大化时两箭头相向。
        // 图形表达点击圆点将执行的操作，已最大化的窗口若仍显示“展开”箭头，就会指向当前状态。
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
    // 紧贴信号灯按钮的细柔焦点光环，间隙 1.5 px、宽度 1.2 px，使用亚像素抗锯齿羽化。
    constexpr qreal gap = 1.5;
    const QRectF ringRect = dot.adjusted(-gap, -gap, gap, gap);

    const QColor base = dotHoverRingColor(type, dark);

    // Core ring (1.2px)
    // 光环主体（1.2 px）。
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(base, 1.2));
    painter.drawEllipse(ringRect);

    // Soft outer feathering pass for silky subpixel transition
    // 渲染柔和的外缘羽化，使亚像素过渡平滑。
    const QColor feather(base.red(), base.green(), base.blue(), base.alpha() / 3);
    painter.setPen(QPen(feather, 0.6));
    painter.drawEllipse(ringRect.adjusted(-0.35, -0.35, 0.35, 0.35));
    painter.drawEllipse(ringRect.adjusted(0.35, 0.35, -0.35, -0.35));
}

} // namespace KOS
