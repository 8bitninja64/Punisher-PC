"""Create an isolated, default-off PFB-service candidate; never edit live sources."""
from pathlib import Path
import hashlib,json,difflib,sys
r=Path(__file__).resolve().parents[2];tool=Path(__file__).parent;o=Path(sys.argv[1]).resolve()
assert o.is_relative_to(r/'private/test_evidence');o.mkdir(exist_ok=False)
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
def replace(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
paths={'layout':r/'external/xboxrecomp/src/kernel/xbox_memory_layout.c','scanner':r/'external/xboxrecomp/src/kernel/nv2a_pb_scan.c','hook':r/'src/probe_audio_capture.c','benchmark':r/'src/renderer/frame_benchmark.h'}
layout=paths['layout'].read_text()
layout=replace(layout,'static DWORD WINAPI nv2a_ack_thread(LPVOID param)', '#include "'+(tool/'worker.h').as_posix()+'"\n\nstatic DWORD WINAPI nv2a_ack_thread(LPVOID param)')
layout=replace(layout,'    g_nv2a_ack_stop = 0;','''    const char *service=getenv("PUNISHER_PFB_SERVICE");
    if(service && !strcmp(service,"1")) {
        if(atexit(pfb_service_stop))pfb_service_error();
        pfb_service_start((volatile LONG *)((char *)g_nv2a_memory+0x100410));
    }
    g_nv2a_ack_stop = 0;''')
layout=replace(layout,'void xbox_MemoryLayoutShutdown(void)\n{','void xbox_MemoryLayoutShutdown(void)\n{\n    pfb_service_stop();')
layout+='\nvoid punisher_pfb_service_shutdown(void){pfb_service_stop();}\n'
scanner=paths['scanner'].read_text()
scanner='#include <windows.h>\nextern void punisher_pfb_service_scope(int);\n'+scanner
scanner=replace(scanner,'    pb_consume(mem, put, &words);             /* the method PUT stalled inside */','''    static int service_mode=-1;
    if(service_mode<0){const char *v=getenv("PUNISHER_PFB_SERVICE");service_mode=v&&!strcmp(v,"1");}
    if(service_mode && get_reg)punisher_pfb_service_scope(1);
    pb_consume(mem, put, &words);             /* the method PUT stalled inside */''')
scanner=replace(scanner,'            *get_reg = s_get;\n            s_pub = s_get;','''            if(service_mode) {
                uint32_t seen=(uint32_t)InterlockedCompareExchange((volatile LONG *)get_reg,(LONG)s_get,(LONG)s_pub);
                if(seen!=s_pub){nv2a_pb_resync(seen);continue;}
            } else *get_reg = s_get;
            s_pub = s_get;''')
anchor='    if (s_exec_enabled) {\n        extern void nv2a_pb_exec_submit(void);\n        nv2a_pb_exec_submit();\n    }\n    if (get_reg) {'
scanner=replace(scanner,anchor,'    if(service_mode && get_reg)punisher_pfb_service_scope(0);\n'+anchor)
scanner=replace(scanner,'''    if (get_reg) {                            /* what the poll thread writes too */
        *get_reg = s_get;
        s_pub = s_get;
    }''','''    if (get_reg) {
        if(service_mode) {
            uint32_t seen=(uint32_t)InterlockedCompareExchange((volatile LONG *)get_reg,(LONG)s_get,(LONG)s_pub);
            if(seen!=s_pub)nv2a_pb_resync(seen);else s_pub=s_get;
        } else {*get_reg=s_get;s_pub=s_get;}
    }''')
hook=replace(paths['hook'].read_text(),'    probe_pfb_request();','    probe_pfb_request();\n    extern void punisher_pfb_service_request(void);\n    punisher_pfb_service_request();')
benchmark='extern "C" void punisher_pfb_service_shutdown(void);\n'+paths['benchmark'].read_text()
benchmark=replace(benchmark,'        ExitProcess(complete?0:97);','        punisher_pfb_service_shutdown();\n        ExitProcess(complete?0:97);')
for name,text in [('layout',layout),('scanner',scanner),('hook',hook),('benchmark',benchmark)]:
    p=paths[name];(o/(name+'.original')).write_bytes(p.read_bytes());(o/(name+'.candidate')).write_text(text)
    (o/(name+'.patch')).write_text(''.join(difflib.unified_diff(p.read_text().splitlines(True),text.splitlines(True),fromfile=str(p),tofile=name+'.candidate')))
manifest={'experiment':'pfb_service','scope':'Default-off event-driven PFB service, owner permission, atomic GET publication; not production integration.','normal_sha256':sha(r/'build/native/RelWithDebInfo/punisher_probe.exe'),'normal_backup':str(r/'private/test_evidence/index_span_native_01/normal'),'sources':{str(p.relative_to(r)).replace('\\','/'):sha(p) for p in paths.values()},'files':{name:str(p.relative_to(r)).replace('\\','/') for name,p in paths.items()},'diagnostic_source_sha256':{str(p.relative_to(r)).replace('\\','/'):sha(p) for p in tool.iterdir() if p.is_file()}}
(o/'manifest.json').write_text(json.dumps(manifest,indent=2));print(o)
