// SPDX-FileCopyrightText: 2024 Matt Anis
// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami

Rectangle {
    id: root

    property color customBackgroundColor: "#ffffff"
    property bool useCustomGlassTint: false
    property real backgroundOpacity: 0.35
    property real glassHighlight: 0.16
    property real glassEdge: 0.22

    readonly property color themeTint: Kirigami.Theme.backgroundColor.hslLightness < 0.5 ? "#1f1f26" : "#f5f7ff"
    color: Qt.alpha(useCustomGlassTint ? customBackgroundColor : themeTint, backgroundOpacity)
    border.color: Qt.alpha("white", glassEdge)
    border.width: glassEdge > 0 ? 1 : 0

    // 高光留在描边内侧，与圆角底板对齐。
    // Keep the sheen inside the border and aligned with the rounded surface.
    Rectangle {
        anchors.fill: parent
        anchors.margins: root.border.width
        visible: root.glassHighlight > 0
        radius: Math.max(0, root.radius - anchors.margins)
        gradient: Gradient {
            GradientStop { position: 0.0; color: Qt.alpha("white", root.glassHighlight) }
            GradientStop { position: 0.35; color: Qt.alpha("white", root.glassHighlight * 0.25) }
            GradientStop { position: 0.75; color: Qt.alpha("white", root.glassHighlight * 0.0625) }
            GradientStop { position: 1.0; color: Qt.alpha("white", root.glassHighlight * 0.375) }
        }
    }
}