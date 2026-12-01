/*
    SPDX-FileCopyrightText: 2012-2013 Eike Hein <hein@kde.org>
    SPDX-FileCopyrightText: 2024 Nate Graham <nate@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

pragma ComponentBehavior: Bound

// 单个任务委托：应用图标、运行状态、悬停反馈和窗口交互。
// Delegate for a single task, including its application icon, running state, hover feedback, and window interactions.
import QtQuick
import QtQuick.Layouts

import org.kde.plasma.core as PlasmaCore
import org.kde.ksvg as KSvg
import org.kde.plasma.extras as PlasmaExtras
import org.kde.plasma.components as PlasmaComponents3
import org.kde.kirigami as Kirigami
import "code/LayoutMetrics.js" as LayoutMetrics
import "code/TaskTools.js" as TaskTools
import org.kde.plasma.plasmoid
import org.kde.taskmanager as TaskManager

PlasmaCore.ToolTipArea {
    id: task

    activeFocusOnTab: true

    // To achieve a bottom-to-top layout on vertical panels, the task manager
    // is rotated by 180 degrees(see main.qml). This makes the tasks rotated,
    // so un-rotate them here to fix that.
    // 为让垂直面板自下而上排列，任务管理器旋转了 180 度（见 main.qml）。任务也随之旋转，因此在此反向旋转恢复朝向。
    rotation: Plasmoid.configuration.reverseMode && (tasksRoot ? tasksRoot.vertical : false) ? 180 : 0

    readonly property real targetZoomFactor: (!inPopup && tasksRoot) ? tasksRoot.magnificationFactorForIndex(index) : 0.0
    readonly property real zoomFactor: targetZoomFactor

    readonly property real maxElevatedReach: {
        if (!tasksRoot) return 60;
        const extraIconHeight = Math.ceil(tasksRoot.iconSize * ((tasksRoot.zoomMultiplier || 1.5) - 1.0));
        const lift = tasksRoot.hoverElevation !== undefined ? tasksRoot.hoverElevation : 12;
        return extraIconHeight + lift + 16;
    }

    readonly property bool isTaskHovered: (!inPopup && (containsMouse || (taskHoverHandler && taskHoverHandler.hovered)))

    readonly property real effectiveZoom: Math.max(0.0, zoomFactor)
    readonly property real currentScale: 1.0 + ((tasksRoot ? tasksRoot.zoomMultiplier : 1.5) - 1.0) * effectiveZoom
    readonly property real currentHoverLift: (tasksRoot ? tasksRoot.hoverElevation : 12) * effectiveZoom
    readonly property real extraSpan: (tasksRoot && !inPopup)
        ? (tasksRoot.iconSize * (currentScale - 1.0) + (tasksRoot.iconSpacing * 0.5) * effectiveZoom)
        : 0.0

    readonly property bool isPinned: Boolean(model?.IsLauncher || model?.HasLauncher)
    readonly property bool shownInDock: inPopup || tasksRoot.showUnpinnedApps || isPinned
    visible: shownInDock

    readonly property string separatorKey: model?.LauncherUrlWithoutIcon?.toString() || model?.AppId || ""
    readonly property bool isDividerTask: !inPopup && tasksRoot.dividerTasks.includes(task)
    readonly property int dividerOffset: isDividerTask ? tasksRoot.dividerSpan : 0
    readonly property bool dividerOnRight: isDividerTask && !tasksRoot.vertical
        && tasksRoot.shouldBeMirrored(Plasmoid.configuration.reverseMode, Application.layoutDirection, false)

    z: inPopup ? 0 : Math.round(effectiveZoom * 100)

    implicitHeight: inPopup
                    ? LayoutMetrics.preferredHeightInPopup()
                    : tasksRoot.iconSize
    implicitWidth: inPopup
                    ? LayoutMetrics.preferredMaxWidth()
                    : tasksRoot.iconSize

    width: Layout.preferredWidth
    height: Layout.preferredHeight

    Layout.fillWidth: false
    Layout.fillHeight: false
    readonly property int flowIndex: inPopup ? -1 : tasksRoot.flowItems.indexOf(task)
    Layout.column: tasksRoot.vertical || flowIndex < 0 ? 0 : flowIndex
    Layout.row: !tasksRoot.vertical || flowIndex < 0 ? 0 : flowIndex
    Layout.preferredWidth: implicitWidth + (!tasksRoot.vertical ? (extraSpan + dividerOffset) : 0)
    Layout.preferredHeight: implicitHeight + (tasksRoot.vertical ? (extraSpan + dividerOffset) : 0)
    Layout.minimumWidth: Layout.preferredWidth
    Layout.minimumHeight: Layout.preferredHeight
    Layout.maximumWidth: Layout.preferredWidth
    Layout.maximumHeight: Layout.preferredHeight

    required property var model
    required property int index
    required property /*main.qml — Dock 入口中的根项*/ Item tasksRoot

    readonly property TaskManager.TasksModel tasksModel: tasksRoot.tasksModel
    readonly property var backend: tasksRoot.backend

    readonly property int pid: model.AppPid
    readonly property string appName: model.AppName || model.display || ""
    readonly property string appId: model.AppId.replace(/\.desktop/, '')
    readonly property bool isIcon: tasksRoot.iconsOnly || model.IsLauncher
    property bool toolTipOpen: false
    property bool inPopup: false
    property bool isWindow: model.IsWindow
    property int childCount: model.ChildCount
    property int previousChildCount: 0
    property alias labelText: label.text
    property QtObject contextMenu: null
    readonly property bool smartLauncherEnabled: !inPopup
    property QtObject smartLauncherItem: null

    property Item audioStreamIcon: null
    property var audioStreams: []
    property bool delayAudioStreamIndicator: false
    property bool completed: false
    readonly property bool audioIndicatorsEnabled: Plasmoid.configuration.indicateAudioStreams
    readonly property bool tooltipControlsEnabled: Plasmoid.configuration.tooltipControls
    readonly property bool hasAudioStream: audioStreams.length > 0
    readonly property bool playingAudio: hasAudioStream && audioStreams.some(item => !item.corked)
    readonly property bool muted: hasAudioStream && audioStreams.every(item => item.muted)

    readonly property bool highlighted: (inPopup && activeFocus) || (!inPopup && isTaskHovered)
        || (task.contextMenu && task.contextMenu.status === PlasmaExtras.Menu.Open)
        || (!!tasksRoot.groupDialog && tasksRoot.groupDialog.visualParent === task)

    property bool hasAttention: false

    function updateAttention(): void {
        if (!tasksModel) {
            return;
        }

        let att = false;
        try {
            // 1. Direct property check on model
            // 1. 直接检查模型属性。
            if (task.model && task.model.IsDemandingAttention) {
                att = true;
            }

            // 2. Query model role on task's own index
            // 2. 用任务自身的索引查询模型角色。
            const mIdx = task.modelIndex();
            if (!att && mIdx) {
                att = Boolean(tasksModel.data(mIdx, TaskManager.AbstractTasksModel.IsDemandingAttention));
            }

            // 3. Smart launcher urgency
            // 3. 检查智能启动器的紧急提示状态。
            if (!att && task.smartLauncherItem && task.smartLauncherItem.urgent) {
                att = true;
            }

            // 4. Query child tasks if grouped
            // 4. 如果已分组，查询子任务。
            if (!att && mIdx) {
                const count = tasksModel.rowCount(mIdx);
                for (let i = 0; i < count; ++i) {
                    const childIdx = tasksModel.makeModelIndex(task.index, i);
                    if (tasksModel.data(childIdx, TaskManager.AbstractTasksModel.IsDemandingAttention)) {
                        att = true;
                        break;
                    }
                }
            }
        } catch (e) {
            // Guard against unready indexes
            // 防止访问尚未就绪的索引。
        }

        hasAttention = att;
    }

    readonly property bool isRunning: Boolean(task.model.IsWindow || (task.childCount > 0))
    readonly property bool demandsAttention: hasAttention || Boolean(task.model.IsDemandingAttention || (task.smartLauncherItem && task.smartLauncherItem.urgent) || task.model.IsStartup)

    active: shownInDock && !inPopup && !tasksRoot.groupDialog && task.contextMenu?.status !== PlasmaExtras.Menu.Open
    interactive: model.IsWindow || mainItem.playerData
    location: tasksRoot ? tasksRoot.effectiveLocation : Plasmoid.location
    mainItem: !Plasmoid.configuration.showToolTips || !model.IsWindow ? pinnedAppToolTipDelegate : openWindowToolTipDelegate

    onXChanged: {
        if (!completed) {
            return;
        }
        if (tasksRoot && tasksRoot.zoomEnabled && (tasksRoot.hoveredTaskIndex >= 0 || tasksRoot.dockHoverProgress > 0 || zoomFactor > 0)) {
            if (moveAnim.running) {
                moveAnim.stop();
                translateTransform.x = 0;
            }
            oldX = x;
            return;
        }
        if (oldX < 0) {
            oldX = x;
            return;
        }
        moveAnim.x = oldX - x + translateTransform.x;
        moveAnim.y = translateTransform.y;
        oldX = x;
        moveAnim.restart();
    }
    onYChanged: {
        if (!completed) {
            return;
        }
        if (tasksRoot && tasksRoot.zoomEnabled && (tasksRoot.hoveredTaskIndex >= 0 || tasksRoot.dockHoverProgress > 0 || zoomFactor > 0)) {
            if (moveAnim.running) {
                moveAnim.stop();
                translateTransform.y = 0;
            }
            oldY = y;
            return;
        }
        if (oldY < 0) {
            oldY = y;
            return;
        }
        moveAnim.y = oldY - y + translateTransform.y;
        moveAnim.x = translateTransform.x;
        oldY = y;
        moveAnim.restart();
    }

    property real oldX: -1
    property real oldY: -1
    SequentialAnimation {
        id: moveAnim
        property real x
        property real y
        onRunningChanged: {
            if (running) {
                ++task.parent.animationsRunning;
            } else {
                --task.parent.animationsRunning;
            }
        }
        ParallelAnimation {
            NumberAnimation {
                target: translateTransform
                properties: "x"
                from: moveAnim.x
                to: 0
                easing.type: Easing.OutQuad
                duration: Kirigami.Units.longDuration
            }
            NumberAnimation {
                target: translateTransform
                properties: "y"
                from: moveAnim.y
                to: 0
                easing.type: Easing.OutQuad
                duration: Kirigami.Units.longDuration
            }
        }
    }
    transform: Translate {
        id: translateTransform
    }

    Accessible.name: model.display
    Accessible.description: {
        if (!model.display) {
            return "";
        }

        if (model.IsLauncher) {
            return i18nc("@info:usagetip %1 application name", "Launch %1", model.display)
        }

        let smartLauncherDescription = "";
        if (iconBox.active) {
            smartLauncherDescription += i18ncp("@info:tooltip", "There is %1 new message.", "There are %1 new messages.", task.smartLauncherItem.count);
        }

        if (model.IsGroupParent) {
            switch (Plasmoid.configuration.groupedTaskVisualization) {
            case 0:
                break; // Use the default description — 使用默认描述
            case 1: {
                return `${i18nc("@info:usagetip %1 task name", "Show Task tooltip for %1", model.display)}; ${smartLauncherDescription}`;
            }
            case 2: {
                if (effectWatcher.registered) {
                    return `${i18nc("@info:usagetip %1 task name", "Show windows side by side for %1", model.display)}; ${smartLauncherDescription}`;
                }
                // fallthrough
                // 继续执行下一个分支。
            }
            default:
                return `${i18nc("@info:usagetip %1 task name", "Open textual list of windows for %1", model.display)}; ${smartLauncherDescription}`;
            }
        }

        return `${i18nc("@info:usagetip %1 task name", "Activate %1", model.display)}; ${smartLauncherDescription}`;
    }
    Accessible.role: Accessible.Button
    Accessible.onPressAction: leftTapHandler.leftClick()

    // Plasma 打开窗口前先绑定当前任务，避免先显示空白提示。
    // Bind the current task before Plasma opens the window so the tooltip is populated on first display.
    onAboutToShow: updateMainItemBindings()

    onToolTipVisibleChanged: toolTipVisible => {
        task.toolTipOpen = toolTipVisible;
        if (!toolTipVisible) {
            tasksRoot.toolTipOpenedByClick = null;
        } else {
            tasksRoot.toolTipAreaItem = task;
        }
    }

    Timer {
        id: hoverToolTipTimer
        interval: (tasksRoot && tasksRoot.toolTipAreaItem && tasksRoot.toolTipAreaItem.toolTipOpen)
            ? 0
            : Kirigami.Units.toolTipDelay
        onTriggered: {
            if (task.isTaskHovered && task.active && !task.toolTipOpen) {
                task.showToolTip();
            }
        }
    }

    readonly property int halfSpacing: Math.ceil((tasksRoot ? tasksRoot.iconSpacing : 4) / 2)

    function reportContinuousHover(pos: point): void {
        if (!tasksRoot || !tasksRoot.zoomEnabled) {
            return;
        }
        const isVert = tasksRoot.vertical;
        const totalSpan = isVert ? task.height : task.width;
        const divOffset = task.dividerOffset || 0;
        const iconSpan = Math.max(1, totalSpan - divOffset);
        const rawCoord = (isVert ? pos.y : pos.x) - halfSpacing;
        const iconCoord = rawCoord - (dividerOnRight ? 0 : divOffset);
        let ratio = (iconCoord - (iconSpan / 2)) / iconSpan;

        const mirrored = tasksRoot.shouldBeMirrored(Plasmoid.configuration.reverseMode, Application.layoutDirection, isVert);
        if (mirrored) {
            ratio = -ratio;
        }

        tasksRoot.setHoverPosition(index, ratio);
    }

    onIsTaskHoveredChanged: {
        if (isTaskHovered) {
            hoverToolTipTimer.restart();
            if (taskHoverHandler && taskHoverHandler.hovered) {
                reportContinuousHover(taskHoverHandler.point.position);
            } else if (tasksRoot) {
                tasksRoot.setHoveredTask(index);
            }
        } else {
            hoverToolTipTimer.stop();
            task.hideToolTip();
            tasksRoot.toolTipOpenedByClick = null;
            if (tasksRoot) {
                tasksRoot.clearHoveredTask(index);
            }
        }
    }

    onHighlightedChanged: {
        // ensure it doesn't get stuck with a window highlighted
        // 避免窗口一直停留在高亮状态。
        tasksRoot.cancelHighlightWindows();
    }

    onPidChanged: updateAudioStreams({delay: false})
    onAppNameChanged: updateAudioStreams({delay: false})

    onIsWindowChanged: {
        if (model.IsWindow) {
            taskInitComponent.createObject(task);
            updateAudioStreams({delay: false});
        }
    }

    onChildCountChanged: {
        if (TaskTools.taskManagerInstanceCount < 2 && childCount > previousChildCount) {
            tasksModel.requestPublishDelegateGeometry(modelIndex(), backend.globalRect(task), task);
        }

        previousChildCount = childCount;
        updateAttention();
    }

    Connections {
        target: tasksModel
        ignoreUnknownSignals: true
        function onDataChanged(): void {
            task.updateAttention();
        }
        function onAnyTaskDemandsAttentionChanged(): void {
            task.updateAttention();
        }
    }

    onIndexChanged: {
        hideToolTip();

        if (!inPopup && !tasksRoot.vertical
                && !Plasmoid.configuration.separateLaunchers) {
            tasksRoot.requestLayout();
        }

        task.updateAttention();
    }

    onSmartLauncherEnabledChanged: {
        if (smartLauncherEnabled && !smartLauncherItem) {
            try {
                const component = Qt.createComponent("plasma.applet.org.kde.plasma.taskmanager", "SmartLauncherItem");
                if (component && component.status === Component.Ready) {
                    const smartLauncher = component.createObject(task);
                    smartLauncher.launcherUrl = Qt.binding(() => model.LauncherUrlWithoutIcon);
                    smartLauncherItem = smartLauncher;
                }
            } catch (e) {
                smartLauncherItem = null;
            }
        }
    }

    onHasAudioStreamChanged: {
        const audioStreamIconActive = hasAudioStream && audioIndicatorsEnabled;
        if (!audioStreamIconActive) {
            if (audioStreamIcon !== null) {
                audioStreamIcon.destroy();
                audioStreamIcon = null;
            }
            return;
        }
        // Create item on demand instead of using Loader to reduce memory consumption,
        // because only a few applications have audio streams.
        // 只有少数应用有音频流，按需创建此项比使用 Loader 更省内存。
        const component = Qt.createComponent("AudioStream.qml");
        audioStreamIcon = component.createObject(task);
        component.destroy();
    }
    onAudioIndicatorsEnabledChanged: task.hasAudioStreamChanged()

    Keys.onMenuPressed: event => contextMenuTimer.start()
    Keys.onReturnPressed: event => TaskTools.activateTask(modelIndex(), model, event.modifiers, task, Plasmoid, tasksRoot, effectWatcher.registered)
    Keys.onEnterPressed: event => Keys.returnPressed(event);
    Keys.onSpacePressed: event => Keys.returnPressed(event);
    Keys.onUpPressed: event => Keys.leftPressed(event)
    Keys.onDownPressed: event => Keys.rightPressed(event)
    Keys.onLeftPressed: event => {
        if (!inPopup && (event.modifiers & Qt.ControlModifier) && (event.modifiers & Qt.ShiftModifier)) {
            tasksModel.move(task.index, task.index - 1);
        } else {
            event.accepted = false;
        }
    }
    Keys.onRightPressed: event => {
        if (!inPopup && (event.modifiers & Qt.ControlModifier) && (event.modifiers & Qt.ShiftModifier)) {
            tasksModel.move(task.index, task.index + 1);
        } else {
            event.accepted = false;
        }
    }

    function modelIndex(): /*QModelIndex — 模型索引*/ var {
        return inPopup
            ? tasksModel.makeModelIndex(groupDialog.visualParent.index, index)
            : tasksModel.makeModelIndex(index);
    }

    function showContextMenu(args: var): void {
        task.hideImmediately();
        contextMenu = tasksRoot.createContextMenu(task, modelIndex(), args) as ContextMenu;
        contextMenu.show();
    }

    function updateAudioStreams(args: var): void {
        if (args) {
            // When the task just appeared (e.g. virtual desktop switch), show the audio indicator
            // right away. Only when audio streams change during the lifetime of this task, delay
            // showing that to avoid distraction.
            // 任务刚出现时（例如切换虚拟桌面），立即显示音频指示器。仅在任务存在期间音频流发生变化时延迟显示，以免分散注意力。
            delayAudioStreamIndicator = !!args.delay;
        }

        var pa = pulseAudio.item;
        if (!pa || !task.isWindow) {
            task.audioStreams = [];
            return;
        }

        // Check appid first for app using portal
        // 对使用门户的应用，先检查应用 ID。
        // https://docs.pipewire.org/page_portal.html
        var streams = pa.streamsForAppId(task.appId);
        if (!streams.length) {
            streams = pa.streamsForPid(model.AppPid);
            if (streams.length) {
                pa.registerPidMatch(model.AppName);
            } else {
                // We only want to fall back to appName matching if we never managed to map
                // a PID to an audio stream window. Otherwise if you have two instances of
                // an application, one playing and the other not, it will look up appName
                // for the non-playing instance and erroneously show an indicator on both.
                // 只有始终无法将 PID 对应到音频流窗口时，才回退到按 appName 匹配。否则在同一应用有两个实例且只有一个播放时，未播放的实例也会按名称匹配，导致两个实例都错误地显示指示器。
                if (!pa.hasPidMatch(model.AppName)) {
                    streams = pa.streamsForAppName(model.AppName);
                }
            }
        }

        task.audioStreams = streams;
    }

    function toggleMuted(): void {
        if (muted) {
            task.audioStreams.forEach(item => item.unmute());
        } else {
            task.audioStreams.forEach(item => item.mute());
        }
    }

    function updateMainItemBindings(): void {
        if (mainItem.parentTask === this && mainItem.rootIndex.row === index) {
            return;
        }

        mainItem.blockingUpdates = (mainItem.isGroup !== model.IsGroupParent); // BUG 464597 Force unload the previous component — 强制卸载前一个组件

        mainItem.parentTask = this;
        mainItem.rootIndex = tasksModel.makeModelIndex(index, -1);

        mainItem.appName = Qt.binding(() => task.appName);
        mainItem.pidParent = Qt.binding(() => model.AppPid);
        mainItem.windows = Qt.binding(() => model.WinIdList);
        mainItem.isGroup = Qt.binding(() => model.IsGroupParent);
        mainItem.icon = Qt.binding(() => model.decoration);
        mainItem.launcherUrl = Qt.binding(() => model.LauncherUrlWithoutIcon);
        mainItem.isLauncher = Qt.binding(() => model.IsLauncher);
        mainItem.isMinimized = Qt.binding(() => model.IsMinimized);
        mainItem.display = Qt.binding(() => model.display);
        mainItem.genericName = Qt.binding(() => model.GenericName);
        mainItem.virtualDesktops = Qt.binding(() => model.VirtualDesktops);
        mainItem.isOnAllVirtualDesktops = Qt.binding(() => model.IsOnAllVirtualDesktops);
        mainItem.activities = Qt.binding(() => model.Activities);

        mainItem.smartLauncherCountVisible = Qt.binding(() => smartLauncherItem?.countVisible ?? false);
        mainItem.smartLauncherCount = Qt.binding(() => mainItem.smartLauncherCountVisible ? (smartLauncherItem?.count ?? 0) : 0);

        mainItem.blockingUpdates = false;
        tasksRoot.toolTipAreaItem = this;
    }

    Connections {
        target: pulseAudio.item
        ignoreUnknownSignals: true // Plasma-PA might not be available — Plasma-PA 可能不可用
        function onStreamsChanged(): void {
            task.updateAudioStreams({delay: true})
        }
    }

    TapHandler {
        id: menuTapHandler
        acceptedButtons: Qt.LeftButton
        acceptedDevices: PointerDevice.TouchScreen | PointerDevice.Stylus
        gesturePolicy: TapHandler.ReleaseWithinBounds
        onLongPressed: {
            // When we're a launcher, there's no window controls, so we can show all
            // places without the menu getting super huge.
            // 启动器没有窗口控制项，因此可以显示所有位置，而不会让菜单过长。
            if (task.model.IsLauncher) {
                task.showContextMenu({showAllPlaces: true})
            } else {
                task.showContextMenu();
            }
        }
    }

    Item {
        id: hoverHitBox

        anchors {
            left: !tasksRoot.vertical ? parent.left : (tasksRoot.effectiveLocation === PlasmaCore.Types.LeftEdge ? parent.left : undefined)
            right: !tasksRoot.vertical ? parent.right : (tasksRoot.effectiveLocation === PlasmaCore.Types.RightEdge ? parent.right : undefined)
            top: tasksRoot.vertical ? parent.top : (tasksRoot.effectiveLocation === PlasmaCore.Types.TopEdge ? parent.top : undefined)
            bottom: tasksRoot.vertical ? parent.bottom : (tasksRoot.effectiveLocation !== PlasmaCore.Types.TopEdge ? parent.bottom : undefined)

            topMargin: tasksRoot.vertical
                ? -task.halfSpacing
                : ((tasksRoot.effectiveLocation === PlasmaCore.Types.TopEdge) ? -(tasksRoot ? tasksRoot.verticalPadding : 8) : 0)
            bottomMargin: tasksRoot.vertical
                ? -task.halfSpacing
                : ((tasksRoot.effectiveLocation !== PlasmaCore.Types.TopEdge) ? -(tasksRoot ? tasksRoot.verticalPadding : 8) : 0)
            leftMargin: !tasksRoot.vertical
                ? -task.halfSpacing
                : ((tasksRoot.effectiveLocation === PlasmaCore.Types.LeftEdge) ? -(tasksRoot ? tasksRoot.horizontalPadding : 8) : 0)
            rightMargin: !tasksRoot.vertical
                ? -task.halfSpacing
                : ((tasksRoot.effectiveLocation === PlasmaCore.Types.RightEdge) ? -(tasksRoot ? tasksRoot.horizontalPadding : 8) : 0)
        }

        width: tasksRoot.vertical ? (parent.width + (tasksRoot ? tasksRoot.horizontalPadding : 8) + task.maxElevatedReach) : (parent.width + task.halfSpacing * 2)
        height: !tasksRoot.vertical ? (parent.height + (tasksRoot ? tasksRoot.verticalPadding : 8) + task.maxElevatedReach) : (parent.height + task.halfSpacing * 2)

        HoverHandler {
            id: taskHoverHandler
            enabled: !task.inPopup
            onPointChanged: {
                if (hovered && tasksRoot && tasksRoot.zoomEnabled) {
                    task.reportContinuousHover(point.position);
                }
            }
        }

        TapHandler {
            acceptedButtons: Qt.LeftButton
            enabled: !task.inPopup && !tasksRoot.editingPanel
            onTapped: (eventPoint, button) => leftTapHandler.leftClick()
        }

        TapHandler {
            acceptedButtons: Qt.RightButton
            acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus
            enabled: !task.inPopup
            gesturePolicy: TapHandler.WithinBounds
            onPressedChanged: if (pressed) contextMenuTimer.start()
        }
    }

    TapHandler {
        acceptedButtons: Qt.RightButton
        acceptedDevices: PointerDevice.Mouse | PointerDevice.TouchPad | PointerDevice.Stylus
        enabled: task.inPopup
        gesturePolicy: TapHandler.WithinBounds // Release grab when menu appears — 菜单出现时释放输入抓取
        onPressedChanged: if (pressed) contextMenuTimer.start()
    }

    Timer {
        id: contextMenuTimer
        interval: 0
        onTriggered: menuTapHandler.longPressed()
    }

    TapHandler {
        id: leftTapHandler
        acceptedButtons: Qt.LeftButton
        enabled: task.inPopup
        onTapped: (eventPoint, button) => leftClick()

        function leftClick(): void {
            if (task.active) {
                task.hideToolTip();
            }
            TaskTools.activateTask(modelIndex(), model, point.modifiers, task, Plasmoid, tasksRoot, effectWatcher.registered);
        }
    }

    TapHandler {
        acceptedButtons: Qt.MiddleButton | Qt.BackButton | Qt.ForwardButton
        enabled: !tasksRoot.editingPanel
        onTapped: (eventPoint, button) => {
            if (button === Qt.MiddleButton) {
                if (Plasmoid.configuration.middleClickAction === tasksRoot.backend.newInstance) {
                    tasksModel.requestNewInstance(modelIndex());
                } else if (Plasmoid.configuration.middleClickAction === tasksRoot.backend.close) {
                    tasksModel.requestClose(modelIndex());
                } else if (Plasmoid.configuration.middleClickAction === tasksRoot.backend.toggleMinimized) {
                    tasksModel.requestToggleMinimized(modelIndex());
                } else if (Plasmoid.configuration.middleClickAction === tasksRoot.backend.toggleGrouping) {
                    tasksModel.requestToggleGrouping(modelIndex());
                } else if (Plasmoid.configuration.middleClickAction === tasksRoot.backend.bringToCurrentDesktop) {
                    tasksModel.requestVirtualDesktops(modelIndex(), [virtualDesktopInfo.currentDesktop]);
                }
            } else if (button === Qt.BackButton || button === Qt.ForwardButton) {
                const playerData = mpris2Source.playerForLauncherUrl(task.model.LauncherUrlWithoutIcon, task.model.AppPid);
                if (playerData) {
                    if (button === Qt.BackButton) {
                        playerData.Previous();
                    } else {
                        playerData.Next();
                    }
                } else {
                    eventPoint.accepted = false;
                }
            }

            task.tasksRoot.cancelHighlightWindows();
        }
    }

    KSvg.FrameSvgItem {
        id: frame
        opacity: task.inPopup ? 1 : 0

        anchors {
            fill: parent

            topMargin: (!task.tasksRoot.vertical && taskList.rows > 1) ? LayoutMetrics.iconMargin : 0
            bottomMargin: (!task.tasksRoot.vertical && taskList.rows > 1) ? LayoutMetrics.iconMargin : 0
            leftMargin: ((task.inPopup || task.tasksRoot.vertical) && taskList.columns > 1) ? LayoutMetrics.iconMargin : 0
            rightMargin: ((task.inPopup || task.tasksRoot.vertical) && taskList.columns > 1) ? LayoutMetrics.iconMargin : 0
        }

        imagePath: "widgets/tasks"
        property bool isHovered: task.highlighted && Plasmoid.configuration.taskHoverEffect
        property string basePrefix: "normal"
        prefix: isHovered ? TaskTools.taskPrefixHovered(basePrefix, Plasmoid.location) : TaskTools.taskPrefix(basePrefix, Plasmoid.location)

        // Avoid repositioning delegate item after dragFinished
        // 避免在 dragFinished 后重新定位委托项。
        DragHandler {
            id: dragHandler
            grabPermissions: PointerHandler.CanTakeOverFromHandlersOfDifferentType

            function setRequestedInhibitDnd(value: bool): void {
                // This is modifying the value in the panel containment that
                // inhibits accepting drag and drop, so that we don't accidentally
                // drop the task on this panel.
                // 修改面板容器中的值以阻止它接受拖放，避免把任务意外放回此面板。
                let item = this;
                while (item.parent) {
                    item = item.parent;
                    if (item.appletRequestsInhibitDnD !== undefined) {
                        item.appletRequestsInhibitDnD = value
                    }
                }
            }

            onActiveChanged: {
                if (active) {
                    icon.grabToImage(result => {
                        if (!dragHandler.active) {
                            // BUG 466675 grabToImage is async, so avoid updating dragSource when active is false
                            // 问题 466675。grabToImage 是异步的，因此 active 为 false 时应避免更新 dragSource。
                            return;
                        }
                        setRequestedInhibitDnd(true);
                        tasksRoot.dragSource = task;
                        dragHelper.Drag.imageSource = result.url;
                        const mimeData = {
                            "text/x-orgkdeplasmataskmanager_taskurl": backend.tryDecodeApplicationsUrl(model.LauncherUrlWithoutIcon).toString(),
                            "application/x-orgkdeplasmataskmanager_taskbuttonitem": model.MimeData ?? "1",
                        };
                        if (model.MimeType && model.MimeData != null) {
                            mimeData[model.MimeType] = model.MimeData;
                        }
                        dragHelper.Drag.mimeData = mimeData;
                        dragHelper.Drag.active = dragHandler.active;
                    });
                } else {
                    setRequestedInhibitDnd(false);
                    dragHelper.Drag.active = false;
                    dragHelper.Drag.imageSource = "";
                }
            }
        }
    }

    Loader {
        id: taskProgressOverlayLoader

        anchors.fill: frame
        asynchronous: true
        active: task.smartLauncherItem && task.smartLauncherItem.progressVisible

        source: "TaskProgressOverlay.qml"
    }

    Loader {
        id: iconBox

        anchors {
            left: parent.left
            leftMargin: adjustMargin(true, parent.width, taskFrame.margins.left)
            top: parent.top
            topMargin: adjustMargin(false, parent.height, taskFrame.margins.top)
        }

        width: task.inPopup ? Math.max(Kirigami.Units.iconSizes.sizeForLabels, Kirigami.Units.iconSizes.medium) : tasksRoot.iconSize
        height: width

        asynchronous: true
        active: height >= Kirigami.Units.iconSizes.small
                && task.smartLauncherItem && task.smartLauncherItem.countVisible
        source: "TaskBadgeOverlay.qml"

        function adjustMargin(isVertical: bool, size: real, margin: real): real {
            if (!size) {
                return margin;
            }

            var margins = isVertical ? LayoutMetrics.horizontalMargins() : LayoutMetrics.verticalMargins();

            if ((size - margins) < Kirigami.Units.iconSizes.small) {
                return Math.ceil((margin * (Kirigami.Units.iconSizes.small / size)) / 2);
            }

            return margin;
        }

        Kirigami.Icon {
            id: icon

            anchors.fill: parent

            active: task.highlighted
            enabled: true

            source: task.model.decoration
        }

        states: [
            // Using a state transition avoids a binding loop between label.visible and
            // the text label margin, which derives from the icon width.
            // 使用状态转换，避免 label.visible 与由图标宽度决定的文本标签边距形成绑定循环。
            State {
                name: "standalone"
                when: !label.visible && task.parent

                AnchorChanges {
                    target: iconBox
                    anchors.left: (tasksRoot.vertical && tasksRoot.effectiveLocation === PlasmaCore.Types.LeftEdge) ? parent.left : undefined
                    anchors.right: (tasksRoot.vertical && tasksRoot.effectiveLocation === PlasmaCore.Types.RightEdge) ? parent.right : undefined
                    anchors.top: (!tasksRoot.vertical && tasksRoot.effectiveLocation === PlasmaCore.Types.TopEdge) ? parent.top : undefined
                    anchors.bottom: (!tasksRoot.vertical && tasksRoot.effectiveLocation !== PlasmaCore.Types.TopEdge) ? parent.bottom : undefined
                    anchors.horizontalCenter: tasksRoot.vertical ? undefined : parent.horizontalCenter
                    anchors.verticalCenter: tasksRoot.vertical ? parent.verticalCenter : undefined
                }

                PropertyChanges {
                    iconBox.anchors.leftMargin: 0
                    iconBox.anchors.topMargin: 0
                    iconBox.anchors.horizontalCenterOffset: (!tasksRoot.vertical && isDividerTask)
                        ? Math.round(dividerOffset / 2) * (dividerOnRight ? -1 : 1) : 0
                    iconBox.anchors.verticalCenterOffset: (tasksRoot.vertical && isDividerTask) ? Math.round(dividerOffset / 2) : 0
                    iconBox.width: Math.round(tasksRoot.iconSize * task.currentScale)
                    iconBox.height: Math.round(tasksRoot.iconSize * task.currentScale)
                }
            }
        ]

        transform: [
            Translate {
                id: bounceTranslate
                x: 0
                y: 0
            },
            Translate {
                id: hoverTranslate
                x: tasksRoot.vertical ? (tasksRoot.effectiveLocation === PlasmaCore.Types.LeftEdge ? task.currentHoverLift : -task.currentHoverLift) : 0
                y: !tasksRoot.vertical ? (tasksRoot.effectiveLocation === PlasmaCore.Types.TopEdge ? task.currentHoverLift : -task.currentHoverLift) : 0
            }
        ]
    }

    property bool testBounce: false

    Timer {
        id: testBounceTimer
        interval: 4500
        onTriggered: task.testBounce = false
    }

    function triggerTestBounce(): void {
        testBounce = true;
        testBounceTimer.restart();
    }

    readonly property real bounceJumpHeight: Math.min(10, Math.max(6, Math.round(tasksRoot.iconSize * 0.18)))
    readonly property real bounceReboundHeight: Math.max(2, Math.round(bounceJumpHeight * 0.3))

    readonly property real bounceOffset: {
        if (!tasksRoot.vertical) {
            return tasksRoot.effectiveLocation === PlasmaCore.Types.TopEdge ? bounceJumpHeight : -bounceJumpHeight;
        } else {
            return tasksRoot.effectiveLocation === PlasmaCore.Types.LeftEdge ? bounceJumpHeight : -bounceJumpHeight;
        }
    }

    readonly property real bounceReboundOffset: {
        if (!tasksRoot.vertical) {
            return tasksRoot.effectiveLocation === PlasmaCore.Types.TopEdge ? bounceReboundHeight : -bounceReboundHeight;
        } else {
            return tasksRoot.effectiveLocation === PlasmaCore.Types.LeftEdge ? bounceReboundHeight : -bounceReboundHeight;
        }
    }

    SequentialAnimation {
        id: bounceAnim
        running: (task.demandsAttention || task.testBounce) && !task.inPopup
        loops: Animation.Infinite

        // Ascend to peak
        // 上升至最高点。
        NumberAnimation {
            target: bounceTranslate
            property: tasksRoot.vertical ? "x" : "y"
            to: task.bounceOffset
            duration: 220
            easing.type: Easing.OutCubic
        }
        // Descend to base
        // 回落至基线。
        NumberAnimation {
            target: bounceTranslate
            property: tasksRoot.vertical ? "x" : "y"
            to: 0
            duration: 200
            easing.type: Easing.InQuad
        }
        // Elastic rebound
        // 弹性回弹。
        NumberAnimation {
            target: bounceTranslate
            property: tasksRoot.vertical ? "x" : "y"
            to: task.bounceReboundOffset
            duration: 110
            easing.type: Easing.OutQuad
        }
        // Settle back to base
        // 回到基线并稳定下来。
        NumberAnimation {
            target: bounceTranslate
            property: tasksRoot.vertical ? "x" : "y"
            to: 0
            duration: 100
            easing.type: Easing.InQuad
        }
        // Rest pause before next bounce
        // 下次弹跳前短暂停顿。
        PauseAnimation {
            duration: 280
        }

        onRunningChanged: {
            if (!running) {
                bounceTranslate.x = 0;
                bounceTranslate.y = 0;
            }
        }
    }

    Rectangle {
        id: runningDot
        visible: task.isRunning && !task.inPopup
        width: tasksRoot.runningIndicatorSize
        height: width
        radius: width / 2
        color: {
            const indicator = tasksRoot.runningIndicatorColor;
            return Qt.rgba(indicator.r, indicator.g, indicator.b, indicator.a * (task.model.IsActive ? 1.0 : 0.75));
        }

        Behavior on color {
            ColorAnimation { duration: 200 }
        }

        // 使用图标的动画位移，缩放或弹跳时也保持固定间距。
        // Use the icon's animated offset to keep the spacing fixed while it scales or bounces.
        transform: Translate {
            x: bounceTranslate.x + hoverTranslate.x
            y: bounceTranslate.y + hoverTranslate.y
        }

        anchors {
            horizontalCenter: tasksRoot.vertical ? undefined : iconBox.horizontalCenter
            verticalCenter: tasksRoot.vertical ? iconBox.verticalCenter : undefined
            top: !tasksRoot.vertical && tasksRoot.effectiveLocation !== PlasmaCore.Types.TopEdge ? iconBox.bottom : undefined
            bottom: !tasksRoot.vertical && tasksRoot.effectiveLocation === PlasmaCore.Types.TopEdge ? iconBox.top : undefined
            right: tasksRoot.vertical && tasksRoot.effectiveLocation === PlasmaCore.Types.LeftEdge ? iconBox.left : undefined
            left: tasksRoot.vertical && tasksRoot.effectiveLocation === PlasmaCore.Types.RightEdge ? iconBox.right : undefined
            margins: tasksRoot.runningIndicatorGap
        }
    }

    Rectangle {
        id: dockDivider
        visible: task.isDividerTask && !task.inPopup
        z: -1

        width: tasksRoot.vertical ? Math.round(tasksRoot.iconSize * 0.55) : 1
        height: !tasksRoot.vertical ? Math.round(tasksRoot.iconSize * 0.55) : 1
        radius: 0.5
        color: tasksRoot.dockSeparatorColor

        anchors {
            // Horizontal dock: center vertically in capsule, position at left + dividerSpan/2
            // 水平 Dock 在胶囊形背景内垂直居中，横坐标为左边缘加 dividerSpan/2。
            verticalCenter: !tasksRoot.vertical ? parent.verticalCenter : undefined
            left: !tasksRoot.vertical && !task.dividerOnRight ? parent.left : undefined
            leftMargin: !tasksRoot.vertical ? Math.round(tasksRoot.dividerSpan / 2) : 0
            right: task.dividerOnRight ? parent.right : undefined
            rightMargin: Math.round(tasksRoot.dividerSpan / 2)

            // Vertical dock: center horizontally in capsule, position at top + dividerSpan/2
            // 垂直 Dock 在胶囊形背景内水平居中，纵坐标为上边缘加 dividerSpan/2。
            horizontalCenter: tasksRoot.vertical ? parent.horizontalCenter : undefined
            top: tasksRoot.vertical ? parent.top : undefined
            topMargin: tasksRoot.vertical ? Math.round(tasksRoot.dividerSpan / 2) : 0
        }
    }

    PlasmaComponents3.Label {
        id: label

        visible: (task.inPopup || !task.tasksRoot.iconsOnly && !task.model.IsLauncher
            && (parent.width - iconBox.height - Kirigami.Units.smallSpacing) >= LayoutMetrics.spaceRequiredToShowText())

        anchors {
            fill: parent
            leftMargin: taskFrame.margins.left + iconBox.width + LayoutMetrics.labelMargin
            topMargin: taskFrame.margins.top
            rightMargin: taskFrame.margins.right + (task.audioStreamIcon !== null && task.audioStreamIcon.visible ? (task.audioStreamIcon.width + LayoutMetrics.labelMargin) : 0)
            bottomMargin: taskFrame.margins.bottom
        }

        wrapMode: (maximumLineCount === 1) ? Text.NoWrap : Text.Wrap
        elide: Text.ElideRight
        textFormat: Text.PlainText
        verticalAlignment: Text.AlignVCenter
        maximumLineCount: Plasmoid.configuration.maxTextLines || undefined

        // The accessible item of this element is only used for debugging
        // purposes, and it will never gain focus (thus it won't interfere
        // with screenreaders).
        // 此元素的无障碍项仅用于调试，永远不会获得焦点，因此不会干扰屏幕阅读器。
        Accessible.ignored: !visible
        Accessible.name: parent.Accessible.name + "-labelhint"

        // use State to avoid unnecessary re-evaluation when the label is invisible
        // 使用 State，避免标签不可见时发生不必要的重复求值。
        states: State {
            name: "labelVisible"
            when: label.visible

            PropertyChanges {
                label.text: task.model.display
            }
        }
    }

    states: [
        State {
            name: "launcher"
            when: task.model.IsLauncher

            PropertyChanges {
                frame.basePrefix: ""
            }
        },
        State {
            name: "attention"
            when: task.demandsAttention

            PropertyChanges {
                frame.basePrefix: "attention"
            }
        },
        State {
            name: "minimized"
            when: task.model.IsMinimized

            PropertyChanges {
                frame.basePrefix: "minimized"
            }
        },
        State {
            name: "active"
            when: task.model.IsActive

            PropertyChanges {
                frame.basePrefix: "focus"
            }
        }
    ]

    Component.onCompleted: {
        if (!inPopup && model.IsWindow) {
            updateAudioStreams({delay: false});
        }

        if (!inPopup && !model.IsWindow) {
            taskInitComponent.createObject(task);
        }
        updateAttention();
        completed = true;
    }
    Component.onDestruction: {
        if (moveAnim.running) {
            (task.parent as TaskList).animationsRunning -= 1;
        }
    }
}
