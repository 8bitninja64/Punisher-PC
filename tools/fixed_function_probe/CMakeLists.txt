cmake_minimum_required(VERSION 3.25)
project(fixed_function_probe LANGUAGES C CXX)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(SDK "${ROOT}/external/xboxrecomp")
find_package(Python3 REQUIRED COMPONENTS Interpreter)
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare.py" "${CMAKE_CURRENT_BINARY_DIR}/generated" COMMAND_ERROR_IS_FATAL ANY)
add_executable(fixed_function_probe main.cpp oracle.c
  "${SDK}/src/kernel/nv2a_vsh_interp.c" "${SDK}/src/kernel/nv2a_combiner.c"
  "${SDK}/src/kernel/nv2a_flip_hold.c")
target_include_directories(fixed_function_probe PRIVATE "${SDK}/src/kernel" "${SDK}/src"
  "${SDK}/tests/nv2a_ffp_backend" "${ROOT}/src/runtime" "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_definitions(fixed_function_probe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(fixed_function_probe PRIVATE /O2 /Ob2)
target_compile_features(fixed_function_probe PRIVATE cxx_std_17)
target_link_libraries(fixed_function_probe PRIVATE d3d11 dxgi d3dcompiler)
