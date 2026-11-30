# Windows build of the back-end stream replay through the project's D3D11
# renderer. The Linux/OpenGL build of the same replay.cpp is the
# gl_backend_replay target in platform/linux/CMakeLists.txt.
#
#   cmake -S tools/backend_replay -B build/backend_replay -G "Visual Studio 17 2022" -A x64
#   cmake --build build/backend_replay --config RelWithDebInfo
#
# Needs build/native (the normal Windows build) for the resident shader
# generator library the renderer links against; the renderer's HLSL is taken
# from the current src/renderer sources.
cmake_minimum_required(VERSION 3.25)
project(backend_replay LANGUAGES C CXX)
if(NOT WIN32)
  message(FATAL_ERROR "Windows/D3D11 replay; on Linux build gl_backend_replay from platform/linux")
endif()
get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../.." ABSOLUTE)
set(SDK "${ROOT}/external/xboxrecomp")
file(READ "${ROOT}/src/renderer/nv2a.hlsl" RENDERER_SHADER_SOURCE)
file(READ "${ROOT}/src/renderer/fixed_function.hlsl" FIXED_FUNCTION_SOURCE)
configure_file("${ROOT}/src/renderer/renderer_shader.h.in" generated/renderer_shader.h @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
  "${ROOT}/src/renderer/nv2a.hlsl" "${ROOT}/src/renderer/fixed_function.hlsl")
set(GENERATOR "${ROOT}/build/native/RelWithDebInfo/punisher_shader_generator.lib")
if(NOT EXISTS "${GENERATOR}")
  message(FATAL_ERROR "Build the Windows project (build/native) first: ${GENERATOR}")
endif()
add_executable(d3d11_backend_replay replay.cpp "${ROOT}/src/renderer/d3d11_renderer.cpp" "${ROOT}/src/probe_cpu_capture.c")
target_compile_features(d3d11_backend_replay PRIVATE c_std_11 cxx_std_17)
target_compile_definitions(d3d11_backend_replay PRIVATE REPLAY_D3D11=1 NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_include_directories(d3d11_backend_replay PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}" "${ROOT}/src/renderer" "${ROOT}/src/runtime"
  "${SDK}/src/kernel" "${SDK}/src/d3d" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(d3d11_backend_replay PRIVATE d3d11 dxgi d3dcompiler bcrypt "${GENERATOR}")
