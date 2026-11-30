cmake_minimum_required(VERSION 3.25)
project(owned_fixed_groups LANGUAGES C CXX)
set(ROOT "${CMAKE_CURRENT_SOURCE_DIR}/../..")
set(SDK "${ROOT}/external/xboxrecomp")
find_package(Python3 3.12 EXACT REQUIRED COMPONENTS Interpreter)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
 "${CMAKE_CURRENT_SOURCE_DIR}/prepare.py"
 "${CMAKE_CURRENT_SOURCE_DIR}/owned.h"
 "${CMAKE_CURRENT_SOURCE_DIR}/renderer_append.inc"
 "${CMAKE_CURRENT_SOURCE_DIR}/alias_checks.inc"
 "${CMAKE_CURRENT_SOURCE_DIR}/boundaries.c.inc"
 "${ROOT}/src/renderer/d3d11_renderer.cpp"
 "${SDK}/src/kernel/nv2a_pb_exec.c")
execute_process(COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/prepare.py" "${CMAKE_CURRENT_BINARY_DIR}/generated" COMMAND_ERROR_IS_FATAL ANY)
add_executable(owned_fixed_groups "${CMAKE_CURRENT_BINARY_DIR}/generated/submission.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/bridge.c"
 "${CMAKE_CURRENT_BINARY_DIR}/generated/renderer.cpp" "${ROOT}/src/probe_cpu_capture.c"
 "${SDK}/src/kernel/nv2a_vsh_interp.c" "${SDK}/src/kernel/nv2a_combiner.c" "${SDK}/src/kernel/nv2a_flip_hold.c")
target_include_directories(owned_fixed_groups PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated" "${ROOT}/tools/fixed_function_probe" "${ROOT}/src/runtime" "${ROOT}/src/renderer" "${ROOT}/src" "${SDK}/src/kernel" "${SDK}/src" "${SDK}/src/d3d" "${SDK}/tests/nv2a_ffp_backend" "${ROOT}/build/native/generated")
target_compile_features(owned_fixed_groups PRIVATE c_std_11 cxx_std_17)
target_compile_definitions(owned_fixed_groups PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_compile_options(owned_fixed_groups PRIVATE /O2 /Ob2)
target_link_libraries(owned_fixed_groups PRIVATE d3d11 dxgi d3dcompiler bcrypt "${ROOT}/build/native/RelWithDebInfo/punisher_shader_generator.lib")
enable_testing()
add_test(NAME original_regression COMMAND owned_fixed_groups)
set_tests_properties(original_regression PROPERTIES TIMEOUT 60)
add_test(NAME original_wrong_position COMMAND owned_fixed_groups --broken)
set_tests_properties(original_wrong_position PROPERTIES WILL_FAIL TRUE TIMEOUT 60)
add_test(NAME shared_state_regression COMMAND owned_fixed_groups)
set_tests_properties(shared_state_regression PROPERTIES ENVIRONMENT "PUNISHER_FIXED_STATE_CACHE_TEST=1" TIMEOUT 60)
add_test(NAME owned_boundaries COMMAND owned_fixed_groups --owned-boundaries)
set_tests_properties(owned_boundaries PROPERTIES TIMEOUT 60)
add_test(NAME missing_boundary_control COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/verify_missing_boundary.py" "$<TARGET_FILE:owned_fixed_groups>")
set_tests_properties(missing_boundary_control PROPERTIES TIMEOUT 60)
add_executable(fixed_append_alias "${CMAKE_CURRENT_BINARY_DIR}/generated/alias.cpp" "${CMAKE_CURRENT_BINARY_DIR}/generated/renderer.cpp" "${ROOT}/src/probe_cpu_capture.c")
target_compile_features(fixed_append_alias PRIVATE cxx_std_17)
target_compile_definitions(fixed_append_alias PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN _CRT_SECURE_NO_WARNINGS)
target_include_directories(fixed_append_alias PRIVATE "${ROOT}/src" "${ROOT}/tests" "${ROOT}/src/renderer" "${ROOT}/src/runtime" "${SDK}/src/kernel" "${SDK}/src/d3d" "${ROOT}/build/native/generated")
target_link_libraries(fixed_append_alias PRIVATE d3d11 dxgi d3dcompiler bcrypt "${ROOT}/build/native/RelWithDebInfo/punisher_shader_generator.lib")
add_test(NAME renderer_fixed_alias COMMAND fixed_append_alias --texture)
set_tests_properties(renderer_fixed_alias PROPERTIES ENVIRONMENT "PUNISHER_PROTECTION_LEASES=1" TIMEOUT 30)
