#pragma once

#include "panelgeometry.h"

#include <QList>
#include <QStringView>
#include <array>

namespace KOS
{

enum class AccessibleControl { Minimize, Maximize, Close };

struct AccessibleTitlebar {
    // AT-SPI window-relative coordinates, not desktop coordinates. | AT-SPI 窗口相对坐标，不是桌面坐标。
    QRectF frame;
    QRectF titlebar;
    std::array<QRectF, 3> buttons;
    QList<QRectF> otherItems;
};

std::optional<AccessibleControl> accessibleControlNamed(QStringView name);
std::optional<PanelGeometry> fitAccessibleTitlebar(const AccessibleTitlebar &,
    const PanelGeometry &base, const QRectF &clientInFrame, const QSizeF &frameSize, qreal outputScale);

} // namespace KOS