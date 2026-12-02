#include "accessibilitylayout.h"

#include <algorithm>
#include <cmath>

namespace KOS
{

std::optional<AccessibleControl> accessibleControlNamed(QStringView name)
{
    // Exact accessible names only: "Close tab" is not "Close". | 只匹配完整的无障碍名称：「关闭标签页」不是「关闭」。
    const QString key = name.trimmed().toString().toCaseFolded();
    if (key == QStringLiteral("minimize") || key == QStringLiteral("minimise") || key == QStringLiteral("minimize window")
        || key == QStringLiteral("最小化") || key == QStringLiteral("最小化窗口"))
        return AccessibleControl::Minimize;
    if (key == QStringLiteral("maximize") || key == QStringLiteral("maximise") || key == QStringLiteral("restore")
        || key == QStringLiteral("maximize window") || key == QStringLiteral("restore down")
        || key == QStringLiteral("最大化") || key == QStringLiteral("最大化窗口") || key == QStringLiteral("还原"))
        return AccessibleControl::Maximize;
    if (key == QStringLiteral("close") || key == QStringLiteral("close window") || key == QStringLiteral("关闭")
        || key == QStringLiteral("关闭窗口"))
        return AccessibleControl::Close;
    return std::nullopt;
}

std::optional<PanelGeometry> fitAccessibleTitlebar(const AccessibleTitlebar &layout,
    const PanelGeometry &base, const QRectF &clientInFrame, const QSizeF &frameSize, qreal outputScale)
{
    const auto valid = [](const QRectF &r) {
        return r.isValid() && std::isfinite(r.left()) && std::isfinite(r.top())
            && std::isfinite(r.right()) && std::isfinite(r.bottom());
    };
    const auto slack = [](const QRectF &r) { return r.adjusted(-0.01, -0.01, 0.01, 0.01); };
    const QRectF bounds(QPointF(), frameSize);
    // Accept only a coordinate system confirmed by both window dimensions. | 仅接受宽、高都能与窗口互相验证的坐标系。
    if (!valid(layout.frame) || !valid(layout.titlebar) || !valid(clientInFrame) || !valid(bounds)
        || !slack(bounds).contains(clientInFrame)
        || base.independentBackground || !std::isfinite(outputScale) || outputScale < 1) return {};
    const auto matches = [&](qreal scale) {
        return std::abs(layout.frame.width() / scale - clientInFrame.width()) <= 2
            && std::abs(layout.frame.height() / scale - clientInFrame.height()) <= 2;
    };
    const qreal scale = matches(1) ? 1 : outputScale;
    if (!matches(scale)) return {};
    const auto local = [&](const QRectF &r) {
        return QRectF(clientInFrame.topLeft() + (r.topLeft() - layout.frame.topLeft()) / scale, r.size() / scale);
    };
    const QRectF titlebar = local(layout.titlebar);
    if (!bounds.adjusted(-2, -2, 2, 2).contains(titlebar)) return {};
    const std::array<QRectF, 3> buttons{local(layout.buttons[0]), local(layout.buttons[1]), local(layout.buttons[2])};
    QRectF cluster;
    for (const auto &button : buttons) {
        if (!valid(button) || !slack(titlebar).contains(button) || button.width() < 10 || button.width() > 72
            || button.height() < 10 || button.height() > 52) return {};
        cluster = cluster.united(button);
    }
    if (cluster.top() > 42 || cluster.bottom() > 82 || cluster.width() > 200
        || std::min(cluster.left(), frameSize.width() - cluster.right()) > 100) return {};

    // The legacy painter uses three evenly spaced lights, in this action order. Reject layouts it cannot represent.
    // 旧版绘制器使用三个等距且动作顺序固定的按钮；无法用它表达的布局不做纠偏。
    const auto a = buttons[0].center(), b = buttons[1].center(), c = buttons[2].center();
    if (buttons[0].right() > buttons[1].left() || buttons[1].right() > buttons[2].left()
        || std::abs((b.x() - a.x()) - (c.x() - b.x())) > 4
        || std::abs(a.y() - b.y()) > 3 || std::abs(c.y() - b.y()) > 3) return {};
    const qreal pitch = (c.x() - a.x()) / 2;
    const qreal size = std::min({base.buttonSize, buttons[0].width(), buttons[1].width(), buttons[2].width(),
        buttons[0].height(), buttons[1].height(), buttons[2].height()});
    if (size < MinButtonSize || pitch < size || pitch - size > MaxButtonSpacing) return {};

    PanelGeometry geometry = base;
    geometry.buttonSize = size;
    geometry.buttonSpacing = pitch - size;
    const QPointF center((a.x() + c.x()) / 2, b.y());
    geometry.panelPaddingX = std::max(center.x() - cluster.left(), cluster.right() - center.x()) - pitch - size / 2;
    geometry.panelPadding = std::max(center.y() - cluster.top(), cluster.bottom() - center.y()) - size / 2;
    if (geometry.panelPaddingX < 0 || geometry.panelPaddingX > MaxPanelPaddingX
        || geometry.panelPadding < 0 || geometry.panelPadding > MaxPanelPadding) return {};
    const QSizeF sizeWithPadding(3 * size + 2 * geometry.buttonSpacing + 2 * geometry.panelPaddingX,
        size + 2 * geometry.panelPadding);
    const QRectF requested(center - QPointF(sizeWithPadding.width(), sizeWithPadding.height()) / 2, sizeWithPadding);
    if (!slack(titlebar).contains(requested) || !slack(bounds).contains(requested)) return {};
    for (const auto &item : layout.otherItems) {
        if (!valid(item) || local(item).intersects(requested)) return {};
    }
    geometry = panelGeometryFromTopLeft(geometry, frameSize, requested.topLeft());
    const auto cover = panelRectUnclipped(geometry, frameSize);
    for (int i = 0; i < 3; ++i) {
        if (!slack(buttons[i]).contains(dotRect(cover.size(), geometry, i).translated(cover.topLeft()))) return {};
    }
    return geometry;
}

} // namespace KOS