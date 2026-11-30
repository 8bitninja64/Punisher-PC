"""Prepare opt-in native source overrides without editing the dependency/root CMake."""
from pathlib import Path
import hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2]
out=Path(sys.argv[1]).resolve()
if not out.is_relative_to(root/'private/test_evidence') or out.exists():
    raise ValueError('Use a new private/test_evidence directory')
if 'unsigned nv2a_pb_exec_register_span(' in (root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c').read_text():
    raise ValueError('Register spans are integrated; use the normal build and receipt instead of experimental overrides')
out.mkdir()
subprocess.run([sys.executable,str(Path(__file__).with_name('prepare.py')),str(out/'generated')],check=True)
p=out/'generated/scanner.c';text=p.read_text()
text=text.replace('static int probe_span_enabled=1;',
    'static int probe_span_enabled=-1,probe_span_audit=-1;\nstatic unsigned long long probe_span_packets,probe_span_words;')
anchor='static void pb_consume(const uint8_t *mem, uint32_t put, uint32_t *words)\n{'
assert text.count(anchor)==1
text=text.replace(anchor,anchor+'''
    if(probe_span_enabled<0) {
        const char *option=getenv("PUNISHER_REGISTER_SPANS");
        probe_span_enabled=option && !strcmp(option,"1");
        option=getenv("PUNISHER_REGISTER_SPAN_AUDIT");
        probe_span_audit=option && !strcmp(option,"1");
    }
    /* Count whole declared packets once, including packets split at PUT.
     * This is volume evidence, not measured-frame timing or delivered words. */
    if(probe_span_audit && s_exec_enabled && !s_pend_noninc && !s_pend_subch &&
       !s_pend_i && s_pend_left>=2 && s_pend_method>=0x480 && s_pend_method<0x680 &&
       s_pend_left<=(0x680-s_pend_method)/4 && s_get!=put) {
        ++probe_span_packets;probe_span_words+=s_pend_left;
    }
''')
anchor='void nv2a_pb_scan_report(void)\n{'
assert text.count(anchor)==1
text=text.replace(anchor,anchor+'''
    if(probe_span_audit>0)fprintf(stderr,"[REGISTER SPANS] enabled=%d declared_packets=%llu declared_words=%llu\\n",
        probe_span_enabled,probe_span_packets,probe_span_words);
''')
p.write_text(text)
cmake='''if(CMAKE_CURRENT_SOURCE_DIR STREQUAL CMAKE_SOURCE_DIR)
 function(punisher_register_span_experiment)
  get_target_property(original xbox_kernel SOURCES)
  set(replaced 0)
  set(kept)
  foreach(source IN LISTS original)
   get_filename_component(name "${source}" NAME)
   if(name STREQUAL "nv2a_pb_exec.c" OR name STREQUAL "nv2a_pb_scan.c")
    math(EXPR replaced "${replaced}+1")
   else()
    list(APPEND kept "${source}")
   endif()
  endforeach()
  if(NOT replaced EQUAL 2)
   message(FATAL_ERROR "Expected exactly two kernel source overrides")
  endif()
  set_property(TARGET xbox_kernel PROPERTY SOURCES "${kept}")
  target_sources(xbox_kernel PRIVATE "@OUT@/generated/executor.c" "@OUT@/generated/scanner.c")
  target_include_directories(xbox_kernel PRIVATE "${SDK}/src/kernel")
  set_property(SOURCE "@OUT@/generated/executor.c" DIRECTORY "${SDK}/src/kernel" APPEND PROPERTY COMPILE_OPTIONS /Ob2)
  set_target_properties(punisher_probe PROPERTIES
   RUNTIME_OUTPUT_DIRECTORY_RELWITHDEBINFO "@OUT@/native"
   PDB_OUTPUT_DIRECTORY_RELWITHDEBINFO "@OUT@/native")
 endfunction()
 cmake_language(DEFER CALL punisher_register_span_experiment)
endif()
'''.replace('@OUT@',out.as_posix())
(out/'override.cmake').write_text(cmake)
(out/'native_generation.json').write_text(json.dumps({
    'default_enabled':False,'register_span_experiment':True,
    'files':{p.relative_to(root).as_posix():hashlib.sha256(p.read_bytes()).hexdigest()
             for p in [out/'generated/executor.c',out/'generated/scanner.c',out/'override.cmake']},
    'audit_scope':'Cumulative eligible declared packet lengths; partial packets counted once; no measured-window attribution'},indent=2))
print(out/'override.cmake')
