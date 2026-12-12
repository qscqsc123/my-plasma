// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root

    required property string iconName
    property string customImage
    property bool active: false

    readonly property bool useDefaultIcon: !customImage && iconName === "start-here-kde-symbolic"
    readonly property real diameter: Math.min(width, height)

    // 只绘制四宫格，底板和悬停轮廓由 Dock 统一处理。
    Grid {
        anchors.centerIn: parent
        visible: root.useDefaultIcon
        columns: 2
        spacing: root.diameter * 0.07

        Repeater {
            model: ["#70b7ff", "#68e0b0", "#ffcb70", "#ff8ea8"]
            Rectangle {
                required property color modelData
                width: root.diameter * 0.19
                height: width
                radius: width * 0.24
                color: modelData
            }
        }
    }

    Kirigami.Icon {
        anchors.fill: parent
        visible: !root.useDefaultIcon
        source: visible ? (root.customImage || root.iconName) : ""
        active: root.active
        smooth: true
    }
}