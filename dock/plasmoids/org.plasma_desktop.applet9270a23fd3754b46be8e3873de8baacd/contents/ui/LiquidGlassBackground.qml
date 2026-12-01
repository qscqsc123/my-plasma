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
    property int customBorderWidth: 1
    property color customBorderColor: "#38ffffff"
    property bool isVertical: false

    property real blurOpacity: 0.35
    property real blurSaturation: 1.3
    property real blurContrast: 1.0
    property real blurBrightness: 1.0

    // 通过桥接组件探测可选模糊模块，缺失时依旧绘制 QML 背景。
    // Use the bridge to detect the optional blur module. Draw the QML background even when the module is unavailable.
    readonly property bool hasBlurPlugin: {
        const comp = Qt.createComponent("BlurAreaBridge.qml");
        return comp.status === Component.Ready;
    }

    // 只有系统模糊和液态玻璃模式需要向 KWin 注册模糊区域。
    // Only the system blur and liquid glass modes register a blur region with KWin.
    Loader {
        id: blurBridgeLoader
        anchors.fill: parent
        active: (root.backgroundType === 3 || root.backgroundType === 4) && root.hasBlurPlugin
        asynchronous: false
        source: root.hasBlurPlugin ? "BlurAreaBridge.qml" : ""
        property real radius: root.radius
        property real saturation: root.blurSaturation
        property real contrast: root.blurContrast
        property real intensity: root.blurBrightness
    }

    // ==========================================
    // MODE 0: SOLID BACKGROUND
    // 模式 0：纯色背景。
    // ==========================================
    Rectangle {
        id: solidBackground
        visible: root.backgroundType === 0
        anchors.fill: parent
        radius: root.radius
        color: root.customBackgroundColor
        border.color: root.customBorderWidth > 0 ? root.customBorderColor : "transparent"
        border.width: root.customBorderWidth
    }

    // ==========================================
    // MODE 2: TRANSLUCENT & MODE 3: SYSTEM BLUR
    // (Translucent is pure QML tint; System Blur adds KWin blur behind it)
    // 模式 2 为半透明，仅使用 QML 着色。模式 3 为系统模糊，在着色背后叠加 KWin 模糊。
    // ==========================================
    Rectangle {
        id: translucentOrBlurBackground
        visible: root.backgroundType === 2 || root.backgroundType === 3
        anchors.fill: parent
        radius: root.radius
        color: Qt.rgba(root.customBackgroundColor.r, root.customBackgroundColor.g, root.customBackgroundColor.b, root.blurOpacity)
        border.color: root.customBorderWidth > 0 ? root.customBorderColor : "transparent"
        border.width: root.customBorderWidth
    }

    // ==========================================
    // MODE 4: LIQUID GLASS
    // 模式 4：液态玻璃。
    // ==========================================
    Item {
        id: liquidGlassContainer
        visible: root.backgroundType === 4
        anchors.fill: parent

        // Single clean glass base rectangle with crisp border
        // 使用单个矩形作为玻璃底板，保持轮廓清晰。
        Rectangle {
            id: glassBase
            anchors.fill: parent
            radius: root.radius
            color: {
                const isDark = Kirigami.Theme.backgroundColor.hslLightness < 0.5;
                return isDark
                    ? Qt.rgba(0.12, 0.12, 0.15, root.blurOpacity)
                    : Qt.rgba(0.96, 0.97, 1.0, root.blurOpacity);
            }
            border.color: root.customBorderWidth > 0 ? root.customBorderColor : "transparent"
            border.width: root.customBorderWidth

            // Internal gloss sheen inset safely inside the border
            // 将玻璃高光向内缩进，确保它留在边框内。
            Rectangle {
                anchors.fill: parent
                anchors.margins: Math.max(0, root.customBorderWidth)
                radius: Math.max(0, root.radius - root.customBorderWidth)
                color: "transparent"
                gradient: Gradient {
                    orientation: root.isVertical ? Gradient.Horizontal : Gradient.Vertical
                    GradientStop { position: 0.0; color: Qt.rgba(1, 1, 1, 0.16) }
                    GradientStop { position: 0.35; color: Qt.rgba(1, 1, 1, 0.04) }
                    GradientStop { position: 0.75; color: Qt.rgba(1, 1, 1, 0.01) }
                    GradientStop { position: 1.0; color: Qt.rgba(1, 1, 1, 0.06) }
                }
            }
        }
    }
}
