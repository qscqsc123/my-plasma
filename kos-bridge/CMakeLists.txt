cmake_minimum_required(VERSION 3.21)

project(kos-bridge LANGUAGES CXX)
enable_language(C)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(QT_MAJOR_VERSION 6)

find_package(ECM REQUIRED NO_MODULE)
set(CMAKE_MODULE_PATH ${CMAKE_MODULE_PATH} ${ECM_MODULE_PATH} ${ECM_KDE_MODULE_DIR})

include(KDEInstallDirs)
include(KDECMakeSettings)
include(KDECompilerSettings NO_POLICY_SCOPE)

find_package(Qt6 6.6 REQUIRED COMPONENTS Core DBus Gui Widgets OpenGL Network Xml)
find_package(KWin REQUIRED COMPONENTS kwineffects)
find_package(epoxy REQUIRED)
find_package(KDecoration3 REQUIRED)
# To read which decoration KWin is configured to use out of kwinrc. Nothing else
# in the plugin uses KConfig.
# 从 kwinrc 读取 KWin 配置的窗口装饰。插件的其他部分都不使用 KConfig。
find_package(KF6 REQUIRED COMPONENTS Config CoreAddons KCMUtils)
find_package(WaylandScanner REQUIRED)
find_package(Wayland REQUIRED COMPONENTS Server)
ecm_add_wayland_server_protocol(controls_protocol
    PROTOCOL "${CMAKE_CURRENT_SOURCE_DIR}/protocols/kos-window-controls-v1.xml"
    BASENAME kos-window-controls-v1)

add_library(kos_bridge MODULE
    ${controls_protocol}
    windowbuttons/cooperativecontrols.cpp
    windowbuttons/accessibilitylayout.cpp
    windowbuttons/accessibilityquery.cpp
    bridge.cpp
    main.cpp
    windowbuttons/adjustbar.cpp
    windowbuttons/adjustsession.cpp
    windowbuttons/buttonglyph.cpp
    windowbuttons/buttonrenderer.cpp
    windowbuttons/buttonconfig.cpp
    windowbuttons/buttoninput.cpp
    windowbuttons/panelgeometry.cpp
    windowbuttons/tilemenu.cpp
    windowbuttons/titlebarmetrics.cpp
    windowbuttons/titlebargputint.cpp
    windowbuttons/titlebarreadback.cpp
    windowbuttons/titlebartint.cpp
    windowbuttons/windowrules.cpp
    windowappearance/contour.cpp
    windowappearance/appearanceconfig.cpp
    windowappearance/sceneshadow.cpp
    windowappearance/continuousclip.cpp
    windowappearance/cornermask.cpp
    windowappearance/windowappearance.cpp
)
qt_add_resources(kos_bridge bridge_button_defaults PREFIX "/kos" FILES window-buttons.json)

target_link_libraries(kos_bridge PRIVATE
    Wayland::Server
    xcb
    Qt6::Core
    Qt6::DBus
    KF6::ConfigCore
    KWin::kwin
    KDecoration3::KDecoration
)
target_include_directories(kos_bridge PRIVATE ${CMAKE_CURRENT_BINARY_DIR})

# KWin 版本写入 MOC 生成的插件接口，SDK 版本变化时需要重新生成并编译。
target_compile_definitions(kos_bridge PRIVATE "KOS_BUILD_KWIN_VERSION=\"${KWin_VERSION}\"")

add_library(kos_bridge_config MODULE
    bridgeconfig.cpp
    windowbuttons/windowrules.cpp
    windowbuttons/panelgeometry.cpp
    windowappearance/contour.cpp)
target_link_libraries(kos_bridge_config PRIVATE KF6::CoreAddons KF6::KCMUtils Qt6::Widgets Qt6::DBus)
install(TARGETS kos_bridge_config DESTINATION ${KDE_INSTALL_PLUGINDIR}/kwin/effects/configs
    COMPONENT kwin_plugins)

# Detect signatures from the installed headers, including distro backports.
# 根据已安装的头文件检测签名，也兼容发行版的反向移植版本。
get_target_property(_kos_kwin_include_dirs KWin::kwin INTERFACE_INCLUDE_DIRECTORIES)
foreach(_dir IN LISTS _kos_kwin_include_dirs)
    if(EXISTS "${_dir}/effect/effect.h")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${_dir}/effect/effect.h")
        file(READ "${_dir}/effect/effect.h" _kos_kwin_effect_header)
        break()
    endif()
endforeach()
if(NOT _kos_kwin_effect_header)
    message(FATAL_ERROR "Cannot locate KWin effect/effect.h to detect the paint API")
endif()
if(_kos_kwin_effect_header MATCHES "prePaintWindow\\([^;]*std::chrono::milliseconds")
    target_compile_definitions(kos_bridge PRIVATE KOS_KWIN_PAINT_TIME_API)
    message(STATUS "Bridge: KWin paint hooks with presentTime (6.6-style)")
else()
    message(STATUS "Bridge: KWin paint hooks without presentTime (6.7-style)")
endif()
# KWin 6.8 propagates paint success through the effect chain.
# KWin 6.8 会沿特效链传递绘制是否成功。
if(_kos_kwin_effect_header MATCHES "bool drawWindow\\(")
    target_compile_definitions(kos_bridge PRIVATE KOS_KWIN_PAINT_RESULT_API)
endif()
set_property(TARGET kos_bridge APPEND PROPERTY AUTOMOC_MACRO_NAMES
    KWIN_EFFECT_FACTORY_SUPPORTED_ENABLED)

# Offline preview of the window-button panel. The lights are pure QPainter
# geometry over a rectangle (see windowbuttons/buttonglyph.h), so the whole panel
# can be rendered without a compositor -- which is the point: the alternative is
# to build the effect, install it to /usr, and restart KWin, and KWin restarting
# takes every Wayland client with it. Hot-loading a replaced plugin .so is the
# operation that has crashed KWin before, so it is not an option either.
# 离线预览窗口按钮面板。三个灯仅用 QPainter 在矩形内绘制几何图形（见
# windowbuttons/buttonglyph.h），因此无需合成器即可渲染整个面板。否则就得编译特效、
# 安装到 /usr 再重启 KWin，而重启 KWin 会断开所有 Wayland 客户端。热加载替换后的
# 插件 .so 曾导致 KWin 崩溃，因此也不可行。
#
#   cmake -S . -B build -DKOS_BRIDGE_BUILD_PREVIEW=ON
#   cmake --build build --target glyph_preview
#   QT_QPA_PLATFORM=offscreen build/glyph_preview /tmp/panel.png
#
# Off by default so packaging builds stay lean.
# 默认关闭，以精简打包构建。
option(KOS_BRIDGE_BUILD_PREVIEW "Build the offline window-button panel preview" OFF)
if(KOS_BRIDGE_BUILD_PREVIEW)
    add_executable(glyph_preview
        preview/glyph_preview.cpp
        windowbuttons/buttonglyph.cpp
        windowbuttons/panelgeometry.cpp
        windowappearance/contour.cpp
    )
    # Qt6::Gui and nothing else: no KWin, no KF6, no DBus. If this target ever
    # needs one of those, the light drawing has picked up a dependency it should
    # not have and the preview has stopped being able to answer the question it
    # exists to answer.
    # 只依赖 Qt6::Gui，无需 KWin、KF6 或 D-Bus。如果此目标需要其中任何一项，说明
    # 按钮灯绘制引入了不该有的依赖，预览也无法再独立验证按钮灯的绘制效果。
    target_link_libraries(glyph_preview PRIVATE Qt6::Gui)
    add_executable(cooperative_light_preview
        preview/cooperative_light_preview.cpp windowbuttons/buttonglyph.cpp)
    target_link_libraries(cooperative_light_preview PRIVATE Qt6::Gui)
endif()

install(TARGETS kos_bridge
    DESTINATION ${KDE_INSTALL_PLUGINDIR}/kwin/effects/plugins
    COMPONENT kwin_plugins)
