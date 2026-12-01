/*
    SPDX-FileCopyrightText: 2013 Eike Hein <hein@kde.org>

    SPDX-License-Identifier: GPL-2.0-or-later
*/

// 注册 Dock 的外观和行为配置页，供 Plasma 的小组件设置打开。
// Register the Dock appearance and behavior pages in Plasma's widget settings.
import QtQuick

import org.kde.plasma.configuration

ConfigModel {
    ConfigCategory {
         name: i18nc("@title:group for configuration dialog page", "外观")
         icon: "preferences-desktop-color"
         source: "ConfigAppearance.qml"
    }
    ConfigCategory {
         name: i18nc("@title:group for configuration dialog page", "行为")
         icon: "preferences-desktop"
         source: "ConfigBehavior.qml"
    }
}
