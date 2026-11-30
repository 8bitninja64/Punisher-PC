# Corpus replay gate for async semaphore releases: replay recorded NV2A back-end
# streams (tools/backend_replay) through a reference renderer (-DBASE, e.g. the
# committed d3d11_renderer.cpp) and through the working-tree renderer, so their
# guest-visible output can be compared byte for byte.
#   cmake -S tools/async_semaphore/replay -B build/async_replay -DBASE=<reference d3d11_renderer.cpp>
cmake_minimum_required(VERSION 3.25)
project(async_replay LANGUAGES C CXX)
get_filename_component(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../../.." ABSOLUTE)
set(SDK "${ROOT}/external/xboxrecomp")
set(GEN "${CMAKE_CURRENT_BINARY_DIR}/generated")
file(READ "${ROOT}/src/renderer/nv2a.hlsl" RENDERER_SHADER_SOURCE)
file(READ "${ROOT}/src/renderer/fixed_function.hlsl" FIXED_FUNCTION_SOURCE)
configure_file("${ROOT}/src/renderer/renderer_shader.h.in" "${GEN}/renderer_shader.h" @ONLY)
configure_file("${BASE}" "${GEN}/base_renderer.cpp" COPYONLY)
set(GENERATOR "${ROOT}/build/native/RelWithDebInfo/punisher_shader_generator.lib")
foreach(kind base current)
  if(kind STREQUAL "base")
    set(source "${GEN}/base_renderer.cpp")
  else()
    set(source "${ROOT}/src/renderer/d3d11_renderer.cpp")
  endif()
  add_executable(${kind}_replay "${ROOT}/tools/backend_replay/replay.cpp" "${source}" "${ROOT}/src/probe_cpu_capture.c")
  target_compile_features(${kind}_replay PRIVATE c_std_11 cxx_std_17)
  target_compile_definitions(${kind}_replay PRIVATE REPLAY_D3D11=1 NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
  target_include_directories(${kind}_replay PRIVATE "${GEN}" "${ROOT}/tools/backend_replay" "${ROOT}/src/renderer" "${ROOT}/src/runtime" "${ROOT}/src"
    "${SDK}/src/kernel" "${SDK}/src/d3d")
  target_link_libraries(${kind}_replay PRIVATE d3d11 dxgi d3dcompiler bcrypt "${GENERATOR}")
endforeach()
