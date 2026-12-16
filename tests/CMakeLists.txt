set(PS2CLOCK_BIOS_DIR "$ENV{PS2CLOCK_BIOS_DIR}" CACHE PATH "A folder of PS2 BIOS dumps the tests read; when empty they are skipped")
if(DEFINED ENV{PS2CLOCK_BIOS_DIR})
    set(PS2CLOCK_BIOS_DIR "$ENV{PS2CLOCK_BIOS_DIR}" CACHE PATH "A folder of PS2 BIOS dumps the tests read; when empty they are skipped" FORCE)
endif()

add_executable(ProgramImageTest scene/program_image_test.cpp)
target_link_libraries(ProgramImageTest PRIVATE ClockSceneNative)
add_test(NAME ProgramImageTest COMMAND ProgramImageTest)

add_executable(DeviceTest render/device_test.cpp)
target_link_libraries(DeviceTest PRIVATE ClockRender)
add_test(NAME DeviceTest COMMAND DeviceTest)

add_executable(SpriteTextureTest render/sprite_texture_test.cpp)
target_link_libraries(SpriteTextureTest PRIVATE ClockRender)
add_test(NAME SpriteTextureTest COMMAND SpriteTextureTest ${CLOCK_BIN_DIR}/shaders)

add_executable(AllocationTest render/allocation_test.cpp)
target_link_libraries(AllocationTest PRIVATE ClockRender)
add_test(NAME AllocationTest COMMAND AllocationTest ${CLOCK_BIN_DIR}/shaders)

add_executable(HostTimeTest app/host_time_test.cpp)
target_link_libraries(HostTimeTest PRIVATE HostInputs)
add_test(NAME HostTimeTest COMMAND HostTimeTest)

add_executable(HostInputsTest app/host_inputs_test.cpp)
target_link_libraries(HostInputsTest PRIVATE HostInputs)
add_test(NAME HostInputsTest COMMAND HostInputsTest)

set_tests_properties(ProgramImageTest DeviceTest SpriteTextureTest AllocationTest HostTimeTest HostInputsTest PROPERTIES LABELS "clock;fast")

add_subdirectory(wallpaper)
