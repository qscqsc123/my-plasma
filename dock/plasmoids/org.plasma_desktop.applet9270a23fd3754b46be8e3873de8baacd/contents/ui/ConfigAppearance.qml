/*
    SPDX-FileCopyrightText: 2013 Eike Hein <hein@kde.org>
    SPDX-FileCopyrightText: 2024 Matt Anis

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// Dock 外观设置：图标、放大效果、颜色、间距和背景。
// Dock appearance settings for icons, magnification, colors, spacing, and backgrounds.
import QtQuick
import QtQuick.Layouts
import QtQuick.Controls as QQC2
import QtQuick.Dialogs as QtDialogs

import org.kde.kcmutils as KCMUtils
import org.kde.kirigami as Kirigami
import org.kde.plasma.core as PlasmaCore
import org.kde.plasma.plasmoid

KCMUtils.SimpleKCM {
    id: root

    readonly property bool plasmaPaAvailable: Qt.createComponent("PulseAudio.qml").status === Component.Ready
    readonly property bool blurPluginAvailable: Qt.createComponent("BlurAreaBridge.qml").status === Component.Ready
    readonly property bool liquidGlass: containerBackgroundTypeComboBox.currentIndex === 4
    readonly property bool systemBlur: containerBackgroundTypeComboBox.currentIndex === 3
    readonly property bool inPanel: Plasmoid.containment?.containmentType === PlasmaCore.Containment.Panel
        || Plasmoid.containment?.containmentType === PlasmaCore.Containment.CustomPanel
    readonly property bool nativePanelAvailable: inPanel && Qt.createComponent("DockNativePanel.qml").status === Component.Ready

    property alias cfg_iconSize: iconSizeSpinBox.value
    property alias cfg_iconSpacing: iconSpacingSpinBox.value
    property alias cfg_elevation: elevationSpinBox.value
    property alias cfg_screenEdgeDistance: screenEdgeDistanceSpinBox.value
    property alias cfg_horizontalPadding: horizontalPaddingSpinBox.value
    property alias cfg_verticalPadding: verticalPaddingSpinBox.value

    property alias cfg_zoomEnabled: zoomEnabledCheckBox.checked
    property alias cfg_zoomAnimationType: zoomAnimationTypeComboBox.currentIndex
    property real cfg_zoomMultiplier: Plasmoid.configuration.zoomMultiplier !== undefined ? Plasmoid.configuration.zoomMultiplier : 1.5
    property alias cfg_zoomBlastRadius: zoomBlastRadiusSpinBox.value
    property alias cfg_hoverElevation: hoverElevationSpinBox.value

    property alias cfg_containerBackgroundType: containerBackgroundTypeComboBox.currentIndex
    property color cfg_containerBackgroundColor: Plasmoid.configuration.containerBackgroundColor || "#202024"
    property alias cfg_useCustomBackgroundColor: customColor.checked
    property real cfg_blurOpacity: Plasmoid.configuration.blurOpacity !== undefined ? Plasmoid.configuration.blurOpacity : 0.35
    property alias cfg_liquidGlassBlur: glassBlur.checked
    property alias cfg_liquidGlassHighlight: glassHighlight.value
    property alias cfg_liquidGlassEdge: glassEdge.value
    property real cfg_blurSaturation: Plasmoid.configuration.blurSaturation !== undefined ? Plasmoid.configuration.blurSaturation : 1.3
    property real cfg_blurContrast: Plasmoid.configuration.blurContrast !== undefined ? Plasmoid.configuration.blurContrast : 1.0
    property real cfg_blurBrightness: Plasmoid.configuration.blurBrightness !== undefined ? Plasmoid.configuration.blurBrightness : 1.0
    property alias cfg_containerBorderWidth: containerBorderWidthSpinBox.value
    property color cfg_containerBorderColor: Plasmoid.configuration.containerBorderColor || "#38ffffff"
    property color cfg_runningIndicatorColor: Plasmoid.configuration.runningIndicatorColor || "#2689c7"
    property color cfg_dockSeparatorColor: Plasmoid.configuration.dockSeparatorColor || "#808080"
    property alias cfg_showUnpinnedApps: showUnpinnedApps.checked

    onCfg_zoomMultiplierChanged: {
        zoomMultiplierSpinBox.value = Math.round(cfg_zoomMultiplier * 10);
    }
    onCfg_blurSaturationChanged: {
        blurSaturationSpinBox.value = Math.round(cfg_blurSaturation * 10);
    }
    onCfg_blurContrastChanged: {
        blurContrastSpinBox.value = Math.round(cfg_blurContrast * 10);
    }
    onCfg_blurBrightnessChanged: {
        blurBrightnessSpinBox.value = Math.round(cfg_blurBrightness * 10);
    }

    property alias cfg_showToolTips: showToolTips.checked
    property alias cfg_highlightWindows: highlightWindows.checked
    property bool cfg_indicateAudioStreams
    property bool cfg_interactiveMute
    property bool cfg_tooltipControls

    // 保留旧版配置字段的绑定，以便继续读取已保存的设置。
    // Keep bindings for legacy configuration fields so saved settings can still be read.
    property alias cfg_maxStripes: maxStripes.value
    property alias cfg_forceStripes: forceStripes.checked
    property alias cfg_taskMaxWidth: taskMaxWidth.currentIndex

    Component.onCompleted: {
        if (maxStripes.value === 1) {
            forbidStripes.checked = true;
        } else if (!Plasmoid.configuration.forceStripes && maxStripes.value > 1) {
            allowStripes.checked = true;
        } else if (Plasmoid.configuration.forceStripes && maxStripes.value > 1) {
            forceStripes.checked = true;
        }
    }

    Kirigami.FormLayout {
        // 图标大小、间距和程序坞留白统一使用像素。
        // Measure icon size, spacing, and Dock padding in pixels.
        Item {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18nc("@title:group", "图标与尺寸")
        }

        QQC2.SpinBox {
            id: iconSizeSpinBox
            Kirigami.FormData.label: i18nc("@label:spinbox", "图标基准大小（像素）：")
            from: 24
            to: 256
            stepSize: 4
            value: Plasmoid.configuration.iconSize || 48
        }

        QQC2.Label {
            visible: root.inPanel
            text: i18n("面板厚度在 Plasma 面板设置中调整，图标大小和留白会在现有厚度内缩放。")
            wrapMode: Text.WordWrap
        }

        QQC2.SpinBox {
            id: iconSpacingSpinBox
            Kirigami.FormData.label: i18nc("@label:spinbox", "图标间距离（像素）：")
            from: 0
            to: 64
            stepSize: 1
            value: Plasmoid.configuration.iconSpacing !== undefined ? Plasmoid.configuration.iconSpacing : 4
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.text: i18n("横向 Dock 两端从边框内侧各留一个图标间距。")
        }

        QQC2.SpinBox {
            id: screenEdgeDistanceSpinBox
            readonly property string themeText: i18n("跟随主题")
            visible: root.nativePanelAvailable && Plasmoid.containment?.pluginName === "org.plasma_desktop.dockcontainment"
            Kirigami.FormData.label: i18nc("@label:spinbox", "Dock 离边距离（像素）：")
            from: -1
            to: 64
            editable: true
            value: Plasmoid.configuration.screenEdgeDistance ?? -1
            textFromValue: (value, locale) => value < 0 ? themeText : Number(value).toLocaleString(locale, "f", 0)
            valueFromText: (text, locale) => text === themeText ? -1 : Number.fromLocaleString(locale, text)
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.text: i18n("设置浮动面板中 Dock 胶囊与屏幕边缘的距离。设为 -1 可恢复主题间距。")
        }

        QQC2.SpinBox {
            id: elevationSpinBox
            Kirigami.FormData.label: root.inPanel
                ? i18nc("@label:spinbox", "靠屏幕边缘一侧的额外留白（像素）：")
                : i18nc("@label:spinbox", "程序坞离边距离（像素）：")
            from: 0
            to: 64
            stepSize: 1
            value: Plasmoid.configuration.elevation !== undefined ? Plasmoid.configuration.elevation : 8
        }

        QQC2.SpinBox {
            id: horizontalPaddingSpinBox
            visible: Plasmoid.formFactor === PlasmaCore.Types.Vertical
            Kirigami.FormData.label: i18nc("@label:spinbox", "水平内边距（像素）：")
            from: 0
            to: 64
            stepSize: 1
            value: Plasmoid.configuration.horizontalPadding !== undefined ? Plasmoid.configuration.horizontalPadding : 10
        }

        QQC2.SpinBox {
            id: verticalPaddingSpinBox
            Kirigami.FormData.label: i18nc("@label:spinbox", "额外垂直内边距（像素）：")
            from: 0
            to: 64
            stepSize: 1
            value: Plasmoid.configuration.verticalPadding ?? 0
            QQC2.ToolTip.visible: hovered
            QQC2.ToolTip.text: i18nc("@info:tooltip", "基础内边距为 4 像素，最终内边距为 4 加上此处设置值。")
        }

        // 启用图标缩放后才显示倍率和影响范围。
        // Show the magnification factor and range only when icon magnification is enabled.
        Item {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18nc("@title:group", "缩放与动画")
        }

        QQC2.CheckBox {
            id: zoomEnabledCheckBox
            Kirigami.FormData.label: i18nc("@label:checkbox", "图标缩放：")
            text: i18nc("@option:check", "悬停时放大图标")
            checked: Plasmoid.configuration.zoomEnabled !== undefined ? Plasmoid.configuration.zoomEnabled : true
        }

        QQC2.ComboBox {
            id: zoomAnimationTypeComboBox
            visible: zoomEnabledCheckBox.checked
            Kirigami.FormData.label: i18nc("@label:combobox", "动画方式：")
            model: [
                i18nc("@item:inlistbox", "弹簧（快速回弹）"),
                i18nc("@item:inlistbox", "平滑（三次缓出）")
            ]
            currentIndex: Plasmoid.configuration.zoomAnimationType !== undefined ? Plasmoid.configuration.zoomAnimationType : 0
        }

        QQC2.SpinBox {
            id: zoomMultiplierSpinBox
            visible: zoomEnabledCheckBox.checked
            Kirigami.FormData.label: i18nc("@label:spinbox", "放大倍率：")
            from: 10
            to: 35
            stepSize: 1
            value: Math.round((Plasmoid.configuration.zoomMultiplier !== undefined ? Plasmoid.configuration.zoomMultiplier : 1.5) * 10)
            textFromValue: function(value, locale) {
                return (value / 10.0).toFixed(1) + "x";
            }
            valueFromText: function(text, locale) {
                return Math.round(parseFloat(text) * 10);
            }
            onValueChanged: {
                root.cfg_zoomMultiplier = value / 10.0;
            }
        }

        QQC2.SpinBox {
            id: zoomBlastRadiusSpinBox
            visible: zoomEnabledCheckBox.checked
            Kirigami.FormData.label: i18nc("@label:spinbox", "放大影响范围（图标数）：")
            from: 1
            to: 4
            stepSize: 1
            value: Plasmoid.configuration.zoomBlastRadius !== undefined ? Plasmoid.configuration.zoomBlastRadius : 2
        }

        QQC2.SpinBox {
            id: hoverElevationSpinBox
            visible: zoomEnabledCheckBox.checked
            Kirigami.FormData.label: i18nc("@label:spinbox", "悬停抬升距离（像素）：")
            from: 0
            to: 32
            stepSize: 2
            value: Plasmoid.configuration.hoverElevation !== undefined ? Plasmoid.configuration.hoverElevation : 12
        }

        // 背景样式的顺序与保存的枚举值对应。
        // Background styles follow the order of the stored enum values.
        Item {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18nc("@title:group", "程序坞背景与边框")
        }

        QQC2.ComboBox {
            id: containerBackgroundTypeComboBox
            Kirigami.FormData.label: i18nc("@label:combobox", "背景样式：")
            model: [
                i18nc("@option:combobox", "纯色"),
                i18nc("@option:combobox", "透明"),
                i18nc("@option:combobox", "半透明"),
                i18nc("@option:combobox", "系统模糊"),
                i18nc("@option:combobox", "液态玻璃")
            ]
            currentIndex: Plasmoid.configuration.containerBackgroundType !== undefined ? Plasmoid.configuration.containerBackgroundType : 0
        }

        QQC2.Label {
            visible: root.systemBlur && !root.blurPluginAvailable
            text: i18nc("@info:usagetip", "启用 Dock 背景模糊需要 Dock 模糊模块。当前使用半透明背景。")
            font: Kirigami.Theme.smallFont
            opacity: 0.75
            wrapMode: Text.WordWrap
            Layout.fillWidth: true
        }

        QQC2.CheckBox {
            id: glassBlur
            visible: root.liquidGlass
            enabled: root.nativePanelAvailable
            text: i18n("使用系统背景模糊")
        }

        QQC2.CheckBox {
            id: customColor
            visible: root.liquidGlass
            text: i18n("自定义背景颜色")
        }

        RowLayout {
            visible: containerBackgroundTypeComboBox.currentIndex !== 1 && (!root.liquidGlass || customColor.checked)
            Kirigami.FormData.label: i18n("背景颜色：")
            spacing: Kirigami.Units.smallSpacing

            Rectangle {
                width: Kirigami.Units.gridUnit * 1.5
                height: Kirigami.Units.gridUnit * 1.5
                radius: Kirigami.Units.smallSpacing
                color: root.cfg_containerBackgroundColor
                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.25)
                border.width: 1
            }

            QQC2.Button {
                text: i18nc("@action:button", "选择颜色…")
                icon.name: "color-picker"
                onClicked: {
                    bgColorDialog.selectedColor = root.cfg_containerBackgroundColor;
                    bgColorDialog.open();
                }
            }

            QtDialogs.ColorDialog {
                id: bgColorDialog
                title: i18nc("@title:window", "选择背景颜色")
                onAccepted: {
                    root.cfg_containerBackgroundColor = selectedColor;
                }
            }
        }

        QQC2.SpinBox {
            id: blurOpacitySpinBox
            visible: containerBackgroundTypeComboBox.currentIndex === 2 || root.systemBlur || root.liquidGlass
            Kirigami.FormData.label: i18n("背景不透明度（%）：")
            from: 0
            to: 100
            editable: true
            value: Math.round(root.cfg_blurOpacity * 100)
            onValueModified: root.cfg_blurOpacity = value / 100
        }

        QQC2.SpinBox {
            id: glassHighlight
            visible: root.liquidGlass
            Kirigami.FormData.label: i18n("玻璃高光强度（%）：")
            from: 0
            to: 100
            editable: true
        }

        QQC2.SpinBox {
            id: glassEdge
            visible: root.liquidGlass
            Kirigami.FormData.label: i18n("玻璃边缘亮度（%）：")
            from: 0
            to: 100
            editable: true
        }

        QQC2.SpinBox {
            id: blurSaturationSpinBox
            visible: root.systemBlur && root.blurPluginAvailable
            Kirigami.FormData.label: i18nc("@label:spinbox", "模糊饱和度：")
            from: 0
            to: 20
            stepSize: 1
            value: Math.round((Plasmoid.configuration.blurSaturation !== undefined ? Plasmoid.configuration.blurSaturation : 1.3) * 10)
            textFromValue: function(value, locale) {
                return (value / 10.0).toFixed(1) + "x";
            }
            valueFromText: function(text, locale) {
                return Math.round(parseFloat(text) * 10) || 0;
            }
            onValueChanged: {
                root.cfg_blurSaturation = value / 10.0;
            }
        }

        QQC2.SpinBox {
            id: blurContrastSpinBox
            visible: root.systemBlur && root.blurPluginAvailable
            Kirigami.FormData.label: i18nc("@label:spinbox", "模糊对比度：")
            from: 5
            to: 15
            stepSize: 1
            value: Math.round((Plasmoid.configuration.blurContrast !== undefined ? Plasmoid.configuration.blurContrast : 1.0) * 10)
            textFromValue: function(value, locale) {
                return (value / 10.0).toFixed(1) + "x";
            }
            valueFromText: function(text, locale) {
                return Math.round(parseFloat(text) * 10) || 0;
            }
            onValueChanged: {
                root.cfg_blurContrast = value / 10.0;
            }
        }

        QQC2.SpinBox {
            id: blurBrightnessSpinBox
            visible: root.systemBlur && root.blurPluginAvailable
            Kirigami.FormData.label: i18nc("@label:spinbox", "模糊亮度：")
            from: 5
            to: 15
            stepSize: 1
            value: Math.round((Plasmoid.configuration.blurBrightness !== undefined ? Plasmoid.configuration.blurBrightness : 1.0) * 10)
            textFromValue: function(value, locale) {
                return (value / 10.0).toFixed(1) + "x";
            }
            valueFromText: function(text, locale) {
                return Math.round(parseFloat(text) * 10) || 0;
            }
            onValueChanged: {
                root.cfg_blurBrightness = value / 10.0;
            }
        }

        QQC2.SpinBox {
            id: containerBorderWidthSpinBox
            visible: !root.liquidGlass
            Kirigami.FormData.label: i18nc("@label:spinbox", "边框粗细（像素）：")
            from: 0
            to: 10
            stepSize: 1
            value: Plasmoid.configuration.containerBorderWidth !== undefined ? Plasmoid.configuration.containerBorderWidth : 1
        }

        RowLayout {
            visible: containerBorderWidthSpinBox.visible && containerBorderWidthSpinBox.value > 0
            Kirigami.FormData.label: i18nc("@label", "边框颜色：")
            spacing: Kirigami.Units.smallSpacing

            Rectangle {
                width: Kirigami.Units.gridUnit * 1.5
                height: Kirigami.Units.gridUnit * 1.5
                radius: Kirigami.Units.smallSpacing
                color: root.cfg_containerBorderColor
                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.25)
                border.width: 1
            }

            QQC2.Button {
                text: i18nc("@action:button", "选择颜色…")
                icon.name: "color-picker"
                onClicked: borderColorDialog.open()
            }

            QtDialogs.ColorDialog {
                id: borderColorDialog
                title: i18nc("@title:window", "选择边框颜色")
                selectedColor: root.cfg_containerBorderColor
                onAccepted: {
                    root.cfg_containerBorderColor = selectedColor;
                }
            }
        }

        // 音频控件依赖 Plasma 音频模块。
        // Audio controls depend on the Plasma audio module.
        Item {
            Kirigami.FormData.isSection: true
            Kirigami.FormData.label: i18nc("@title:group", "预览与指示器")
        }

        RowLayout {
            Kirigami.FormData.label: i18nc("@label", "运行指示点颜色：")
            spacing: Kirigami.Units.smallSpacing

            Rectangle {
                width: Kirigami.Units.gridUnit * 1.5
                height: width
                radius: width / 2
                color: root.cfg_runningIndicatorColor
                border.color: Kirigami.Theme.textColor
                border.width: 1
            }

            QQC2.Button {
                text: i18nc("@action:button", "选择颜色…")
                icon.name: "color-picker"
                onClicked: {
                    runningIndicatorColorDialog.selectedColor = root.cfg_runningIndicatorColor;
                    runningIndicatorColorDialog.open();
                }
            }

            QtDialogs.ColorDialog {
                id: runningIndicatorColorDialog
                title: i18nc("@title:window", "选择运行指示点颜色")
                onAccepted: root.cfg_runningIndicatorColor = selectedColor
            }
        }

        RowLayout {
            Kirigami.FormData.label: i18nc("@label", "分隔线颜色：")
            spacing: Kirigami.Units.smallSpacing

            Rectangle {
                width: Kirigami.Units.gridUnit * 1.5
                height: width
                radius: Kirigami.Units.smallSpacing
                color: root.cfg_dockSeparatorColor
                border.color: Kirigami.Theme.textColor
                border.width: 1
            }

            QQC2.Button {
                text: i18nc("@action:button", "选择颜色…")
                icon.name: "color-picker"
                onClicked: {
                    dockSeparatorColorDialog.selectedColor = root.cfg_dockSeparatorColor;
                    dockSeparatorColorDialog.open();
                }
            }

            QtDialogs.ColorDialog {
                id: dockSeparatorColorDialog
                title: i18nc("@title:window", "选择分隔线颜色")
                onAccepted: root.cfg_dockSeparatorColor = selectedColor
            }
        }

        QQC2.CheckBox {
            id: showUnpinnedApps
            text: i18nc("@option:check", "显示未固定的应用图标")
        }

        QQC2.CheckBox {
            id: showToolTips
            Kirigami.FormData.label: i18nc("@label for preview checkboxes", "窗口预览：")
            text: i18nc("@option:check section General", "悬停在任务上时显示窗口预览")
        }

        QQC2.CheckBox {
            id: highlightWindows
            visible: showToolTips.checked
            text: i18nc("@option:check section General", "悬停在预览上时隐藏其他窗口")
        }

        QQC2.CheckBox {
            id: indicateAudioStreams
            Kirigami.FormData.label: i18nc("@label for audio indicator checkboxes", "音频指示器：")
            text: i18nc("@option:check section General", "任务播放音频时显示指示器")
            checked: root.cfg_indicateAudioStreams && root.plasmaPaAvailable
            onToggled: root.cfg_indicateAudioStreams = checked
            enabled: root.plasmaPaAvailable
        }

        QQC2.CheckBox {
            id: interactiveMute
            visible: indicateAudioStreams.checked && root.plasmaPaAvailable
            text: i18nc("@option:check section General", "点击指示器时将任务静音")
            checked: root.cfg_interactiveMute && root.plasmaPaAvailable
            onToggled: root.cfg_interactiveMute = checked
            enabled: indicateAudioStreams.checked && root.plasmaPaAvailable
        }

        QQC2.CheckBox {
            id: tooltipControls
            Kirigami.FormData.label: i18nc("@label for media controls checkbox", "媒体控制：")
            text: i18nc("@option:check section General", "在提示中显示媒体播放和音量控件")
            checked: root.cfg_tooltipControls && root.plasmaPaAvailable
            onToggled: root.cfg_tooltipControls = checked
            enabled: root.plasmaPaAvailable
        }

        // 隐藏控件用于承接旧版配置字段的绑定。
        // Hidden controls retain bindings for legacy configuration fields.
        Item {
            visible: false
            QQC2.ComboBox { id: taskMaxWidth; model: [] }
            QQC2.RadioButton { id: forbidStripes }
            QQC2.RadioButton { id: allowStripes }
            QQC2.RadioButton { id: forceStripes }
            QQC2.SpinBox { id: maxStripes; value: 1 }
        }
    }
}
