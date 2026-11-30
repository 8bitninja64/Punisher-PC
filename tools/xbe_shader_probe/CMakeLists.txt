cmake_minimum_required(VERSION 3.25)
project(xbe_shader_probe LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 20)
set(SDK "${CMAKE_CURRENT_SOURCE_DIR}/../../external/XboxXBERecomp")
# This isolated feasibility executable links the unmodified MIT-licensed SDK.
# It is deliberately not linked into the game runtime.
add_executable(xbe_shader_probe main.cpp "${SDK}/runtime/gpu/shaders.cpp")
target_include_directories(xbe_shader_probe PRIVATE "${SDK}/runtime")
target_compile_definitions(xbe_shader_probe PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(xbe_shader_probe PRIVATE d3dcompiler)
add_executable(vertex_compare compare.cpp "${SDK}/runtime/gpu/shaders.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../external/xboxrecomp/src/kernel/nv2a_vsh_interp.c")
target_include_directories(vertex_compare PRIVATE "${SDK}/runtime"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../src/renderer"
    "${CMAKE_CURRENT_SOURCE_DIR}/../../external/xboxrecomp/src/kernel")
target_compile_definitions(vertex_compare PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(vertex_compare PRIVATE d3dcompiler d3d11 dxgi)
add_executable(vertex_asset_corpus asset_corpus.cpp
    "${CMAKE_CURRENT_SOURCE_DIR}/../../external/xboxrecomp/src/kernel/nv2a_vsh_interp.c")
target_include_directories(vertex_asset_corpus PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/../../external/xboxrecomp/src/kernel")
target_compile_definitions(vertex_asset_corpus PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN)
