// SPDX-License-Identifier: GPL-2.0-or-later
pragma ComponentBehavior: Bound

// 接管原生任务图标的悬停和选中底框，退出时恢复原样。
// Style the native task icons' hover and selection backgrounds, then restore the originals on exit.
import QtQuick
import QtQuick.Effects
import QtQml.Models
import org.kde.kirigami as Kirigami
import org.kde.plasma.plasmoid
import org.kde.ksvg as KSvg

Item {
    id: style

    required property ContainmentItem panel
    required property Item panelBackground
    required property bool active
    required property real rounding

    readonly property var taskManagers: {
        if (!active || !panel || panel.isLoading) {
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
                const frames = [];
                for (const task of taskList?.children ?? []) {
                    if (!task.tasksRoot || task.inPopup) {
                        continue;
                    }
                    const frame = task.children.find(child => child instanceof KSvg.FrameSvgItem
                        && child.imagePath === "widgets/tasks" && child.basePrefix !== undefined);
                    if (frame) {
                        frames.push(frame);
                    }
                }

                const next = [];
                for (const mask of masks) {
                    if (mask && frames.includes(mask.frame)) {
                        next.push(mask);
                    } else if (mask) {
                        mask.destroy();
                    }
                }
                for (const frame of frames) {
                    if (!next.some(mask => mask.frame === frame)) {
                        const mask = frameMask.createObject(manager, { frame });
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

            component FrameMask: Item {
                id: maskItem
                required property KSvg.FrameSvgItem frame
                parent: style.panel
                width: frame?.width ?? 0
                height: frame?.height ?? 0
                readonly property real diameter: Math.min(width, height)
                readonly property real inset: Math.min(4, diameter / 4)
                readonly property rect panelBounds: {
                    const background = style.panelBackground;
                    if (!frame || !background) {
                        return Qt.rect(0, 0, width, height);
                    }
                    // A square inset by this distance clears a quarter-circle corner.
                    // 正方形按此距离内缩，就不会超出四分之一圆形的圆角边界。
                    const radius = Math.max(background.topLeftRadius ?? 0, background.topRightRadius ?? 0,
                        background.bottomLeftRadius ?? 0, background.bottomRightRadius ?? 0);
                    const edge = Math.min(Math.max(inset, Math.ceil(radius * (1 - Math.SQRT1_2))),
                        Math.min(background.width, background.height) / 2);
                    return Qt.rect(background.Kirigami.ScenePosition.x - frame.Kirigami.ScenePosition.x + edge,
                        background.Kirigami.ScenePosition.y - frame.Kirigami.ScenePosition.y + edge,
                        background.width - 2 * edge, background.height - 2 * edge);
                }
                readonly property Item task: frame?.parent ?? null
                readonly property Item iconBox: task?.children.find(child => typeof child.adjustMargin === "function") ?? null
                readonly property Kirigami.Icon icon: iconBox?.children.find(child => child instanceof Kirigami.Icon) ?? null
                visible: false
                layer.enabled: style.rounding > 0
                layer.smooth: true

                Rectangle {
                    readonly property real roundedWidth: maskItem.width + (maskItem.diameter - maskItem.width) * style.rounding
                    readonly property real roundedHeight: maskItem.height + (maskItem.diameter - maskItem.height) * style.rounding
                    readonly property rect bounds: maskItem.panelBounds

                    x: Math.max((maskItem.width - roundedWidth) / 2 + maskItem.inset, bounds.x)
                    y: Math.max((maskItem.height - roundedHeight) / 2 + maskItem.inset, bounds.y)
                    width: Math.max(0, Math.min((maskItem.width + roundedWidth) / 2 - maskItem.inset, bounds.x + bounds.width) - x)
                    height: Math.max(0, Math.min((maskItem.height + roundedHeight) / 2 - maskItem.inset, bounds.y + bounds.height) - y)
                    radius: Math.min(width, height) * style.rounding / 2
                    antialiasing: true
                }

                Binding {
                    target: maskItem.icon
                    property: "scale"
                    value: Math.min(1, maskItem.diameter * 0.72 / Math.max(1,
                        maskItem.icon?.paintedWidth ?? 0, maskItem.icon?.paintedHeight ?? 0))
                    when: maskItem.icon !== null
                }

                Binding {
                    target: maskItem.frame?.layer ?? null
                    property: "effect"
                    value: Component {
                        MultiEffect {
                            autoPaddingEnabled: false
                            maskEnabled: true
                            maskSource: maskItem
                        }
                    }
                    when: style.rounding > 0 && maskItem.frame !== null
                }

                Binding {
                    target: maskItem.frame?.layer ?? null
                    property: "enabled"
                    value: true
                    when: style.rounding > 0 && maskItem.frame !== null
                }
            }

            Component {
                id: frameMask
                FrameMask {}
            }
        }
    }
}