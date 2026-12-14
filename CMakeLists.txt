cmake_minimum_required(VERSION 4.2)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
project(ps2-clock-wallpaper-kde VERSION 0.1.0 DESCRIPTION "The PS2 Crystal Clock as a KDE Plasma wallpaper" LANGUAGES C CXX)

if(NOT CMAKE_CXX_COMPILER_ID STREQUAL "Clang" OR NOT CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "GNU")
    message(FATAL_ERROR "ps2-clock-wallpaper-kde builds with clang++ (got ${CMAKE_CXX_COMPILER_ID}, ${CMAKE_CXX_COMPILER_FRONTEND_VARIANT} front end); use a preset from CMakePresets.json")
endif()

set(CMAKE_CXX_STANDARD 26)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
add_compile_options(-ffp-contract=off)

include(FetchContent)

option(CLOCK_BUILD_TESTS "Build the tests tree too" OFF)
set(CLOCK_DEPS_DIR ${CMAKE_SOURCE_DIR}/build/_deps CACHE PATH "Dependency sources shared by the build trees")
if(CLOCK_BUILD_TESTS)
    set(CLOCK_BIN_DIR ${CMAKE_BINARY_DIR}/bin)
else()
    set(CLOCK_BIN_DIR ${CMAKE_SOURCE_DIR}/bin)
endif()

find_package(Git REQUIRED)
function(clock_fetch NAME REPOSITORY TAG)
    string(TOUPPER ${NAME} UPPER)
    set(DIR ${CLOCK_DEPS_DIR}/${NAME}-src)
    if(NOT EXISTS ${DIR}/.git)
        file(REMOVE_RECURSE ${DIR})
        execute_process(COMMAND ${GIT_EXECUTABLE} clone --quiet --depth 1 --branch ${TAG} ${REPOSITORY} ${DIR} RESULT_VARIABLE STATUS)
        if(NOT STATUS EQUAL 0)
            file(REMOVE_RECURSE ${DIR})
            message(FATAL_ERROR "clone of ${REPOSITORY} ${TAG} failed")
        endif()
    else()
        execute_process(COMMAND ${GIT_EXECUTABLE} -C ${DIR} rev-parse HEAD OUTPUT_VARIABLE CURRENT OUTPUT_STRIP_TRAILING_WHITESPACE)
        execute_process(COMMAND ${GIT_EXECUTABLE} -C ${DIR} rev-parse --verify --quiet ${TAG}^{commit} OUTPUT_VARIABLE WANTED OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(WANTED STREQUAL "" OR NOT CURRENT STREQUAL WANTED)
            execute_process(COMMAND ${GIT_EXECUTABLE} -C ${DIR} fetch --quiet --depth 1 origin tag ${TAG} RESULT_VARIABLE FETCHED)
            execute_process(COMMAND ${GIT_EXECUTABLE} -C ${DIR} checkout --quiet ${TAG} RESULT_VARIABLE MOVED)
            if(NOT FETCHED EQUAL 0 OR NOT MOVED EQUAL 0)
                message(FATAL_ERROR "moving ${DIR} to ${TAG} failed")
            endif()
            message(STATUS "${NAME}: moved from ${CURRENT} to ${TAG}")
        endif()
    endif()
    set(FETCHCONTENT_SOURCE_DIR_${UPPER} ${DIR} CACHE PATH "" FORCE)
    FetchContent_Declare(${NAME} GIT_REPOSITORY ${REPOSITORY} GIT_TAG ${TAG})
    FetchContent_MakeAvailable(${NAME})
endfunction()

find_package(Vulkan)
find_package(Qt6 6.5 COMPONENTS Core Quick OpenGL DBus)
find_package(OpenGL COMPONENTS EGL)
find_program(GLSLC glslc HINTS "$ENV{VULKAN_SDK}/bin")
set(MISSING "")
if(NOT Vulkan_FOUND)
    list(APPEND MISSING "Vulkan (headers and loader)")
endif()
if(NOT Qt6_FOUND)
    list(APPEND MISSING "Qt 6.5 or later with Core, Quick, OpenGL and DBus")
endif()
if(NOT TARGET OpenGL::EGL)
    list(APPEND MISSING "EGL")
endif()
if(NOT GLSLC)
    list(APPEND MISSING "glslc (shaderc, or the Vulkan SDK with VULKAN_SDK set)")
endif()
if(MISSING)
    list(JOIN MISSING "; " MISSING_TEXT)
    message(FATAL_ERROR "missing: ${MISSING_TEXT}")
endif()

clock_fetch(SDL3 https://github.com/libsdl-org/SDL.git release-3.4.18)
clock_fetch(vma https://github.com/GPUOpen-LibrariesAndSDKs/VulkanMemoryAllocator.git v3.4.0)
clock_fetch(vk-bootstrap https://github.com/charles-lunarg/vk-bootstrap.git v1.4.350)
clock_fetch(json https://github.com/nlohmann/json.git v3.12.0)

set(SHADER_SRC_DIR ${CMAKE_CURRENT_SOURCE_DIR}/shaders)
set(SHADER_OUT_DIR ${CLOCK_BIN_DIR}/shaders)
file(MAKE_DIRECTORY ${SHADER_OUT_DIR})

file(GLOB SHADER_SOURCES
    ${SHADER_SRC_DIR}/*.vert
    ${SHADER_SRC_DIR}/*.frag
    ${SHADER_SRC_DIR}/*.comp
)

set(SHADER_SPIRV_OUTPUTS "")
foreach(SHADER_SRC ${SHADER_SOURCES})
    get_filename_component(SHADER_NAME ${SHADER_SRC} NAME)
    set(SHADER_SPV ${SHADER_OUT_DIR}/${SHADER_NAME}.spv)

    add_custom_command(
        OUTPUT ${SHADER_SPV}
        COMMAND ${GLSLC} -o ${SHADER_SPV} ${SHADER_SRC}
        DEPENDS ${SHADER_SRC}
        COMMENT "Compiling shader: ${SHADER_NAME}"
        VERBATIM
    )
    list(APPEND SHADER_SPIRV_OUTPUTS ${SHADER_SPV})
endforeach()

add_custom_target(Shaders ALL DEPENDS ${SHADER_SPIRV_OUTPUTS})

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CLOCK_BIN_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_DEBUG ${CLOCK_BIN_DIR})
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_RELEASE ${CLOCK_BIN_DIR})

add_library(ClockVma STATIC src/core/vma_usage.cpp)
target_link_libraries(ClockVma PUBLIC VulkanMemoryAllocator Vulkan::Vulkan)

add_library(ClockStb STATIC src/core/stb_image.cpp)
target_include_directories(ClockStb PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party)

add_library(ClockSceneNative STATIC src/scene/clock_state.cpp src/scene/camera.cpp src/scene/frame_head.cpp src/scene/orbs.cpp src/scene/rods.cpp src/scene/clock.cpp
    src/scene/font.cpp src/scene/program_image.cpp src/scene/text.cpp src/scene/clock_date.cpp src/scene/console_clock.cpp src/scene/menus.cpp src/scene/cubes.cpp)
target_include_directories(ClockSceneNative PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_compile_definitions(ClockSceneNative PRIVATE SCENE_NATIVE_ONLY)
target_link_libraries(ClockSceneNative PRIVATE nlohmann_json::nlohmann_json)
target_sources(ClockSceneNative PRIVATE src/scene/cold_ramps.cpp)
target_sources(ClockSceneNative PRIVATE src/scene/cold_time.cpp)
target_sources(ClockSceneNative PRIVATE src/scene/cold_camera.cpp)
target_sources(ClockSceneNative PRIVATE src/scene/cold_font.cpp)
target_sources(ClockSceneNative PRIVATE src/scene/cold_state.cpp)
target_sources(ClockSceneNative PRIVATE src/scene/cold_config.cpp)
target_sources(ClockSceneNative PRIVATE src/scene/cold_start.cpp src/scene/clock_alone.cpp)

add_library(ClockRender STATIC src/render/device.cpp src/render/native_renderer.cpp)
add_dependencies(ClockRender Shaders)
target_include_directories(ClockRender PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ClockRender PUBLIC ClockVma ClockStb vk-bootstrap VulkanMemoryAllocator Vulkan::Vulkan SDL3::SDL3 ClockSceneNative)

# The clock's assets from the console's own resource files (src/assets: no Vulkan), and their decoded cache.
add_library(ClockAssets STATIC src/assets/bytes.cpp src/assets/expand.cpp src/assets/romdir.cpp src/assets/elf_image.cpp src/assets/image_cipher.cpp
    src/assets/clock_textures.cpp src/assets/resources.cpp src/assets/program.cpp)
target_include_directories(ClockAssets PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_library(WallpaperBios STATIC src/wallpaper/sha256.cpp src/wallpaper/osdsys.cpp src/wallpaper/code_window.cpp src/wallpaper/bios_program.cpp)
set_source_files_properties(src/wallpaper/sha256.cpp src/wallpaper/code_window.cpp PROPERTIES COMPILE_OPTIONS -O2)
target_include_directories(WallpaperBios PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(WallpaperBios PUBLIC ClockAssets ClockSceneNative)

add_library(WallpaperProtocol STATIC src/wallpaper/framing.cpp src/wallpaper/protocol.cpp)
target_include_directories(WallpaperProtocol PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_library(WallpaperExport STATIC src/wallpaper/export_ring.cpp)
target_include_directories(WallpaperExport PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_library(WallpaperClock STATIC src/wallpaper/wallpaper_clock.cpp src/app/clock_assets.cpp)
target_include_directories(WallpaperClock PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)

add_executable(PS2ClockWallpaper src/wallpaper/main.cpp src/wallpaper/helper.cpp)
target_link_libraries(PS2ClockWallpaper PRIVATE WallpaperClock WallpaperExport WallpaperProtocol)
add_dependencies(PS2ClockWallpaper Shaders)
set_target_properties(PS2ClockWallpaper PROPERTIES SKIP_BUILD_RPATH ON INSTALL_RPATH "$ORIGIN" BUILD_WITH_INSTALL_RPATH ON)
add_custom_command(TARGET PS2ClockWallpaper POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different $<TARGET_SONAME_FILE:SDL3::SDL3> $<TARGET_FILE_DIR:PS2ClockWallpaper>)

set(PS2CLOCK_HELPER_PATH "$ENV{HOME}/.local/libexec/ps2-clock-wallpaper/PS2ClockWallpaper" CACHE FILEPATH "Where the QML module starts the wallpaper helper")
set_target_properties(WallpaperProtocol PROPERTIES POSITION_INDEPENDENT_CODE ON)
add_subdirectory(plasma/module)

add_library(HostInputs STATIC src/app/host_inputs.cpp src/app/settings_store.cpp src/app/host_time.cpp)
target_include_directories(HostInputs PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(HostInputs PUBLIC nlohmann_json::nlohmann_json ClockSceneNative)

add_library(ClockScreen STATIC src/app/clock_screen.cpp)
target_include_directories(ClockScreen PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(ClockScreen PUBLIC ClockSceneNative)
target_link_libraries(WallpaperClock PUBLIC ClockScreen HostInputs WallpaperBios ClockRender)
target_link_libraries(WallpaperExport PUBLIC ClockRender WallpaperProtocol)

if(CLOCK_BUILD_TESTS AND EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/tests/CMakeLists.txt)
    enable_testing()
    add_subdirectory(tests)
endif()
