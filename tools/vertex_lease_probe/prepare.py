"""Copy actual renderer and alias fixture; never modify production behavior."""
from pathlib import Path
import sys,json,hashlib,subprocess
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
source=root/'src/renderer/d3d11_renderer.cpp';s=source.read_text()
a='    std::array<uint8_t,0x4000> texture_pages{};';assert s.count(a)==1
s=s.replace(a,a+'\n    std::array<uint64_t,0x4000> probe_page_versions{};')
a='            for(;page<end;++page)texture_pages[page]|=5;';assert s.count(a)==1
s=s.replace(a,'            for(;page<end;++page){texture_pages[page]|=5;if(++probe_page_versions[page]==0)stop("input page version exhausted");}')
a='public:';assert s.count(a)==1
s=s.replace(a,a+"""
    bool probe_input_snapshot(uint32_t va,uint32_t bytes,uint64_t *versions,unsigned capacity,unsigned *count) {
        auto range=resource_alias::contiguous(va,bytes);
        if(!range.known)return false;
        size_t first=size_t(range.begin/4096),last=size_t((range.end+4095)/4096);
        if(last-first>capacity||!guard_texture(range))return false;
        *count=unsigned(last-first);
        for(size_t i=first;i<last;++i)versions[i-first]=probe_page_versions[i];
        return true;
    }
""")
s='#include <atomic>\nstatic std::atomic<unsigned> probe_fault_entries{};\nstatic std::atomic<unsigned> probe_observation_frame{};\n'+s
s=s.replace('    RendererLock lock;return renderer?renderer->access_fault(record):EXCEPTION_CONTINUE_SEARCH;', '    ++probe_fault_entries;RendererLock lock;return renderer?renderer->access_fault(record):EXCEPTION_CONTINUE_SEARCH;')
s+='\n'+(Path(__file__).with_name('bridge.inc')).read_text()
s+='\n'+(Path(__file__).with_name('observe.inc')).read_text()
s+='\n'+(Path(__file__).with_name('observe_checks.inc')).read_text()
s+='\n'+(Path(__file__).with_name('cache.inc')).read_text()
s+='\n'+(Path(__file__).with_name('cache_checks.inc')).read_text()
(out/'renderer.cpp').write_text(s)
p=root/'tests/test_resource_alias.cpp';s=p.read_text()
s=s.replace('int main(int argc,char **argv) {', 'extern "C" void *probe_input_begin(unsigned,unsigned,unsigned long long*,unsigned,unsigned*);\nextern "C" void probe_input_end(void*);\nextern "C" unsigned probe_fault_count();\nint main(int argc,char **argv) {')
s=s.replace('int main(int argc,char **argv) {',(Path(__file__).with_name('replay.inc')).read_text()+'\nint main(int argc,char **argv) {')
s=s.replace('int main(int argc,char **argv) {','extern "C" int probe_observation_selftest();\nint main(int argc,char **argv) {')
s=s.replace('int main(int argc,char **argv) {','extern "C" int probe_decoded_selftest();\nint main(int argc,char **argv) {')
a=' if(host_io)host_io(reinterpret_cast<void*>(offset+0x80220000),16,1);';assert s.count(a)==1
s=s.replace(a,' if(const char *path=std::getenv("PUNISHER_VERTEX_LEASE_REPLAY")){lease_replay::run(path,physical);probe_renderer_shutdown();UnmapViewOfFile(tiled);UnmapViewOfFile(physical);CloseHandle(section);return 0;}\n'+(Path(__file__).with_name('checks.inc')).read_text()+'\n'+a)
s=s.replace(a,' if(std::getenv("PUNISHER_INPUT_OBSERVATION_TEST")){int result=probe_observation_selftest();probe_renderer_shutdown();UnmapViewOfFile(tiled);UnmapViewOfFile(physical);CloseHandle(section);return result;}\n'+a)
s=s.replace(a,' if(std::getenv("PUNISHER_DECODED_CACHE_TEST")){int result=probe_decoded_selftest();probe_renderer_shutdown();UnmapViewOfFile(tiled);UnmapViewOfFile(physical);CloseHandle(section);return result;}\n'+a)
(out/'fixture.cpp').write_text(s)
subprocess.run([sys.executable,str(root/'tools/raw_fetch_probe/prepare.py'),str(out)],check=True)
(out/'receipt.json').write_text(json.dumps({'sources':{str(p.relative_to(root)):hashlib.sha256(p.read_bytes()).hexdigest() for p in [source,p,root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c',root/'tools/owned_input_probe/reference.c']},'generated':{n:hashlib.sha256((out/n).read_bytes()).hexdigest() for n in ['renderer.cpp','fixture.cpp','reference.h']},'scope':'Offline page-generation/read-lease prototype and reconstructed decoded-input cache replay. No native performance claim.'},indent=2))
