// Offline preview of the window-button panel.
// 窗口按钮面板的离线预览。
//
// The panel is pure QPainter geometry over a rectangle, so it can be rendered
// without a compositor, without the effect, and without touching a running
// KWin. That is the whole point: the alternative loop is build -> install to
// /usr -> restart KWin, and a KWin restart takes every Wayland client with it.
// Hot-loading a replaced plugin .so is not a way out either -- it is the
// operation that has crashed KWin before, which is why kosctl's
// kosctl leaves effect loading to the next compositor/session start.
// 面板仅用 QPainter 在矩形内绘制几何图形，因此无需合成器或特效，也不必触碰
// 已在运行的 KWin。否则每次都得编译、安装到 /usr 再重启 KWin，而重启会断开
// 所有 Wayland 客户端。热加载替换后的插件 .so 曾导致 KWin 崩溃，所以 kosctl
// 把特效加载留到下次启动合成器或会话时。
//
//   cmake -S kwin/kos-bridge -B build -DKOS_BRIDGE_BUILD_PREVIEW=ON
//   cmake --build build --target glyph_preview
//   QT_QPA_PLATFORM=offscreen build/glyph_preview panel.png
//
// What it draws, top to bottom:
// 从上到下绘制以下内容：
//
//   row 1-2  the whole panel at 1:1, both maximize states, light and dark --
//            what the panel actually looks like on screen, at its actual size
//   row 3-4  the green light alone, at every button size the configuration
//            accepts, magnified to a common on-screen size so the two marks can
//            be compared shape for shape rather than by area
//   第 1–2 行：按 1:1 比例绘制完整面板，覆盖两种最大化状态及浅色和深色主题，
//              展示面板在屏幕上的实际尺寸和外观。
//   第 3–4 行：为配置支持的每种按钮尺寸单独绘制绿灯，放大到相同的屏幕尺寸，
//              便于直接比较两种标记的形状。
//
// The magnification is what makes this worth running: at the shipped 14 px the
// green light is 14 px across and the mark inside it is 8 or 13 px, which is
// not a thing anyone can judge from a screenshot.
// 放大有助于看清细节。默认的绿灯直径只有 14 px，内部标记只有 8 或 13 px，
// 单看原始截图很难判断。

#include "../windowbuttons/buttonglyph.h"
#include "../windowbuttons/panelgeometry.h"

#include <QGuiApplication>
#include <QImage>
#include <QPainter>
#include <QString>

#include <array>
#include <cstdio>

using namespace KOS;

namespace
{

// Matches ButtonRenderer's own supersampling, so what is rendered here is
// rasterised exactly the way the effect rasterises it.
// 采用与 ButtonRenderer 相同的超采样方式，使这里的光栅化结果与特效一致。
constexpr int Supersample = 4;

// The panel as the effect draws it: an opaque rounded chip, with the three
// lights on it. The hover ring and the adjust ring are deliberately absent --
// they are affordances of a panel that has a pointer on it, and this one does
// not.
// 按特效的方式绘制面板：不透明的圆角底板上有三个灯。悬停环和调整环只在指针位于
// 面板上时出现，因此此处省略。
QImage buildPanel(const PanelGeometry &geometry, bool maximized, bool dark)
{
    const QSizeF panel =
        panelRectUnclipped(geometry, QSizeF(100000, 100000)).size();
    QImage image(qRound(panel.width() * Supersample),
                 qRound(panel.height() * Supersample),
                 QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.scale(Supersample, Supersample);

    painter.setPen(Qt::NoPen);
    painter.setBrush(dark ? QColor(28, 28, 32) : QColor(242, 242, 245));
    painter.drawPath(panelBackgroundPath(QRectF(QPointF(0, 0), panel), geometry));

    for (int i = 0; i < TypeCount; ++i) {
        // The order the panel is laid out in, which ButtonRenderer::typeAt owns.
        // Repeated here rather than shared because the preview must be able to
        // show a panel whose order is being reconsidered, and a preview that
        // reads the order out of the thing it is previewing cannot do that.
        // 面板的按钮顺序由 ButtonRenderer::typeAt 定义。预览在此单独定义顺序，
        // 以便在决定是否调整顺序时，能先预览与实际实现不同的排列。
        constexpr Type Order[TypeCount] = {Minimize, Maximize, Close};
        drawLight(painter, dotRect(panel, geometry, i), Order[i], true,
                  maximized);
    }

    painter.end();
    return image;
}

} // namespace

int main(int argc, char **argv)
{
    QGuiApplication app(argc, argv);
    const QString path = argc > 1 ? QString::fromLocal8Bit(argv[1])
                                  : QStringLiteral("panel.png");

    // Everything the configuration accepts, so the marks are checked at the
    // sizes a user can actually drag the panel to rather than only at the
    // shipped default.
    // 覆盖配置允许的所有尺寸，以验证用户拖动调整面板后可能得到的标记尺寸。
    constexpr std::array<qreal, 6> Sizes{6.0, 10.0, 14.0, 20.0, 28.0, 40.0};
    constexpr qreal Cell = 118.0;      // on-screen box for one magnified light / 单个放大按钮灯占用的屏幕方格。
    constexpr qreal RowH = Cell + 30.0;

    PanelGeometry geometry;
    const QSizeF defaultPanel =
        panelRectUnclipped(geometry, QSizeF(100000, 100000)).size();

    const qreal stripW = Cell * qreal(Sizes.size()) + 20.0;
    const qreal headerH = defaultPanel.height() * 2.0 + 90.0;

    QImage sheet(int(std::max(stripW, defaultPanel.width() * 2 + 60) + 40),
                 int(headerH + RowH * 2 + 30), QImage::Format_RGB32);
    sheet.fill(QColor(58, 62, 70));

    QPainter p(&sheet);
    p.setRenderHint(QPainter::Antialiasing, true);
    p.setRenderHint(QPainter::SmoothPixmapTransform, true);
    QFont font = p.font();
    font.setPixelSize(12);
    p.setFont(font);

    // --- the panel at its actual size -------------------------------------
    // 按实际尺寸绘制面板。
    p.setPen(QColor(210, 215, 225));
    p.drawText(QPointF(20, 22),
               QStringLiteral("the panel at 1:1 — left: maximized=false "
                              "(expand)   right: maximized=true (restore)"));
    qreal y = 34.0;
    for (bool dark : {false, true}) {
        const QImage left = buildPanel(geometry, false, dark);
        const QImage right = buildPanel(geometry, true, dark);
        p.drawImage(QRectF(20, y, defaultPanel.width(), defaultPanel.height()),
                    left);
        p.drawImage(QRectF(20 + defaultPanel.width() + 16, y,
                           defaultPanel.width(), defaultPanel.height()),
                    right);
        y += defaultPanel.height() + 12;
    }

    // --- the green light across the range of button sizes -----------------
    // 绘制不同按钮尺寸下的绿灯。
    y += 24.0;
    p.setPen(QColor(210, 215, 225));
    p.drawText(QPointF(20, y - 8),
               QStringLiteral("the green light, magnified — top: maximized="
                              "false   bottom: maximized=true"));
    y += 4.0;

    for (bool maximized : {false, true}) {
        for (std::size_t i = 0; i < Sizes.size(); ++i) {
            PanelGeometry sized;
            sized.buttonSize = Sizes[i];
            const QImage panel = buildPanel(sized, maximized, false);
            const QRectF dot = dotRect(
                panelRectUnclipped(sized, QSizeF(100000, 100000)).size(), sized,
                0);
            // A common on-screen size per cell, so the two marks are compared
            // shape for shape rather than by area -- which is exactly the
            // comparison that is impossible at 1:1. drawImage scales the source
            // rect into the cell, so the magnification is implicit in the two
            // rectangles and there is no factor to name.
            // 每个单元格使用相同的屏幕尺寸，从而能直接比较两种标记的形状，
            // 这是 1:1 绘制时无法做到的。drawImage 将源矩形缩放到单元格，
            // 因此两个矩形已决定放大倍数，无需另设变量。
            const QRectF cell(20 + Cell * qreal(i), y, Cell, Cell);
            p.drawImage(cell, panel,
                        QRectF(dot.x() * Supersample, dot.y() * Supersample,
                               dot.width() * Supersample,
                               dot.height() * Supersample));
            p.setPen(QColor(150, 156, 168));
            p.drawText(QPointF(cell.left(), cell.bottom() + 14),
                       QString::number(int(Sizes[i])) + QStringLiteral("px"));
        }
        y += RowH;
    }

    p.end();
    sheet.save(path);
    std::printf("wrote %s\n", qPrintable(path));
    return 0;
}
