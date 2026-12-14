qt_policy(SET QTP0001 NEW)
set(CMAKE_AUTOMOC ON)

qt_add_library(PS2ClockWallpaperModule STATIC)
qt_add_plugin(PS2ClockWallpaperPlugin SHARED CLASS_NAME org_ps2clock_wallpaperPlugin)
qt_add_qml_module(PS2ClockWallpaperModule
    URI org.ps2clock.wallpaper
    VERSION 1.0
    PLUGIN_TARGET PS2ClockWallpaperPlugin
    OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/org/ps2clock/wallpaper
    SOURCES frame_slots.hpp frame_slots.cpp helper_connection.hpp helper_connection.cpp dmabuf_texture.hpp dmabuf_texture.cpp crystal_clock_item.hpp crystal_clock_item.cpp
)
set_target_properties(PS2ClockWallpaperModule PROPERTIES POSITION_INDEPENDENT_CODE ON)
target_include_directories(PS2ClockWallpaperModule PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(PS2ClockWallpaperModule PUBLIC Qt6::Core Qt6::Quick Qt6::OpenGL Qt6::DBus OpenGL::EGL WallpaperProtocol)
target_compile_definitions(PS2ClockWallpaperModule PRIVATE PS2CLOCK_HELPER_DEFAULT="${PS2CLOCK_HELPER_PATH}")
set_target_properties(PS2ClockWallpaperPlugin PROPERTIES LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/qml/org/ps2clock/wallpaper$<0:>)
