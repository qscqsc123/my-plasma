/*
    SPDX-FileCopyrightText: 2024 Matt Anis
    SPDX-License-Identifier: GPL-2.0-or-later
*/

// 绘制整条 Dock 的玻璃底板；独立于应用和原生小组件的布局。
// Draw the glass backing for the entire Dock independently of the layout of apps and native widgets.
import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root

    property real radius: Math.min(width, height) / 3
    property int backgroundType: 0 // 0 = Solid, 1 = Transparent, 2 = Translucent, 3 = SystemBlur, 4 = LiquidGlass — 0 为纯色，1 为透明，2 为半透明，3 为系统模糊，4 为液态玻璃
    property color customBackgroundColor: "#202024"
    property bool useCustomGlassTint: false
    property int customBorderWidth: 1
    property color customBorderColor: "#38ffffff"
    property bool isVertical: false

    property real backgroundOpacity: 0.35
    property real glassHighlight: 0.16
    property real glassEdge: 0.22
    property real blurSaturation: 1.3
    property real blurContrast: 1.0
    property real blurBrightness: 1.0

    // 通过桥接组件探测可选模糊模块，缺失时依旧绘制 QML 背景。
    // Use the bridge to detect the optional blur module. Draw the QML background even when the module is unavailable.
    readonly property bool hasBlurPlugin: Qt.createComponent("BlurAreaBridge.qml").status === Component.Ready

    // 单独的系统模糊模式继续支持上游桥接组件。
    // Keep the upstream bridge for the separate system-blur mode.
    Loader {
        id: blurBridgeLoader
        anchors.fill: parent
        active: root.backgroundType === 3 && root.hasBlurPlugin
        asynchronous: false
        source: active ? "BlurAreaBridge.qml" : ""
        property real radius: root.radius
        property real saturation: root.blurSaturation
        property real contrast: root.blurContrast
        property real intensity: root.blurBrightness
    }

    // 纯色、半透明和上游模糊共用自定义颜色与边框。
    // Solid, translucent, and upstream blur modes share the custom tint and border.
    Rectangle {
        visible: root.backgroundType === 0 || root.backgroundType === 2 || root.backgroundType === 3
        anchors.fill: parent
        radius: root.radius
        color: root.backgroundType === 0 ? root.customBackgroundColor : Qt.alpha(root.customBackgroundColor, root.backgroundOpacity)
        border.color: root.customBorderColor
        border.width: root.customBorderWidth
    }

    Rectangle {
        id: glassBase
        visible: root.backgroundType === 4
        anchors.fill: parent
        radius: root.radius
        readonly property color themeTint: Kirigami.Theme.backgroundColor.hslLightness < 0.5 ? "#1f1f26" : "#f5f7ff"
        color: Qt.alpha(root.useCustomGlassTint ? root.customBackgroundColor : themeTint, root.backgroundOpacity)
        border.color: Qt.alpha("white", root.glassEdge)
        border.width: root.glassEdge > 0 ? 1 : 0

        // 将玻璃高光向内缩进，确保它留在边框内。
        // Inset the glass sheen so it stays inside the border.
        Rectangle {
            anchors.fill: parent
            anchors.margins: glassBase.border.width
            visible: root.glassHighlight > 0
            radius: Math.max(0, root.radius - anchors.margins)
            gradient: Gradient {
                orientation: root.isVertical ? Gradient.Horizontal : Gradient.Vertical
                GradientStop { position: 0.0; color: Qt.alpha("white", root.glassHighlight) }
                GradientStop { position: 0.35; color: Qt.alpha("white", root.glassHighlight * 0.25) }
                GradientStop { position: 0.75; color: Qt.alpha("white", root.glassHighlight * 0.0625) }
                GradientStop { position: 1.0; color: Qt.alpha("white", root.glassHighlight * 0.375) }
            }
        }
    }
}
