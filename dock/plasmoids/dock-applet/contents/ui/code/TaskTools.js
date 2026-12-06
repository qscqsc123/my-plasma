/*
    SPDX-FileCopyrightText: 2012-2016 Eike Hein <hein@kde.org>
    SPDX-FileCopyrightText: 2020 Nate Graham <nate@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// 任务、窗口和启动器共用的操作及数据转换，避免事件处理逻辑重复。
// Share operations and data conversions across tasks, windows, and launchers to avoid duplicating event-handling logic.
.pragma library

.import org.kde.taskmanager as TaskManager
.import org.kde.plasma.core as PlasmaCore // Needed by TaskManager — TaskManager 需要此导入

// Can't be `let`, or else QML counterpart won't be able to assign to it.
// 不能用 `let`，否则对应的 QML 代码无法给它赋值。
var taskManagerInstanceCount = 0;

function activateNextPrevTask(anchor, next, wheelSkipMinimized, wheelEnabled, tasks) {
    // FIXME TODO: Unnecessarily convoluted and costly; optimize.
    // 待修复。当前实现过于复杂且开销较高，需要优化。

    if (wheelEnabled === 2) { // TaskOnly — 仅当前任务
        // anchor can be undefined if scrolling on an empty area
        // 在空白区域滚动时，anchor 可能为 undefined。
        if (!anchor) return;
        // Get the number of open windows for the application
        // 获取该应用已打开的窗口数量。
        const anchorModelIndex = anchor.modelIndex(anchor.index);
        const winIdList = tasks.tasksModel.data(anchorModelIndex, TaskManager.AbstractTasksModel.WinIdList);
        const windowCount = winIdList ? winIdList.length : 0;
        // No windows
        // 没有窗口。
        if (windowCount === 0) {
            return;
        }

        // Single window
        // 只有一个窗口。
        if (windowCount === 1) {
            const isHidden = tasks.tasksModel.data(anchorModelIndex, TaskManager.AbstractTasksModel.IsHidden);
            if (!wheelSkipMinimized || !isHidden) {
                tasks.tasksModel.requestActivate(anchorModelIndex);
            }
            return;
        }
    }

    // Multiple windows
    // 有多个窗口。
    let taskIndexList = [];
    const activeTaskIndex = tasks.tasksModel.activeTask;

    for (let i = 0; i < tasks.taskList.children.length - 1; ++i) {
        const task = tasks.taskList.children[i];
        const modelIndex = task.modelIndex(i);

        if (!task.model.IsLauncher && !task.model.IsStartup) {
            if (task.model.IsGroupParent) {
                if (wheelEnabled === 2 && task === anchor) { // If TaskOnly mode and the anchor is a group parent, collect only windows within the group. — 在 TaskOnly 模式下，如果锚定任务是组的父项，只收集组内窗口。
                    taskIndexList = [];
                }

                for (let j = 0; j < tasks.tasksModel.rowCount(modelIndex); ++j) {
                    const childModelIndex = tasks.tasksModel.makeModelIndex(i, j);
                    const childHidden = tasks.tasksModel.data(childModelIndex, TaskManager.AbstractTasksModel.IsHidden);
                    if (!wheelSkipMinimized || !childHidden) {
                        taskIndexList.push(childModelIndex);
                    }
                }

                if (wheelEnabled === 2 && task === anchor) { // If TaskOnly mode, break after processing the anchor group. — 在 TaskOnly 模式下，处理完锚定任务组后退出循环。
                    break;
                }
            } else {
                if (!wheelSkipMinimized || !task.model.IsHidden) {
                    taskIndexList.push(modelIndex);
                }
            }
        }
    }

    if (!taskIndexList.length) {
        return;
    }

    let target = taskIndexList[0];

    for (let i = 0; i < taskIndexList.length; ++i) {
        if (taskIndexList[i] === activeTaskIndex)
        {
            if (next && i < (taskIndexList.length - 1)) {
                target = taskIndexList[i + 1];
            } else if (!next) {
                if (i) {
                    target = taskIndexList[i - 1];
                } else {
                    target = taskIndexList[taskIndexList.length - 1];
                }
            }

            break;
        }
    }

    tasks.tasksModel.requestActivate(target);
}

// Get the model index of the task with the maximum value for `attribute`,
// or `undefined` if the attribute is undefined for all tasks in the group (for instance LastActivated may be undefined)
// 获取组内 `attribute` 值最大的任务的模型索引。如果组内所有任务的该属性均未定义（例如 LastActivated），返回 `undefined`。
function groupTopTask(childTaskList, attribute, tasks) {
    let topAttribute = -1;
    let topTaskIndex = undefined;

    for (let task = 0; task < childTaskList.length; ++task) {
        const childTaskModelIndex = childTaskList[task];
        const taskAttribute = tasks.tasksModel.data(childTaskModelIndex, attribute);

        if (taskAttribute !== undefined && taskAttribute > topAttribute) {
            topAttribute = taskAttribute;
            topTaskIndex = childTaskModelIndex;
        }
    }

    return topTaskIndex;
}

function activateTask(index, model, modifiers, task, plasmoid, tasks, windowViewAvailable) {
    if (modifiers & Qt.ShiftModifier) {
        tasks.tasksModel.requestNewInstance(index);
        return;
    }
    // Publish delegate geometry again if there are more than one task manager instance
    // 如果有多个任务管理器实例，则重新发布委托的几何信息。
    if (taskManagerInstanceCount >= 2) {
        tasks.tasksModel.requestPublishDelegateGeometry(task.modelIndex(), tasks.backend.globalRect(task), task);
    }

    if (model.IsGroupParent) {
        // Option 1 (default): Cycle through this group's tasks
        // 选项 1（默认）：循环切换此组中的任务。
        // ====================================================
        // If the grouped task does not include the currently active task, bring
        // forward the most recently used task in the group.
        // Otherwise cycle through all tasks in the group without paying attention
        // to the last activation time, which otherwise would change with every click
        // 如果当前活动任务不在组内，则将组中最近使用的任务切到前台。否则依次切换组内所有任务，忽略每次点击都会改变的最近激活时间。
        if (plasmoid.configuration.groupedTaskVisualization === 0) {
            let childTaskList = [];

            for (let i = 0; i < tasks.tasksModel.rowCount(task.modelIndex(index)); ++i) {
                const childTaskModelIndex = tasks.tasksModel.makeModelIndex(task.index, i);
                childTaskList.push(childTaskModelIndex);
            }

            // If the active task is already among in the group that was
            // activated, cycle through all tasks according to the order of
            // the immutable model index so the order doesn't change with
            // every click.
            // 如果活动任务已经在所选组中，则按固定的模型索引顺序循环切换，避免顺序随点击变化。
            if (childTaskList.some(index => tasks.tasksModel.data(index, TaskManager.AbstractTasksModel.IsActive))) {
                for (let j = 0; j < childTaskList.length; ++j) {
                    const childTask = childTaskList[j];
                    if (tasks.tasksModel.data(childTask, TaskManager.AbstractTasksModel.IsActive)) {
                        // Found the current task. Activate the next one
                        // 找到当前任务后激活下一个。
                        let nextTask = j + 1;
                        if (nextTask >= childTaskList.length) {
                            nextTask = 0;
                        }
                        tasks.tasksModel.requestActivate(childTaskList[nextTask]);
                        break;
                    }
                }
            } else {
                // If the active task is from a different app from the group that
                // was clicked on switch to the last-used task from that app.
                // 如果活动任务与点击的任务组分属不同应用，则切换到该组所属应用最近使用的任务。
                let topTaskIndex = groupTopTask(childTaskList, TaskManager.AbstractTasksModel.LastActivated, tasks);

                // If no task in the group was ever active, the LastActivated property is not set on any task
                // -> default to the stacking order
                // 如果组内从未有任务激活，则均无 LastActivated 属性，默认采用窗口堆叠顺序。
                if (topTaskIndex === undefined) {
                    topTaskIndex = groupTopTask(childTaskList, TaskManager.AbstractTasksModel.StackingOrder, tasks)
                }

                tasks.tasksModel.requestActivate(topTaskIndex);
            }
        }

        // Option 2: show tooltips for all child tasks
        // 选项 2：显示所有子任务的悬停提示。
        // ===========================================
        else if (plasmoid.configuration.groupedTaskVisualization === 1) {
            if (tasks.toolTipOpenedByClick) {
                task.hideImmediately();
            } else {
                tasks.toolTipOpenedByClick = task;
                task.showToolTip();
            }
        }

        // Option 3: show Window View for all child tasks
        // 选项 3：在窗口概览中显示所有子任务。
        // ==================================================
        // Make sure the Window View effect is  are actually enabled though;
        // if not, fall through to the next option.
        // 确认窗口概览效果已启用，否则顺延到下一个选项。
        else if (plasmoid.configuration.groupedTaskVisualization === 2 && windowViewAvailable) {
            task.hideToolTip();
            tasks.activateWindowView(model.WinIdList);
        }

        // Option 4: show group dialog/textual list
        // 选项 4：显示任务组对话框或文本列表。
        // ========================================
        // This is also the final fallback option if Window View
        // is chosen but not actually available
        // 选中了窗口概览但实际不可用时，也以此作为最终回退选项。
        else {
            if (tasks.groupDialog) {
                task.hideToolTip();
                tasks.groupDialog.visible = false;
            } else {
                createGroupDialog(task, tasks);
            }
        }
    } else {
        if (model.IsMinimized) {
            tasks.tasksModel.requestToggleMinimized(index);
            tasks.tasksModel.requestActivate(index);
        } else if (model.IsActive && plasmoid.configuration.minimizeActiveTaskOnClick) {
            tasks.tasksModel.requestToggleMinimized(index);
        } else {
            tasks.tasksModel.requestActivate(index);
        }
    }
}

function taskPrefix(prefix, location) {
    let effectivePrefix;

    switch (location) {
    case PlasmaCore.Types.LeftEdge:
        effectivePrefix = "west-" + prefix;
        break;
    case PlasmaCore.Types.TopEdge:
        effectivePrefix = "north-" + prefix;
        break;
    case PlasmaCore.Types.RightEdge:
        effectivePrefix = "east-" + prefix;
        break;
    default:
        effectivePrefix = "south-" + prefix;
    }
    return [effectivePrefix, prefix];
}

function taskPrefixHovered(prefix, location) {
    return [
        ...taskPrefix((prefix || "launcher") + "-hover", location),
        ...prefix ? taskPrefix("hover", location) : [],
        ...taskPrefix(prefix, location),
    ];
}

function createGroupDialog(visualParent, tasks) {
    if (!visualParent) {
        return;
    }

    if (tasks.groupDialog) {
        tasks.groupDialog.visualParent = visualParent;
        return;
    }

    tasks.groupDialog = tasks.groupDialogComponent.createObject(tasks, { visualParent });
}
