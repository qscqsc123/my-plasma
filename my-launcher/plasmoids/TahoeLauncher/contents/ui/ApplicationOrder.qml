// SPDX-License-Identifier: GPL-2.0-or-later
import QtQml
import QtQml.Models
import org.kde.plasma.plasmoid

DelegateModel {
    id: order
    property bool useSavedOrder: false

    function applyOrder() {
        const positions = new Map();
        const saved = useSavedOrder ? Plasmoid.configuration.manualAppOrder : [];
        for (let i = 0; i < saved.length; ++i) {
            positions.set(saved[i], i);
        }

        const entries = [];
        for (let i = 0; i < items.count; ++i) {
            const entry = items.get(i);
            entries.push({entry, row: entry.model.index,
                position: positions.get(entry.model.favoriteId) ?? saved.length});
        }
        entries.sort((a, b) => a.position - b.position || a.row - b.row);
        for (let i = 0; i < entries.length; ++i) {
            const current = entries[i].entry.itemsIndex;
            if (current !== i) {
                items.move(current, i, 1);
            }
        }
    }

    function moveApplication(from, to) {
        items.move(from, to, 1);
        const saved = [];
        for (let i = 0; i < items.count; ++i) {
            const id = items.get(i).model.favoriteId;
            if (id) {
                saved.push(id);
            }
        }
        Plasmoid.configuration.manualAppOrder = saved;
    }

    function indexOfApplication(id) {
        for (let i = 0; i < items.count; ++i) {
            if (items.get(i).model.favoriteId === id) {
                return i;
            }
        }
        return -1;
    }

    onModelChanged: Qt.callLater(applyOrder)
    onUseSavedOrderChanged: Qt.callLater(applyOrder)
    Component.onCompleted: Qt.callLater(applyOrder)

    property Connections itemChanges: Connections {
        target: order.items
        function onChanged() { Qt.callLater(order.applyOrder); }
    }

    property Connections settingChanges: Connections {
        target: Plasmoid.configuration
        function onManualAppOrderChanged() { Qt.callLater(order.applyOrder); }
    }
}