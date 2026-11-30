"""Generate an isolated native cache candidate; never apply source edits here."""
from pathlib import Path
import difflib,hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=False)
tool=Path(__file__).parent
subprocess.run([sys.executable,str(tool/'prepare.py'),str(out/'generated')],check=True)
renderer=root/'src/renderer/d3d11_renderer.cpp';sdk=root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c'
r=(out/'generated/renderer.cpp').read_text()
for name in ['observe.inc','observe_checks.inc','cache_checks.inc']:r=r.replace((tool/name).read_text(),'')
r='static void probe_decoded_report();\n'+r
anchor='void flip_callback(){RendererLock lock;';assert r.count(anchor)==1
r=r.replace(anchor,anchor+'if(++probe_observation_frame%60==0)probe_decoded_report();')
s=sdk.read_text();start=s.index('static int try_program_backend(void) {');end=s.index('\nstatic void raster_batch_program',start);f=s[start:end]
anchor='    memset(cache_slot,0xFF,sizeof cache_slot);';assert f.count(anchor)==1
begin='''    extern void *probe_decoded_begin(unsigned,unsigned,unsigned,unsigned,const uint32_t[16][4],unsigned,const uint32_t*,float*,uint32_t*,uint32_t*,int*);
    extern void probe_decoded_finish(void*,const float*,const uint32_t*,unsigned);
    uint32_t cache_attrs[16][4];int cache_skip=0;
    for(unsigned a=0;a<16;++a){cache_attrs[a][0]=s_gpu.attr[a].offset;cache_attrs[a][1]=s_gpu.attr[a].stride;cache_attrs[a][2]=s_gpu.attr[a].type;cache_attrs[a][3]=s_gpu.attr[a].size;}
    void *cache_pending=probe_decoded_begin(s_gpu.prim,used_inputs,compact,s_gpu.inline_active,cache_attrs,n,s_gpu.idx,(float*)inputs,stream,&vertices,&cache_skip);
    if(!cache_skip){
'''
f=f.replace(anchor,begin+anchor)
anchor='    for(uint32_t i=0;i+2<n;i+=(s_gpu.prim==NV_PRIM_TRIANGLES?3:1)) {';assert f.count(anchor)==1
f=f.replace(anchor,'    }\n    probe_decoded_finish(cache_pending,(const float*)inputs,stream,vertices);\n'+anchor)
s=s[:start]+f+s[end:]
for source,candidate,name in [(renderer,r,'renderer'),(sdk,s,'executor')]:
 original=source.read_text();(out/(name+'.patch')).write_text(''.join(difflib.unified_diff(original.splitlines(True),candidate.splitlines(True),fromfile='a/'+source.relative_to(root).as_posix(),tofile='b/'+source.relative_to(root).as_posix())))
 (out/(name+'.original')).write_bytes(source.read_bytes());(out/(name+'.candidate')).write_text(candidate)
(out/'manifest.json').write_text(json.dumps({'experiment':'decoded_cache','scope':'Experimental exact decoded-input cache; default off; verify mode compares fresh outputs; no normal-play integration.', 'sources':{p.relative_to(root).as_posix():hashlib.sha256(p.read_bytes()).hexdigest() for p in [renderer,sdk]},'diagnostic_source_sha256':{p.relative_to(root).as_posix():hashlib.sha256(p.read_bytes()).hexdigest() for p in tool.glob('*') if p.is_file()}},indent=2))
