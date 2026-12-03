/*
    SPDX-FileCopyrightText: 2012-2016 Eike Hein <hein@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/
pragma ComponentBehavior: Bound

// Dock 小组件入口：连接任务模型、应用布局、背景和同面板的其他小组件。
// Dock widget entry point connecting the task model, application layout, background, and other widgets on the panel.
import QtQuick
import QtQuick.Layouts
import QtQuick.Window
import QtQml.Models

import org.kde.plasma.plasmoid
import org.kde.plasma.components as PlasmaComponents3
import org.kde.plasma.core as PlasmaCore
import org.kde.ksvg as KSvg
import org.kde.plasma.private.mpris as Mpris
import org.kde.kirigami as Kirigami

import org.kde.plasma.workspace.trianglemousefilter

import org.kde.taskmanager as TaskManager
import "code/LayoutMetrics.js" as LayoutMetrics
import "code/TaskTools.js" as TaskTools
import org.kde.plasma.workspace.dbus as DBus

PlasmoidItem {
    id: tasks

    // 小组件自行绘制程序坞背景，桌面容器无需再画一层外框。
    // The widget draws its own background, so the desktop containment need not add a frame.
    Plasmoid.backgroundHints: PlasmaCore.Types.NoBackground

    Binding {
        target: Plasmoid
        property: "title"
        value: i18n("程序坞应用区")
        when: Plasmoid.containment?.pluginName === "org.plasma_desktop.dockcontainment"
    }

    // 优先使用 Plasma 面板的停靠边缘判断方向，独立窗口则根据容器尺寸判断。
    // Use the Plasma panel edge to determine orientation when available, or the containment size in a standalone window.
    readonly property bool vertical: {
        if (Plasmoid.location === PlasmaCore.Types.LeftEdge || Plasmoid.location === PlasmaCore.Types.RightEdge) {
            return true;
        }
        if (Plasmoid.location === PlasmaCore.Types.TopEdge || Plasmoid.location === PlasmaCore.Types.BottomEdge) {
            return false;
        }
        if (Plasmoid.formFactor === PlasmaCore.Types.Vertical) {
            return true;
        }
        if (Plasmoid.formFactor === PlasmaCore.Types.Horizontal) {
            return false;
        }
        if (parent && parent.height > 0 && parent.width > 0) {
            return parent.height > parent.width;
        }
        return false;
    }

    readonly property int effectiveLocation: {
        if (Plasmoid.location === PlasmaCore.Types.LeftEdge || Plasmoid.location === PlasmaCore.Types.RightEdge
            || Plasmoid.location === PlasmaCore.Types.TopEdge || Plasmoid.location === PlasmaCore.Types.BottomEdge) {
            return Plasmoid.location;
        }
        if (vertical) {
            if (tasks.window && tasks.window.screen) {
                const panelCenterX = tasks.window.x + tasks.window.width / 2;
                const screenCenterX = (tasks.window.screen.virtualX || 0) + tasks.window.screen.width / 2;
                return panelCenterX < screenCenterX ? PlasmaCore.Types.LeftEdge : PlasmaCore.Types.RightEdge;
            }
            return PlasmaCore.Types.LeftEdge;
        }
        if (tasks.window && tasks.window.screen) {
            const panelCenterY = tasks.window.y + tasks.window.height / 2;
            const screenCenterY = (tasks.window.screen.virtualY || 0) + tasks.window.screen.height / 2;
            return panelCenterY < screenCenterY ? PlasmaCore.Types.TopEdge : PlasmaCore.Types.BottomEdge;
        }
        return PlasmaCore.Types.BottomEdge;
    }

    // For making a bottom to top layout since qml flow can't do that.
    // We just hang the task manager upside down to achieve that.
    // This mirrors the tasks and group dialog as well, so we un-rotate them
    // to fix that (see Task.qml and GroupDialog.qml).
    // QML Flow 不支持自下而上排列，所以将任务管理器倒转。任务和组对话框也随之倒转，分别在 Task.qml 和 GroupDialog.qml 中转回去。
    rotation: Plasmoid.configuration.reverseMode && vertical ? 180 : 0

    readonly property bool shouldShrinkToZero: tasksCount === 0
    readonly property bool iconsOnly: true

    property Task toolTipOpenedByClick
    property Task toolTipAreaItem

    readonly property Component contextMenuComponent: Qt.createComponent("ContextMenu.qml")
    readonly property Component pulseAudioComponent: Qt.createComponent("PulseAudio.qml")

    property alias taskList: taskList

    preferredRepresentation: fullRepresentation

    readonly property int preferredIconSize: Plasmoid.configuration.iconSize || 48
    readonly property int configuredIconSpacing: (Plasmoid.configuration.iconSpacing !== undefined && Plasmoid.configuration.iconSpacing >= 0)
        ? Plasmoid.configuration.iconSpacing
        : 4
    readonly property int configuredHorizontalPadding: Plasmoid.configuration.horizontalPadding !== undefined
        ? Plasmoid.configuration.horizontalPadding
        : 10
    // 设置值是额外留白，指示点与边框所需的空间另由布局计算。
    // The setting adds extra padding. The layout separately accounts for the indicator dots and border.
    readonly property int configuredVerticalPadding: 4 + (Plasmoid.configuration.verticalPadding ?? 0)
    readonly property int configuredElevation: Plasmoid.configuration.elevation !== undefined
        ? Plasmoid.configuration.elevation
        : 8
    readonly property int horizontalPadding: Math.round(configuredHorizontalPadding * dockScale)
    readonly property int verticalPadding: Math.round(configuredVerticalPadding * dockScale)
    readonly property real elevation: configuredElevation * dockScale
    readonly property int containerBackgroundType: Plasmoid.configuration.containerBackgroundType !== undefined
        ? Plasmoid.configuration.containerBackgroundType
        : 0
    readonly property color containerBackgroundColor: Plasmoid.configuration.containerBackgroundColor || "#202024"
    readonly property real glassEdge: Plasmoid.configuration.liquidGlassEdge / 100
    readonly property int configuredBorderWidth: containerBackgroundType === 4
        ? (glassEdge > 0 ? 1 : 0) : (Plasmoid.configuration.containerBorderWidth ?? 1)
    readonly property int containerBorderWidth: configuredBorderWidth > 0
        ? (containerBackgroundType === 4 ? 1 : Math.max(1, Math.round(configuredBorderWidth * dockScale))) : 0
    readonly property color containerBorderColor: Plasmoid.configuration.containerBorderColor || "#38ffffff"
    readonly property color runningIndicatorColor: Plasmoid.configuration.runningIndicatorColor || "#2689c7"
    readonly property bool showUnpinnedApps: Plasmoid.configuration.showUnpinnedApps
    readonly property real backgroundOpacity: Plasmoid.configuration.blurOpacity ?? 0.35
    readonly property real blurSaturation: (Plasmoid.configuration.blurSaturation !== undefined)
        ? Plasmoid.configuration.blurSaturation
        : 1.3
    readonly property real blurContrast: (Plasmoid.configuration.blurContrast !== undefined)
        ? Plasmoid.configuration.blurContrast
        : 1.0
    readonly property real blurBrightness: (Plasmoid.configuration.blurBrightness !== undefined)
        ? Plasmoid.configuration.blurBrightness
        : 1.0
    readonly property bool zoomEnabled: Plasmoid.configuration.zoomEnabled !== undefined
        ? Plasmoid.configuration.zoomEnabled
        : true
    readonly property real configuredZoomMultiplier: Plasmoid.configuration.zoomMultiplier !== undefined
        ? Plasmoid.configuration.zoomMultiplier
        : 1.5
    readonly property int zoomBlastRadius: Plasmoid.configuration.zoomBlastRadius !== undefined
        ? Plasmoid.configuration.zoomBlastRadius
        : 2
    readonly property int configuredHoverElevation: Plasmoid.configuration.hoverElevation !== undefined
        ? Plasmoid.configuration.hoverElevation
        : 12
    readonly property real hoverElevation: configuredHoverElevation * dockScale
    readonly property int zoomAnimationType: Plasmoid.configuration.zoomAnimationType !== undefined
        ? Plasmoid.configuration.zoomAnimationType
        : 0

    property int hoveredTaskIndex: -1
    property real continuousHoverPosition: -1.0
    property real dockHoverProgress: 0.0

    SpringAnimation {
        id: dockSpringAnim
        target: tasks
        property: "dockHoverProgress"
        spring: 7.5
        damping: 0.55
        epsilon: 0.002
    }

    NumberAnimation {
        id: dockSmoothAnim
        target: tasks
        property: "dockHoverProgress"
        duration: 260
        easing.type: Easing.OutCubic
    }

    Behavior on dockHoverProgress {
        animation: tasks.zoomAnimationType === 1 ? dockSmoothAnim : dockSpringAnim
    }

    onDockHoverProgressChanged: {
        if (dockHoverProgress <= 0.0) {
            continuousHoverPosition = -1.0;
            hoveredTaskIndex = -1;
        }
    }

    function magnificationFactorForIndex(index: int): real {
        if (!zoomEnabled || dragSource || panelWidgets.draggedSlot || dockHoverProgress <= 0.0 || continuousHoverPosition < -0.5) {
            return 0.0;
        }
        const dist = Math.abs(index - continuousHoverPosition);
        const maxReach = zoomBlastRadius + 0.5;
        if (dist >= maxReach) {
            return 0.0;
        }
        const u = dist / maxReach;
        const linearFalloff = 1.0 - u;
        const smoothTail = 0.5 * (1.0 + Math.cos(Math.PI * u));
        const waveFactor = (0.6 * linearFalloff + 0.4 * smoothTail) * linearFalloff;
        return dockHoverProgress * waveFactor;
    }

    Timer {
        id: resetHoverTimer
        interval: 140
        onTriggered: {
            tasks.dockHoverProgress = 0.0;
        }
    }

    function setHoverPosition(index: int, offsetRatio: real): void {
        if (editingPanel || dragSource || panelWidgets.draggedSlot) {
            return;
        }
        resetHoverTimer.stop();
        tasks.dockHoverProgress = 1.0;
        hoveredTaskIndex = index;
        const clampedOffset = Math.max(-0.5, Math.min(0.5, offsetRatio));
        continuousHoverPosition = index + clampedOffset;
    }

    function setHoveredTask(index: int): void {
        setHoverPosition(index, 0.0);
    }

    function clearHoveredTask(index: int): void {
        if (hoveredTaskIndex === index) {
            resetHoverTimer.restart();
        }
    }

    readonly property real runningIndicatorSize: 4 * dockScale
    readonly property real runningIndicatorGap: 2 * dockScale
    readonly property real crossAxisPadding: configuredCrossAxisPadding * dockScale
    // Keep both sides inside the border. The outer side also fits the running dot and its gap.
    // 两侧都留出边框所需的空间；靠屏幕边缘的一侧还要容纳运行圆点和间隔。
    readonly property int configuredCrossAxisPadding: Math.max(configuredBorderWidth + 1,
        vertical ? configuredHorizontalPadding : configuredVerticalPadding)
    readonly property int configuredIndicatorSidePadding: Math.max(configuredCrossAxisPadding, 4 + 2 + configuredBorderWidth + 1)
    readonly property real indicatorSidePadding: (configuredIndicatorSidePadding
        + (panelThickness > 0 ? configuredElevation : 0)) * dockScale
    readonly property var panelWindow: panelWidgets.layout ? tasks.Window.window : null
    readonly property int panelThickness: panelWindow?.thickness ?? 0
    // The capsule fills the configured thickness; Plasma's own floating margins stay outside it.
    // 胶囊背景占满面板设置的厚度，Plasma 自己的浮动边距仍在背景外。
    readonly property real capsuleThickness: panelThickness > 0 ? panelThickness : iconSize + crossAxisPadding + indicatorSidePadding
    readonly property real capsuleElevation: panelThickness > 0 ? 0 : elevation
    readonly property real laneCenterOffset: (indicatorSidePadding - crossAxisPadding) / 2

    // Size resting icons from the visible thickness. Never reserve full animation travel in the base layout.
    // 静止图标按可见厚度计算，不为完整的动画行程预留一大片空白。
    readonly property int baseCapsuleThickness: preferredIconSize + configuredCrossAxisPadding
        + configuredIndicatorSidePadding + configuredElevation
    readonly property real configuredBounceHeight: Math.max(preferredIconSize * 0.22,
        configuredCrossAxisPadding + preferredIconSize * 0.05)
    readonly property int targetThickness: panelThickness || Math.ceil((baseCapsuleThickness - configuredCrossAxisPadding
        + Math.max(configuredCrossAxisPadding, configuredBounceHeight + (zoomEnabled
            ? preferredIconSize * (configuredZoomMultiplier - 1) + configuredHoverElevation : 0)) + 1) * dockScale)

    // Floating panels may draw into the inner margin, but Wayland clips at the surface edge.
    // 浮动面板可以画到内侧浮动留白里，但不能超出 Wayland 窗口边界。
    readonly property real innerFloatingSpace: {
        if (!panelWindow || !containmentItem || panelThickness <= 0) {
            return 0;
        }
        const pos = containmentItem.Kirigami.ScenePosition;
        const room = effectiveLocation === PlasmaCore.Types.LeftEdge ? panelWindow.width - pos.x - panelThickness
            : effectiveLocation === PlasmaCore.Types.RightEdge ? pos.x
            : effectiveLocation === PlasmaCore.Types.TopEdge ? panelWindow.height - pos.y - panelThickness : pos.y;
        return Math.max(0, room);
    }
    readonly property real innerCapsuleSpace: (capsuleThickness - iconSize) / 2 - laneCenterOffset
    readonly property real inwardAnimationRoom: panelThickness > 0
        ? Math.max(0, innerCapsuleSpace + innerFloatingSpace - 1) : Infinity
    readonly property real bounceHeight: innerFloatingSpace > 1
        ? Math.max(configuredBounceHeight * dockScale, innerCapsuleSpace + Math.min(innerFloatingSpace - 1, 4 * dockScale))
        : configuredBounceHeight * dockScale
    readonly property real hoverScale: {
        const reach = iconSize * (zoomMultiplier - 1) + hoverElevation;
        // Keep some travel available when hover and bounce run together.
        // 悬停和弹跳同时播放时，为弹跳留出一小段位移。
        return reach > 0 ? Math.min(1, inwardAnimationRoom * 0.8 / reach) : 1;
    }

    readonly property int dividerSpan: Math.round(16 * dockScale)
    readonly property bool editingPanel: panelWidgets.editing
    readonly property color dockSeparatorColor: Plasmoid.configuration.dockSeparatorColor || "#808080"
    readonly property list<string> dockSeparatorApps: Plasmoid.configuration.dockSeparatorApps ?? []

    // 保留 TasksModel 的原始行号，只用可见任务计算程序坞尺寸和快捷键顺序。
    // Preserve the original TasksModel row numbers but use only visible tasks to size the Dock and order shortcuts.
    readonly property list<Task> visibleTasks: Array.from(taskList.children)
        .filter(item => item instanceof Task && item.shownInDock).sort((first, second) => first.index - second.index)
    readonly property var flowItems: panelWidgets.flowItems
    readonly property list<Task> dividerTasks: {
        // 分隔线随应用排序移动，同一应用有多个窗口时只画在第一个图标前。
        // Separators follow the application order. For apps with multiple windows, draw the separator only before the first icon.
        const remaining = new Set(dockSeparatorApps);
        return visibleTasks.filter((task, index) => remaining.delete(task.separatorKey)
            && (index > 0 || hasWidgetBeforeFirstTask));
    }
    readonly property bool hasWidgetBeforeFirstTask: panelWidgets.hasWidgetBeforeFirstTask
    readonly property bool hasWidgetAfterLastTask: panelWidgets.hasWidgetAfterLastTask
    readonly property bool showDividerAfterApps: visibleTasks.length > 0 && hasWidgetAfterLastTask
        && Plasmoid.configuration.dockSeparatorAfterApps

    Plasmoid.contextualActions: [
        PlasmaCore.Action {
            readonly property Task firstTask: tasks.visibleTasks[0] ?? null
            readonly property bool hasSeparator: !!firstTask?.separatorKey
                && tasks.dockSeparatorApps.includes(firstTask.separatorKey)

            visible: tasks.hasWidgetBeforeFirstTask && !!firstTask?.separatorKey
            text: hasSeparator ? i18n("删除应用区前的分隔线") : i18n("在应用区前添加分隔线")
            onTriggered: tasks.toggleDockSeparator(firstTask)
        },
        PlasmaCore.Action {
            visible: tasks.hasWidgetAfterLastTask && tasks.visibleTasks.length > 0
            text: tasks.showDividerAfterApps ? i18n("删除应用区后的分隔线") : i18n("在应用区后添加分隔线")
            onTriggered: Plasmoid.configuration.dockSeparatorAfterApps = !Plasmoid.configuration.dockSeparatorAfterApps
        }
    ]

    function toggleDockSeparator(task: Task): void {
        const key = task?.separatorKey;
        if (!key) {
            return;
        }
        const index = visibleTasks.findIndex(item => item.separatorKey === key);
        if (visibleTasks[index] !== task) {
            return;
        }
        if (dockSeparatorApps.includes(key)) {
            Plasmoid.configuration.dockSeparatorApps = dockSeparatorApps.filter(app => app !== key);
        } else if (index > 0 || hasWidgetBeforeFirstTask) {
            Plasmoid.configuration.dockSeparatorApps = [...dockSeparatorApps, key];
        }
    }

    readonly property real screenAvailableLength: {
        let fullLength = 0;
        if (tasks.window && tasks.window.screen) {
            fullLength = vertical ? tasks.window.screen.height : tasks.window.screen.width;
        } else if (Plasmoid.containment && Plasmoid.containment.screenGeometry) {
            fullLength = vertical ? Plasmoid.containment.screenGeometry.height : Plasmoid.containment.screenGeometry.width;
        }
        if (fullLength <= 0) {
            fullLength = vertical ? (parent ? parent.height : 1080) : (parent ? parent.width : 1920);
        }
        // Reserve a 48px safety margin so the dock never touches the screen corners
        // 预留 48 像素的安全边距，避免 Dock 碰到屏幕角落。
        return Math.max(300, fullLength - 48);
    }

    readonly property real zoomFactorSum: {
        let sum = 1.0;
        const maxReach = zoomBlastRadius + 0.5;
        for (let d = 1; d <= zoomBlastRadius; ++d) {
            const u = d / maxReach;
            const linearFalloff = 1.0 - u;
            const smoothTail = 0.5 * (1.0 + Math.cos(Math.PI * u));
            sum += 2.0 * ((0.6 * linearFalloff + 0.4 * smoothTail) * linearFalloff);
        }
        return sum;
    }

    readonly property real configuredZoomSpanFactor: zoomEnabled
        ? ((configuredZoomMultiplier - 1.0) * 1.0 * zoomFactorSum)
        : 0.0

    readonly property real configuredLengthOverhead: {
        const pad = (vertical ? configuredVerticalPadding
            : configuredIconSpacing + (containerBackgroundType === 1 ? 0 : configuredBorderWidth)) * 2;
        const widgetDividers = panelWidgets.outsideSlots.reduce((count, slot) => {
            const id = String(slot.applet.Plasmoid.id);
            return count + Number(panelWidgets.dividerWidgets.includes(id)) + Number(panelWidgets.dividerWidgetsAfter.includes(id));
        }, 0);
        const div = (dividerTasks.length + panelWidgets.inlineDividerCount + widgetDividers + Number(showDividerAfterApps)) * 16;
        const sp = Math.max(0, flowItems.length + panelWidgets.outsideSlots.length - 1) * configuredIconSpacing;
        return pad + div + sp;
    }

    readonly property int iconSize: {
        // Reserve one icon slot per external applet without depending on its icon-size-driven geometry.
        // 为每个外部小组件预留一个图标位，避免依赖由图标大小决定的小组件几何尺寸。
        const divisor = flowItems.length + panelWidgets.outsideSlots.length + configuredZoomSpanFactor
            + configuredLengthOverhead / preferredIconSize;
        const lengthLimit = tasksCount > 0 && divisor > 0
            ? Math.max(1, (screenAvailableLength - (zoomEnabled ? 24 : 0)) / divisor) : preferredIconSize;
        const thicknessLimit = panelThickness > 0
            ? preferredIconSize * panelThickness / baseCapsuleThickness : preferredIconSize;
        return Math.max(1, Math.floor(Math.min(lengthLimit, thicknessLimit)));
    }

    readonly property real dockScale: iconSize / preferredIconSize
    readonly property real zoomMultiplier: zoomEnabled ? configuredZoomMultiplier : 1.0
    readonly property int iconSpacing: Math.round(configuredIconSpacing * dockScale)

    readonly property int tasksCount: visibleTasks.length
    readonly property real tasksLength: tasksCount > 0
        ? (tasksCount * iconSize + Math.max(0, flowItems.length - 1) * iconSpacing
            + dividerTasks.length * dividerSpan + panelWidgets.inlineSpan)
        : 0

    readonly property real maxExtraSpan: {
        if (!zoomEnabled) {
            return 0;
        }
        if (panelWidgets.backgroundHost) {
            return Math.max(0, (vertical ? taskList.implicitHeight : taskList.implicitWidth) - tasksLength);
        }
        return Math.ceil(iconSize * configuredZoomSpanFactor) + 24;
    }

    readonly property real dockWidth: {
        if (shouldShrinkToZero) {
            return Kirigami.Units.gridUnit;
        }
        return vertical ? targetThickness : Math.min(screenAvailableLength,
            tasksLength + panelWidgets.startPadding + panelWidgets.endPadding + maxExtraSpan);
    }
    readonly property real dockHeight: {
        if (shouldShrinkToZero) {
            return Kirigami.Units.gridUnit;
        }
        return vertical ? Math.min(screenAvailableLength,
            tasksLength + panelWidgets.startPadding + panelWidgets.endPadding + maxExtraSpan) : targetThickness;
    }

    width: (vertical && parent) ? parent.width : dockWidth
    height: (!vertical && parent) ? parent.height : dockHeight
    implicitWidth: dockWidth
    implicitHeight: dockHeight

    Layout.fillWidth: vertical
    Layout.fillHeight: !vertical

    Layout.alignment: {
        if (!vertical) {
            return effectiveLocation === PlasmaCore.Types.TopEdge ? Qt.AlignTop : Qt.AlignBottom;
        } else {
            return effectiveLocation === PlasmaCore.Types.LeftEdge ? Qt.AlignLeft : Qt.AlignRight;
        }
    }

    Layout.minimumWidth: vertical ? 0 : dockWidth
    Layout.maximumWidth: vertical ? Infinity : dockWidth
    Layout.preferredWidth: dockWidth
    Layout.minimumHeight: vertical ? dockHeight : 0
    Layout.maximumHeight: vertical ? dockHeight : Infinity
    Layout.preferredHeight: dockHeight

    readonly property bool inPanel: Plasmoid.containment?.containmentType === PlasmaCore.Containment.Panel
        || Plasmoid.containment?.containmentType === PlasmaCore.Containment.CustomPanel

    // 只有面板内的程序坞才需要补偿容器内边距，桌面小组件应留在自己的边界内。
    // Compensate for containment padding only in a panel. A desktop widget should stay within its own bounds.
    readonly property Item containmentItem: {
        if (!inPanel) {
            return null;
        }
        let candidate = tasks.parent;
        while (candidate) {
            if (candidate instanceof ContainmentItem) {
                return candidate;
            }
            candidate = candidate.parent;
        }
        return null;
    }

    DockPanelWidgets {
        id: panelWidgets
        dock: tasks
        capsule: tmf
        lane: taskList

        onEditingChanged: {
            if (editing) {
                resetHoverTimer.stop();
                tasks.dockHoverProgress = 0;
            }
        }
        onDraggedSlotChanged: {
            if (draggedSlot) {
                resetHoverTimer.stop();
                tasks.dockHoverProgress = 0;
            }
        }
    }

    readonly property bool controlsPanelBackground: inPanel
        && (panelWidgets.layout !== null || Plasmoid.containment?.applets.length === 1)
    readonly property bool wantsNativeGlassBlur: controlsPanelBackground
        && containerBackgroundType === 4 && Plasmoid.configuration.liquidGlassBlur
    readonly property var nativeBackgroundLayers: wantsNativeGlassBlur
        ? nativePanel.item?.panelBackgroundLayers(panelWidgets.panelViewItem) ?? [] : []
    readonly property bool useNativeGlassBlur: nativeBackgroundLayers.length > 0 && dockBackground.width > 0 && dockBackground.height > 0
    readonly property int screenEdgeDistance: Math.min(64, Plasmoid.configuration.screenEdgeDistance ?? -1)
    readonly property bool useCustomScreenEdgeDistance: panelWidgets.dedicatedPanel && screenEdgeDistance >= 0

    // 用同一主题的留白作为基准，只覆盖 Dock 所在的一边。
    // Start with the theme's padding and override only the edge where the Dock sits.
    Loader {
        id: themeFloatingFrame
        active: tasks.useCustomScreenEdgeDistance
        sourceComponent: KSvg.FrameSvgItem {
            visible: false
            imagePath: "widgets/panel-background"
            prefix: ["floating", ""]
        }
    }

    readonly property var customFloatingPadding: {
        const root = panelWidgets.panelViewItem;
        const frame = themeFloatingFrame.item;
        if (!useCustomScreenEdgeDistance || !root || !panelWindow || !frame) {
            return null;
        }
        const margins = frame.fixedMargins;
        const themed = frame.usedPrefix === "floating";
        return {
            root, window: panelWindow,
            left: effectiveLocation === PlasmaCore.Types.LeftEdge ? screenEdgeDistance : themed ? margins.left : 8,
            top: effectiveLocation === PlasmaCore.Types.TopEdge ? screenEdgeDistance : themed ? margins.top : 8,
            right: effectiveLocation === PlasmaCore.Types.RightEdge ? screenEdgeDistance : themed ? margins.right : 8,
            bottom: effectiveLocation === PlasmaCore.Types.BottomEdge ? screenEdgeDistance : themed ? margins.bottom : 8
        };
    }

    function updateFloatingPadding(): void {
        const padding = customFloatingPadding;
        if (padding) {
            nativePanel.item?.setFloatingPadding(padding.root, padding.window, padding.left, padding.top, padding.right, padding.bottom);
        } else {
            nativePanel.item?.resetFloatingPadding();
        }
    }
    onCustomFloatingPaddingChanged: updateFloatingPadding()

    Loader {
        id: nativePanel
        active: panelWidgets.panelViewItem !== null && (tasks.wantsNativeGlassBlur || tasks.useCustomScreenEdgeDistance)
        source: active ? "DockNativePanel.qml" : ""
        onLoaded: tasks.updateFloatingPadding()
    }

    // PanelView 会自行加上浮动偏移。遮罩先换算到面板未偏移的坐标。
    // PanelView adds the floating offset itself. Give it the mask relative to that origin.
    Binding {
        target: panelWidgets.panelViewItem
        property: "panelMask"
        when: tasks.useNativeGlassBlur
        value: {
            const panel = panelWidgets.panelViewItem;
            const mask = nativePanel.item;
            if (!panel || !mask) {
                return undefined;
            }
            const rect = panelWidgets.sceneBounds(dockBackground, !panelWidgets.backgroundHost && tasks.rotation === 180);
            const offset = panel.floatingTranslucentItemOffset;
            return mask.roundedRect(Qt.rect(rect.x - offset.x, rect.y - offset.y, rect.width, rect.height),
                dockBackground.radius);
        }
    }

    // 原生面板处理模糊与对比度，玻璃底板仍由 Dock 绘制。
    // The native panel handles blur and contrast while the Dock paints the glass surface.
    Binding {
        target: Plasmoid.containment
        property: "backgroundHints"
        value: tasks.useNativeGlassBlur ? PlasmaCore.Types.StandardBackground : PlasmaCore.Types.NoBackground
        when: tasks.controlsPanelBackground
    }

    Instantiator {
        // 保留主题层提供的几何数据，只关闭底板的绘制。
        // Keep the theme layers' geometry while suppressing their artwork.
        model: tasks.nativeBackgroundLayers
        delegate: Binding {
            required property Item modelData
            target: modelData
            property: "opacity"
            value: 0
        }
    }

    Instantiator {
        // PanelView 禁用延伸到屏幕边缘的阴影。用屏幕跨度隐藏四边宿主阴影。
        // PanelView disables shadows reaching a screen edge. Use the screen span to suppress all four host shadows.
        model: ["leftShadowMargin", "rightShadowMargin", "topShadowMargin", "bottomShadowMargin"]
        delegate: Binding {
            required property string modelData
            target: panelWidgets.panelViewItem
            property: modelData
            when: tasks.useNativeGlassBlur
            value: {
                const screen = Plasmoid.containment?.screenGeometry;
                return Math.max(screen?.width ?? 0, screen?.height ?? 0);
            }
        }
    }

    Plasmoid.onUserConfiguringChanged: {
        if (Plasmoid.userConfiguring && groupDialog !== null) {
            groupDialog.visible = false;
        }
    }

    property Item dragSource

    signal requestLayout

    onDragSourceChanged: {
        if (dragSource === null) {
            tasksModel.syncLaunchers();
        } else {
            resetHoverTimer.stop();
            dockHoverProgress = 0;
        }
    }

    function windowsHovered(winIds: var, hovered: bool): DBus.DBusPendingReply {
        if (!Plasmoid.configuration.highlightWindows) {
            return;
        }
        return DBus.SessionBus.asyncCall({service: "org.kde.KWin.HighlightWindow", path: "/org/kde/KWin/HighlightWindow", iface: "org.kde.KWin.HighlightWindow", member: "highlightWindows", arguments: [hovered ? winIds : []], signature: "(as)"});
    }

    function cancelHighlightWindows(): DBus.DBusPendingReply {
        return DBus.SessionBus.asyncCall({service: "org.kde.KWin.HighlightWindow", path: "/org/kde/KWin/HighlightWindow", iface: "org.kde.KWin.HighlightWindow", member: "highlightWindows", arguments: [[]], signature: "(as)"});
    }

    function activateWindowView(winIds: var): DBus.DBusPendingReply {
        if (!effectWatcher.registered) {
            return;
        }
        cancelHighlightWindows();
        return DBus.SessionBus.asyncCall({service: "org.kde.KWin.Effect.WindowView1", path: "/org/kde/KWin/Effect/WindowView1", iface: "org.kde.KWin.Effect.WindowView1", member: "activate", arguments: [winIds.map(s => String(s))], signature: "(as)"});
    }

    function publishIconGeometries(taskItems: /*list<Item> — 任务项列表*/var): void {
        if (TaskTools.taskManagerInstanceCount >= 2) {
            return;
        }
        for (let i = 0; i < taskItems.length - 1; ++i) {
            const task = taskItems[i];

            if (task.shownInDock && !task.model.IsLauncher && !task.model.IsStartup) {
                tasksModel.requestPublishDelegateGeometry(tasksModel.makeModelIndex(task.index),
                    backend.globalRect(task), task);
            }
        }
    }

    readonly property TaskManager.TasksModel tasksModel: TaskManager.TasksModel {
        id: tasksModel

        readonly property int logicalLauncherCount: {
            if (Plasmoid.configuration.separateLaunchers) {
                return launcherCount;
            }

            let startupsWithLaunchers = 0;

            for (let i = 0; i < taskRepeater.count; ++i) {
                const item = taskRepeater.itemAt(i) as Task;

                // During destruction required properties such as item.model can go null for a while,
                // so in paths that can trigger on those moments, they need to be guarded
                // 销毁期间，item.model 等必需属性可能暂时为 null。此时仍可能执行的路径必须先检查它们。
                if (item?.model?.IsStartup && item.model.HasLauncher) {
                    ++startupsWithLaunchers;
                }
            }

            return launcherCount + startupsWithLaunchers;
        }

        virtualDesktop: virtualDesktopInfo.currentDesktop
        screenGeometry: Plasmoid.containment.screenGeometry
        activity: activityInfo.currentActivity

        filterByVirtualDesktop: Plasmoid.configuration.showOnlyCurrentDesktop
        filterByScreen: Plasmoid.configuration.showOnlyCurrentScreen
        filterByActivity: Plasmoid.configuration.showOnlyCurrentActivity
        filterNotMinimized: Plasmoid.configuration.showOnlyMinimized

        hideActivatedLaunchers: tasks.iconsOnly || Plasmoid.configuration.hideLauncherOnStart
        sortMode: sortModeEnumValue(Plasmoid.configuration.sortingStrategy)
        launchInPlace: tasks.iconsOnly && Plasmoid.configuration.sortingStrategy === 1
        separateLaunchers: {
            if (!tasks.iconsOnly && !Plasmoid.configuration.separateLaunchers
                && Plasmoid.configuration.sortingStrategy === 1) {
                return false;
            }

            return true;
        }

        groupMode: groupModeEnumValue(Plasmoid.configuration.groupingStrategy)
        groupInline: !Plasmoid.configuration.groupPopups && !tasks.iconsOnly
        groupingWindowTasksThreshold: (Plasmoid.configuration.onlyGroupWhenFull && !tasks.iconsOnly
            ? LayoutMetrics.optimumCapacity(tasks.width, tasks.height) + 1 : -1)

        onLauncherListChanged: {
            Plasmoid.configuration.launchers = launcherList;
        }

        onGroupingAppIdBlacklistChanged: {
            Plasmoid.configuration.groupingAppIdBlacklist = groupingAppIdBlacklist;
        }

        onGroupingLauncherUrlBlacklistChanged: {
            Plasmoid.configuration.groupingLauncherUrlBlacklist = groupingLauncherUrlBlacklist;
        }

        function sortModeEnumValue(index: int): /*TaskManager.TasksModel.SortMode — 排序模式枚举*/ int {
            switch (index) {
            case 0:
                return TaskManager.TasksModel.SortDisabled;
            case 1:
                return TaskManager.TasksModel.SortManual;
            case 2:
                return TaskManager.TasksModel.SortAlpha;
            case 3:
                return TaskManager.TasksModel.SortVirtualDesktop;
            case 4:
                return TaskManager.TasksModel.SortActivity;
            // 5 is SortLastActivated, skipped
            // 5 对应 SortLastActivated，此处跳过。
            case 6:
                return TaskManager.TasksModel.SortWindowPositionHorizontal;
            default:
                return TaskManager.TasksModel.SortDisabled;
            }
        }

        function groupModeEnumValue(index: int): /*TaskManager.TasksModel.GroupMode — 分组模式枚举*/ int {
            switch (index) {
            case 0:
                return TaskManager.TasksModel.GroupDisabled;
            case 1:
                return TaskManager.TasksModel.GroupApplications;
            }
        }

        Component.onCompleted: {
            launcherList = Plasmoid.configuration.launchers;
            groupingAppIdBlacklist = Plasmoid.configuration.groupingAppIdBlacklist;
            groupingLauncherUrlBlacklist = Plasmoid.configuration.groupingLauncherUrlBlacklist;

            // Only hook up view only after the above churn is done.
            // 等上面的变更都处理完后再连接视图。
            taskRepeater.model = tasksModel;
        }
    }

    readonly property QtObject backend: QtObject {
        id: backend

        signal addLauncher(url url)

        readonly property int none: 0
        readonly property int close: 1
        readonly property int newInstance: 2
        readonly property int toggleMinimized: 3
        readonly property int toggleGrouping: 4
        readonly property int bringToCurrentDesktop: 5

        function globalRect(item) {
            if (!item || !item.window) {
                return Qt.rect(0, 0, 0, 0);
            }
            const pt = item.mapToItem(null, 0, 0);
            return Qt.rect(pt.x, pt.y, item.width, item.height);
        }

        function tryDecodeApplicationsUrl(url) {
            return url;
        }

        function parentPid(pid) {
            return 0;
        }

        function jumpListActions(launcherUrl, parent) {
            return [];
        }

        function placesActions(launcherUrl, showAllPlaces, parent) {
            return [];
        }

        function recentDocumentActions(launcherUrl, parent) {
            return [];
        }

        function setActionGroup(action) {}

        onAddLauncher: url => {
            tasks.addLauncher(url);
        }
    }

    DBus.DBusServiceWatcher {
        id: effectWatcher
        busType: DBus.BusType.Session
        watchedService: "org.kde.KWin.Effect.WindowView1"
    }

    readonly property Component taskInitComponent: Component {
        Timer {
            interval: 200
            running: true

            onTriggered: {
                const task = parent as Task;
                if (task) {
                    tasks.tasksModel.requestPublishDelegateGeometry(task.modelIndex(), tasks.backend.globalRect(task), task);
                }
                destroy();
            }
        }
    }

    Connections {
        target: Plasmoid

        function onLocationChanged(): void {
            if (TaskTools.taskManagerInstanceCount >= 2) {
                return;
            }
            // This is on a timer because the panel may not have
            // settled into position yet when the location prop-
            // erty updates.
            // 使用定时器，因为 location 属性更新时，面板可能还没有移动到最终位置。
            iconGeometryTimer.start();
        }
    }

    Connections {
        target: Plasmoid.containment

        function onScreenGeometryChanged(): void {
            iconGeometryTimer.start();
        }
    }

    Mpris.Mpris2Model {
        id: mpris2Source
    }

    Item {
        anchors.fill: parent

        TaskManager.VirtualDesktopInfo {
            id: virtualDesktopInfo
        }

        TaskManager.ActivityInfo {
            id: activityInfo
            readonly property string nullUuid: "00000000-0000-0000-0000-000000000000"
        }

        Loader {
            id: pulseAudio
            sourceComponent: tasks.pulseAudioComponent
            active: tasks.pulseAudioComponent.status === Component.Ready
        }

        Timer {
            id: iconGeometryTimer

            interval: 500
            repeat: false

            onTriggered: {
                tasks.publishIconGeometries(taskList.children, tasks);
            }
        }

        Binding {
            target: Plasmoid
            property: "status"
            value: (tasksModel.anyTaskDemandsAttention && Plasmoid.configuration.unhideOnAttention
                ? PlasmaCore.Types.NeedsAttentionStatus : PlasmaCore.Types.PassiveStatus)
            restoreMode: Binding.RestoreBinding
        }

        Connections {
            target: Plasmoid.configuration

            function onLaunchersChanged(): void {
                tasksModel.launcherList = Plasmoid.configuration.launchers
            }
            function onGroupingAppIdBlacklistChanged(): void {
                tasksModel.groupingAppIdBlacklist = Plasmoid.configuration.groupingAppIdBlacklist;
            }
            function onGroupingLauncherUrlBlacklistChanged(): void {
                tasksModel.groupingLauncherUrlBlacklist = Plasmoid.configuration.groupingLauncherUrlBlacklist;
            }
        }

        Component {
            id: busyIndicator
            PlasmaComponents3.BusyIndicator {}
        }

        // Save drag data
        // 保存拖动数据。
        Item {
            id: dragHelper

            Drag.dragType: Drag.Automatic
            Drag.supportedActions: Qt.CopyAction | Qt.MoveAction | Qt.LinkAction
            Drag.onDragFinished: dropAction => {
                tasks.dragSource = null;
            }
        }

        KSvg.FrameSvgItem {
            id: taskFrame

            visible: false

            imagePath: "widgets/tasks"
            prefix: TaskTools.taskPrefix("normal", Plasmoid.location)
        }

        MouseHandler {
            id: mouseHandler

            anchors.fill: parent

            target: taskList

            onUrlsDropped: urls => {
                if (tasks.pinApplications(urls)) {
                    return;
                }

                if (!hoveredItem) {
                    return;
                }

                // Otherwise we'll just start a new instance of the application with the URLs as argument,
                // as you probably don't expect some of your files to open in the app and others to spawn launchers.
                // 否则，把这些 URL 作为参数启动一个新的应用实例，因为用户大概不会希望部分文件在应用中打开、另一部分却生成启动器。
                tasksModel.requestOpenUrls((hoveredItem as Task).modelIndex(), urls);
            }
        }

        ToolTipDelegate {
            id: openWindowToolTipDelegate
            visible: false
        }

        ToolTipDelegate {
            id: pinnedAppToolTipDelegate
            visible: false
        }

        TriangleMouseFilter {
            id: tmf
            filterTimeOut: 300
            active: tasks.toolTipAreaItem && tasks.toolTipAreaItem.toolTipOpen
            blockFirstEnter: false

            edge: {
                switch (tasks.effectiveLocation) {
                case PlasmaCore.Types.BottomEdge:
                    return Qt.TopEdge;
                case PlasmaCore.Types.TopEdge:
                    return Qt.BottomEdge;
                case PlasmaCore.Types.LeftEdge:
                    return Qt.RightEdge;
                case PlasmaCore.Types.RightEdge:
                    return Qt.LeftEdge;
                default:
                    return Qt.TopEdge;
                }
            }

            LayoutMirroring.enabled: tasks.shouldBeMirrored(Plasmoid.configuration.reverseMode, Application.layoutDirection, tasks.vertical)

            width: tasks.vertical ? tasks.capsuleThickness : taskList.width + panelWidgets.startPadding + panelWidgets.endPadding
            height: tasks.vertical ? taskList.height + panelWidgets.startPadding + panelWidgets.endPadding : tasks.capsuleThickness

            readonly property bool fillsPanel: tasks.panelThickness > 0 && !!tasks.containmentItem
            readonly property real panelCenterOffset: {
                const containment = tasks.containmentItem;
                if (!fillsPanel || !parent) {
                    return 0;
                }
                const reversed = tasks.rotation === 180;
                const panel = panelWidgets.sceneBounds(containment, false);
                const layout = panelWidgets.sceneBounds(parent, reversed);
                const offset = tasks.vertical ? panel.x - layout.x + (panel.width - layout.width) / 2
                    : panel.y - layout.y + (panel.height - layout.height) / 2;
                return reversed ? -offset : offset;
            }

            anchors {
                horizontalCenter: !tasks.vertical || tmf.fillsPanel ? parent.horizontalCenter : undefined
                verticalCenter: tasks.vertical || tmf.fillsPanel ? parent.verticalCenter : undefined
                alignWhenCentered: false
                horizontalCenterOffset: tasks.vertical ? tmf.panelCenterOffset * (tmf.LayoutMirroring.enabled ? -1 : 1) : 0
                verticalCenterOffset: tasks.vertical ? 0 : tmf.panelCenterOffset
                bottom: !tmf.fillsPanel && !tasks.vertical && tasks.effectiveLocation !== PlasmaCore.Types.TopEdge ? parent.bottom : undefined
                bottomMargin: tasks.capsuleElevation
                top: !tmf.fillsPanel && !tasks.vertical && tasks.effectiveLocation === PlasmaCore.Types.TopEdge ? parent.top : undefined
                topMargin: tasks.capsuleElevation
                left: !tmf.fillsPanel && tasks.vertical && tasks.effectiveLocation === PlasmaCore.Types.LeftEdge ? parent.left : undefined
                leftMargin: tasks.capsuleElevation
                right: !tmf.fillsPanel && tasks.vertical && tasks.effectiveLocation === PlasmaCore.Types.RightEdge ? parent.right : undefined
                rightMargin: tasks.capsuleElevation
            }

            // 程序坞支持纯色、透明、半透明、系统模糊和液态玻璃背景。
            // The Dock supports solid, transparent, translucent, system blur, and liquid glass backgrounds.
            LiquidGlassBackground {
                id: dockBackground
                parent: panelWidgets.backgroundHost ?? tmf
                x: panelWidgets.backgroundRect.x
                y: panelWidgets.backgroundRect.y
                width: panelWidgets.backgroundHost ? panelWidgets.backgroundRect.width : tmf.width
                height: panelWidgets.backgroundHost ? panelWidgets.backgroundRect.height : tmf.height
                radius: Math.min(width, height) / 3
                backgroundType: tasks.containerBackgroundType
                customBackgroundColor: tasks.containerBackgroundColor
                useCustomGlassTint: Plasmoid.configuration.useCustomBackgroundColor
                customBorderWidth: tasks.containerBorderWidth
                customBorderColor: tasks.containerBorderColor
                backgroundOpacity: tasks.backgroundOpacity
                glassHighlight: Plasmoid.configuration.liquidGlassHighlight / 100
                glassEdge: tasks.glassEdge
                blurSaturation: tasks.blurSaturation
                blurContrast: tasks.blurContrast
                blurBrightness: tasks.blurBrightness
                isVertical: tasks.vertical
                z: -1
            }

            Rectangle {
                visible: tasks.showDividerAfterApps
                width: tasks.vertical ? Math.round(tasks.iconSize * 0.55) : 1
                height: tasks.vertical ? 1 : Math.round(tasks.iconSize * 0.55)
                x: tasks.vertical ? taskList.x + (taskList.width - width) / 2
                    : taskList.x + (panelWidgets.tasksMirrored ? -tasks.dividerSpan / 2 : taskList.width + tasks.dividerSpan / 2)
                y: tasks.vertical ? taskList.y + taskList.height + tasks.dividerSpan / 2
                    : taskList.y + (taskList.height - height) / 2
                radius: 0.5
                color: tasks.dockSeparatorColor
            }

            TaskList {
                id: taskList

                vertical: tasks.vertical
                LayoutMirroring.enabled: tasks.shouldBeMirrored(Plasmoid.configuration.reverseMode, Application.layoutDirection, tasks.vertical)
                x: tasks.vertical ? 0 : panelWidgets.startPadding
                y: tasks.vertical ? panelWidgets.startPadding : 0
                anchors.horizontalCenter: tasks.vertical ? parent.horizontalCenter : undefined
                anchors.verticalCenter: tasks.vertical ? undefined : parent.verticalCenter
                anchors.alignWhenCentered: false
                anchors.horizontalCenterOffset: !tasks.vertical ? 0 : tasks.laneCenterOffset
                    * ((tasks.effectiveLocation === PlasmaCore.Types.LeftEdge) !== LayoutMirroring.enabled ? 1 : -1)
                    * (tasks.rotation === 180 ? -1 : 1)
                anchors.verticalCenterOffset: tasks.vertical ? 0 : tasks.laneCenterOffset
                    * (tasks.effectiveLocation === PlasmaCore.Types.TopEdge ? 1 : -1)

                count: tasks.flowItems.length
                iconSpacing: tasks.iconSpacing

                width: tasks.shouldShrinkToZero ? 0 : (tasks.vertical ? tasks.iconSize : Math.max(tasks.tasksLength, implicitWidth))
                height: tasks.shouldShrinkToZero ? 0 : (tasks.vertical ? Math.max(tasks.tasksLength, implicitHeight) : tasks.iconSize)

                onAnimatingChanged: {
                    if (!animating) {
                        tasks.publishIconGeometries(children, tasks);
                    }
                }

                Repeater {
                    id: taskRepeater

                    delegate: Task {
                        tasksRoot: tasks
                    }
                }
            }
        }
    }

    readonly property Component groupDialogComponent: Qt.createComponent("GroupDialog.qml")
    property GroupDialog groupDialog

    readonly property bool supportsLaunchers: true

    function hasLauncher(url: url): bool {
        return tasksModel.launcherPosition(url) !== -1;
    }

    function isApplicationUrl(url: url): bool {
        const value = String(url);
        return /^(?:file:\/\/|applications:).+\.desktop(?:\?[^#]*)?$/i.test(value);
    }

    function pinApplications(urls: var): bool {
        if (urls.length === 0 || !urls.every(url => isApplicationUrl(url))) {
            return false;
        }
        let pinned = false;
        for (const url of urls) {
            pinned = addLauncher(url) || pinned;
        }
        return pinned;
    }

    function addLauncher(url: url): bool {
        return Plasmoid.immutability !== PlasmaCore.Types.SystemImmutable
            && (tasksModel.requestAddLauncher(url) || hasLauncher(url));
    }

    function removeLauncher(url: url): void {
        if (Plasmoid.immutability !== PlasmaCore.Types.SystemImmutable) {
            tasksModel.requestRemoveLauncher(url);
        }
    }

    // This is called by plasmashell in response to a Meta+number shortcut.
    // plasmashell 响应 Meta+数字 快捷键时调用此函数。
    // TODO: Change type to int
    // 待办：将类型改为 int。
    function activateTaskAtIndex(index: var): void {
        if (typeof index !== "number") {
            return;
        }

        const task = visibleTasks[index];
        if (task) {
            TaskTools.activateTask(task.modelIndex(), task.model, null, task, Plasmoid, this, effectWatcher.registered);
        }
    }

    function createContextMenu(rootTask, modelIndex, args = {}) {
        const initialArgs = Object.assign(args, {
            visualParent: rootTask,
            modelIndex,
            mpris2Source,
            backend,
        });
        return contextMenuComponent.createObject(rootTask, initialArgs);
    }

    function shouldBeMirrored(reverseMode, layoutDirection, vertical): bool {
        // LayoutMirroring is only horizontal
        // LayoutMirroring 只支持水平镜像。
        if (vertical) {
            return layoutDirection === Qt.RightToLeft;
        }

        if (layoutDirection === Qt.LeftToRight) {
            return reverseMode;
        }
        return !reverseMode;
    }

    Component.onCompleted: {
        TaskTools.taskManagerInstanceCount += 1;
        requestLayout.connect(iconGeometryTimer.restart);
    }

    Component.onDestruction: {
        TaskTools.taskManagerInstanceCount -= 1;
    }
}
