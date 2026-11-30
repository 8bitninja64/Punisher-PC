cmake_minimum_required(VERSION 3.25)
project(punisher_sdk_probe LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Build only upstream analysis tools: no game or graphics dependencies needed.
get_filename_component(SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../external/XboxXBERecomp" ABSOLUTE)
include(FetchContent)
set(ZYDIS_BUILD_TOOLS OFF CACHE BOOL "" FORCE)
set(ZYDIS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(zydis GIT_REPOSITORY https://github.com/zyantific/zydis.git GIT_TAG v4.1.1 GIT_SHALLOW TRUE)
FetchContent_Declare(tomlplusplus GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git GIT_TAG v3.4.0 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(zydis tomlplusplus)
file(GLOB RECOMP_SOURCES CONFIGURE_DEPENDS "${SDK}/tools/recomp/*.cpp")
add_executable(xbe_recomp ${RECOMP_SOURCES})
add_executable(xbe_symbols "${SDK}/tools/symbols/main.cpp")
foreach(target xbe_recomp xbe_symbols)
  target_include_directories(${target} PRIVATE "${SDK}/runtime" "${SDK}/tools/recomp")
  target_compile_definitions(${target} PRIVATE _CRT_SECURE_NO_WARNINGS)
  target_link_libraries(${target} PRIVATE Zydis tomlplusplus::tomlplusplus)
endforeach()

add_executable(sdk_vertex_probe ../../tests/test_sdk_vertices.cpp "${SDK}/runtime/gpu/vertex.cpp")
target_include_directories(sdk_vertex_probe PRIVATE "${SDK}/runtime" ../../src/renderer ../../src/runtime)
enable_testing()
add_test(NAME sdk_vertex_probe COMMAND sdk_vertex_probe)

option(PUNISHER_SDK_GPU_PROBE "Build the bounded actual SDK D3D12 fixture" OFF)
if(PUNISHER_SDK_GPU_PROBE)
  # Match the pinned SDK's dependency version; no game assets are downloaded.
  FetchContent_Declare(imgui GIT_REPOSITORY https://github.com/ocornut/imgui.git GIT_TAG 8199457a7d9e453f8d3d9cadc14683fb54a858b5)
  FetchContent_MakeAvailable(imgui)
  add_executable(sdk_gpu_probe ../../tests/test_sdk_gpu.cpp
    "${SDK}/runtime/gpu/d3d12.cpp" "${SDK}/runtime/gpu/shaders.cpp"
    "${SDK}/runtime/gpu/vertex.cpp" "${SDK}/runtime/gpu/texture.cpp"
    "${SDK}/runtime/gpu/texturedumper.cpp"
    "${imgui_SOURCE_DIR}/imgui.cpp" "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp" "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp" "${imgui_SOURCE_DIR}/backends/imgui_impl_dx12.cpp")
  target_include_directories(sdk_gpu_probe PRIVATE "${SDK}/runtime" "${imgui_SOURCE_DIR}" ../../src/runtime)
  target_compile_definitions(sdk_gpu_probe PRIVATE _CRT_SECURE_NO_WARNINGS UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
  target_link_libraries(sdk_gpu_probe PRIVATE d3d12 dxgi dxguid d3dcompiler ole32 windowscodecs dwmapi)
  add_test(NAME sdk_gpu_probe COMMAND sdk_gpu_probe)
  set_tests_properties(sdk_gpu_probe PROPERTIES TIMEOUT 60)
endif()

# Focused host ABI checks against the actual generated reviewed symbols and SDK.
get_filename_component(REVIEWED "${CMAKE_CURRENT_SOURCE_DIR}/../../private/generated/xbe_sdk_reviewed" ABSOLUTE)
if(EXISTS "${REVIEWED}/image_symbols.h")
  add_executable(sdk_abi_probe ../../tests/test_sdk_abi.cpp)
  target_include_directories(sdk_abi_probe PRIVATE "${SDK}/runtime" "${REVIEWED}")
  add_library(sdk_d3d_bindings OBJECT "${SDK}/runtime/xdk/d3d8.cpp")
  target_include_directories(sdk_d3d_bindings PRIVATE "${SDK}/runtime" "${REVIEWED}")
  enable_testing()
  add_test(NAME sdk_abi_probe COMMAND sdk_abi_probe)
endif()
get_filename_component(FIXUP "${CMAKE_CURRENT_SOURCE_DIR}/../../private/generated/xbe_sdk_fixup" ABSOLUTE)
if(EXISTS "${FIXUP}/x86_recomp.0.cpp")
  # Unedited generated output, bounded by the SDK's supported analysis ranges.
  add_library(sdk_fixup_partition OBJECT "${FIXUP}/x86_recomp.0.cpp")
  target_include_directories(sdk_fixup_partition PRIVATE "${SDK}/runtime" "${SDK}/runtime/cpu/freestanding" "${FIXUP}")
  target_compile_definitions(sdk_fixup_partition PRIVATE X86_GAME_CODE)
  target_compile_options(sdk_fixup_partition PRIVATE /Gy /O2 /clang:-nostdinc /clang:-nostdinc++ /w)
  add_executable(sdk_fixup_probe ../../tests/test_sdk_fixup.cpp $<TARGET_OBJECTS:sdk_fixup_partition>)
  target_include_directories(sdk_fixup_probe PRIVATE "${SDK}/runtime" ../../src/runtime)
  target_link_options(sdk_fixup_probe PRIVATE /OPT:REF /INCREMENTAL:NO)
  enable_testing()
  add_test(NAME sdk_fixup_probe COMMAND sdk_fixup_probe)
endif()
