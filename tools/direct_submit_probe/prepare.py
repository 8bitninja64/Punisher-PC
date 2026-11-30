"""Generate a bounded direct-destination feasibility fixture; no runtime edits."""
from pathlib import Path
import subprocess,sys
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
subprocess.run([sys.executable,str(root/'tools/program_batch_probe/prepare.py'),str(out)],check=True)
s=(root/'tools/program_batch_probe/main.cpp').read_text().split('int main(int argc,char **argv)try{')[0]
s=s.replace('#include <regex>','#include <regex>\n#include <functional>\nstatic std::function<void(bool)> draw_probe;')
a='gpu.context->DrawIndexed(UINT(indices.size()),0,0);'
assert s.count(a)==1;s=s.replace(a,'if(draw_probe)draw_probe(true);'+a+'if(draw_probe)draw_probe(false);')
s=s.replace('unsigned limit;bool broken=false;', 'unsigned limit;bool broken=false,direct=false,cpu_only=false;std::vector<float> temporary;')
a='  gpu.upload(gpu.vertices.Get(),vertices.data(),vertices.size()*sizeof(Vertex));'
assert s.count(a)==1
s=s.replace(a,'  if(!cpu_only){'+a)
a='  ++draws;bytes+='
assert s.count(a)==1;s=s.replace(a,'  }\n'+a)
a='states.size()/768>=limit'
assert s.count(a)==1;s=s.replace(a,'(states.size()/768>=limit&&std::memcmp(states.data()+states.size()-768,p.constants.data(),3072))')
a='UINT base=UINT(vertices.size()),state=broken?0:UINT(states.size()/768);states.insert(states.end(),p.constants.begin(),p.constants.end());'
assert s.count(a)==1;s=s.replace(a,'UINT base=UINT(vertices.size());if(states.empty()||std::memcmp(states.data()+states.size()-768,p.constants.data(),3072))states.insert(states.end(),p.constants.begin(),p.constants.end());UINT state=broken?0:UINT(states.size()/768-1);')
a='  for(auto &packet:d.packets){Vertex v;reference_decode_split(memory,packet.position,packet.color,v.v);v.state=state;vertices.push_back(v);}'
assert s.count(a)==1
s=s.replace(a,'''  if(!direct){temporary.resize(d.packets.size()*12);for(size_t i=0;i<d.packets.size();++i){auto &p=d.packets[i];reference_decode_split(memory,p.position,p.color,temporary.data()+i*12);}}
  vertices.resize(base+d.packets.size());
  for(size_t i=0;i<d.packets.size();++i){auto &v=vertices[base+i];auto &p=d.packets[i];
   if(direct)reference_decode_split(memory,p.position,p.color,v.v);else std::memcpy(v.v,temporary.data()+i*12,48);v.state=state;}''')
(out/'batch_base.h').write_text(s)
