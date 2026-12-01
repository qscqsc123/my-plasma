// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

// 调整原生任务图标尺寸，不替换任务模型或交互。
// Resize native task icons while retaining the task model and interactions.
import QtQuick
import QtQuick.Effects
import QtQml.Models
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasmoid

Item {
    id: style

    required property ContainmentItem panel
    required property real rounding

    readonly property var taskManagers: {
        if (!panel || panel.isLoading || rounding <= 0) {
            return [];
        }
        return Array.from(panel.plasmoid.applets)
            .filter(applet => applet.pluginName === "org.kde.plasma.icontasks")
            .map(applet => panel.itemFor(applet))
            .filter(item => item !== null);
    }

    Instantiator {
        model: style.taskManagers

        delegate: Item {
            id: manager
            required property Item modelData
            readonly property Item taskList: modelData?.taskList ?? null
            property list<Item> masks

            function syncMasks(): void {
                const icons = [];
                for (const task of taskList?.children ?? []) {
                    if (!task.tasksRoot || task.inPopup) {
                        continue;
                    }
                    const box = task.children.find(child => typeof child.adjustMargin === "function");
                    const icon = box?.children.find(child => child instanceof Kirigami.Icon);
                    if (icon) {
                        icons.push(icon);
                    }
                }

                const next = [];
                for (const mask of masks) {
                    if (mask && icons.includes(mask.icon)) {
                        next.push(mask);
                    } else if (mask) {
                        mask.destroy();
                    }
                }
                for (const icon of icons) {
                    if (!next.some(mask => mask.icon === icon)) {
                        const mask = iconMask.createObject(manager, { icon });
                        if (mask) {
                            next.push(mask);
                        }
                    }
                }
                masks = next;
            }

            Component.onCompleted: Qt.callLater(syncMasks)
            onTaskListChanged: Qt.callLater(syncMasks)

            Connections {
                target: manager.taskList
                function onChildrenChanged(): void {
                    Qt.callLater(manager.syncMasks);
                }
            }

            component IconMask: Item {
                id: maskItem
                required property Kirigami.Icon icon
                parent: style
                width: icon?.width ?? 0
                height: icon?.height ?? 0
                visible: false
                layer.enabled: true
                layer.smooth: true

                Rectangle {
                    anchors.centerIn: parent
                    width: Math.min(parent.width, parent.height,
                        Math.max(maskItem.icon?.paintedWidth ?? 0, maskItem.icon?.paintedHeight ?? 0))
                    height: width
                    radius: width * style.rounding / 2
                    antialiasing: true
                }

                Binding {
                    target: maskItem.icon?.layer ?? null
                    property: "effect"
                    value: Component {
                        MultiEffect {
                            autoPaddingEnabled: false
                            maskEnabled: true
                            maskSource: maskItem
                        }
                    }
                    when: maskItem.icon !== null
                }

                Binding {
                    target: maskItem.icon?.layer ?? null
                    property: "enabled"
                    value: true
                    when: maskItem.icon !== null
                }
            }

            Component {
                id: iconMask
                IconMask {}
            }
        }
    }
}