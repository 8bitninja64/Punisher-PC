# PUNISHER_GAME_MODULE: which targets reach the guest registers through the game
# module (RECOMP_REGS_IN_MODULE, recomp_module_regs.h). Included by the Windows
# and Linux builds after the framework is added.
#
# Every library the framework defines gets the definition, as does the runtime
# executable (punisher_regs_in_module(target)). Programs that link the libraries
# without a game module -- the tests and probes -- are compiled without it and get
# the register file from punisher_regs_local (src/module/regs_local.c), which the
# kernel library carries as a link dependency. The runtime defines the same two
# symbols itself (module_host.c), so the linker never takes regs_local for it.

function(_punisher_framework_libraries dir out)
  get_property(targets DIRECTORY "${dir}" PROPERTY BUILDSYSTEM_TARGETS)
  set(found "")
  foreach(target IN LISTS targets)
    get_target_property(type ${target} TYPE)
    if(type STREQUAL "STATIC_LIBRARY" OR type STREQUAL "OBJECT_LIBRARY")
      list(APPEND found ${target})
    endif()
  endforeach()
  get_property(children DIRECTORY "${dir}" PROPERTY SUBDIRECTORIES)
  foreach(child IN LISTS children)
    _punisher_framework_libraries("${child}" nested)
    list(APPEND found ${nested})
  endforeach()
  set(${out} ${found} PARENT_SCOPE)
endfunction()

function(punisher_regs_in_module_setup framework_dir root)
  _punisher_framework_libraries("${framework_dir}" libraries)
  foreach(target IN LISTS libraries)
    target_compile_definitions(${target} PRIVATE RECOMP_REGS_IN_MODULE)
  endforeach()
  add_library(punisher_regs_local STATIC "${root}/src/module/regs_local.c")
  target_include_directories(punisher_regs_local PRIVATE "${framework_dir}/templates/runtime" "${framework_dir}/src")
  target_link_libraries(xbox_kernel INTERFACE punisher_regs_local)
endfunction()

function(punisher_regs_in_module target)
  target_compile_definitions(${target} PRIVATE RECOMP_REGS_IN_MODULE)
endfunction()
