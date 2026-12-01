/*
    SPDX-FileCopyrightText: 2013 Eike Hein <hein@kde.org>
    SPDX-FileCopyrightText: 2024 Matt Anis

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Dock 行为设置：窗口筛选、分组、鼠标操作和预览。
// Dock behavior settings for window filtering, grouping, mouse actions, and previews.
import QtQuick
import QtQuick.Controls as QQC2
import QtQuick.Layouts

import org.kde.kcmutils as KCMUtils
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid

import org.kde.plasma.workspace.dbus as DBus
import org.kde.taskmanager as TaskManager

KCMUtils.SimpleKCM {
    id: root

    readonly property bool iconOnly: true

    property alias cfg_groupingStrategy: groupingStrategy.currentIndex
    property alias cfg_groupedTaskVisualization: groupedTaskVisualization.currentIndex
    property alias cfg_groupPopups: groupPopups.checked
    property alias cfg_onlyGroupWhenFull: onlyGroupWhenFull.checked
    property int cfg_sortingStrategy
    property alias cfg_separateLaunchers: separateLaunchers.checked
    property alias cfg_hideLauncherOnStart: hideLauncherOnStart.checked
    property alias cfg_middleClickAction: middleClickAction.currentIndex
    property alias cfg_wheelEnabled: wheelEnabled.currentIndex
    property alias cfg_wheelSkipMinimized: wheelSkipMinimized.checked
    property alias cfg_showOnlyCurrentScreen: showOnlyCurrentScreen.checked
    property alias cfg_showOnlyCurrentDesktop: showOnlyCurrentDesktop.checked
    property alias cfg_showOnlyCurrentActivity: showOnlyCurrentActivity.checked
    property alias cfg_showOnlyMinimized: showOnlyMinimized.checked
    property alias cfg_minimizeActiveTaskOnClick: minimizeActive.checked
    property alias cfg_unhideOnAttention: unhideOnAttention.checked
    property alias cfg_reverseMode: reverseMode.checked

    headerPaddingEnabled: false
    header: ColumnLayout {
        spacing: Kirigami.Units.smallSpacing

        Kirigami.InlineMessage {
            id: annoyingAppWorkaroundMessage

            Layout.fillWidth: true
            position: Kirigami.InlineMessage.Position.Header

            text: i18nc("@info", "如果某个应用频繁请求关注，可先在该应用的设置中关闭此行为。如果找不到相关选项，可以向应用开发者报告问题。")
        }
    }

    DBus.DBusServiceWatcher {
        id: effectWatcher
        busType: DBus.BusType.Session
        watchedService: "org.kde.KWin.Effect.WindowView1"
    }

    Kirigami.FormLayout {
        anchors.left: parent.left
        anchors.right: parent.right

        // 分组选项的顺序与保存的枚举值对应。
        // Grouping options follow the order of the stored enum values.
        Item {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18nc("@title:group", "分组与排序")
        }

        QQC2.ComboBox {
            id: groupingStrategy
            Kirigami.FormData.label: i18nc("@label:listbox how to group tasks", "分组方式：")
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 14
            model: [
                i18nc("@item:inlistbox how to group tasks", "不分组"),
                i18nc("@item:inlistbox how to group tasks", "按应用名称分组")
            ]
        }

        QQC2.ComboBox {
            id: groupedTaskVisualization
            Kirigami.FormData.label: i18nc("@label:listbox completes sentence like: … cycles through tasks", "点击任务组时：")
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 14

            enabled: groupingStrategy.currentIndex !== 0

            model: [
                i18nc("@item:inlistbox Completes the sentence 'Clicking grouped task cycles through tasks' ", "循环切换任务"),
                i18nc("@item:inlistbox Completes the sentence 'Clicking grouped task shows small window previews' ", "显示小窗口预览"),
                i18nc("@item:inlistbox Completes the sentence 'Clicking grouped task shows large window previews' ", "显示大窗口预览"),
                i18nc("@item:inlistbox Completes the sentence 'Clicking grouped task shows textual list' ", "显示文本列表"),
            ]

            Accessible.name: currentText
            Accessible.onPressAction: currentIndex = currentIndex === count - 1 ? 0 : (currentIndex + 1)
        }

        // 用户选择大预览但 KWin 未提供窗口概览时，提示会改用文本列表。
        // If the user selects large previews and KWin does not provide Window View, the tooltip falls back to a text list.
        Kirigami.InlineMessage {
            Layout.fillWidth: true
            visible: groupedTaskVisualization.currentIndex === 2 && !effectWatcher.registered
            type: Kirigami.MessageType.Warning
            text: i18nc("@info displayed as InlineMessage", "当前合成器不支持并排显示窗口，将改为显示文本列表。")
        }

        QQC2.ComboBox {
            id: sortingStrategy
            Kirigami.FormData.label: i18nc("@label:listbox sort tasks in grouped task", "排序方式：")
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 14
            textRole: "text"
            valueRole: "value"
            model: [
                {
                    "text": i18nc("@item:inlistbox sort tasks in grouped task", "不排序"),
                    "value": TaskManager.TasksModel.SortDisabled,
                },
                {
                    "text": i18nc("@item:inlistbox sort tasks in grouped task", "手动排序"),
                    "value": TaskManager.TasksModel.SortManual,
                },
                {
                    "text": i18nc("@item:inlistbox sort tasks in grouped task", "按字母顺序"),
                    "value": TaskManager.TasksModel.SortAlpha,
                },
                {
                    "text": i18nc("@item:inlistbox sort tasks in grouped task", "按虚拟桌面"),
                    "value": TaskManager.TasksModel.SortVirtualDesktop,
                },
                {
                    "text": i18nc("@item:inlistbox sort tasks in grouped task", "按活动"),
                    "value": TaskManager.TasksModel.SortActivity,
                },
                {
                    "text": i18nc("@item:inlistbox sort tasks in grouped task", "按窗口水平位置"),
                    "value": TaskManager.TasksModel.SortWindowPositionHorizontal,
                },
            ]
            onActivated: root.cfg_sortingStrategy = currentValue
            Component.onCompleted: currentIndex = indexOfValue(root.cfg_sortingStrategy)
        }

        // 鼠标操作覆盖单击、中键和滚轮。
        // Mouse actions cover clicks, middle clicks, and wheel scrolling.
        Item {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18nc("@title:group", "鼠标操作")
        }

        QQC2.CheckBox {
            id: minimizeActive
            Kirigami.FormData.label: i18nc("@label for checkbox Part of a sentence: 'Clicking active task minimizes the task'", "点击当前任务时：")
            text: i18nc("@option:check Part of a sentence: 'Clicking active task minimizes the task'", "最小化任务")
        }

        QQC2.ComboBox {
            id: middleClickAction
            Kirigami.FormData.label: i18nc("@label:listbox completes sentence like: … does nothing", "点击鼠标中键时：")
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 14
            model: [
                i18nc("@item:inlistbox Part of a sentence: 'Middle-clicking any task does nothing'", "无操作"),
                i18nc("@item:inlistbox Part of a sentence: 'Middle-clicking any task closes window or group'", "关闭窗口或任务组"),
                i18nc("@item:inlistbox Part of a sentence: 'Middle-clicking any task opens a new window'", "打开新窗口"),
                i18nc("@item:inlistbox Part of a sentence: 'Middle-clicking any task minimizes/restores window or group'", "最小化或还原窗口或任务组"),
                i18nc("@item:inlistbox Part of a sentence: 'Middle-clicking any task toggles grouping'", "切换任务分组"),
                i18nc("@item:inlistbox Part of a sentence: 'Middle-clicking any task brings it to the current virtual desktop'", "移到当前虚拟桌面")
            ]
        }

        QQC2.ComboBox {
            id: wheelEnabled
            Kirigami.FormData.label: i18nc("@label:listbox", "滚动鼠标滚轮时：")
            Layout.fillWidth: true
            Layout.minimumWidth: Kirigami.Units.gridUnit * 14
            model: [
                i18nc("@item:inlistbox Part of a sentence: 'Scrolling behavior does nothing'", "无操作"),
                i18nc("@item:inlistbox Part of a sentence: 'Scrolling behavior cycles through all tasks'", "循环切换所有任务"),
                i18nc("@item:inlistbox Part of a sentence: 'Scrolling behavior cycles through the hovered task's windows'", "循环切换鼠标所在任务的窗口"),
                i18nc("@item:inlistbox Part of a sentence: 'Scrolling behavior adjusts the hovered task’s volume'", "调节鼠标所在任务的音量"),
            ]
        }

        QQC2.CheckBox {
            id: wheelSkipMinimized
            visible: wheelEnabled.currentIndex !== 0
            text: i18nc("@option:check mouse wheel task cycling", "滚轮切换时跳过已最小化的任务")
            enabled: wheelEnabled.currentIndex !== 0
        }

        // 各筛选条件独立保存，可同时启用。
        // Filters are stored independently and can be enabled together.
        Item {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18nc("@title:group", "任务筛选")
        }

        QQC2.CheckBox {
            id: showOnlyCurrentScreen
            Kirigami.FormData.label: i18nc("@label for checkbox group", "仅显示以下任务：")
            text: i18nc("@option:check completes sentence: show only tasks", "当前屏幕上的任务")
        }

        QQC2.CheckBox {
            id: showOnlyCurrentDesktop
            text: i18nc("@option:check completes sentence: show only tasks", "当前虚拟桌面上的任务")
        }

        QQC2.CheckBox {
            id: showOnlyCurrentActivity
            text: i18nc("@option:check completes sentence: show only tasks", "当前活动中的任务")
        }

        QQC2.CheckBox {
            id: showOnlyMinimized
            text: i18nc("@option:check completes sentence: show only tasks", "已最小化的任务")
        }

        // 使用面板方向和语言书写方向决定排列选项的文案。
        // Choose the ordering labels based on panel orientation and the language's writing direction.
        Item {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18nc("@title:group", "面板与排列方向")
        }

        QQC2.CheckBox {
            id: unhideOnAttention
            Kirigami.FormData.label: i18nc("@label for checkbox", "窗口提醒：")
            text: i18nc("@option:check completes sentence: When panel is hidden", "窗口请求关注时显示面板")
            onToggled: {
                annoyingAppWorkaroundMessage.visible = !unhideOnAttention.checked;
            }
        }

        QQC2.ButtonGroup {
            id: reverseModeRadioButtonGroup
        }

        QQC2.RadioButton {
            Kirigami.FormData.label: i18nc("@label for radiobutton group", "任务排列方向：")
            checked: !reverseMode.checked
            text: {
                if (Plasmoid.formFactor === PlasmaCore.Types.Vertical) {
                    return i18nc("@option:check completes sentence: New tasks appear", "从上到下");
                }
                if (Application.layoutDirection === Qt.LeftToRight) {
                    return i18nc("@option:check completes sentence: New tasks appear", "从左到右");
                } else {
                    return i18nc("@option:check completes sentence: New tasks appear", "从右到左");
                }
            }
            QQC2.ButtonGroup.group: reverseModeRadioButtonGroup
        }

        QQC2.RadioButton {
            id: reverseMode
            checked: Plasmoid.configuration.reverseMode === true
            text: {
                if (Plasmoid.formFactor === PlasmaCore.Types.Vertical) {
                    return i18nc("@option:check completes sentence: New tasks appear", "从下到上");
                }
                if (Application.layoutDirection === Qt.LeftToRight) {
                    return i18nc("@option:check completes sentence: New tasks appear", "从右到左");
                } else {
                    return i18nc("@option:check completes sentence: New tasks appear", "从左到右");
                }
            }
            QQC2.ButtonGroup.group: reverseModeRadioButtonGroup
        }

        // 隐藏控件用于承接旧版配置字段的绑定。
        // Hidden controls retain bindings for legacy configuration fields.
        Item {
            visible: false
            QQC2.CheckBox { id: groupPopups; enabled: false }
            QQC2.CheckBox { id: onlyGroupWhenFull; enabled: false }
            QQC2.CheckBox { id: separateLaunchers; enabled: false }
            QQC2.CheckBox { id: hideLauncherOnStart; enabled: false }
        }
    }
}
