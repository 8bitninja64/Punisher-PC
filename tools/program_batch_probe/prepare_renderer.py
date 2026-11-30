"""Generate isolated current renderer/alias fixtures; no production edits."""
from pathlib import Path
import sys,json,hashlib
root=Path(__file__).resolve().parents[2];tool=Path(__file__).parent;out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
s=(root/'src/renderer/d3d11_renderer.cpp').read_text()
def replace(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
if 'bool attempted=false,indexed_program=false;' in s:
 replace('    bool program_batch_enabled=', '    bool program_batch_broken=std::getenv("PUNISHER_PROGRAM_BATCH_BROKEN")!=nullptr;\n    bool program_batch_enabled=')
 replace('        uint32_t state=uint32_t(program_states.size()/768-1),base=uint32_t(owned_inputs.size()/13);','        uint32_t state=uint32_t(program_states.size()/768-1),base=uint32_t(owned_inputs.size()/13);\n        if(program_batch_broken)state=0;')
else:
 s='#include <regex>\nstatic unsigned long long program_batch_appends=0,program_batch_flushes=0;\n'+s
 replace('bool attempted=false;','bool attempted=false,indexed_program=false;')
 replace('    Program fixed_program,indexed_fixed_program;','''    Program fixed_program,indexed_fixed_program;
     bool program_batch_enabled=std::getenv("PUNISHER_PROGRAM_BATCH")!=nullptr;
     bool program_batch_broken=std::getenv("PUNISHER_PROGRAM_BATCH_BROKEN")!=nullptr;
     unsigned program_batch_limit=4;
     std::vector<float> program_states;
     ComPtr<ID3D11Buffer> program_state_table;
 ''')
 a='            std::string source=resident_vertex_source(raw.program,raw.instructions,program.input_mask);'
 replace(a,a+'''
             program.indexed_program=program_batch_enabled&&program.input_mask==7;
             if(program.indexed_program){
                 auto patch=[&](const std::string &from,const std::string &to){auto at=source.find(from);if(at==std::string::npos||source.find(from,at+from.size())!=std::string::npos)stop("indexed program shader anchor");source.replace(at,from.size(),to);};
                 patch("float4 c[192];","float4 indexedConstants[768];");
                 source=std::regex_replace(source,std::regex("\\\\bc\\\\["),"indexedConstants[stateBase+");
                 patch("struct VIn {","struct VIn { uint state:ATTR16;");
                 patch("ResidentVertex main(VIn i) {","ResidentVertex main(VIn i) { uint stateBase=i.state*192;");
             }
 ''')
 replace('            D3D11_INPUT_ELEMENT_DESC attrs[16]{};','            D3D11_INPUT_ELEMENT_DESC attrs[17]{};')
 a='            program.input_stride=count*16;program.attribute_count=count;'
 replace(a,a+'''
             if(program.indexed_program){attrs[count]={"ATTR",16,DXGI_FORMAT_R32_UINT,0,count*16,D3D11_INPUT_PER_VERTEX_DATA,0};++count;program.input_stride+=4;}
 ''')
 replace('        return queue_resident(s,b,raw,program);','        if(program.indexed_program)return queue_indexed_program(s,b,raw,program);\n        return queue_resident(s,b,raw,program);')
 replace('    bool queue_indexed_fixed(', (tool/'renderer_queue.inc').read_text()+'\n    bool queue_indexed_fixed(')
 a='            }else upload_constant(program_constants.Get(),raw.constants,program_constant_snapshot,program_constant_valid);'
 replace(a,'''            }else if(active_program->indexed_program){
                 if(program_states.empty()||program_states.size()>4*768)stop("indexed program table extent");
                 if(!program_state_table){D3D11_BUFFER_DESC desc{};desc.ByteWidth=4*3072;desc.Usage=D3D11_USAGE_DYNAMIC;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;desc.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;checked(device->CreateBuffer(&desc,nullptr,&program_state_table),"indexed program table");}
                 D3D11_MAPPED_SUBRESOURCE map{};checked(context->Map(program_state_table.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map),"indexed program constants");
                 std::memcpy(map.pData,program_states.data(),program_states.size()*4);context->Unmap(program_state_table.Get(),0);++program_batch_flushes;
             }else upload_constant(program_constants.Get(),raw.constants,program_constant_snapshot,program_constant_valid);''')
 replace('ID3D11Buffer *vertex_constants=active_program==&indexed_fixed_program?indexed_state_buffer.Get():program_constants.Get();','ID3D11Buffer *vertex_constants=active_program==&indexed_fixed_program?indexed_state_buffer.Get():active_program->indexed_program?program_state_table.Get():program_constants.Get();')
 s+='\nextern "C" void program_batch_stats(unsigned long long *a,unsigned long long *f){RendererLock lock;*a=program_batch_appends;*f=program_batch_flushes;}\n'
(out/'renderer.cpp').write_text(s)
s=(root/'tests/test_resource_alias.cpp').read_text()
a='extern "C" void nv2a_backend_register_compact_program_callback(int(*)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aProgramBatch*)){}';assert s.count(a)==1
s=s.replace(a,'static int (*program_draw)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aProgramBatch*);\nextern "C" void program_batch_stats(unsigned long long*,unsigned long long*);\nextern "C" void nv2a_backend_register_compact_program_callback(int(*p)(const Nv2aSurface*,const Nv2aBatch*,const Nv2aProgramBatch*)){program_draw=p;}')
a=' if(host_io)host_io(reinterpret_cast<void*>(offset+0x80220000),16,1);';assert s.count(a)==1
s=s.replace(a,' if(std::getenv("PUNISHER_PROGRAM_BATCH_TEST"))\n'+(tool/'renderer_checks.inc').read_text()+'\n'+a)
(out/'alias.cpp').write_text(s)
(out/'receipt.json').write_text(json.dumps({'production_renderer':hashlib.sha256((root/'src/renderer/d3d11_renderer.cpp').read_bytes()).hexdigest(),'generated':{n:hashlib.sha256((out/n).read_bytes()).hexdigest() for n in ['renderer.cpp','alias.cpp']}},indent=2))
