// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import org.kde.kirigami as Kirigami

Item {
    id: root

    required property string iconName
    property string customImage
    property bool active: false

    // 玻璃后的窗口颜色可与 Plasma 主题不同，默认图标自带对比色。
    readonly property bool useContrastBackground: !customImage && iconName === "start-here-kde-symbolic"
    readonly property real diameter: Math.min(width, height)

    Rectangle {
        anchors.centerIn: parent
        width: root.diameter * 0.88
        height: width
        radius: width * 0.24
        color: root.active ? "#375982" : "#252c37"
        border.color: root.active ? "#b9e1ff" : "#b0bbc9"
        border.width: root.active ? 2 : 1
        visible: root.useContrastBackground

        Grid {
            anchors.centerIn: parent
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
    }

    Kirigami.Icon {
        anchors.fill: parent
        visible: !root.useContrastBackground
        source: visible ? (root.customImage || root.iconName) : ""
        active: root.active
        smooth: true
    }
}