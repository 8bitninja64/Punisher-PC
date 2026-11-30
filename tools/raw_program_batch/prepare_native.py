"""Prepare default-off native experiment with restoring builder and strict receipt gates."""
from pathlib import Path
import sys,subprocess,json,hashlib,difflib
r=Path(__file__).resolve().parents[2];tool=Path(__file__).parent;o=Path(sys.argv[1]).resolve()
assert o.is_relative_to(r/'private/test_evidence');o.mkdir(exist_ok=False)
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
def patch(s,a,b):
 assert s.count(a)==1,a
 return s.replace(a,b)
subprocess.run([sys.executable,str(tool/'prepare_executor.py'),str(o/'executor_generated')],check=True)
subprocess.run([sys.executable,str(tool/'prepare_renderer.py'),str(o/'renderer_generated')],check=True)
renderer=(o/'renderer_generated/renderer.cpp').read_text()
renderer=patch(renderer,'    bool program_batch_broken=std::getenv("PUNISHER_PROGRAM_BATCH_BROKEN")!=nullptr;\n','')
renderer=patch(renderer,'        if(program_batch_broken)state=0;\n','')
executor=(o/'executor_generated/candidate.c').read_text()
executor=patch(executor,'\nvoid probe_set_decode(int value){(void)value;}\n','\n')
executor=patch(executor,'static void raw_snapshot7(', 'static int raw_audit;\nstatic unsigned long long raw_batches,raw_vertices;\nstatic void raw_snapshot7(')
executor=patch(executor,'raw_enabled=v&&!strcmp(v,"1");}', 'raw_enabled=v&&!strcmp(v,"1");v=getenv("PUNISHER_RAW_PROGRAM_AUDIT");raw_audit=v&&!strcmp(v,"1");}')
executor=patch(executor,'    if(!s_program_draw(&surf,&batch,&raw))return 0;', '    if(!s_program_draw(&surf,&batch,&raw))return 0;\n    if(use_raw&&raw_audit){++raw_batches;raw_vertices+=vertices;}')
executor=patch(executor,'void nv2a_pb_exec_report(void)\n{', 'void nv2a_pb_exec_report(void)\n{\n    if(raw_audit)fprintf(stderr,"[RAW PROGRAM] batches=%llu vertices=%llu\\n",raw_batches,raw_vertices);')
files=[('src/renderer/d3d11_renderer.cpp','renderer',renderer),('external/xboxrecomp/src/kernel/nv2a_pb_exec.c','executor',executor),('external/xboxrecomp/src/kernel/nv2a_backend.h','backend_header',(o/'executor_generated/nv2a_backend.h').read_text())]
for name,kind,candidate in files:
 p=r/name;(o/(kind+'.original')).write_bytes(p.read_bytes());(o/(kind+'.candidate')).write_text(candidate)
 (o/(kind+'.patch')).write_text(''.join(difflib.unified_diff(p.read_text().splitlines(True),candidate.splitlines(True),fromfile='a/'+name,tofile='b/'+name)))
manifest=dict(experiment='raw_program_batches',scope='Default-off owned raw programmable vertex snapshots within existing indexed batches; isolated native candidate, no integration.',normal_sha256=sha(r/'build/native/RelWithDebInfo/punisher_probe.exe'),sources={name:sha(r/name) for name,_,_ in files},diagnostic_source_sha256={p.relative_to(r).as_posix():sha(p) for p in tool.rglob('*') if p.is_file() and '__pycache__' not in str(p)})
(o/'manifest.json').write_text(json.dumps(manifest,indent=2))
runner=(r/'scripts/benchmark_checkpoint.py').read_text()
runner=patch(runner,'ROOT = Path(__file__).resolve().parents[1]', 'ROOT = Path('+repr(str(r))+')\nimport sys\nsys.path.insert(0,str(ROOT/"scripts"))')
anchor="    if args.indexed_fixed:\n"
runner=patch(runner,anchor,'''    if not receipt or receipt.get('raw_program_batches') is not True:
        raise ValueError('Explicit raw-program experiment receipt required')
    archived=Path(__file__).parent
    manifest=json.loads((archived/'manifest.json').read_text())
    for name,kind in [('src/renderer/d3d11_renderer.cpp','renderer'),('external/xboxrecomp/src/kernel/nv2a_pb_exec.c','executor'),('external/xboxrecomp/src/kernel/nv2a_backend.h','backend_header')]:
        if receipt.get('experiment_source_sha256',{}).get(name)!=digest(archived/(kind+'.candidate')):
            raise ValueError('Raw experiment source receipt mismatch')
    class ExperimentSources:
        def __truediv__(self,name):
            return archived/'renderer.candidate' if str(name)=='src/renderer/d3d11_renderer.cpp' else ROOT/name
'''+anchor)
runner=patch(runner,'indexed_fixed_capability(receipt,ROOT)', 'indexed_fixed_capability(receipt,ExperimentSources())')
runner=patch(runner,'indexed_program_capability(receipt,ROOT)', 'indexed_program_capability(receipt,ExperimentSources())')
anchor="    if args.active_workload:\n        settings['RECOMP_PAD_LIVE']"
runner=patch(runner,anchor,"    for key in ['PUNISHER_RAW_PROGRAM','PUNISHER_RAW_PROGRAM_AUDIT']:\n        if os.environ.get(key)=='1':settings[key]='1'\n"+anchor)
anchor="    if args.register_span_audit: report['profile']=True"
runner=patch(runner,anchor,anchor+"\n    report['raw_program_batches']=settings.get('PUNISHER_RAW_PROGRAM')=='1'\n    if settings.get('PUNISHER_RAW_PROGRAM_AUDIT')=='1':report['profile']=True")
(o/'runner.py').write_text(runner)
print(o)
