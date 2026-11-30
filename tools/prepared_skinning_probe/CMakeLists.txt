cmake_minimum_required(VERSION 3.25)
project(skin_executor_probe C)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(SDK "${ROOT}/external/xboxrecomp")
execute_process(COMMAND python "${CMAKE_CURRENT_SOURCE_DIR}/prepare_executor.py" "${CMAKE_CURRENT_BINARY_DIR}/generated" COMMAND_ERROR_IS_FATAL ANY)
add_executable(skin_executor_probe executor.c "${CMAKE_CURRENT_BINARY_DIR}/generated/executor.c"
  "${SDK}/src/kernel/nv2a_vsh_interp.c" "${SDK}/src/kernel/nv2a_combiner.c" "${SDK}/src/kernel/nv2a_flip_hold.c")
target_include_directories(skin_executor_probe PRIVATE . "${CMAKE_CURRENT_BINARY_DIR}/generated"
  "${ROOT}/src/runtime" "${SDK}/src/kernel" "${SDK}/src" "${SDK}/tests/nv2a_ffp_backend")
target_compile_options(skin_executor_probe PRIVATE /O2 /Ob2)
target_compile_definitions(skin_executor_probe PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
