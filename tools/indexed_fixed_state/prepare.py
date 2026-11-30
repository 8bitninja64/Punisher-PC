"""Generate isolated renderer-owned fixed-state indexing; no production edits."""
from pathlib import Path
import hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2];tool=Path(__file__).parent;out=Path(sys.argv[1])
subprocess.run([sys.executable,str(root/'tools/owned_fixed_groups/prepare.py'),str(out)],check=True)
def once(s,a,b):
 assert s.count(a)==1,a
 return s.replace(a,b)
shader=(root/'src/renderer/fixed_function.hlsl').read_text()
shader=once(shader,'cbuffer FixedState : register(b1) { float4 fixedState[68]; };','cbuffer IndexedFixedState : register(b1) { float4 indexedState[4080]; };')
shader=once(shader,'ResidentVertex fixed_transform(FixedInput i){','ResidentVertex fixed_transform(FixedInput i){\n uint stateBase=asuint(i.flags.y)*68;')
shader=shader.replace('fixedState[','indexedState[stateBase+')
r=(out/'renderer.cpp').read_text()
r='static bool indexed_fixed_enabled=true,indexed_fixed_broken=false;\nstatic unsigned long long indexed_fixed_flushes=0,indexed_fixed_state_bytes=0;\nstatic const char indexed_fixed_source[]=R"IDX('+shader+')IDX";\n'+r
r=once(r,'    Program fixed_program;','    Program fixed_program,indexed_fixed_program;\n    std::vector<float> indexed_states;\n    ComPtr<ID3D11Buffer> indexed_state_buffer;')
r=once(r,'        auto &program=fixed_program;','        auto &program=indexed_fixed_enabled?indexed_fixed_program:fixed_program;')
r=once(r,'D3DCompile(fixed_function_source,sizeof fixed_function_source-1,','D3DCompile(indexed_fixed_enabled?indexed_fixed_source:fixed_function_source,indexed_fixed_enabled?sizeof indexed_fixed_source-1:sizeof fixed_function_source-1,')
anchor='        // Append to the renderer\'s EXISTING owned queue'
r=once(r,anchor,'        if(indexed_fixed_enabled)return queue_indexed_fixed(s,b,fixed,program);\n'+anchor)
anchor='    bool draw_fixed(const Nv2aSurface &s,const Nv2aBatch &b,const Nv2aFixedBatch &fixed) {'
r=once(r,anchor,(tool/'queue.inc').read_text()+'\n'+anchor)
r=once(r,'            upload_constant(program_constants.Get(),raw.constants,program_constant_snapshot,program_constant_valid);',(tool/'upload.inc').read_text())
r=once(r,'            context->VSSetConstantBuffers(1,1,program_constants.GetAddressOf());','            ID3D11Buffer *vertex_constants=active_program==&indexed_fixed_program?indexed_state_buffer.Get():program_constants.Get();\n            context->VSSetConstantBuffers(1,1,&vertex_constants);')
r+='''\nextern "C" void fixed_indexed_enable(int enabled){RendererLock lock;if(renderer)renderer->sync();indexed_fixed_enabled=enabled!=0;indexed_fixed_broken=std::getenv("PUNISHER_INDEXED_STATE_BROKEN")!=nullptr;indexed_fixed_flushes=indexed_fixed_state_bytes=0;}
extern "C" unsigned long long fixed_indexed_flush_count(){return indexed_fixed_flushes;}
extern "C" unsigned long long fixed_indexed_upload_bytes(){return indexed_fixed_state_bytes;}
'''
(out/'renderer.cpp').write_text(r)
alias=(out/'alias.cpp').read_text()
alias=once(alias,'triangle(8,8);triangle(32,8);','triangle(8,8);constants[4][0]=4;triangle(28,8);constants[4][0]=0;')
(out/'alias.cpp').write_text(alias)
s=(out/'bridge.c').read_text()+'\n'+(tool/'sequence.c.inc').read_text();(out/'bridge.c').write_text(s)
s=(out/'submission.cpp').read_text();s=once(s,'#include "strip_benchmark.h"','#include "strip_benchmark.h"\n'+(tool/'sequence.cpp.inc').read_text())
s=once(s,'bool boundary_test=argc==2','bool indexed_test=argc==2&&!std::strcmp(argv[1],"--indexed-states");\n bool boundary_test=argc==2')
s=once(s,'!strips&&!boundary_test)return 2','!strips&&!boundary_test&&!indexed_test)return 2')
s=once(s,'fixed_submission_corrupt(broken);','if(indexed_test)return indexed_state_test();\n fixed_submission_corrupt(broken);')
(out/'submission.cpp').write_text(s)
(out/'indexed_receipt.json').write_text(json.dumps({str(p.relative_to(root)):hashlib.sha256(p.read_bytes()).hexdigest() for p in [*tool.glob('*'),root/'src/renderer/fixed_function.hlsl',root/'src/renderer/d3d11_renderer.cpp'] if p.is_file()},indent=2))
