"""Prepare the tested fixed-only candidate, retaining normal runtime artifacts."""
from pathlib import Path
import difflib, hashlib, json, subprocess, sys
root=Path(__file__).resolve().parents[2];tool=Path(__file__).parent
out=Path(sys.argv[1]).resolve();assert out.is_relative_to(root/'private/test_evidence')
out.mkdir(exist_ok=False)
subprocess.run([sys.executable,str(tool/'prepare.py'),str(out/'generated')],check=True)
def once(s,a,b):
 assert s.count(a)==1,a
 return s.replace(a,b)
s=(out/'generated/nv2a_pb_exec.c').read_text()
s=once(s,'static int fixed_epoch_mode;\nstatic unsigned fixed_epoch_wraps;','static int fixed_epoch_mode=-1;')
s=once(s,'static int try_fixed_backend(void) {','''static int try_fixed_backend(void) {
    if(fixed_epoch_mode<0){const char *option=getenv("PUNISHER_FIXED_INDEX_EPOCH");fixed_epoch_mode=option&&option[0]=='1';
        fprintf(stderr,"[FIXED INDEX EPOCH] enabled=%d\\n",fixed_epoch_mode);}''')
s=once(s,'        if(fixed_epoch_mode==2)epoch=UINT32_MAX; /* Fixture-only forced wrap. */\n','')
s=once(s,'epoch=1;++fixed_epoch_wraps;','epoch=1;')
assert 'fixed_epoch_wraps' not in s and 'Fixture-only' not in s
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
sources=[(root/'src/renderer/d3d11_renderer.cpp',None,'renderer'),(root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c',s,'executor')]
for p,candidate,name in sources:
 (out/(name+'.original')).write_bytes(p.read_bytes())
 if candidate is None:(out/(name+'.candidate')).write_bytes(p.read_bytes())
 else:(out/(name+'.candidate')).write_text(candidate)
 if candidate is not None:(out/(name+'.patch')).write_text(''.join(difflib.unified_diff(p.read_text().splitlines(True),candidate.splitlines(True),fromfile='a/'+p.relative_to(root).as_posix(),tofile='b/'+p.relative_to(root).as_posix())))
manifest=dict(experiment='fixed_index_epoch',scope='Isolated fixed-only index generation tags; original hash/collision/input/state/completion semantics. Off by default. No normal-play integration.',normal_sha256=sha(root/'build/native/RelWithDebInfo/punisher_probe.exe'),sources={p.relative_to(root).as_posix():sha(p) for p,_,_ in sources},diagnostic_source_sha256={p.relative_to(root).as_posix():sha(p) for p in tool.iterdir() if p.is_file()})
(out/'manifest.json').write_text(json.dumps(manifest,indent=2))
runner=(root/'scripts/benchmark_checkpoint.py').read_text()
runner=once(runner,'ROOT = Path(__file__).resolve().parents[1]','ROOT = Path('+repr(str(root))+')\nimport sys\nsys.path.insert(0,str(ROOT/"scripts"))')
runner=once(runner,"    if args.active_workload:\n        settings['RECOMP_PAD_LIVE']",'''    for key in ['PUNISHER_FIXED_INDEX_EPOCH','PUNISHER_FIXED_STATE_CACHE_TEST']:
        if key in os.environ:settings[key]=os.environ[key]
    if args.active_workload:
        settings['RECOMP_PAD_LIVE']''')
(out/'runner.py').write_text(runner)
print(out)
