cmake_minimum_required(VERSION 3.25)
project(controller_probe C)
set(CMAKE_C_STANDARD 11)
get_filename_component(ROOT "../.." ABSOLUTE)
add_library(controller_probe SHARED "${ROOT}/src/runtime/controller_sdl.c")
target_link_libraries(controller_probe PRIVATE xinput)
target_compile_definitions(controller_probe PRIVATE WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
set_target_properties(controller_probe PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
if(MSVC)
  target_compile_options(controller_probe PRIVATE /W4 /O2)
endif()
set(SDK "${ROOT}/external/xboxrecomp/src")
add_library(controller_chain SHARED
  "${ROOT}/src/runtime/controller_sdl.c"
  "${SDK}/input/xinput_device.c" "${SDK}/input/keyboard.c"
  "${SDK}/input/input_map.c" "${SDK}/input/mkb_input.c"
  "${SDK}/usb/usb_gamepad.c")
target_include_directories(controller_chain PRIVATE "${SDK}" "${ROOT}/src/runtime")
target_compile_definitions(controller_chain PRIVATE PUNISHER_SDL_INPUT WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_link_libraries(controller_chain PRIVATE xinput user32)
set_target_properties(controller_chain PROPERTIES WINDOWS_EXPORT_ALL_SYMBOLS ON)
