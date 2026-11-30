"""Isolated raw-input ABI and renderer; retain all actual resource boundaries."""
from pathlib import Path
import subprocess,sys,json,hashlib
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
subprocess.run([sys.executable,str(root/'tools/program_batch_probe/prepare_renderer.py'),str(out)],check=True)
def patch(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
h=(root/'external/xboxrecomp/src/kernel/nv2a_backend.h').read_text()
h=patch(h,'} Nv2aProgramBatch;','    /* Isolated: owned/borrowed 24-byte position/color/UV records. */\n    const unsigned char *raw_inputs;\n} Nv2aProgramBatch;')
(out/'nv2a_backend.h').write_text(h)
s=(out/'renderer.cpp').read_text()
s=patch(s,'bool attempted=false,indexed_program=false;','bool attempted=false,indexed_program=false,raw_program=false;')
s=patch(s,'        if(raw.compact_inputs) {','''        if(raw.raw_inputs) {
            if(!compact_inputs||!program_batch_enabled||raw.inputs||raw.compact_inputs||raw.input_mask!=7||!raw.indices||!raw.program||!raw.constants)return false;
            if(resident_input_mask(raw.program,raw.instructions)!=7)return false;
        } else if(raw.compact_inputs) {''')
s=patch(s,'        auto &program=programs[k];','        k.push_back(raw.raw_inputs?1:0);\n        auto &program=programs[k];')
s=patch(s,'        auto &program=programs[k];\n        if(!program.attempted) {','        auto &program=programs[k];\n        if(!program.attempted) {\n            program.raw_program=raw.raw_inputs!=nullptr;')
anchor='                patch("ResidentVertex main(VIn i) {","ResidentVertex main(VIn i) { uint stateBase=i.state*192;");'
s=patch(s,anchor,anchor+'''
                if(program.raw_program)patch("ResidentVertex main(VIn i) { uint stateBase=i.state*192;",R"(
struct RawInput {float3 position:ATTR0;uint color:ATTR1;float2 uv:ATTR2;uint state:ATTR16;};
ResidentVertex main(RawInput raw) { VIn i;i.state=raw.state;i.v0=float4(raw.position,1);
i.v1=float4((raw.color>>16)&255,(raw.color>>8)&255,raw.color&255,raw.color>>24)/255.0;
i.v2=float4(raw.uv,0,1);uint stateBase=i.state*192;
)");''')
anchor='            checked(device->CreateInputLayout(attrs,count,code->GetBufferPointer(),code->GetBufferSize(),&program.layout),"resident input layout");'
s=patch(s,anchor,'''            if(program.raw_program){
                attrs[0]={"ATTR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0};
                attrs[1]={"ATTR",1,DXGI_FORMAT_R32_UINT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0};
                attrs[2]={"ATTR",2,DXGI_FORMAT_R32G32_FLOAT,0,16,D3D11_INPUT_PER_VERTEX_DATA,0};
                attrs[3]={"ATTR",16,DXGI_FORMAT_R32_UINT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0};
                count=4;program.input_stride=28;
            }
'''+anchor)
start=s.index('    bool queue_indexed_program(');end=s.index('    bool queue_indexed_fixed(',start)
q=s[start:end];q=patch(q,'        const unsigned input_count=', '        const unsigned lanes=program.raw_program?7:13;\n        const unsigned input_count=')
q=q.replace('/13','/lanes').replace('*13','*lanes')
q=patch(q,'owned_raw.program=nullptr;','owned_raw.program=nullptr;owned_raw.raw_inputs=nullptr;')
q=patch(q,'            if(raw.compact_inputs)std::memcpy', '            if(raw.raw_inputs)std::memcpy(dst,raw.raw_inputs+size_t(v)*24,24);\n            else if(raw.compact_inputs)std::memcpy')
q=patch(q,'std::memcpy(dst+12,&state,4);','std::memcpy(dst+lanes-1,&state,4);')
s=s[:start]+q+s[end:];(out/'renderer.cpp').write_text(s)
s=(out/'alias.cpp').read_text()
s=patch(s,'  auto triangle=[&](float x,float y,float extent=16)', '  unsigned raw_draw_number=0;unsigned char packed[3][24]{};\n  auto triangle=[&](float x,float y,float extent=16)')
anchor='   CHECK(program_draw(&surface,&batch,&raw));std::memset(inputs,0,sizeof inputs);constants[0][0]=-4096;'
s=patch(s,anchor,'''   const char *raw_mode=std::getenv("PUNISHER_RAW_PROGRAM_TEST");
   bool use_raw=raw_mode&&(raw_mode[0]!='2'||(++raw_draw_number%2));
   raw.compact_inputs=use_raw?nullptr:&inputs[0][0][0];raw.raw_inputs=use_raw?&packed[0][0]:nullptr;
   for(unsigned i=0;i<3;++i){std::memcpy(packed[i],inputs[i][0],12);uint32_t color=0xffffffff;std::memcpy(packed[i]+12,&color,4);std::memcpy(packed[i]+16,inputs[i][2],8);}
   CHECK(program_draw(&surface,&batch,&raw));std::memset(packed,0,sizeof packed);std::memset(inputs,0,sizeof inputs);constants[0][0]=-4096;''')
# Alternating layouts must flush, so only identical-layout mode asserts append counts.
s=patch(s,'CHECK(appends==(enabled?1:0));','CHECK(appends==(enabled&&!std::getenv("PUNISHER_RAW_MIXED")?1:0));')
s=patch(s,'if(enabled){CHECK(appends-before_appends==7);CHECK(flushes-before_flushes==1);}', 'if(enabled){bool mixed=std::getenv("PUNISHER_RAW_MIXED")!=nullptr;CHECK(appends-before_appends==(mixed?0:7));CHECK(flushes-before_flushes==(mixed?8:1));}')
s=patch(s,'if(enabled){CHECK(appends>=4);CHECK(flushes>=6);}', 'if(enabled){if(std::getenv("PUNISHER_RAW_MIXED"))CHECK(appends==0);else CHECK(appends>=4);CHECK(flushes>=6);}')
(out/'alias.cpp').write_text(s)
(out/'raw_renderer_receipt.json').write_text(json.dumps({p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in out.iterdir() if p.suffix in ['.cpp','.h']},indent=2))
