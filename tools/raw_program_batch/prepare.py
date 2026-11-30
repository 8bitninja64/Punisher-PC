"""Copy the qualified batched producer; generate an isolated raw snapshot variant."""
from pathlib import Path
import hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2]
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
subprocess.run([sys.executable,str(root/'tools/program_batch_probe/prepare.py'),str(out)],check=True)
source=root/'tools/program_batch_probe/main.cpp'
s=source.read_text().split('int main(int argc,char **argv)try{')[0]
def replace(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
s=replace(s,'gpu.context->DrawIndexed(UINT(indices.size()),0,0);',
          'if(diagnostic_draw)diagnostic_draw(true);gpu.context->DrawIndexed(UINT(indices.size()),0,0);if(diagnostic_draw)diagnostic_draw(false);')
# Match the integrated renderer's consecutive constant reuse, on both arms.
s=replace(s,'states.size()/768>=limit', '(states.size()/768>=limit&&std::memcmp(states.data()+states.size()-768,p.constants.data(),3072))')
s=replace(s,'UINT base=UINT(vertices.size()),state=broken?0:UINT(states.size()/768);states.insert(states.end(),p.constants.begin(),p.constants.end());',
'''UINT base=UINT(vertices.size());
  if(states.empty()||std::memcmp(states.data()+states.size()-768,p.constants.data(),3072))states.insert(states.end(),p.constants.begin(),p.constants.end());
  UINT state=broken?0:UINT(states.size()/768-1);''')
raw=s.replace('IndexedPrograms','RawPrograms')
raw=replace(raw,'struct Vertex {float v[12];uint32_t state;};','struct Vertex {uint32_t v[6];uint32_t state;};')
raw=replace(raw,'sizeof(Vertex)==52','sizeof(Vertex)==28')
# Keep identical logical batch capacity on both arms, even though raw records
# occupy less space. Otherwise the 1 MiB diagnostic buffer changes draw counts.
raw=replace(raw,'(vertices.size()+d.packets.size())*sizeof(Vertex)', '(vertices.size()+d.packets.size())*52')
raw=replace(raw,'d.packets.size()*sizeof(Vertex)', 'd.packets.size()*52')
raw=replace(raw,'auto code=compile(s,"vs_5_0");',r'''replace("ResidentVertex main(VIn i) { uint stateBase=i.state*192;", R"(
struct RawInput {float3 position:ATTR0;uint color:ATTR1;float2 uv:ATTR2;uint state:ATTR3;};
ResidentVertex main(RawInput raw) {
 VIn i;i.state=raw.state;i.v0=float4(raw.position,1);
 i.v1=float4((raw.color>>16)&255,(raw.color>>8)&255,raw.color&255,raw.color>>24)/255.0;
 i.v2=float4(raw.uv,0,1);uint stateBase=i.state*192;
)");
   auto code=compile(s,"vs_5_0");''')
raw=replace(raw,'for(UINT i=0;i<3;++i)a[i]={"ATTR",i,DXGI_FORMAT_R32G32B32A32_FLOAT,0,i*16,D3D11_INPUT_PER_VERTEX_DATA,0};a[3]={"ATTR",3,DXGI_FORMAT_R32_UINT,0,48,D3D11_INPUT_PER_VERTEX_DATA,0};',
'''a[0]={"ATTR",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0};
   a[1]={"ATTR",1,DXGI_FORMAT_R32_UINT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0};
   a[2]={"ATTR",2,DXGI_FORMAT_R32G32_FLOAT,0,16,D3D11_INPUT_PER_VERTEX_DATA,0};
   a[3]={"ATTR",3,DXGI_FORMAT_R32_UINT,0,24,D3D11_INPUT_PER_VERTEX_DATA,0};''')
raw=replace(raw,'reference_decode_split(memory,packet.position,packet.color,v.v);',
'''std::memcpy(v.v,memory+packet.position,12);
   std::memcpy(v.v+3,memory+packet.color,4);
   std::memcpy(v.v+4,memory+packet.position+12,8);''')
# Emit the shared includes once. Neither existing fixture nor production changes.
raw=raw[raw.index('struct RawPrograms'):]
(out/'batched.h').write_text(s+'\n'+raw)
(out/'raw_batch_receipt.json').write_text(json.dumps({'source':str(source),'sha256':hashlib.sha256(source.read_bytes()).hexdigest(),'generated_sha256':hashlib.sha256((out/'batched.h').read_bytes()).hexdigest()},indent=2))
