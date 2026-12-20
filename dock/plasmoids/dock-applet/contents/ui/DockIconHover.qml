// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.plasma.core as PlasmaCore

// 应用和原生小组件共用一个悬停波形。热区跟随布局，不跟随图标向内抬升。
Item {
    id: hitBox

    required property var dock
    required property Item iconItem
    property bool containsMouse: false
    property real dividerBefore: 0
    property real dividerAfter: 0
    // 应用已包含额外占位和分隔线，原生小组件则把它们留在图标两侧。
    property bool externalSpacing: false

    readonly property bool hovered: enabled && visible && (pointer.hovered || containsMouse)
    readonly property bool zoomActive: dock.zoomEnabled && (dock.hoveredIcon !== null || dock.dockHoverProgress > 0)
    readonly property int zoomIndex: dock.zoomItems.indexOf(iconItem)
    readonly property real factor: enabled && zoomIndex >= 0
        ? Math.max(0, Math.min(1, dock.magnificationFactorForIndex(zoomIndex))) : 0
    readonly property real appliedZoom: factor * dock.hoverScale
    readonly property real growth: dock.iconSize * (dock.zoomMultiplier - 1) * appliedZoom
    readonly property int iconSize: Math.round(dock.iconSize + growth)
    readonly property real lift: dock.hoverElevation * appliedZoom
    readonly property real liftX: dock.vertical ? (positive ? lift : -lift) : 0
    readonly property real liftY: dock.vertical ? 0 : (positive ? lift : -lift)
    readonly property real extraSpan: growth + dock.iconSpacing * 0.5 * appliedZoom

    readonly property real halfGap: Math.ceil(dock.iconSpacing / 2)
    readonly property real startMargin: halfGap + (externalSpacing ? extraSpan / 2 + dividerBefore : 0)
    readonly property real endMargin: halfGap + (externalSpacing ? extraSpan / 2 + dividerAfter : 0)
    readonly property real reach: Math.ceil(dock.iconSize * (dock.zoomMultiplier - 1)) + dock.hoverElevation + 16
    readonly property bool positive: dock.effectiveLocation === PlasmaCore.Types.LeftEdge
        || dock.effectiveLocation === PlasmaCore.Types.TopEdge
    x: dock.vertical ? (positive ? -dock.horizontalPadding : -reach) : -startMargin
    y: dock.vertical ? -startMargin : (positive ? -dock.verticalPadding : -reach)
    width: (parent?.width ?? 0) + (dock.vertical ? dock.horizontalPadding + reach : startMargin + endMargin)
    height: (parent?.height ?? 0) + (dock.vertical ? startMargin + endMargin : dock.verticalPadding + reach)

    function reportPosition(): void {
        if (!hovered || !dock.zoomEnabled || zoomIndex < 0) {
            return;
        }
        const point = pointer.point.position;
        const span = Math.max(1, (dock.vertical ? height : width) - 2 * halfGap - dividerBefore - dividerAfter);
        const offset = (dock.vertical ? point.y : point.x) - halfGap - dividerBefore;
        dock.setHoverPosition(iconItem, pointer.hovered ? offset / span - 0.5 : 0);
    }

    onHoveredChanged: {
        if (hovered) {
            reportPosition();
        } else if (dock) {
            dock.clearHoverPosition(iconItem);
        }
    }

    HoverHandler {
        id: pointer
        blocking: false
        onPointChanged: if (hovered) hitBox.reportPosition()
    }
}