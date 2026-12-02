# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.22)
project(MyPlasmaDockRegion LANGUAGES CXX)

find_package(Qt6 REQUIRED COMPONENTS Gui Qml)
qt_add_library(dockregionplugin MODULE dockregion.cpp)
set_target_properties(dockregionplugin PROPERTIES CXX_STANDARD 17 AUTOMOC ON)
target_link_libraries(dockregionplugin PRIVATE Qt6::Gui Qt6::Qml)
install(TARGETS dockregionplugin LIBRARY DESTINATION .)