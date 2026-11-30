"""Compare preserved normal to admitted candidate after both same-exe orders pass."""
from pathlib import Path
import hashlib,json,os,subprocess,sys
r=Path(__file__).resolve().parents[2];e=Path(sys.argv[1]).resolve();assert e.is_relative_to(r/'private/test_evidence')
for i in [1,2]:
    p=json.loads((e/f'pair_{i:02d}.json').read_text());assert p['passes'] and not p['scene_review_pending']
sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
normal=r/'build/native/RelWithDebInfo/punisher_probe.exe';a=json.loads((e/'acceptance.json').read_text());assert sha(normal)==a['normal']['punisher_probe.exe']
nr=json.loads(normal.with_suffix('.exe.build.json').read_text());cr=json.loads((e/'native/punisher_probe.exe.build.json').read_text());assert nr['compile_options']==cr['compile_options']
size=sum(p.stat().st_size for p in r.rglob('*') if p.is_file());projected=size+5243404288+104000000+500000000;assert projected<100000000000
name='pfb_service_normal_01';cmd=[sys.executable,str(r/'scripts/benchmark_checkpoint.py'),'--name',name,'--executable',str(normal),'--frames','600','--unpaused','--compact-inputs','--protection-leases','--gp-jit',str(r/'private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll'),'--hrtf-reference','--register-spans','--indexed-fixed','--fixed-index-epochs','--indexed-programs']
(e/'normal_comparison_plan.json').open('x').write(json.dumps({'order':['normal','candidate'],'frames':600,'normal_sha256':sha(normal),'candidate_sha256':sha(e/'native/punisher_probe.exe'),'projected_bytes':projected,'command':cmd,'gate':'Both mean and p95 improve, clean saves/scenes; no profiling or concurrent build.'},indent=2))
env={k:v for k,v in os.environ.items() if not k.startswith(('PUNISHER_','RECOMP_'))}
with (e/(name+'.log')).open('w') as log:subprocess.run(cmd,cwd=r,env=env,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=190)
report=json.loads((r/'private/test_evidence'/name/'report.json').read_text());assert report['exit_code']==0 and report['measurement_complete'] and report['fixture_unchanged'] and not report['fault_lines'] and not report['profile'] and not report['renderdoc_capture']
assert report['executable_sha256']==sha(normal)
helper=r/'private/test_evidence/register_span_native_01/compare_active.py';ns={};exec(compile(helper.read_text().split('exe=evidence/')[0],str(helper),'exec'),ns);ns['archive'](name)
control={'name':name,'metrics':report['metrics'],'scene':report['measurement_scene_capture'],'clean':True,'scene_review_pending':True,'executable_sha256':sha(normal)}
(e/'normal_summary.json').write_text(json.dumps(control,indent=2));print(json.dumps(control),flush=True)
candidate_name='pfb_service_normal_candidate_01'
subprocess.run([sys.executable,str(Path(__file__).with_name('run_native.py')),str(e),'--name',candidate_name,'--frames','600','--enabled'],cwd=r,check=True,timeout=280)
candidate=json.loads((e/(candidate_name+'_summary.json')).read_text())
reduction={key:100*(1-candidate['metrics'][key]/control['metrics'][key]) for key in ['mean_ms','p95_ms']}
result={'control':control,'candidate':candidate,'reduction_percent':reduction,'passes':all(v>0 for v in reduction.values()),'scene_review_pending':True}
(e/'normal_comparison.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2))
