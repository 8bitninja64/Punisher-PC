"""Generate explicit native diagnostic diffs without applying them."""
from pathlib import Path
import difflib,hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=False)
subprocess.run([sys.executable,str(Path(__file__).with_name('prepare.py')),str(out/'generated')],check=True)
renderer=root/'src/renderer/d3d11_renderer.cpp';sdk=root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c'
r=(out/'generated/renderer.cpp').read_text()
r=r.replace(Path(__file__).with_name('observe_checks.inc').read_text(),'')
for name in ['cache.inc','cache_checks.inc']:r=r.replace(Path(__file__).with_name(name).read_text(),'')
anchor='void flip_callback(){RendererLock lock;';assert r.count(anchor)==1
r=r.replace(anchor,anchor+'++probe_observation_frame;')
s=sdk.read_text();anchor='    if(!s_program_draw(&surf,&batch,&raw))return 0;';assert s.count(anchor)==1
hook='''
    { extern void probe_input_observe(unsigned,unsigned,unsigned,unsigned,const uint32_t[16][4],unsigned,const uint32_t*);
      uint32_t attributes_observe[16][4];
      for(unsigned a=0;a<16;++a){attributes_observe[a][0]=s_gpu.attr[a].offset;attributes_observe[a][1]=s_gpu.attr[a].stride;attributes_observe[a][2]=s_gpu.attr[a].type;attributes_observe[a][3]=s_gpu.attr[a].size;}
      probe_input_observe(s_gpu.prim,used_inputs,compact,s_gpu.inline_active,attributes_observe,n,s_gpu.idx);
    }
'''
for source,candidate,name in [(renderer,r,'renderer'),(sdk,s.replace(anchor,anchor+hook),'executor')]:
    original=source.read_text();(out/(name+'.patch')).write_text(''.join(difflib.unified_diff(original.splitlines(True),candidate.splitlines(True),fromfile='a/'+source.relative_to(root).as_posix(),tofile='b/'+source.relative_to(root).as_posix())))
    (out/(name+'.original')).write_bytes(source.read_bytes());(out/(name+'.candidate')).write_text(candidate)
(out/'manifest.json').write_text(json.dumps({'scope':'Diagnostic only; 32 flip intervals after benchmark trigger; accepted resident draws still fully decoded/rendered; no performance comparison.', 'sources':{str(p.relative_to(root)):hashlib.sha256(p.read_bytes()).hexdigest() for p in [renderer,sdk]},'diagnostic_source_sha256':{str(p.relative_to(root)):hashlib.sha256(p.read_bytes()).hexdigest() for p in Path(__file__).parent.glob('*') if p.is_file()}},indent=2))
