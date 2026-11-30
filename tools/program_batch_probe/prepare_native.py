"""Prepare tested renderer candidate; existing guarded builder restores normal files."""
from pathlib import Path
import difflib,hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2];tool=Path(__file__).parent;out=Path(sys.argv[1]).resolve()
assert out.is_relative_to(root/'private/test_evidence');out.mkdir(exist_ok=False)
subprocess.run([sys.executable,str(tool/'prepare_renderer.py'),str(out/'generated')],check=True)
s=(out/'generated/renderer.cpp').read_text()
def once(a,b):
 global s
 assert s.count(a)==1,a
 s=s.replace(a,b)
once('    bool program_batch_broken=std::getenv("PUNISHER_PROGRAM_BATCH_BROKEN")!=nullptr;\n','')
once('        if(program_batch_broken)state=0;\n','')
once('    void shutdown() {','    void shutdown() {\n        if(program_batch_enabled)std::fprintf(stderr,"[PROGRAM BATCH] appends=%llu flushes=%llu limit=%u\\n",program_batch_appends,program_batch_flushes,program_batch_limit);')
once('resident_report=now;','resident_report=now;\n            if(program_batch_enabled&&std::getenv("PUNISHER_PROGRAM_BATCH_AUDIT"))std::fprintf(stderr,"[PROGRAM BATCH] appends=%llu flushes=%llu limit=%u\\n",program_batch_appends,program_batch_flushes,program_batch_limit);')
assert 'PROGRAM_BATCH_BROKEN' not in s
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
files=[(root/'src/renderer/d3d11_renderer.cpp',s,'renderer'),(root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c',None,'executor')]
for p,candidate,name in files:
 (out/(name+'.original')).write_bytes(p.read_bytes())
 if candidate is None:(out/(name+'.candidate')).write_bytes(p.read_bytes())
 else:
  (out/(name+'.candidate')).write_text(candidate)
  (out/(name+'.patch')).write_text(''.join(difflib.unified_diff(p.read_text().splitlines(True),candidate.splitlines(True),fromfile='a/'+p.relative_to(root).as_posix(),tofile='b/'+p.relative_to(root).as_posix())))
manifest=dict(experiment='indexed_program_batches',scope='Isolated four-record programmable constant batching for mask7; owned constants/inputs and full per-draw renderer validation. Off by default, no normal-play integration.',normal_sha256=sha(root/'build/native/RelWithDebInfo/punisher_probe.exe'),sources={p.relative_to(root).as_posix():sha(p) for p,_,_ in files},diagnostic_source_sha256={p.relative_to(root).as_posix():sha(p) for p in tool.rglob('*') if p.is_file()})
(out/'manifest.json').write_text(json.dumps(manifest,indent=2))
runner=(root/'scripts/benchmark_checkpoint.py').read_text();a='ROOT = Path(__file__).resolve().parents[1]';assert runner.count(a)==1
runner=runner.replace(a,'ROOT = Path('+repr(str(root))+')\nimport sys\nsys.path.insert(0,str(ROOT/"scripts"))')
# The diagnostic renderer is archived beside this runner, while normal source
# is already restored. Retain the ordinary receipt verifier against that exact
# compiled candidate and unchanged current shader/patch files.
a='        if not indexed_fixed_capability(receipt,ROOT):';assert runner.count(a)==1
runner=runner.replace(a,'''        class ExperimentSources:
            def __truediv__(self,name):
                return Path(__file__).parent/'renderer.candidate' if str(name)=='src/renderer/d3d11_renderer.cpp' else ROOT/name
        if not receipt or receipt.get('indexed_program_batches') is not True:
            raise ValueError('This runner requires the explicit indexed-program experiment receipt')
        if not indexed_fixed_capability(receipt,ExperimentSources()):''')
a="    if args.active_workload:\n        settings['RECOMP_PAD_LIVE']";assert runner.count(a)==1
runner=runner.replace(a,"    for key in ['PUNISHER_PROGRAM_BATCH','PUNISHER_PROGRAM_BATCH_AUDIT']:\n        if os.environ.get(key)=='1':settings[key]='1'\n"+a)
a="    if args.register_span_audit: report['profile']=True";assert runner.count(a)==1
runner=runner.replace(a,a+"\n    report['indexed_program_batches']=settings.get('PUNISHER_PROGRAM_BATCH')=='1'\n    if settings.get('PUNISHER_PROGRAM_BATCH_AUDIT')=='1':report['profile']=True")
(out/'runner.py').write_text(runner)
print(out)
