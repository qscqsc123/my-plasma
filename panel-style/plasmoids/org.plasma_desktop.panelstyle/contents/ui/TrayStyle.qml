// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

// 定位原生托盘的可见图标，应用尺寸、底框及可选的收纳组件。
// Locate visible native tray icons and apply sizing, backgrounds, and the optional collection component.
import QtQuick
import QtQml.Models
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasmoid

Item {
    id: style

    required property ContainmentItem panel
    required property bool active
    required property bool collectionEnabled
    required property var configuration
    required property int iconSize
    required property real rounding

    readonly property var trays: {
        if ((!active && !collectionEnabled) || !panel || panel.isLoading) {
            return [];
        }
        return Array.from(panel.plasmoid.applets)
            .filter(applet => applet.pluginName === "org.kde.plasma.systemtray")
            .map(applet => panel.itemFor(applet))
            .filter(item => item !== null);
    }

    Instantiator {
        model: style.trays

        delegate: Item {
            id: trayStyle
            required property Item modelData
            parent: style
            readonly property GridView grid: modelData?.visibleLayout ?? null
            readonly property Item gridContent: grid?.contentItem ?? null
            readonly property Item nativeHighlight: modelData?.children.find(child => child.highlightedItem !== undefined
                && child.imagePath === "widgets/tabbar") ?? null
            readonly property int size: Math.max(1, Math.min(style.iconSize, (grid?.cellHeight ?? 0) - 2))
            property list<Item> cells

            Loader {
                active: style.collectionEnabled && trayStyle.grid !== null
                    && trayStyle.modelData?.hiddenLayout != null
                    && trayStyle.modelData?.systemTrayState != null
                Component.onCompleted: setSource("TrayCollection.qml", {
                    tray: trayStyle.modelData,
                    configuration: style.configuration,
                    collectionEnabled: Qt.binding(() => style.collectionEnabled),
                    nativePanelModel: trayStyle.grid?.model,
                    nativeCollectionModel: trayStyle.modelData?.hiddenModel
                })
            }

            function syncCells(): void {
                const loaders = (gridContent?.children ?? []).filter(child => child instanceof Loader && child.model !== undefined);
                const next = [];
                for (const cell of cells) {
                    if (cell && loaders.includes(cell.loader)) {
                        next.push(cell);
                    } else if (cell) {
                        cell.destroy();
                    }
                }
                for (const loader of loaders) {
                    if (!next.some(cell => cell.loader === loader)) {
                        const cell = cellStyle.createObject(trayStyle, { loader });
                        if (cell) {
                            next.push(cell);
                        }
                    }
                }
                cells = next;
            }

            Component.onCompleted: Qt.callLater(syncCells)
            onGridContentChanged: Qt.callLater(syncCells)

            Connections {
                target: trayStyle.gridContent
                function onChildrenChanged(): void {
                    Qt.callLater(trayStyle.syncCells);
                }
            }

            Binding {
                target: trayStyle.grid
                property: "cellWidth"
                value: trayStyle.size + Kirigami.Units.smallSpacing
                when: style.active && trayStyle.grid !== null
            }

            Binding {
                target: trayStyle.nativeHighlight
                property: "visible"
                value: false
                when: style.active && style.rounding > 0
                    && (trayStyle.nativeHighlight?.highlightedItem?.inVisibleLayout ?? false)
            }

            Component {
                id: cellStyle

                Item {
                    id: cell
                    required property Loader loader
                    readonly property Item trayItem: loader?.item ?? null
                    readonly property Kirigami.Icon applicationIcon: trayItem?.iconContainer?.children.find(
                        child => child instanceof Kirigami.Icon) ?? null
                    readonly property Item embeddedApplet: trayItem?.applet ?? null
                    readonly property bool selected: trayItem !== null && trayStyle.nativeHighlight?.highlightedItem === trayItem

                    Binding {
                        target: cell.applicationIcon
                        property: "roundToIconSize"
                        value: false
                        when: style.active && cell.applicationIcon !== null
                    }

                    Binding {
                        target: cell.applicationIcon
                        property: "scale"
                        value: trayStyle.size / Math.max(1, cell.applicationIcon?.paintedWidth ?? 0,
                            cell.applicationIcon?.paintedHeight ?? 0)
                        when: style.active && cell.applicationIcon !== null
                    }

                    Binding {
                        target: cell.embeddedApplet
                        property: "scale"
                        value: trayStyle.size / Math.max(1, Math.min(cell.embeddedApplet?.width ?? 0,
                            cell.embeddedApplet?.height ?? 0))
                        when: style.active && cell.embeddedApplet !== null
                    }

                    Rectangle {
                        id: background
                        parent: cell.trayItem ?? cell
                        anchors.centerIn: background.parent
                        z: -1
                        visible: style.active && style.rounding > 0 && cell.trayItem !== null
                            && (cell.selected || cell.trayItem.containsMouse || cell.trayItem.iconContainer?.pressed)
                        readonly property real cellWidth: background.parent?.width ?? 0
                        readonly property real cellHeight: background.parent?.height ?? 0
                        readonly property real diameter: Math.min(cellWidth, cellHeight, trayStyle.size + Kirigami.Units.smallSpacing)
                        width: cellWidth + (diameter - cellWidth) * style.rounding
                        height: cellHeight + (diameter - cellHeight) * style.rounding
                        radius: diameter * style.rounding / 2
                        color: Qt.alpha(Kirigami.Theme.highlightColor, cell.selected ? 0.35 : 0.2)
                    }
                }
            }
        }
    }
}