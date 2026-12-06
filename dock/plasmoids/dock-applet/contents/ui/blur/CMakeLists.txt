# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.22)
project(MyPlasmaDockRegion LANGUAGES CXX)

find_package(ECM REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_KDE_MODULE_DIR})
set(QT_MAJOR_VERSION 6)
include(KDEInstallDirs)

find_package(PlasmaQuick REQUIRED)
find_package(Qt6 REQUIRED COMPONENTS DBus Gui Qml)
find_package(KWayland REQUIRED)
qt_add_library(dockregionplugin MODULE dockregion.cpp)
set_target_properties(dockregionplugin PROPERTIES CXX_STANDARD 17 AUTOMOC ON)
target_link_libraries(dockregionplugin PRIVATE Qt6::DBus Qt6::Gui Qt6::Qml Plasma::KWaylandClient Plasma::PlasmaQuick)
install(TARGETS dockregionplugin LIBRARY DESTINATION .)