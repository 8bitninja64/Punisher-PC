"""Exercise the actual integrated executor/renderer, with fixture-only controls."""
from pathlib import Path
import hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2];tool=Path(__file__).parent;out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
old=root/'tools/fixed_function_probe'
subprocess.run([sys.executable,str(old/'prepare.py'),str(out)],check=True)
def once(s,a,b):
 assert s.count(a)==1,a
 return s.replace(a,b)
(out/'nv2a_pb_exec.c').write_bytes((root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c').read_bytes())
r=(root/'src/renderer/d3d11_renderer.cpp').read_text()
r='static bool indexed_test_broken=false;\n'+r
anchor='        const float *first=&fixed.inputs[0][0][0];owned_inputs.insert'
r=once(r,anchor,'        if(indexed_test_broken)state_index=0; // Fixture failing control only.\n'+anchor)
r+='''
extern "C" void fixed_indexed_enable(int enabled){RendererLock lock;if(renderer)renderer->sync();indexed_fixed_enabled=enabled!=0;indexed_test_broken=std::getenv("PUNISHER_INDEXED_STATE_BROKEN")!=nullptr;indexed_fixed_flushes=indexed_fixed_state_bytes=0;}
extern "C" unsigned long long fixed_indexed_flush_count(){return indexed_fixed_flushes;}
extern "C" unsigned long long fixed_indexed_upload_bytes(){return indexed_fixed_state_bytes;}
extern "C" void fixed_renderer_append(int){RendererLock lock;if(renderer)renderer->sync();indexed_fixed_appends=0;}
extern "C" unsigned long long fixed_renderer_append_hits(){return indexed_fixed_appends;}
'''
(out/'renderer.cpp').write_text(r)
s=(old/'submission_bridge.c').read_text()
s+='\nvoid fixed_owned_enable(int enabled){nv2a_pb_exec_finish();fixed_state_cache_enabled=enabled>=2;fixed_state_dirty=1;}\n'
guard=(root/'tools/owned_fixed_groups/boundaries.c.inc').read_text().split('int fixed_owned_boundary_case')[0]
guard=guard.replace('owned_state_cache_enabled','fixed_state_cache_enabled').replace('owned_state_dirty','fixed_state_dirty')
guard=once(guard,'int fixed_owned_register_guard(void){','int fixed_owned_register_guard(void){\n int previous=fixed_state_cache_enabled;')
guard=once(guard,'fixed_state_cache_enabled=0;fixed_state_dirty=1;','fixed_state_cache_enabled=previous;fixed_state_dirty=1;')
s+=guard
s+='\n'+(tool/'sequence.c.inc').read_text();(out/'bridge.c').write_text(s)
s=(old/'submission.cpp').read_text()
s='extern "C" void fixed_owned_enable(int);\nextern "C" int fixed_owned_register_guard(void);\n'+s
s=once(s,'#include "strip_benchmark.h"','#include "strip_benchmark.h"\n'+(tool/'sequence.cpp.inc').read_text())
s=once(s,'bool bench=argc==2','bool indexed_test=argc==2&&!std::strcmp(argv[1],"--indexed-states");\n bool bench=argc==2')
s=once(s,'!broken&&!strips)return 2','!broken&&!strips&&!indexed_test)return 2')
s=once(s,'probe_renderer_init();','_putenv_s("PUNISHER_FIXED_STATE_BATCHES","1");probe_renderer_init();')
s=once(s,'fixed_submission_corrupt(broken);','if(fixed_owned_register_guard())return 1;\n if(indexed_test)return indexed_state_test();\n fixed_submission_corrupt(broken);')
(out/'submission.cpp').write_text(s)
(out/'strip_benchmark.h').write_bytes((old/'strip_benchmark.h').read_bytes())
alias=(root/'tests/test_resource_alias.cpp').read_text()
alias=once(alias,'extern "C" void nv2a_backend_register_fixed_callback(int(*)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*),uint32_t){}','static int (*fixed_draw)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*);\nextern "C" void fixed_renderer_append(int);\nextern "C" unsigned long long fixed_renderer_append_hits();\nextern "C" void nv2a_backend_register_fixed_callback(int(*f)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aFixedBatch*),uint32_t){fixed_draw=f;}')
alias=alias.replace('probe_renderer_init();','_putenv_s("PUNISHER_RESIDENT_FIXED","1");_putenv_s("PUNISHER_FIXED_STATE_BATCHES","1");probe_renderer_init();')
checks=(root/'tools/owned_fixed_groups/alias_checks.inc').read_text().replace('triangle(8,8);triangle(32,8);','triangle(8,8);constants[4][0]=4;triangle(28,8);constants[4][0]=0;')
anchor=' if(host_io)host_io(reinterpret_cast<void*>(offset+0x80220000),16,1);'
alias=once(alias,anchor,checks+'\n'+anchor);(out/'alias.cpp').write_text(alias)
(out/'integrated_receipt.json').write_text(json.dumps({str(p.relative_to(root)):hashlib.sha256(p.read_bytes()).hexdigest() for p in [root/'src/renderer/d3d11_renderer.cpp',root/'src/renderer/fixed_function.hlsl',root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c',Path(__file__)]},indent=2))
