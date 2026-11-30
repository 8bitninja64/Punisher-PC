"""Isolated actual-renderer leases plus immutable decoded GPU input buffers."""
from pathlib import Path
import subprocess, sys, json, hashlib
root=Path(__file__).resolve().parents[2]
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
subprocess.run([sys.executable,str(root/'tools/vertex_lease_probe/prepare.py'),str(out)],check=True)
s=(root/'tools/owned_input_gpu/main.cpp').read_text().split('int main(int argc,char **argv)try{')[0]
s=s.replace('#include "../owned_input_probe/main.cpp"','#include "'+(root/'tools/owned_input_probe/main.cpp').as_posix()+'"')
(out/'gpu_base.h').write_text(s)
s=(out/'fixture.cpp').read_text()
anchor=' if(host_io)host_io(reinterpret_cast<void*>(offset+0x80220000),16,1);'
assert s.count(anchor)==1
s=s.replace('int main(int argc,char **argv) {','extern "C" int run_gpu_lease(const char*,const char*,void*);\nint main(int argc,char **argv) {')
s=s.replace(anchor,' if(const char *path=std::getenv("PUNISHER_GPU_LEASE_WORKLOAD")){int result=run_gpu_lease(path,std::getenv("PUNISHER_GPU_LEASE_PROGRAMS"),physical);probe_renderer_shutdown();UnmapViewOfFile(tiled);UnmapViewOfFile(physical);CloseHandle(section);return result;}\n'+anchor)
(out/'fixture.cpp').write_text(s)
sources=[*Path(__file__).parent.glob('*'),root/'tools/owned_input_gpu/main.cpp',root/'tools/vertex_lease_probe/prepare.py',root/'tools/vertex_lease_probe/bridge.inc',root/'src/renderer/d3d11_renderer.cpp']
(out/'gpu_receipt.json').write_text(json.dumps({'sources':{str(p.relative_to(root)):hashlib.sha256(p.read_bytes()).hexdigest() for p in sources if p.is_file()},'generated':{n:hashlib.sha256((out/n).read_bytes()).hexdigest() for n in ['fixture.cpp','renderer.cpp','gpu_base.h','reference.h']},'scope':'Offline immutable GPU input reuse; not native integration'},indent=2))
