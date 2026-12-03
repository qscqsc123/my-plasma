// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.plasma.plasmoid
import "blur" as Blur

LiquidGlassSurface {
    id: surface

    radius: Math.min(Plasmoid.configuration.liquidGlassRadius, width / 2, height / 2)
    backgroundOpacity: Plasmoid.configuration.liquidGlassOpacity / 100
    glassHighlight: Plasmoid.configuration.liquidGlassHighlight / 100
    glassEdge: Plasmoid.configuration.liquidGlassEdge / 100
    useCustomGlassTint: Plasmoid.configuration.liquidGlassCustomColor
    customBackgroundColor: Plasmoid.configuration.liquidGlassColor

    Blur.PopupBlur {
        window: surface.Window.window
        enabled: Plasmoid.configuration.liquidGlassBlur
        radius: surface.radius
    }
}