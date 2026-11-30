"""One ordered quiet native pair; retained evidence, no production integration."""
from pathlib import Path
import argparse,hashlib,json,os,subprocess,sys
root=Path(__file__).resolve().parents[2]
ap=argparse.ArgumentParser();ap.add_argument('evidence',type=Path);ap.add_argument('--pair',type=int,choices=(1,2),required=True);a=ap.parse_args()
out=a.evidence.resolve();assert out.is_relative_to(root/'private/test_evidence')
exe=out/'native/punisher_probe.exe';sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
receipt=json.loads(exe.with_suffix('.exe.build.json').read_text());assert receipt['sha256']==sha(exe) and receipt['indexed_program_batches'] is True
if a.pair==2:assert json.loads((out/'pair_01.json').read_text())['passes'], 'Forward pair failed; do not repeat the rejected candidate'
plan=dict(pair=a.pair,executable_sha256=sha(exe),frames=600,order=['control','candidate'] if a.pair==1 else ['candidate','control'],gate='Both mean and p95 must improve in both orders; single quiet checkpoint, not sustained gameplay',no_concurrent_gpu_tests_or_builds=True)
(out/f'pair_{a.pair:02d}_plan.json').open('x').write(json.dumps(plan,indent=2))
helper=root/'private/test_evidence/register_span_native_01/compare_active.py';ns={};exec(compile(helper.read_text().split('exe=evidence/')[0],str(helper),'exec'),ns)
results={}
for mode in plan['order']:
    size=sum(p.stat().st_size for p in root.rglob('*') if p.is_file());projected=size+5243404288+104000000+500000000;assert projected<100000000000
    name=f'program_batch_{mode}_{a.pair:02d}'
    cmd=[sys.executable,str(out/'runner.py'),'--name',name,'--executable',str(exe),'--frames','600','--unpaused','--compact-inputs','--protection-leases','--gp-jit',str(root/'private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll'),'--hrtf-reference','--register-spans','--indexed-fixed','--fixed-index-epochs']
    env={k:v for k,v in os.environ.items() if not k.startswith(('PUNISHER_','RECOMP_'))}
    if mode=='candidate':env['PUNISHER_PROGRAM_BATCH']='1'
    (out/f'{name}_command.json').write_text(json.dumps(dict(command=cmd,projected_bytes=projected),indent=2))
    with (out/f'{name}.log').open('w') as log:r=subprocess.run(cmd,cwd=root,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=190)
    p=root/'private/test_evidence'/name;d=json.loads((p/'report.json').read_text())
    assert r.returncode==0 and d['exit_code']==0 and d['measurement_complete'] and d['fixture_unchanged'] and not d['fault_lines']
    assert d['executable_sha256']==plan['executable_sha256'] and not d['profile'] and not d['renderdoc_capture'] and d['indexed_program_batches']==(mode=='candidate')
    ns['archive'](name)
    results[mode]=dict(name=name,metrics=d['metrics'],scene=d['measurement_scene_capture'])
    (out/f'pair_{a.pair:02d}_partial.json').write_text(json.dumps(results,indent=2));print(mode,d['metrics'],flush=True)
reduction={k:100*(1-results['candidate']['metrics'][k]/results['control']['metrics'][k]) for k in ['mean_ms','p95_ms']}
result=dict(results=results,reduction_percent=reduction,passes=all(v>0 for v in reduction.values()),scene_review_pending=True)
(out/f'pair_{a.pair:02d}.json').write_text(json.dumps(result,indent=2));print(json.dumps(result,indent=2),flush=True)
