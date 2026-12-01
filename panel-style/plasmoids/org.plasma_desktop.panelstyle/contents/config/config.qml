// SPDX-License-Identifier: GPL-2.0-or-later
// 注册顶栏样式小组件的外观配置页。
// Register the appearance settings page for the top panel style widget.
import org.kde.plasma.configuration

ConfigModel {
    ConfigCategory {
        name: i18n("外观")
        icon: "preferences-desktop-theme"
        source: "ConfigAppearance.qml"
    }
}