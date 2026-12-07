# SPDX-License-Identifier: GPL-2.0-or-later
cmake_minimum_required(VERSION 3.22)
project(ex-magiclamp LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(QT_MAJOR_VERSION 6)

find_package(ECM REQUIRED NO_MODULE)
list(APPEND CMAKE_MODULE_PATH ${ECM_MODULE_PATH} ${ECM_KDE_MODULE_DIR})
include(KDEInstallDirs)
include(KDECompilerSettings NO_POLICY_SCOPE)

find_package(Qt6 6.6 REQUIRED COMPONENTS Core DBus Widgets)
find_package(KWin REQUIRED COMPONENTS kwineffects)
find_package(KF6 REQUIRED COMPONENTS Config CoreAddons KCMUtils)
find_package(Wayland REQUIRED COMPONENTS Server)

add_library(ex-magiclamp MODULE magiclamp.cpp)
target_link_libraries(ex-magiclamp PRIVATE KWin::kwin KF6::ConfigCore Qt6::DBus Wayland::Server)
set_target_properties(ex-magiclamp PROPERTIES PREFIX "")
set_property(TARGET ex-magiclamp APPEND PROPERTY AUTOMOC_MACRO_NAMES
    KWIN_EFFECT_FACTORY_SUPPORTED_ENABLED)

# KWin 版本写入 MOC 生成的插件接口，SDK 版本变化时需要重新生成并编译。
target_compile_definitions(ex-magiclamp PRIVATE "MAGICLAMP_BUILD_KWIN_VERSION=\"${KWin_VERSION}\"")

# KWin 6.6 passes a timestamp to the paint hook. Detect the signature for backports as well.
get_target_property(kwin_include_dirs KWin::kwin INTERFACE_INCLUDE_DIRECTORIES)
find_path(kwin_effect_include_dir effect/effect.h PATHS ${kwin_include_dirs} NO_DEFAULT_PATH REQUIRED)
set(kwin_effect_header "${kwin_effect_include_dir}/effect/effect.h")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${kwin_effect_header}")
file(READ "${kwin_effect_header}" kwin_effect_api)
if(kwin_effect_api MATCHES "prePaintWindow\\([^;]*std::chrono::milliseconds")
    target_compile_definitions(ex-magiclamp PRIVATE MAGICLAMP_KWIN_PAINT_TIME_API)
endif()

install(TARGETS ex-magiclamp
    DESTINATION ${KDE_INSTALL_PLUGINDIR}/kwin/effects/plugins
    COMPONENT kwin_ex_magiclamp)

add_library(ex-magiclamp-config MODULE magiclampconfig.cpp)
target_link_libraries(ex-magiclamp-config PRIVATE KF6::ConfigCore KF6::CoreAddons KF6::KCMUtils Qt6::DBus Qt6::Widgets)
set_target_properties(ex-magiclamp-config PROPERTIES PREFIX "")
install(TARGETS ex-magiclamp-config
    DESTINATION ${KDE_INSTALL_PLUGINDIR}/kwin/effects/configs
    COMPONENT kwin_ex_magiclamp)