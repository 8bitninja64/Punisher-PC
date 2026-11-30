# The game module (PUNISHER_GAME_MODULE): the translated code as punisher_game.dll,
# loaded by punisher_probe.exe (src/module/module_abi.h, docs/RELEASE_MODEL_TENCHU.md).
# A directory of its own, added before the runtime's RECOMP_REGS_IN_MODULE is
# defined: directory definitions reach every target of a directory, and the
# module owns the guest registers. The Linux counterpart is platform/linux/module.
find_package(Python3 COMPONENTS Interpreter REQUIRED)
set(MODULE_GLUE "${CMAKE_BINARY_DIR}/game_module/module_glue.c")
add_custom_command(OUTPUT "${MODULE_GLUE}"
  COMMAND "${Python3_EXECUTABLE}" "${ROOT_DIR}/tools/module_split/gen_module_glue.py" --gen "${GEN}"
          --xbe-sha256 890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3 --out "${MODULE_GLUE}"
  DEPENDS "${ROOT_DIR}/tools/module_split/gen_module_glue.py" "${GEN}/recomp_stubs_unresolved.c" ${GAME_CODE}
  VERBATIM)
add_library(punisher_game SHARED ${GAME_CODE} "${ROOT_DIR}/src/module/module_main.c" "${MODULE_GLUE}")
target_include_directories(punisher_game PRIVATE "${GEN}" "${SDK}/src" "${SDK}/include" "${ROOT_DIR}/src/module")
# Beside punisher_probe.exe, where the runtime looks for it.
set_target_properties(punisher_game PROPERTIES
  RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>")
if(MSVC)
  # The flags the translated code has in the single executable (PUNISHER_OPTIMIZE_GUEST).
  target_compile_options(punisher_game PRIVATE /bigobj $<$<NOT:$<CONFIG:Debug>>:/O2> $<$<NOT:$<CONFIG:Debug>>:/Ob2>)
endif()
