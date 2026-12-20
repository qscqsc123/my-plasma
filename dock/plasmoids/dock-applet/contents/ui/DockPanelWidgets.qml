// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

// 接入同一面板上的原生小组件，使它们与应用图标共享背景、排序和分隔线。
// Integrate native widgets on the same panel so they share the background, ordering, and separators with application icons.
import QtQuick
import QtQuick.Layouts
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.shell as PlasmaShell
import org.kde.plasma.plasmoid
import org.kde.taskmanager as TaskManager

Item {
    id: group

    required property Item dock
    required property Item capsule
    required property Item lane

    readonly property Item dockSlot: dock.inPanel && dock.parent?.isAppletContainer && dock.parent.applet === dock
        ? dock.parent : null
    readonly property Item panel: dock.containmentItem
    readonly property Item layout: panel?.configOverlay?.currentLayout ?? dockSlot?.parent ?? null
    readonly property bool dedicatedPanel: panel?.plasmoid?.pluginName === "org.plasma_desktop.dockcontainment"
    readonly property bool editing: panel?.plasmoid?.corona?.editMode ?? false
    readonly property Item toolBox: editing ? panel?.toolBox ?? null : null
    readonly property Item backgroundHost: slots.length > 0 || toolBox ? layout?.parent ?? null : null
    readonly property list<Item> slots: (layout?.children ?? []).filter(item => item !== dockSlot
        && item.isAppletContainer && item.visible && item.applet instanceof PlasmoidItem
        && item.applet.Plasmoid.status !== PlasmaCore.Types.HiddenStatus)
        .sort((a, b) => a.appletIndex - b.appletIndex)
    readonly property bool widgetReorderEnabled: dedicatedPanel && !editing && !panel.plasmoid.immutable
        && typeof panel.layoutManager?.move === "function"
    property Item draggedSlot: null
    property point widgetDragPosition

    readonly property var widgetPositions: {
        try {
            const positions = JSON.parse(Plasmoid.configuration.dockWidgetPositions);
            return Array.isArray(positions) ? positions : [];
        } catch (error) {
            return [];
        }
    }
    readonly property var dividerWidgets: Plasmoid.configuration.dockWidgetSeparators ?? []
    readonly property var dividerWidgetsAfter: Plasmoid.configuration.dockWidgetSeparatorsAfter ?? []
    readonly property var inlineWidgets: {
        const available = dedicatedPanel && dock.visibleTasks.length > 1 ? slots : [];
        return widgetPositions.filter(position => Number.isInteger(position?.index)).map(position => {
            const slot = available.find(item => item.applet.Plasmoid.id === position.id);
            return slot ? { slot, position, adapter: adapters.get(slot) } : null;
        }).filter(entry => entry?.adapter);
    }
    readonly property var outsideSlots: slots.filter(slot => !inlineWidgets.some(entry => entry.slot === slot))
    readonly property var flowItems: {
        const tasks = Array.from(dock.visibleTasks);
        const items = [];
        for (let i = 0; i < tasks.length; ++i) {
            for (const entry of inlineWidgets) {
                const index = Math.max(1, Math.min(tasks.length - 1, entry.position.index));
                if (index === i) {
                    items.push(entry.adapter.widgetSpace);
                }
            }
            items.push(tasks[i]);
        }
        return items;
    }
    readonly property real inlineSpan: inlineWidgets.reduce((span, entry) => span + entry.adapter.widgetSpan, 0)
    readonly property int inlineDividerCount: inlineWidgets.reduce((count, entry) => count
        + Number(entry.adapter.hasDivider) + Number(entry.adapter.hasDividerAfter), 0)

    // 横栏从边框内沿开始留出一个图标间距，边框厚度单独加上。
    // Leave one icon gap inside the horizontal capsule's border, and account for the stroke separately.
    readonly property int padding: dock.vertical ? dock.verticalPadding
        : dock.iconSpacing + (dock.containerBackgroundType === 1 ? 0 : dock.containerBorderWidth)
    readonly property bool gridReversed: !dock.vertical && layout?.layoutDirection === Qt.RightToLeft
    readonly property bool widgetsBefore: !!dockSlot && outsideSlots.some(slot => slot.appletIndex < dockSlot.appletIndex)
    readonly property bool widgetsAfter: !!dockSlot && outsideSlots.some(slot => slot.appletIndex > dockSlot.appletIndex)
    readonly property bool localOrderReversed: gridReversed !== (dock.rotation === 180)
    readonly property bool tasksMirrored: !dock.vertical && lane.LayoutMirroring.enabled
    readonly property bool tasksReversed: localOrderReversed !== tasksMirrored
    // 从左至右（竖栏从上至下）排成连续的放大序列。面板和应用行可独立反向。
    readonly property var zoomItems: {
        const row = flowItems.map(item => item.widgetSlot ?? item);
        if (dock.vertical ? dock.rotation === 180 : tasksMirrored) {
            row.reverse();
        }
        if (!dedicatedPanel || !dockSlot) {
            return row;
        }
        const outer = Array.from(outsideSlots);
        const before = outer.filter(slot => slot.appletIndex < dockSlot.appletIndex).length;
        if (gridReversed) {
            outer.reverse();
        }
        outer.splice(gridReversed ? outer.length - before : before, 0, ...row);
        return outer;
    }
    readonly property bool hasWidgetBeforeFirstTask: tasksReversed ? widgetsAfter : widgetsBefore
    readonly property bool hasWidgetAfterLastTask: tasksReversed ? widgetsBefore : widgetsAfter
    readonly property int endDividerSpan: dock.showDividerAfterApps ? dock.dividerSpan : 0
    readonly property int startPadding: (localOrderReversed ? widgetsAfter : widgetsBefore)
        ? (tasksMirrored ? endDividerSpan : 0) : padding
    readonly property int endPadding: (localOrderReversed ? widgetsBefore : widgetsAfter)
        ? (tasksMirrored ? 0 : endDividerSpan) : padding

    readonly property real crossSpan: (dock.vertical ? layout?.width : layout?.height) ?? 0
    readonly property real contentSpan: Math.min(dock.iconSize, crossSpan)
    readonly property rect laneBounds: sceneBounds(lane, dock.rotation === 180)
    readonly property real leadingMargin: {
        if (!layout) {
            return 0;
        }
        const center = dock.vertical
            ? laneBounds.x + laneBounds.width / 2 - layout.Kirigami.ScenePosition.x
            : laneBounds.y + laneBounds.height / 2 - layout.Kirigami.ScenePosition.y;
        return Math.max(0, Math.min(crossSpan - contentSpan, center - contentSpan / 2));
    }

    function sceneBounds(item: Item, flipped: bool): rect {
        const x = item.Kirigami.ScenePosition.x;
        const y = item.Kirigami.ScenePosition.y;
        if (flipped) {
            return item.mapToItem(null, Qt.rect(0, 0, item.width, item.height));
        }
        return Qt.rect(x, y, item.width, item.height);
    }

    readonly property var widgetDropTarget: {
        if (!widgetReorderEnabled || !draggedSlot || !slots.includes(draggedSlot)
                || !panel.contains(panel.mapFromItem(null, widgetDragPosition))) {
            return null;
        }
        const axis = point => dock.vertical ? point.y : point.x;
        const entries = outsideSlots.map(slot => ({ item: slot, slot }));
        for (const item of flowItems) {
            entries.push({ item, slot: item.widgetSlot ?? null });
        }
        const candidates = entries.filter(entry => entry.slot !== draggedSlot).map(entry => ({
            item: entry.item, slot: entry.slot,
            center: axis(entry.item.mapToItem(null, entry.item.width / 2, entry.item.height / 2))
        })).sort((a, b) => a.center - b.center);
        const next = candidates.findIndex(entry => axis(widgetDragPosition) < entry.center);
        const previous = next === -1 ? candidates[candidates.length - 1] : candidates[next - 1];
        const following = candidates[next];
        const target = following ?? previous;
        if (!target) {
            return null;
        }
        const before = !!following;
        const inLane = entry => entry && flowItems.includes(entry.item);
        if (inLane(previous) && inLane(following)) {
            const reversed = dock.vertical ? dock.rotation === 180 : tasksMirrored;
            const logicalNext = (reversed ? previous : following).item;
            const at = flowItems.indexOf(logicalNext);
            const nextTask = flowItems.slice(at).find(item => !item.widgetSlot);
            return { item: target.item, before, nextTask, nextSlot: logicalNext.widgetSlot ?? null };
        }
        const boundary = inLane(target) ? dockSlot : target.slot;
        const index = boundary.appletIndex + (before === gridReversed ? 1 : 0);
        return { item: inLane(target) ? lane : target.item, before, index };
    }

    function finishWidgetDrag(slot: Item, commit: bool): void {
        if (draggedSlot !== slot) {
            return;
        }
        const destination = commit ? widgetDropTarget : null;
        draggedSlot = null;
        if (destination) {
            const id = slot.applet.Plasmoid.id;
            const positions = widgetPositions.filter(position => position.id !== id);
            if (destination.nextTask) {
                const next = destination.nextSlot?.applet.Plasmoid.id;
                const index = positions.findIndex(position => position.id === next);
                positions.splice(index < 0 ? positions.length : index, 0, {
                    id, index: dock.visibleTasks.indexOf(destination.nextTask)
                });
            } else if (destination.index !== slot.appletIndex && destination.index !== slot.appletIndex + 1) {
                panel.layoutManager.move(slot, destination.index);
            }
            const serialized = JSON.stringify(positions);
            if (serialized !== Plasmoid.configuration.dockWidgetPositions) {
                Plasmoid.configuration.dockWidgetPositions = serialized;
                Plasmoid.configuration.writeConfig();
            }
        }
    }

    Rectangle {
        id: widgetDropMarker
        parent: group.dedicatedPanel ? group.panel : null
        visible: group.widgetDropTarget !== null
        z: 1000
        color: Kirigami.Theme.highlightColor
        radius: 1
        width: group.dock.vertical ? group.contentSpan * 0.65 : 2
        height: group.dock.vertical ? 2 : group.contentSpan * 0.65

        readonly property rect targetBounds: {
            const target = group.widgetDropTarget;
            if (!target || !parent) {
                return Qt.rect(0, 0, 0, 0);
            }
            const bounds = target.item.mapToItem(null, Qt.rect(0, 0, target.item.width, target.item.height));
            return Qt.rect(bounds.x - parent.Kirigami.ScenePosition.x,
                bounds.y - parent.Kirigami.ScenePosition.y, bounds.width, bounds.height);
        }
        readonly property real centerOnLane: group.dock.vertical
            ? group.laneBounds.x + group.laneBounds.width / 2 - (parent?.Kirigami.ScenePosition.x ?? 0)
            : group.laneBounds.y + group.laneBounds.height / 2 - (parent?.Kirigami.ScenePosition.y ?? 0)
        readonly property bool atStart: group.widgetDropTarget?.before ?? true
        x: (group.dock.vertical ? centerOnLane : targetBounds.x + (atStart ? 0 : targetBounds.width)) - width / 2
        y: (group.dock.vertical ? targetBounds.y + (atStart ? 0 : targetBounds.height) : centerOnLane) - height / 2
    }

    readonly property rect backgroundRect: {
        const host = backgroundHost;
        if (!host) {
            return Qt.rect(0, 0, 0, 0);
        }
        const base = sceneBounds(capsule, dock.rotation === 180);
        let left = base.x;
        let right = base.x + base.width;
        let top = base.y;
        let bottom = base.y + base.height;
        if (dock.panelThickness > 0 && panel) {
            if (dock.vertical) {
                left = panel.Kirigami.ScenePosition.x;
                right = left + dock.panelThickness;
            } else {
                top = panel.Kirigami.ScenePosition.y;
                bottom = top + dock.panelThickness;
            }
        }
        for (const slot of outsideSlots) {
            const bounds = sceneBounds(slot, false);
            const beforeDock = slot.appletIndex < (dockSlot?.appletIndex ?? 0);
            const zoomMargin = adapters.get(slot)?.zoomMargin ?? 0;
            const outerStart = zoomMargin + (slot === outsideSlots[0] && beforeDock ? padding : 0)
                + (dividerWidgets.includes(String(slot.applet.Plasmoid.id)) ? dock.dividerSpan : 0);
            const outerEnd = zoomMargin + (slot === outsideSlots[outsideSlots.length - 1] && !beforeDock ? padding : 0)
                + (dividerWidgetsAfter.includes(String(slot.applet.Plasmoid.id)) ? dock.dividerSpan : 0);
            if (dock.vertical) {
                top = Math.min(top, bounds.y - outerStart);
                bottom = Math.max(bottom, bounds.y + bounds.height + outerEnd);
            } else {
                left = Math.min(left, bounds.x - (gridReversed ? outerEnd : outerStart));
                right = Math.max(right, bounds.x + bounds.width + (gridReversed ? outerStart : outerEnd));
            }
        }
        if (toolBox) {
            const bounds = sceneBounds(toolBox, false);
            if (dock.vertical) {
                top = Math.min(top, bounds.y);
                bottom = Math.max(bottom, bounds.y + bounds.height);
            } else {
                left = Math.min(left, bounds.x);
                right = Math.max(right, bounds.x + bounds.width);
            }
        }
        return Qt.rect(left - host.Kirigami.ScenePosition.x, top - host.Kirigami.ScenePosition.y,
            right - left, bottom - top);
    }

    readonly property Item panelViewItem: {
        const item = panel?.parent?.parent;
        // Check for the property without subscribing to the value we replace below.
        // 只检查属性是否存在，不依赖下方绑定会改写的属性值。
        return item && item.containment === panel && typeof item.touchingWindowDirectChanged === "function" ? item : null;
    }
    // 模糊和窗口避让使用同一个胶囊位置，避让仍由原生面板计时和唤出。
    // Blur and dodge use the same capsule geometry. Plasma still handles dodge timing and reveal.
    readonly property bool useCapsuleDodge: dedicatedPanel && !!panelViewItem && !dock.shouldShrinkToZero
        && dock.panelWindow?.visibilityMode === PlasmaShell.Panel.DodgeWindows

    Loader {
        id: dodgeDetector
        active: group.useCapsuleDodge
        sourceComponent: Component {
            TaskManager.TasksModel {
                filterByCurrentVirtualDesktop: true
                filterByActivity: true
                filterHidden: true
                filterMinimized: true
                filterByRegion: TaskManager.RegionFilterMode.Intersect
                groupMode: TaskManager.TasksModel.GroupDisabled
                screenGeometry: Plasmoid.containment.screenGeometry
                activity: activityInfo.currentActivity

                property TaskManager.ActivityInfo activityInfo: TaskManager.ActivityInfo {}

                Binding on regionGeometry {
                    delayed: true
                    value: {
                        const window = group.dock.panelWindow;
                        if (!window) {
                            return Qt.rect(0, 0, 0, 0);
                        }
                        const host = group.backgroundHost;
                        const bounds = host ? group.backgroundRect : group.sceneBounds(group.capsule, group.dock.rotation === 180);
                        const offset = host?.Kirigami.ScenePosition;
                        const x = window.x + (offset?.x ?? 0) + bounds.x;
                        const y = window.y + (offset?.y ?? 0) + bounds.y;
                        return Qt.rect(Math.round(x), Math.round(y),
                            Math.round(x + bounds.width) - Math.round(x),
                            Math.round(y + bounds.height) - Math.round(y));
                    }
                }
            }
        }
    }

    Binding {
        target: group.panelViewItem
        property: "touchingWindowDirect"
        when: group.useCapsuleDodge && dodgeDetector.item !== null
        delayed: true
        value: (dodgeDetector.item?.count ?? 0) > 0
    }

    // Keep the native edit actions and drag handles. Their background fills are
    // designed for a full-height panel and would cover the dock's own capsule.
    // 保留原生编辑操作和拖动手柄。它们的背景填充是为占满面板高度而设计的，会遮住 Dock 自己的胶囊形背景。
    readonly property Item panelEditFill: panel?.children.find(item => item instanceof MouseArea
        && item.children.some(child => child instanceof PlasmaCore.ToolTipArea))
        ?.children.find(item => item instanceof Rectangle) ?? null
    readonly property Item appletEditFill: panel?.configOverlay?.children.find(item => item instanceof Rectangle
        && item.children.some(child => child instanceof Kirigami.Icon && String(child.source) === "transform-move")) ?? null

    // Only application drops are consumed here. Other drops go to the native panel.
    // 此处只接收应用拖放，其他拖放交给原生面板。
    DropArea {
        id: applicationDropArea
        parent: group.dedicatedPanel ? group.panel : null
        anchors.fill: parent
        z: (group.panel?.configOverlay?.z ?? 1000) + 1
        enabled: parent !== null && !group.panel.plasmoid.immutable && !group.dock.dragSource

        function applicationUrls(event: DragEvent): list<url> {
            if (event.formats.includes("text/x-plasmoidservicename")
                    || event.formats.includes("text/x-plasmoidinstanceid")) {
                return [];
            }
            if (event.hasUrls) {
                return event.urls;
            }
            const taskUrl = "text/x-orgkdeplasmataskmanager_taskurl";
            return event.formats.includes(taskUrl) ? [event.getDataAsString(taskUrl).trim()] : [];
        }

        onEntered: event => {
            const urls = applicationUrls(event);
            event.accepted = urls.length > 0 && urls.every(url => group.dock.isApplicationUrl(url));
        }
        onDropped: event => {
            if (group.dock.pinApplications(applicationUrls(event))) {
                event.acceptProposedAction();
            } else {
                event.accepted = false;
            }
        }
    }

    Binding {
        target: group.layout?.parent?.marginAreasEnabled !== undefined ? group.layout.parent : null
        property: "marginAreasEnabled"
        value: false
        when: group.editing
    }

    Binding {
        target: group.layout
        property: group.dock.vertical ? "rowSpacing" : "columnSpacing"
        value: group.dock.iconSpacing
    }

    // The application row is part of the dock itself. The native editor still
    // handles the individual applets and can drag them across this row.
    // 应用图标行属于 Dock。各小组件仍由原生编辑器管理，也可以由它拖过这一行。
    Binding {
        target: group.dedicatedPanel ? group.panel.configOverlay : null
        property: "containmentMask"
        value: editHitArea
        when: !group.dock.shouldShrinkToZero
    }

    QtObject {
        id: editHitArea

        function contains(point: point): bool {
            const slot = group.dockSlot;
            const overlay = group.panel?.configOverlay;
            return !slot || !overlay || !slot.contains(slot.mapFromItem(overlay, point));
        }
    }

    Binding {
        target: group.panelEditFill
        property: "color"
        value: "transparent"
        when: group.editing
    }

    Binding {
        target: group.appletEditFill
        property: "color"
        value: "transparent"
    }

    Binding {
        target: group.appletEditFill?.children.find(child => child instanceof Kirigami.Icon) ?? null
        property: "scale"
        value: 0.4
    }

    Binding {
        target: group.toolBox
        property: group.dock.vertical ? "anchors.horizontalCenterOffset" : "anchors.verticalCenterOffset"
        value: group.dock.vertical
            ? group.laneBounds.x + (group.laneBounds.width - (group.panel?.width ?? 0)) / 2 - (group.panel?.Kirigami.ScenePosition.x ?? 0)
            : group.laneBounds.y + (group.laneBounds.height - (group.panel?.height ?? 0)) / 2 - (group.panel?.Kirigami.ScenePosition.y ?? 0)
    }

    property var adapters: new Map()

    function syncAdapters(): void {
        const next = new Map();
        for (const [slot, adapter] of adapters) {
            if (!slots.includes(slot)) {
                finishWidgetDrag(slot, false);
                adapter.slot = null;
                adapter.destroy();
            }
        }
        for (const slot of slots) {
            const adapter = adapters.get(slot) ?? slotAdapter.createObject(group, { slot });
            if (adapter) {
                next.set(slot, adapter);
            }
        }
        adapters = next;
    }

    Component.onCompleted: syncAdapters()
    onSlotsChanged: Qt.callLater(syncAdapters)

    component WidgetSeparator: Rectangle {
        required property bool trailingOnScreen
        required property real zoomMargin

        width: group.dock.vertical ? group.contentSpan * 0.55 : 1
        height: group.dock.vertical ? 1 : group.contentSpan * 0.55
        readonly property real offset: group.dock.dividerSpan / 2 + zoomMargin
        x: group.dock.vertical ? ((parent?.width ?? 0) - width) / 2
            : (trailingOnScreen ? (parent?.width ?? 0) + offset : -offset) - width / 2
        y: group.dock.vertical
            ? (trailingOnScreen ? (parent?.height ?? 0) + offset : -offset) - height / 2
            : ((parent?.height ?? 0) - height) / 2
        radius: 0.5
        color: group.dock.dockSeparatorColor
    }

    // Keep bindings per container instead of rebuilding them every time a widget is added.
    // Plasma derives the available height (or width) from these margins; its length hints stay native.
    // 为每个容器保留各自的绑定，避免每次新增小组件都重建绑定。Plasma 根据这些边距计算可用高度或宽度，长度提示仍由原生机制提供。
    Component {
        id: slotAdapter

        QtObject {
            id: adapter
            required property Item slot
            readonly property var layoutHints: slot?.Layout ?? null
            readonly property Item applet: slot?.applet ?? null
            readonly property string widgetId: String(applet?.Plasmoid.id ?? "")
            readonly property bool inLane: group.inlineWidgets.some(entry => entry.slot === slot)
            // inLane 只表示插在应用之间。首尾的原生面板槽也属于专用 Dock。
            // 按静止占位判断图标，不依赖插件 ID，也不让放大后的尺寸反过来影响判断。
            readonly property bool dockIcon: group.dedicatedPanel && !!applet
                && widgetGeometry.width > 0 && widgetGeometry.height > 0
                && (group.dock.vertical ? widgetGeometry.height <= widgetGeometry.width * 1.25
                                        : widgetGeometry.width <= widgetGeometry.height * 1.25)
            readonly property real zoomMargin: widgetHover.extraSpan / 2
            readonly property bool hasDivider: group.dedicatedPanel && group.dividerWidgets.includes(widgetId)
            readonly property bool hasDividerAfter: group.dedicatedPanel && group.dividerWidgetsAfter.includes(widgetId)
            readonly property int dividerSpace: hasDivider ? group.dock.dividerSpan : 0
            readonly property int dividerSpaceAfter: hasDividerAfter ? group.dock.dividerSpan : 0
            readonly property real iconSpan: Math.max(group.dock.iconSize, (group.dock.vertical
                ? applet?.Layout.preferredHeight : applet?.Layout.preferredWidth) || 0)
            readonly property real widgetSpan: iconSpan + dividerSpace + dividerSpaceAfter
            readonly property var shortcut: group.dedicatedPanel
                && slot?.applet?.Plasmoid.pluginName === "org.kde.plasma.icon" ? slot.applet.Plasmoid : null
            readonly property var removeShortcut: shortcut?.internalAction("remove") ?? null

            readonly property Item gestureOwner: Item {
                id: gestureOwner

                DragHandler {
                    parent: adapter.applet ?? gestureOwner
                    target: null
                    enabled: group.widgetReorderEnabled && adapter.slot !== null
                    acceptedButtons: Qt.LeftButton
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    grabPermissions: PointerHandler.CanTakeOverFromItems | PointerHandler.CanTakeOverFromHandlersOfDifferentType
                    onActiveChanged: {
                        if (active) {
                            group.widgetDragPosition = centroid.scenePosition;
                            group.draggedSlot = adapter.slot;
                        }
                    }
                    onCentroidChanged: {
                        if (active) {
                            group.widgetDragPosition = centroid.scenePosition;
                        }
                    }
                    onGrabChanged: (transition, point) => {
                        if (transition === PointerDevice.UngrabExclusive) {
                            group.widgetDragPosition = point.scenePosition;
                            group.finishWidgetDrag(adapter.slot, true);
                        } else if (transition === PointerDevice.CancelGrabExclusive) {
                            group.finishWidgetDrag(adapter.slot, false);
                        }
                    }
                }
            }

            readonly property Binding dragFeedback: Binding {
                target: adapter.slot?.applet ?? null
                property: "opacity"
                value: 0.5
                when: adapter.slot !== null && group.draggedSlot === adapter.slot
            }

            // 玻璃后面的窗口随时可能变色。为图标提供与面板前景色相反的底板，
            // 不依赖小组件内部的 Item 层级，也不改动原生图标源和鼠标区域。
            readonly property Item widgetBackground: Rectangle {
                parent: adapter.applet
                anchors.centerIn: parent
                width: Math.round(Math.min(parent?.width ?? 0, parent?.height ?? 0) * 0.82)
                height: width
                z: -1
                visible: adapter.dockIcon
                radius: width * 0.24
                readonly property color foreground: Kirigami.Theme.textColor
                readonly property bool lightIcon: 0.2126 * foreground.r + 0.7152 * foreground.g + 0.0722 * foreground.b > 0.5
                color: lightIcon ? "#657388" : "#f1f4f8"
                border.color: lightIcon ? "#aab6c7" : "#c0c9d6"
                border.width: 1
            }

            readonly property DockIconHover widgetHover: DockIconHover {
                parent: adapter.widgetGeometry
                dock: group.dock
                iconItem: adapter.slot
                externalSpacing: true
                dividerBefore: adapter.reversedOnScreen ? adapter.dividerSpaceAfter : adapter.dividerSpace
                dividerAfter: adapter.reversedOnScreen ? adapter.dividerSpace : adapter.dividerSpaceAfter
                enabled: adapter.dockIcon && !group.editing && !group.draggedSlot && !group.dock.dragSource
            }

            readonly property Item widgetHighlight: Rectangle {
                parent: adapter.applet
                anchors.centerIn: parent
                z: 1
                width: adapter.widgetBackground.width
                height: width
                visible: adapter.widgetHover.hovered && Plasmoid.configuration.taskHoverEffect
                radius: adapter.widgetBackground.radius
                color: Qt.alpha(Kirigami.Theme.highlightColor, 0.15)
                border.color: Kirigami.Theme.highlightColor
                border.width: 1
            }

            readonly property Item widgetSpace: Item {
                id: space
                readonly property Item widgetSlot: adapter.slot
                readonly property int flowIndex: group.flowItems.indexOf(space)
                parent: adapter.inLane ? group.lane : null
                Layout.row: group.dock.vertical ? Math.max(0, flowIndex) : 0
                Layout.column: group.dock.vertical ? 0 : Math.max(0, flowIndex)
                implicitWidth: group.dock.vertical ? group.dock.iconSize : adapter.widgetSpan + adapter.widgetHover.extraSpan
                implicitHeight: group.dock.vertical ? adapter.widgetSpan + adapter.widgetHover.extraSpan : group.dock.iconSize
                Layout.minimumWidth: implicitWidth
                Layout.maximumWidth: implicitWidth
                Layout.minimumHeight: implicitHeight
                Layout.maximumHeight: implicitHeight
            }

            readonly property bool reversedOnScreen: inLane
                ? (group.dock.vertical ? group.dock.rotation === 180 : group.tasksMirrored)
                : group.gridReversed
            readonly property Item widgetGeometry: Item {
                parent: adapter.slot
                z: 2
                readonly property point position: {
                    if (!adapter.inLane || !parent) {
                        return Qt.point(0, 0);
                    }
                    const space = adapter.widgetSpace;
                    const bounds = group.sceneBounds(space, group.dock.rotation === 180);
                    const x = bounds.x - parent.Kirigami.ScenePosition.x;
                    const y = bounds.y - parent.Kirigami.ScenePosition.y;
                    const offset = adapter.widgetHover.dividerBefore + adapter.zoomMargin;
                    return group.dock.vertical ? Qt.point(x, y + offset) : Qt.point(x + offset, y);
                }
                x: position.x
                y: position.y
                width: !adapter.inLane ? parent?.width ?? 0 : group.dock.vertical ? group.dock.iconSize : adapter.iconSpan
                height: !adapter.inLane ? parent?.height ?? 0 : group.dock.vertical ? adapter.iconSpan : group.dock.iconSize
            }

            // 只放大小组件本身。与应用图标一样，靠屏幕边缘的一侧为基线，分隔线留在原高度。
            readonly property Item iconGeometry: Item {
                parent: adapter.slot
                readonly property real growth: adapter.widgetHover.iconSize - group.dock.iconSize
                readonly property real edgeOffset: adapter.widgetHover.positive ? 0 : -growth
                x: adapter.widgetGeometry.x + (group.dock.vertical ? edgeOffset : -growth / 2) + adapter.widgetHover.liftX
                y: adapter.widgetGeometry.y + (group.dock.vertical ? -growth / 2 : edgeOffset) + adapter.widgetHover.liftY
                width: adapter.widgetGeometry.width + growth
                height: adapter.widgetGeometry.height + growth
            }

            // Keep the native applet parent for its lifecycle and context menu. Its
            // real geometry follows the space reserved in the application row.
            // 保留小组件的原生父项，以维持其生命周期和右键菜单。实际几何尺寸和位置由应用图标行预留的空间决定。
            readonly property Binding appletGeometry: Binding {
                target: adapter.applet?.anchors ?? null
                property: "fill"
                value: adapter.iconGeometry
                when: adapter.inLane || adapter.widgetHover.factor > 0
            }
            readonly property Binding inlineMinimum: Binding {
                target: adapter.layoutHints
                property: group.dock.vertical ? "minimumHeight" : "minimumWidth"
                value: 0
                when: adapter.inLane
            }
            readonly property Binding inlinePreferred: Binding {
                target: adapter.layoutHints
                property: group.dock.vertical ? "preferredHeight" : "preferredWidth"
                value: 0
                when: adapter.inLane
            }
            readonly property Binding inlineMaximum: Binding {
                target: adapter.layoutHints
                property: group.dock.vertical ? "maximumHeight" : "maximumWidth"
                value: 0
                when: adapter.inLane
            }
            readonly property Binding inlineStacking: Binding {
                target: adapter.slot
                property: "z"
                value: 1
                when: adapter.inLane
            }

            readonly property Item separator: WidgetSeparator {
                parent: adapter.inLane ? adapter.widgetGeometry : adapter.slot
                visible: adapter.slot !== null && adapter.hasDivider
                trailingOnScreen: adapter.reversedOnScreen
                zoomMargin: adapter.zoomMargin
            }
            readonly property Item separatorAfter: WidgetSeparator {
                parent: adapter.inLane ? adapter.widgetGeometry : adapter.slot
                visible: adapter.slot !== null && adapter.hasDividerAfter
                trailingOnScreen: !adapter.reversedOnScreen
                zoomMargin: adapter.zoomMargin
            }

            function toggleSeparator(setting: string, widgetIds: var): void {
                Plasmoid.configuration[setting] = widgetIds.includes(widgetId)
                    ? widgetIds.filter(id => id !== widgetId) : [...widgetIds, widgetId];
            }

            readonly property PlasmaCore.Action separatorAction: PlasmaCore.Action {
                text: adapter.hasDivider ? i18n("删除此图标前的分隔线") : i18n("在此图标前添加分隔线")
                onTriggered: adapter.toggleSeparator("dockWidgetSeparators", group.dividerWidgets)
            }
            readonly property PlasmaCore.Action separatorAfterAction: PlasmaCore.Action {
                text: adapter.hasDividerAfter ? i18n("删除此图标后的分隔线") : i18n("在此图标后添加分隔线")
                onTriggered: adapter.toggleSeparator("dockWidgetSeparatorsAfter", group.dividerWidgetsAfter)
            }
            readonly property Connections widgetMenu: Connections {
                target: group.dedicatedPanel ? adapter.applet?.Plasmoid ?? null : null
                function onContextualActionsAboutToShow(): void {
                    const actions = target.contextualActions;
                    for (const action of [adapter.separatorAction, adapter.separatorAfterAction]) {
                        if (!actions.includes(action)) {
                            actions.push(action);
                        }
                    }
                }
            }

            readonly property Item inlineMenuArea: MouseArea {
                parent: adapter.applet
                anchors.fill: parent
                z: 1
                enabled: adapter.inLane
                acceptedButtons: Qt.RightButton
                onClicked: {
                    const plasmoid = adapter.applet.Plasmoid;
                    plasmoid.contextualActionsAboutToShow();
                    const actions = Array.from(plasmoid.contextualActions).filter(action => action !== null);
                    for (const name of ["configure", "alternatives", "remove"]) {
                        const action = plasmoid.internalAction(name);
                        if (action?.visible && (name !== "remove" || group.editing) && !actions.includes(action)) {
                            actions.push(action);
                        }
                    }
                    const menu = inlineMenu.createObject(adapter, { visualParent: adapter.applet, actions });
                    menu.openRelative();
                }
            }

            readonly property Component inlineMenu: Component {
                PlasmaExtras.Menu {
                    id: menu
                    required property var actions
                    placement: {
                        switch (group.dock.effectiveLocation) {
                        case PlasmaCore.Types.LeftEdge: return PlasmaExtras.Menu.RightPosedTopAlignedPopup;
                        case PlasmaCore.Types.RightEdge: return PlasmaExtras.Menu.LeftPosedTopAlignedPopup;
                        case PlasmaCore.Types.TopEdge: return PlasmaExtras.Menu.BottomPosedLeftAlignedPopup;
                        default: return PlasmaExtras.Menu.TopPosedLeftAlignedPopup;
                        }
                    }
                    Component.onCompleted: {
                        for (const action of actions) {
                            addMenuItem(menuItem.createObject(menu, { menuAction: action }));
                        }
                    }
                    onStatusChanged: if (status === PlasmaExtras.Menu.Closed) destroy()
                }
            }
            readonly property Component menuItem: Component {
                PlasmaExtras.MenuItem {
                    required property var menuAction
                    text: menuAction.text
                    icon: menuAction.icon
                    visible: menuAction.visible
                    enabled: menuAction.enabled
                    separator: !!menuAction.separator
                    onClicked: menuAction.trigger()
                }
            }

            readonly property Timer importShortcut: Timer {
                interval: 0
                running: !!adapter.shortcut?.valid && !!adapter.removeShortcut?.enabled
                    && group.dock.isApplicationUrl(adapter.shortcut.url)
                onTriggered: {
                    // Keep the original shortcut if the task manager cannot pin it.
                    // 如果任务管理器无法固定快捷方式，保留原来的快捷方式。
                    if (adapter.shortcut && group.dock.addLauncher(adapter.shortcut.url)) {
                        adapter.removeShortcut?.trigger();
                    }
                }
            }

            readonly property Binding leadingBinding: Binding {
                target: adapter.layoutHints
                property: group.dock.vertical ? "leftMargin" : "topMargin"
                value: group.leadingMargin
            }
            readonly property Binding trailingBinding: Binding {
                target: adapter.layoutHints
                property: group.dock.vertical ? "rightMargin" : "bottomMargin"
                value: group.crossSpan - group.leadingMargin - group.contentSpan
            }

            readonly property Binding outerStartBinding: Binding {
                target: adapter.layoutHints
                property: group.dock.vertical ? "topMargin" : (group.gridReversed ? "rightMargin" : "leftMargin")
                value: adapter.inLane ? -group.dock.iconSpacing
                    : (adapter.slot === group.outsideSlots[0] && adapter.slot.appletIndex < group.dockSlot?.appletIndex
                        ? group.padding : 0) + adapter.dividerSpace + adapter.zoomMargin
                when: adapter.slot !== null && (adapter.inLane || adapter.hasDivider || adapter.zoomMargin > 0
                    || (adapter.slot === group.outsideSlots[0] && adapter.slot.appletIndex < group.dockSlot?.appletIndex))
            }

            readonly property Binding outerEndBinding: Binding {
                target: adapter.layoutHints
                property: group.dock.vertical ? "bottomMargin" : (group.gridReversed ? "leftMargin" : "rightMargin")
                readonly property bool atEnd: adapter.slot !== null && adapter.slot === group.outsideSlots[group.outsideSlots.length - 1]
                    && adapter.slot.appletIndex > group.dockSlot?.appletIndex
                value: (atEnd ? group.padding : 0) + adapter.dividerSpaceAfter + adapter.zoomMargin
                when: adapter.slot !== null && !adapter.inLane && (atEnd || adapter.hasDividerAfter || adapter.zoomMargin > 0)
            }
        }
    }
}