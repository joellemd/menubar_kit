# The Flutter tooling requires that developers have a version of Visual Studio
# installed that includes CMake 3.14 or later. You should not increase this
# version, as doing so will cause the plugin to fail to compile for some
# customers of the plugin.
cmake_minimum_required(VERSION 3.14)

set(PROJECT_NAME "menubar_kit")
project(${PROJECT_NAME} LANGUAGES CXX)

cmake_policy(VERSION 3.14...3.25)

# This value is used when generating builds using this plugin, so it must
# not be changed.
set(PLUGIN_NAME "menubar_kit_plugin")

list(APPEND PLUGIN_SOURCES
  "menubar_kit_plugin.cpp"
  "tray_icon.cpp"
  "tray_icon.h"
  "panel_window.cpp"
  "panel_window.h"
  "icon_image.cpp"
  "icon_image.h"
  "util.cpp"
  "util.h"
)

add_library(${PLUGIN_NAME} SHARED
  "include/menubar_kit/menubar_kit_plugin_c_api.h"
  ${PLUGIN_SOURCES}
)

apply_standard_settings(${PLUGIN_NAME})

set_target_properties(${PLUGIN_NAME} PROPERTIES
  CXX_VISIBILITY_PRESET hidden)
target_compile_definitions(${PLUGIN_NAME} PRIVATE FLUTTER_PLUGIN_IMPL)

target_include_directories(${PLUGIN_NAME} INTERFACE
  "${CMAKE_CURRENT_SOURCE_DIR}/include")
# flutter_wrapper_app brings FlutterViewController, which runs each panel in
# an engine of its own.
target_link_libraries(${PLUGIN_NAME} PRIVATE
  flutter flutter_wrapper_plugin flutter_wrapper_app)
target_link_libraries(${PLUGIN_NAME} PRIVATE
  shell32 windowscodecs dwmapi ole32 advapi32)

set(menubar_kit_bundled_libraries
  ""
  PARENT_SCOPE
)
