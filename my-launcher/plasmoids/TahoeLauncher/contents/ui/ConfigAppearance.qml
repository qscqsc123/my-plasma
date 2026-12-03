// SPDX-License-Identifier: GPL-2.0-or-later
import QtQuick
import QtQuick.Controls as Controls
import QtQuick.Dialogs as Dialogs
import QtQuick.Layouts
import org.kde.kcmutils as KCM
import org.kde.kirigami as Kirigami

KCM.SimpleKCM {
    id: root

    property alias cfg_liquidGlassEnabled: glass.checked
    property alias cfg_liquidGlassBlur: blur.checked
    property alias cfg_liquidGlassCustomColor: customColor.checked
    property color cfg_liquidGlassColor: "white"
    property alias cfg_liquidGlassOpacity: backgroundOpacity.value
    property alias cfg_liquidGlassHighlight: highlight.value
    property alias cfg_liquidGlassEdge: edge.value
    property alias cfg_liquidGlassRadius: cornerRadius.value

    Kirigami.FormLayout {
        Controls.CheckBox {
            id: glass
            text: i18n("为启动器弹窗启用液态玻璃")
        }

        Controls.CheckBox {
            id: blur
            text: i18n("使用系统背景模糊")
            enabled: glass.checked
        }

        Controls.CheckBox {
            id: customColor
            text: i18n("自定义背景颜色")
            enabled: glass.checked
        }

        RowLayout {
            Kirigami.FormData.label: i18n("背景颜色：")
            visible: customColor.checked
            enabled: customColor.enabled

            Rectangle {
                implicitWidth: Kirigami.Units.gridUnit * 1.5
                implicitHeight: implicitWidth
                radius: Kirigami.Units.smallSpacing
                color: root.cfg_liquidGlassColor
                border.color: Qt.alpha(Kirigami.Theme.textColor, 0.25)
                border.width: 1
            }

            Controls.Button {
                text: i18n("选择颜色…")
                icon.name: "color-picker"
                onClicked: {
                    colorDialog.selectedColor = root.cfg_liquidGlassColor;
                    colorDialog.open();
                }
            }

            Dialogs.ColorDialog {
                id: colorDialog
                title: i18n("选择背景颜色")
                onAccepted: root.cfg_liquidGlassColor = selectedColor
            }
        }

        Controls.SpinBox {
            id: backgroundOpacity
            Kirigami.FormData.label: i18n("背景不透明度（%）：")
            to: 100
            editable: true
            enabled: glass.checked
        }

        Controls.SpinBox {
            id: highlight
            Kirigami.FormData.label: i18n("高光强度（%）：")
            to: 100
            editable: true
            enabled: glass.checked
        }

        Controls.SpinBox {
            id: edge
            Kirigami.FormData.label: i18n("边缘强度（%）：")
            to: 100
            editable: true
            enabled: glass.checked
        }

        Controls.SpinBox {
            id: cornerRadius
            Kirigami.FormData.label: i18n("圆角半径（像素）：")
            to: 48
            editable: true
            enabled: glass.checked
        }
    }
}