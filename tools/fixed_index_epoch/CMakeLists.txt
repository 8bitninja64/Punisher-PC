cmake_minimum_required(VERSION 3.25)
project(fixed_index_epoch LANGUAGES C CXX)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(SDK "${ROOT}/external/xboxrecomp")
find_package(Python3 3.12 EXACT REQUIRED COMPONENTS Interpreter)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
 "${CMAKE_CURRENT_SOURCE_DIR}/prepare.py"
 "${ROOT}/tools/indexed_fixed_state/prepare_integrated.py"
 "${ROOT}/tools/indexed_fixed_state/queue.inc"
 "${ROOT}/tools/indexed_fixed_state/upload.inc"
 "${ROOT}/tools/indexed_fixed_state/sequence.c.inc"
 "${ROOT}/tools/indexed_fixed_state/sequence.cpp.inc"
 "${ROOT}/tools/owned_fixed_groups/prepare.py"
 "${ROOT}/src/renderer/d3d11_renderer.cpp"
 "${ROOT}/src/renderer/fixed_function.hlsl"
 "${ROOT}/tools/owned_fixed_groups/renderer_append.inc"
 "${ROOT}/tools/owned_fixed_groups/alias_checks.inc"
 "${ROOT}/tools/owned_fixed_groups/boundaries.c.inc"
 "${ROOT}/tools/owned_fixed_groups/owned.h"
 "${SDK}/src/kernel/nv2a_pb_exec.c")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare.py" "${CMAKE_CURRENT_BINARY_DIR}/generated" COMMAND_ERROR_IS_FATAL ANY)
add_executable(indexed_fixed_state "${CMAKE_CURRENT_BINARY_DIR}/generated/submission.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/bridge.c"
 "${CMAKE_CURRENT_BINARY_DIR}/generated/renderer.cpp" "${ROOT}/src/probe_cpu_capture.c"
 "${SDK}/src/kernel/nv2a_vsh_interp.c" "${SDK}/src/kernel/nv2a_combiner.c" "${SDK}/src/kernel/nv2a_flip_hold.c")
target_include_directories(indexed_fixed_state PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated" "${ROOT}/tools/fixed_function_probe" "${ROOT}/src/runtime" "${ROOT}/src/renderer" "${ROOT}/src" "${SDK}/src/kernel" "${SDK}/src" "${SDK}/src/d3d" "${SDK}/tests/nv2a_ffp_backend" "${ROOT}/build/native/generated")
target_compile_features(indexed_fixed_state PRIVATE c_std_11 cxx_std_17)
target_compile_definitions(indexed_fixed_state PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(indexed_fixed_state PRIVATE /O2 /Ob2)
target_link_libraries(indexed_fixed_state PRIVATE d3d11 dxgi d3dcompiler bcrypt "${ROOT}/build/native/RelWithDebInfo/punisher_shader_generator.lib")
enable_testing()
add_test(NAME original_regression COMMAND indexed_fixed_state)
set_tests_properties(original_regression PROPERTIES TIMEOUT 60)
add_test(NAME original_wrong_position COMMAND indexed_fixed_state --broken)
set_tests_properties(original_wrong_position PROPERTIES WILL_FAIL TRUE TIMEOUT 60)
add_test(NAME shared_state_regression COMMAND indexed_fixed_state)
set_tests_properties(shared_state_regression PROPERTIES ENVIRONMENT "PUNISHER_FIXED_STATE_CACHE_TEST=1" TIMEOUT 60)
add_executable(fixed_append_alias "${CMAKE_CURRENT_BINARY_DIR}/generated/alias.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/renderer.cpp" "${ROOT}/src/probe_cpu_capture.c")
target_compile_features(fixed_append_alias PRIVATE cxx_std_17)
target_compile_definitions(fixed_append_alias PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_include_directories(fixed_append_alias PRIVATE "${ROOT}/src" "${ROOT}/tests" "${ROOT}/src/renderer" "${ROOT}/src/runtime" "${SDK}/src/kernel" "${SDK}/src/d3d" "${ROOT}/build/native/generated")
target_link_libraries(fixed_append_alias PRIVATE d3d11 dxgi d3dcompiler bcrypt "${ROOT}/build/native/RelWithDebInfo/punisher_shader_generator.lib")
add_test(NAME renderer_fixed_alias COMMAND fixed_append_alias --texture)
set_tests_properties(renderer_fixed_alias PROPERTIES ENVIRONMENT "PUNISHER_PROTECTION_LEASES=1" TIMEOUT 30)

add_test(NAME indexed_state_sequence COMMAND indexed_fixed_state --indexed-states)
set_tests_properties(indexed_state_sequence PROPERTIES TIMEOUT 90)
add_test(NAME indexed_wrong_state_control COMMAND "${Python3_EXECUTABLE}" "${ROOT}/tools/indexed_fixed_state/verify_wrong_index.py" "$<TARGET_FILE:indexed_fixed_state>")
set_tests_properties(indexed_wrong_state_control PROPERTIES TIMEOUT 65)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/checks.c.inc" "${CMAKE_CURRENT_SOURCE_DIR}/driver.cpp.inc")
add_test(NAME fixed_epoch_exact COMMAND indexed_fixed_state --epoch-check)
set_tests_properties(fixed_epoch_exact PROPERTIES TIMEOUT 60)
set_tests_properties(original_regression shared_state_regression indexed_state_sequence PROPERTIES ENVIRONMENT "PUNISHER_FIXED_INDEX_MODE=1;PUNISHER_FIXED_STATE_CACHE_TEST=1")
