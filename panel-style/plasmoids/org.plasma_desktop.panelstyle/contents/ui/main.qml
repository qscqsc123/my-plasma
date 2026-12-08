// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

// 面板样式入口：给宿主面板加自定义背景，并把样式应用到原生任务栏和托盘。
// Panel style entry point. Add a custom background to the host panel and apply styles to the native task manager and tray.
import QtQuick
import QtQuick.Layouts
import QtQml.Models
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid

PlasmoidItem {
    id: style

    // These geometry properties are shared by Panel.qml and Plasma's PanelView.
    // 这些几何属性由 Panel.qml 和 Plasma 的 PanelView 共享。
    readonly property Item panelSurface: {
        if (Plasmoid.containment?.containmentType !== PlasmaCore.Containment.Panel) {
            return null;
        }
        let item = style.parent;
        while (item) {
            if (item.floatingTranslucentItemOffset !== undefined
                    && item.leftFloatingPadding !== undefined
                    && item.rightFloatingPadding !== undefined
                    && item.containment) {
                return item;
            }
            item = item.parent;
        }
        return null;
    }
    readonly property bool customBackground: panelSurface !== null && Plasmoid.configuration.customBackground
    readonly property bool liquidGlass: customBackground && Plasmoid.configuration.liquidGlassEnabled
    readonly property bool liquidGlassBlur: liquidGlass && Plasmoid.configuration.liquidGlassBlur
    readonly property bool vertical: Plasmoid.formFactor === PlasmaCore.Types.Vertical

    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground
    Plasmoid.status: panelSurface ? PlasmaCore.Types.HiddenStatus : PlasmaCore.Types.ActiveStatus
    preferredRepresentation: fullRepresentation
    implicitWidth: Kirigami.Units.iconSizes.small
    implicitHeight: implicitWidth
    Layout.preferredWidth: implicitWidth
    Layout.preferredHeight: implicitHeight

    Kirigami.Icon {
        anchors.centerIn: parent
        width: Math.min(style.width, style.height, style.implicitWidth)
        height: width
        source: Plasmoid.icon
        Accessible.name: i18n("Plasma 原生面板样式")
    }

    Binding {
        target: style.panelSurface ? Plasmoid.containment : null
        property: "backgroundHints"
        value: style.liquidGlassBlur ? PlasmaCore.Types.StandardBackground : PlasmaCore.Types.NoBackground
        when: style.customBackground
    }

    Instantiator {
        // 保留原生面板的模糊区域，只隐藏主题绘制的底板。
        // Keep the native panel's blur region while hiding its theme artwork.
        model: style.liquidGlassBlur ? style.panelSurface.children.filter(item =>
            item.imagePath === "widgets/panel-background" || item.imagePath === "solid/widgets/panel-background") : []
        delegate: Binding {
            required property Item modelData
            target: modelData
            property: "visible"
            value: false
        }
    }

    Rectangle {
        id: background
        parent: style.panelSurface ?? style
        visible: style.customBackground
        z: -1
        x: style.panelSurface?.floatingTranslucentItemOffset.x ?? 0
        y: style.panelSurface?.floatingTranslucentItemOffset.y ?? 0
        width: style.panelSurface
            ? style.vertical ? parent.containment.width : Math.max(0, parent.width - parent.leftFloatingPadding - parent.rightFloatingPadding)
            : 0
        height: style.panelSurface
            ? style.vertical ? Math.max(0, parent.height - parent.topFloatingPadding - parent.bottomFloatingPadding) : parent.containment.height
            : 0
        topLeftRadius: cornerRadius(Plasmoid.configuration.topLeftRadius)
        topRightRadius: cornerRadius(Plasmoid.configuration.topRightRadius)
        bottomLeftRadius: cornerRadius(Plasmoid.configuration.bottomLeftRadius)
        bottomRightRadius: cornerRadius(Plasmoid.configuration.bottomRightRadius)
        readonly property real opacityFraction: Plasmoid.configuration.backgroundOpacity / 100
        readonly property bool legacyGlass: !style.liquidGlass && Plasmoid.configuration.glassBackground
        readonly property color glassTint: Kirigami.Theme.backgroundColor.hslLightness < 0.5 ? "#1f1f26" : "#f5f7ff"
        readonly property color baseColor: Plasmoid.configuration.useCustomBackgroundColor
            ? Plasmoid.configuration.backgroundColor
            : (style.liquidGlass ? glassTint : Kirigami.Theme.backgroundColor)
        readonly property real edgeOpacity: style.liquidGlass ? Plasmoid.configuration.liquidGlassEdge / 100
            : legacyGlass ? Math.min(0.7, opacityFraction * 1.4) : 0
        color: Qt.alpha(baseColor, opacityFraction)
        gradient: legacyGlass ? glassGradient : null
        border.width: edgeOpacity > 0 ? 1 : 0
        border.color: Qt.alpha("white", edgeOpacity)

        Gradient {
            id: glassGradient
            orientation: style.vertical ? Gradient.Horizontal : Gradient.Vertical
            GradientStop {
                position: 0
                color: Qt.alpha(Qt.tint(background.baseColor, "#26ffffff"), background.opacityFraction)
            }
            GradientStop {
                position: 1
                color: Qt.alpha(background.baseColor, background.opacityFraction * 0.8)
            }
        }

        Rectangle {
            id: sheen
            readonly property real strength: Plasmoid.configuration.liquidGlassHighlight / 100
            visible: style.liquidGlass && strength > 0
            anchors.fill: parent
            anchors.margins: background.border.width
            topLeftRadius: Math.max(0, background.topLeftRadius - anchors.margins)
            topRightRadius: Math.max(0, background.topRightRadius - anchors.margins)
            bottomLeftRadius: Math.max(0, background.bottomLeftRadius - anchors.margins)
            bottomRightRadius: Math.max(0, background.bottomRightRadius - anchors.margins)
            gradient: Gradient {
                orientation: style.vertical ? Gradient.Horizontal : Gradient.Vertical
                GradientStop { position: 0; color: Qt.alpha("white", sheen.strength) }
                GradientStop { position: 0.35; color: Qt.alpha("white", sheen.strength * 0.25) }
                GradientStop { position: 0.75; color: Qt.alpha("white", sheen.strength * 0.0625) }
                GradientStop { position: 1; color: Qt.alpha("white", sheen.strength * 0.375) }
            }
        }

        function cornerRadius(value: int): real {
            const radius = value < 0 ? Plasmoid.configuration.cornerRadius : value;
            return Math.min(radius, width / 2, height / 2);
        }
    }

    TaskBackgroundStyle {
        panel: style.panelSurface?.containment ?? null
        panelBackground: style.customBackground ? background : panel
        active: Plasmoid.configuration.taskStyleEnabled
        iconSize: Plasmoid.configuration.taskIconSize
        iconSpacing: Plasmoid.configuration.taskIconSpacing
        rounding: Plasmoid.configuration.taskIconRounding / 100
    }

    TrayStyle {
        panel: style.panelSurface?.containment ?? null
        active: Plasmoid.configuration.trayStyleEnabled
        collectionEnabled: Plasmoid.configuration.trayCollectionEnabled
        configuration: Plasmoid.configuration
        iconSize: Plasmoid.configuration.trayIconSize
        rounding: Plasmoid.configuration.trayBackgroundRounding / 100
    }
}