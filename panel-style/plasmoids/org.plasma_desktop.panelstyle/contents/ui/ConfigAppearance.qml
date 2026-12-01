// SPDX-License-Identifier: GPL-2.0-or-later
// 顶栏配置界面：面板圆角、任务样式、托盘尺寸和收纳开关。
// Top panel settings for corner rounding, task style, tray size, and the collection toggle.
import QtQuick
import QtQuick.Controls as Controls
import org.kde.kcmutils as KCM
import org.kde.kirigami as Kirigami

KCM.SimpleKCM {
    property alias cfg_customBackground: customBackground.checked
    property alias cfg_glassBackground: glassBackground.checked
    property alias cfg_topLeftRadius: topLeft.value
    property alias cfg_topRightRadius: topRight.value
    property alias cfg_bottomLeftRadius: bottomLeft.value
    property alias cfg_bottomRightRadius: bottomRight.value
    property alias cfg_backgroundOpacity: opacityPercent.value
    property alias cfg_taskStyleEnabled: taskStyle.checked
    // Keep the existing configuration key so saved percentages also apply to the background.
    // 保留现有配置键，让已保存的百分比也适用于背景。
    property alias cfg_taskIconRounding: taskBackground.value
    property alias cfg_trayStyleEnabled: trayStyle.checked
    property alias cfg_trayIconSize: traySize.value
    property alias cfg_trayBackgroundRounding: trayBackground.value
    property alias cfg_trayCollectionEnabled: trayCollection.checked

    component CornerSpinBox: Controls.SpinBox {
        from: -1
        to: 64
        textFromValue: (value, locale) => value === -1 ? i18n("沿用原值") : Number(value).toLocaleString(locale, "f", 0)
    }

    Kirigami.FormLayout {
        Controls.CheckBox {
            id: customBackground
            text: i18n("自定义面板背景")
        }

        Controls.CheckBox {
            id: glassBackground
            text: i18n("玻璃渐变和描边")
            enabled: customBackground.checked
        }

        CornerSpinBox {
            id: topLeft
            Kirigami.FormData.label: i18n("左上圆角（逻辑像素）：")
            enabled: customBackground.checked
        }

        CornerSpinBox {
            id: topRight
            Kirigami.FormData.label: i18n("右上圆角（逻辑像素）：")
            enabled: customBackground.checked
        }

        CornerSpinBox {
            id: bottomLeft
            Kirigami.FormData.label: i18n("左下圆角（逻辑像素）：")
            enabled: customBackground.checked
        }

        CornerSpinBox {
            id: bottomRight
            Kirigami.FormData.label: i18n("右下圆角（逻辑像素）：")
            enabled: customBackground.checked
        }

        Controls.SpinBox {
            id: opacityPercent
            Kirigami.FormData.label: i18n("背景不透明度（%）：")
            enabled: customBackground.checked
            from: 0
            to: 100
            editable: true
        }

        Controls.CheckBox {
            id: taskStyle
            text: i18n("自定义任务图标尺寸和背景")
        }

        Controls.SpinBox {
            id: taskBackground
            Kirigami.FormData.label: i18n("任务背景框圆角（%，100 为圆形）：")
            enabled: taskStyle.checked
            from: 0
            to: 100
            editable: true
        }

        Controls.CheckBox {
            id: trayStyle
            text: i18n("自定义系统托盘尺寸和背景")
        }

        Controls.SpinBox {
            id: traySize
            Kirigami.FormData.label: i18n("托盘图标大小（逻辑像素）：")
            enabled: trayStyle.checked
            from: 8
            to: 64
            editable: true
        }

        Controls.SpinBox {
            id: trayBackground
            Kirigami.FormData.label: i18n("托盘背景圆角（%，100 为圆形）：")
            enabled: trayStyle.checked
            from: 0
            to: 100
            editable: true
        }

        Controls.CheckBox {
            id: trayCollection
            text: i18n("启用托盘收纳与 Alt 拖动排序")
        }
    }
}