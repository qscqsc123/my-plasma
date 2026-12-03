// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

// 挂接原生托盘和弹窗的排序代理；归属仍写入原生配置，样式只保存顺序。
// Attach sorting proxies to the native tray and popup. Item placement stays in the native configuration, and the style saves only the order.
import QtQuick
import QtQml.Models
import QtQuick.Window
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.components as PlasmaComponents
import org.kde.plasma.plasmoid

Item {
    id: collection

    required property ContainmentItem tray
    required property var configuration
    required property bool collectionEnabled
    required property var nativePanelModel
    required property var nativeCollectionModel
    readonly property GridView panelGrid: tray?.visibleLayout ?? null
    readonly property GridView collectionGrid: tray?.hiddenLayout ?? null
    readonly property var trayState: tray?.systemTrayState ?? null
    readonly property var trayConfiguration: tray?.plasmoid?.configuration ?? null
    readonly property string trayId: String(tray?.plasmoid?.id ?? "")
    readonly property Item arrow: panelGrid?.parent?.children.find(child => child.arrowAnimationDuration !== undefined) ?? null
    readonly property var orders: readOrders(configuration.trayCollectionOrder)
    readonly property var panelOrder: uniqueIds(orders[trayId]?.panel ?? [])
    readonly property var collectionOrder: uniqueIds(orders[trayId]?.collection ?? [])
    readonly property string gHelperId: "G-Helper Linux"
    readonly property var rawShownItems: Array.from(trayConfiguration?.shownItems ?? [])
    readonly property var rawHiddenItems: Array.from(trayConfiguration?.hiddenItems ?? [])
    readonly property var shownItems: uniqueIds(rawShownItems)
    readonly property var hiddenItems: uniqueIds(rawHiddenItems)
    readonly property string gHelperPreference: {
        const isTemperatureId = id => id !== gHelperId && stableId(id) === gHelperId;
        const rawShown = rawShownItems.some(isTemperatureId);
        const rawHidden = rawHiddenItems.some(isTemperatureId);
        if (rawShown !== rawHidden) {
            return rawShown ? "panel" : "collection";
        }
        return shownItems.includes(gHelperId) ? "panel" : (hiddenItems.includes(gHelperId) ? "collection" : "");
    }
    readonly property string gHelperPlacement: trayConfiguration?.showAllItems ? "panel" : gHelperPreference
    readonly property var explicitlyCollected: hiddenItems
        .filter(id => collectionOrder.includes(id))
    readonly property string dragFormat: "application/x-plasma-panelstyle-tray-item"

    property bool initialized: false
    readonly property bool ready: initialized && collectionEnabled && panelGrid !== null && collectionGrid !== null
        && nativePanelModel != null && nativeCollectionModel != null
    property var drag: null
    property var nativePanelFilter
    property var nativeCollectionFilter
    property var recentPanelApps: []
    property bool panelAppsInitialized: false

    function readOrders(value) {
        try {
            return JSON.parse(value) ?? {};
        } catch (error) {
            return {};
        }
    }

    function stableId(id: string): string {
        // G-Helper reports the current sensor readings in its StatusNotifierItem Id.
        if (/^G-Helper(?: Linux)?(?:\s+(?:CPU|GPU)\s*:|$)/i.test(id)) {
            return gHelperId;
        }
        return id;
    }

    function uniqueIds(ids): var {
        return [...new Set(ids.filter(id => typeof id === "string" && id.length > 0).map(id => stableId(id)))];
    }

    function migrateSavedIds(): void {
        const entry = orders[trayId];
        const shown = rawShownItems;
        const hidden = rawHiddenItems;
        const preference = gHelperPreference;
        if (entry) {
            const cleaned = {
                panel: preference === "collection" ? panelOrder.filter(id => id !== gHelperId) : panelOrder,
                collection: preference === "panel" ? collectionOrder.filter(id => id !== gHelperId) : collectionOrder
            };
            if (JSON.stringify(entry) !== JSON.stringify(cleaned)) {
                const saved = readOrders(configuration.trayCollectionOrder);
                saved[trayId] = cleaned;
                configuration.trayCollectionOrder = JSON.stringify(saved);
            }
        }
        const cleanShown = preference === "collection" ? shownItems.filter(id => id !== gHelperId) : shownItems;
        const cleanHidden = preference === "panel" ? hiddenItems.filter(id => id !== gHelperId) : hiddenItems;
        if (JSON.stringify(shown) !== JSON.stringify(cleanShown)) {
            trayConfiguration.shownItems = cleanShown;
        }
        if (JSON.stringify(hidden) !== JSON.stringify(cleanHidden)) {
            trayConfiguration.hiddenItems = cleanHidden;
        }
    }

    function syncRecentPanelApps(): void {
        const current = [];
        for (let i = 0; i < nativePanelRows.items.count; ++i) {
            const item = nativePanelRows.items.get(i).model;
            if (item.itemType === "StatusNotifier" || item.itemType === "BackgroundApp") {
                current.push(item.itemId);
            }
        }
        const ids = uniqueIds(current);
        const previous = recentPanelApps;
        const added = ids.filter(id => !previous.includes(id));
        const next = panelAppsInitialized ? added.reverse().concat(previous.filter(id => ids.includes(id))) : ids;
        panelAppsInitialized = ids.length > 0;
        if (JSON.stringify(next) !== JSON.stringify(previous)) {
            recentPanelApps = next;
        }
    }

    component RoleData: QtObject {
        property string itemId
    }

    // Keep the native models and delegates. The proxies only change presentation order.
    // 保留原生模型和委托，代理只改变显示顺序。
    component OrderedItems: SortFilterProxyModel {
        id: ordered
        required property var order
        required property GridView grid
        property var recentApps: []
        property bool reversed: false
        onOrderChanged: invalidateSorter()
        onRecentAppsChanged: invalidateSorter()
        onReversedChanged: invalidateSorter()

        function position(rawId: string): int {
            const id = collection.stableId(rawId);
            const saved = order.indexOf(id);
            if (saved >= 0) {
                return saved;
            }
            const recent = recentApps.indexOf(id);
            if (recent < 0) {
                return order.length;
            }
            return reversed ? order.length + recentApps.length - recent : recent - recentApps.length;
        }

        sorters: FunctionSorter {
            function compare(left: RoleData, right: RoleData): int {
                return ordered.position(left.itemId) - ordered.position(right.itemId);
            }
        }
    }

    ListModel { id: emptyModel }

    OrderedItems {
        id: panelModel
        model: collection.nativePanelModel ?? emptyModel
        grid: collection.panelGrid
        order: collection.panelOrder
        recentApps: collection.recentPanelApps
        reversed: collection.tray?.plasmoid?.formFactor !== PlasmaCore.Types.Vertical && grid?.effectiveLayoutDirection === Qt.RightToLeft
    }
    OrderedItems { id: collectionModel; model: collection.nativeCollectionModel ?? emptyModel; grid: collection.collectionGrid; order: collection.collectionOrder }

    Binding { target: collection.panelGrid; property: "model"; value: panelModel; when: collection.ready }
    Binding { target: collection.collectionGrid; property: "model"; value: collectionModel; when: collection.ready }
    Binding { target: collection.arrow; property: "visible"; value: true; when: collection.ready && collection.arrow !== null }

    readonly property bool collectionOpen: trayState?.expanded === true && !trayState.activeApplet

    // Plasma normally excludes intrinsically hidden items, even when configured as hidden.
    // Plasma 通常会排除自身处于隐藏状态的项目，即使它们也在配置中设为隐藏。
    DelegateModel { id: nativeRows; model: collection.nativeCollectionModel?.sourceModel ?? null }
    DelegateModel { id: nativePanelRows; model: collection.nativePanelModel ?? null }

    Connections {
        target: collection.panelGrid
        function onCountChanged(): void { Qt.callLater(collection.syncRecentPanelApps); }
    }

    Connections {
        target: nativeRows.model
        enabled: collection.gHelperPlacement !== ""
        function onRowsInserted(): void { Qt.callLater(collection.refreshFilters); }
        function onModelReset(): void { Qt.callLater(collection.refreshFilters); }
    }

    function filterPanelRow(row, parentIndex): bool {
        const item = row < nativeRows.items.count ? nativeRows.items.get(row).model : null;
        if (gHelperPlacement && item?.canRender && stableId(item.itemId ?? "") === gHelperId) {
            return gHelperPlacement === "panel";
        }
        return nativePanelFilter(row, parentIndex);
    }

    function filterCollectionRow(row, parentIndex): bool {
        const item = row < nativeRows.items.count ? nativeRows.items.get(row).model : null;
        if (gHelperPlacement && item?.canRender && stableId(item.itemId ?? "") === gHelperId) {
            return gHelperPlacement === "collection";
        }
        if (nativeCollectionFilter(row, parentIndex)) {
            return true;
        }
        if (explicitlyCollected.length === 0 || row >= nativeRows.items.count) {
            return false;
        }
        return item?.effectiveStatus === PlasmaCore.Types.HiddenStatus && item.canRender
            && explicitlyCollected.includes(stableId(item.itemId));
    }

    onExplicitlyCollectedChanged: Qt.callLater(refreshFilters)
    onGHelperPlacementChanged: Qt.callLater(refreshFilters)

    Binding {
        target: collection.nativePanelModel
        property: "dynamicSortFilter"
        value: true
        when: collection.ready && collection.collectionOpen
    }

    Binding {
        target: collection.nativeCollectionModel
        property: "dynamicSortFilter"
        value: true
        when: collection.ready && collection.collectionOpen
    }

    Binding {
        target: collection.collectionGrid?.Window.window ?? null
        property: "hideOnWindowDeactivate"
        value: false
        when: collection.drag !== null && collection.collectionOpen
    }

    Component.onCompleted: {
        migrateSavedIds();
        nativePanelFilter = nativePanelModel.filterRowCallback;
        nativeCollectionFilter = nativeCollectionModel.filterRowCallback;
        nativePanelModel.filterRowCallback = filterPanelRow;
        nativeCollectionModel.filterRowCallback = filterCollectionRow;
        initialized = true;
        Qt.callLater(syncRecentPanelApps);
    }

    Component.onDestruction: {
        initialized = false;
        if (panelGrid?.model === panelModel && nativePanelModel) {
            panelGrid.model = nativePanelModel;
        }
        if (collectionGrid?.model === collectionModel && nativeCollectionModel) {
            collectionGrid.model = nativeCollectionModel;
        }
        if (nativePanelModel && nativePanelFilter) {
            nativePanelModel.filterRowCallback = nativePanelFilter;
        }
        if (nativeCollectionModel && nativeCollectionFilter) {
            nativeCollectionModel.filterRowCallback = nativeCollectionFilter;
        }
    }

    DelegateModel { id: panelRows; model: collection.ready ? panelModel : null }
    DelegateModel { id: collectionRows; model: collection.ready ? collectionModel : null }

    function insertAt(grid, point): int {
        if (point === null) {
            return grid.count;
        }
        const local = grid.contentItem.mapFromItem(grid, point.x, point.y);
        const index = grid.indexAt(local.x, local.y);
        const cell = index >= 0 ? grid.itemAtIndex(index) : null;
        if (!cell) {
            return grid.count;
        }
        const vertical = grid.flow === GridView.TopToBottom
            ? grid.height >= 2 * grid.cellHeight : grid.width < 2 * grid.cellWidth;
        const reversed = vertical ? grid.verticalLayoutDirection === GridView.BottomToTop
            : grid.effectiveLayoutDirection === Qt.RightToLeft;
        const after = vertical ? local.y >= cell.y + cell.height / 2 : local.x >= cell.x + cell.width / 2;
        return index + (after !== reversed ? 1 : 0);
    }

    function finishDrop(moved, target, point): void {
        if (!ready || !target) {
            return;
        }

        const hidden = target === collectionGrid;
        const rows = hidden ? collectionRows.items : panelRows.items;
        const ids = [];
        for (let i = 0; i < rows.count; ++i) {
            ids.push(stableId(rows.get(i).model.itemId ?? ""));
        }
        let position = insertAt(target, point);
        const previous = ids.indexOf(moved.itemId);
        if (previous >= 0) {
            ids.splice(previous, 1);
            if (previous < position) {
                --position;
            }
        }
        ids.splice(position, 0, moved.itemId);

        const saved = readOrders(configuration.trayCollectionOrder);
        const entry = saved[trayId] ?? {};
        const key = hidden ? "collection" : "panel";
        const other = hidden ? "panel" : "collection";
        entry[key] = uniqueIds(ids.concat(entry[key] ?? []));
        if (moved.source !== target) {
            entry[other] = uniqueIds(entry[other] ?? []).filter(id => id !== moved.itemId);
        }
        saved[trayId] = entry;
        configuration.trayCollectionOrder = JSON.stringify(saved);

        if (moved.source !== target) {
            const shown = shownItems.filter(id => id !== moved.itemId);
            const hiddenItems = collection.hiddenItems.filter(id => id !== moved.itemId);
            (hidden ? hiddenItems : shown).push(moved.itemId);
            if (hidden && trayConfiguration.showAllItems) {
                entry.panel.forEach(id => {
                    if (!hiddenItems.includes(id) && !shown.includes(id)) {
                        shown.push(id);
                    }
                });
                trayConfiguration.showAllItems = false;
            }
            trayConfiguration.shownItems = shown;
            trayConfiguration.hiddenItems = hiddenItems;
            Qt.callLater(refreshFilters);
        }
    }

    function refreshFilters(): void {
        nativePanelModel?.invalidateFilter();
        nativeCollectionModel?.invalidateFilter();
    }

    component GridGestures: Item {
        id: gestures

        required property GridView grid
        readonly property list<Item> loaders: grid?.contentItem?.children.filter(
            item => item instanceof Loader && item.model?.itemId) ?? []

        Instantiator {
            model: gestures.loaders
            delegate: Item {
                id: handle
                required property Item modelData
                parent: modelData
                anchors.fill: parent
                readonly property string itemId: collection.stableId(modelData?.model?.itemId ?? "")

                Drag.active: collection.drag?.origin === handle
                Drag.dragType: Drag.Automatic
                Drag.supportedActions: Qt.MoveAction
                Drag.mimeData: ({ [collection.dragFormat]: collection.trayId })
                Drag.onDragFinished: collection.drag = null

                DragHandler {
                    target: null
                    acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad
                    acceptedButtons: Qt.LeftButton
                    acceptedModifiers: Qt.AltModifier
                    grabPermissions: PointerHandler.CanTakeOverFromAnything
                    onActiveChanged: {
                        if (active && !collection.drag && handle.itemId) {
                            collection.drag = { itemId: handle.itemId, source: gestures.grid, origin: handle };
                        }
                    }
                }

                Component.onDestruction: {
                    if (collection.drag?.origin === handle) {
                        collection.drag = null;
                    }
                }
            }
        }
    }

    GridGestures { grid: collection.panelGrid }
    GridGestures { grid: collection.collectionGrid }

    component TrayDropArea: DropArea {
        required property Item grid
        anchors.fill: parent
        z: 1000
        onEntered: event => {
            event.accepted = collection.drag !== null && event.formats.includes(collection.dragFormat)
                && event.getDataAsString(collection.dragFormat) === collection.trayId;
        }
        onDropped: event => {
            if (!collection.drag) {
                return;
            }
            const target = grid ?? (collection.drag.source === collection.collectionGrid
                ? collection.panelGrid : collection.collectionGrid);
            Qt.callLater(collection.finishDrop, collection.drag, target, grid ? Qt.point(event.x, event.y) : null);
            event.accept(Qt.MoveAction);
        }
    }

    TrayDropArea { parent: collection.panelGrid; grid: collection.panelGrid }
    TrayDropArea { id: collectionDropArea; parent: collection.collectionGrid; grid: collection.collectionGrid }
    TrayDropArea { parent: collection.arrow; grid: null }

    Instantiator {
        model: collection.arrow?.children.filter(child => child instanceof Kirigami.Icon) ?? []
        delegate: Binding {
            required property Item modelData
            target: modelData
            property: "visible"
            value: false
        }
    }

    Item {
        id: arrows
        parent: collection.arrow ?? collection
        anchors.centerIn: parent
        width: Math.min(collection.arrow?.width ?? 0, collection.arrow?.height ?? 0, 16)
        height: width
        visible: collection.arrow !== null
        rotation: {
            const location = collection.tray?.plasmoid?.location;
            const angle = location === PlasmaCore.Types.TopEdge ? 0 : location === PlasmaCore.Types.LeftEdge ? -90
                : location === PlasmaCore.Types.RightEdge ? 90 : 180;
            return angle + (collection.trayState?.expanded ? 180 : 0);
        }
        Repeater {
            model: 2
            delegate: Kirigami.Icon {
                required property int index
                width: arrows.width
                height: width / 2
                y: arrows.height * (0.10 + index * 0.30)
                source: "go-down-symbolic"
            }
        }
    }

    Rectangle {
        parent: collection.collectionGrid
        anchors.fill: parent
        anchors.margins: Kirigami.Units.largeSpacing
        visible: collection.collectionOpen && collection.collectionGrid?.count === 0
        readonly property bool hovered: collectionDropArea.containsDrag
        radius: Kirigami.Units.cornerRadius
        color: Qt.alpha(Kirigami.Theme.highlightColor, hovered ? 0.20 : 0.06)
        border.color: Qt.alpha(Kirigami.Theme.highlightColor, hovered ? 0.8 : 0.25)

        PlasmaComponents.Label {
            anchors.centerIn: parent
            width: Math.max(0, parent.width - Kirigami.Units.largeSpacing * 2)
            horizontalAlignment: Text.AlignHCenter
            wrapMode: Text.WordWrap
            text: i18n("将图标拖到这里收纳\n按住 Alt 拖动可排序、收纳或设为常驻")
        }
    }
}