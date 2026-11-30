"""Bounded same-executable comparison; preserves full windows and archives fixtures."""
from pathlib import Path
import hashlib,json,os,re,subprocess,sys
root=Path(__file__).resolve().parents[2];base=root/'private/test_evidence/decoded_cache_build_01'
reverse='--reverse' in sys.argv;suffix='02' if reverse else '01'
exe=base/'native/punisher_probe.exe';sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
expected='e581ec948e7e84be2dd18400c5c4b9c3b381141702383bce95aa1df353982e96';assert sha(exe)==expected
assert json.loads((root/'private/test_evidence/decoded_cache_verify_01/verification.json').read_text())['last_reported_counters']['verified']>1000
if reverse:assert json.loads((base/'pair_01.json').read_text())['passes']
gate=base/('gate_'+suffix+'.json');assert not gate.exists();gate.write_text(json.dumps({'acceptance':'Both mean and p95 lower in forward and reverse quiet pairs; exact-output verification precedes timing; full windows retained. No sustained/combat/60FPS acceptance.','frames':600,'native':expected},indent=2))
helpers=(root/'private/test_evidence/register_span_native_01/compare_active.py').read_text().split('exe=evidence/')[0]
namespace={};exec(compile(helpers,'archive_helpers','exec'),namespace)
parts=sum(r['bytes'] for r in json.loads((root/'private/analysis/storage_vertex_observation_live_01/verified.json').read_text()))
fixture=sum(p.stat().st_size for p in (root/'private/benchmarks/section2_fixture').rglob('*') if p.is_file());results=[]
for mode in (['candidate','control'] if reverse else ['control','candidate']):
 size=sum(p.stat().st_size for p in root.rglob('*') if p.is_file());assert size+parts+fixture+30000000<100000000000
 name='decoded_cache_'+mode+'_'+suffix;env=os.environ.copy();env.pop('PUNISHER_CACHE_TEST_MODE',None)
 if mode=='candidate':env['PUNISHER_CACHE_TEST_MODE']='1'
 command=[sys.executable,str(base/'runner.py'),'--name',name,'--executable',str(exe),'--frames','600','--unpaused','--compact-inputs','--protection-leases','--register-spans','--gp-jit','private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll','--hrtf-reference']
 with (base/(name+'.log')).open('w') as log:result=subprocess.run(command,cwd=root,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=190)
 out=root/'private/test_evidence'/name;r=json.loads((out/'report.json').read_text())
 assert result.returncode==0 and r['exit_code']==0 and r['measurement_complete'] and r['fixture_unchanged'] and not r['fault_lines'] and r['executable_sha256']==expected
 log=(out/'run.log').read_text(errors='replace');assert ('[DECODED CACHE] mode=1' in log)==(mode=='candidate')
 namespace['archive'](name)
 results.append(dict(mode=mode,name=name,metrics=r['metrics'],scene=r['measurement_scene_capture']));print(mode,json.dumps(r['metrics']),flush=True)
 (base/('partial_'+suffix+'.json')).write_text(json.dumps(results,indent=2))
by_mode={r['mode']:r['metrics'] for r in results};print(json.dumps(by_mode),flush=True)
# Retain metric names as emitted by the authoritative harness.
control,candidate=by_mode['control'],by_mode['candidate']
passes=candidate['mean_ms']<control['mean_ms'] and candidate['p95_ms']<control['p95_ms']
(base/('pair_'+suffix+'.json')).write_text(json.dumps(dict(results=results,passes=passes),indent=2));print('passes',passes,flush=True)
