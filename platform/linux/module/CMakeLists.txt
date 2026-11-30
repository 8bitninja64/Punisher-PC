# The game module (PUNISHER_GAME_MODULE): the translated code as punisher_game.so.
# A directory of its own so the runtime's RECOMP_REGS_IN_MODULE never reaches it.
set(PUNISHER_GENERATED_OPT "-O2" CACHE STRING "Optimisation for the 116 generated translation units")
set_source_files_properties(${GAME_CODE} PROPERTIES COMPILE_OPTIONS "${PUNISHER_GENERATED_OPT};-w")
set(MODULE_GLUE "${CMAKE_BINARY_DIR}/module/module_glue.c")
add_custom_command(OUTPUT "${MODULE_GLUE}"
  COMMAND "${Python3_EXECUTABLE}" "${ROOT}/tools/module_split/gen_module_glue.py" --gen "${GEN}"
          --xbe-sha256 890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3 --out "${MODULE_GLUE}"
  DEPENDS "${ROOT}/tools/module_split/gen_module_glue.py" "${GEN}/recomp_stubs_unresolved.c" ${GAME_CODE}
  VERBATIM)
add_library(punisher_game SHARED ${GAME_CODE} "${ROOT}/src/module/module_main.c" "${MODULE_GLUE}")
set_target_properties(punisher_game PROPERTIES PREFIX "" C_VISIBILITY_PRESET hidden POSITION_INDEPENDENT_CODE ON
  LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}")
target_include_directories(punisher_game PRIVATE "${GEN}" "${SDK}/src" "${ROOT}/src/module")
# The registers are this library's own thread-local variables: initial-exec keeps
# every access a direct thread-pointer offset, as in the executable.
target_compile_options(punisher_game PRIVATE -ftls-model=initial-exec)
target_link_options(punisher_game PRIVATE -Wl,--no-undefined)
target_link_libraries(punisher_game PRIVATE m)
