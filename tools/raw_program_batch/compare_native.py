"""Bounded same-executable quiet pair; reject failure before further native work."""
from pathlib import Path
import sys,os,json,subprocess,hashlib
r=Path(__file__).resolve().parents[2];e=Path(sys.argv[1]).resolve();pair=int(sys.argv[2])
assert e.is_relative_to(r/'private/test_evidence') and pair in (1,2)
qualification=json.loads((e/'admission.json').read_text());assert qualification['clean'] and qualification['reviewed_scene'] and qualification['raw_batches']>0
if pair==2:
 previous=json.loads((e/'pair_01.json').read_text())
 assert previous['performance_gate_pass'] and all(not row['scene_review_pending'] for row in previous['rows'])
exe=e/'native/punisher_probe.exe';sha=lambda p:hashlib.sha256(p.read_bytes()).hexdigest()
assert sha(exe)==qualification['executable_sha256']
output=e/f'pair_{pair:02}.json';assert not output.exists()
helper=r/'private/test_evidence/register_span_native_01/compare_active.py';ns={};exec(compile(helper.read_text().split('exe=evidence/')[0],str(helper),'exec'),ns)
rows=[]
for mode in ([0,1] if pair==1 else [1,0]):
 name=f'raw_program_{"candidate" if mode else "control"}_{pair:02}'
 size=sum(p.stat().st_size for p in r.rglob('*') if p.is_file());assert size+5847404288<100000000000,(size,size+5847404288)
 env={k:v for k,v in os.environ.items() if not k.startswith(('PUNISHER_','RECOMP_'))}
 if mode:env['PUNISHER_RAW_PROGRAM']='1'
 command=[sys.executable,str(e/'runner.py'),'--normal-engine','--executable',str(exe),'--name',name,'--frames','600','--unpaused']
 with (e/(name+'.log')).open('x') as log:result=subprocess.run(command,cwd=r,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=210)
 report=json.loads((r/'private/test_evidence'/name/'report.json').read_text());ns['archive'](name)
 assert result.returncode==0 and report['measurement_complete'] and report['fixture_unchanged'] and not report['fault_lines']
 assert report['executable_sha256']==qualification['executable_sha256'] and not report['profile'] and report['raw_program_batches']==bool(mode)
 rows.append(dict(mode=mode,name=name,metrics=report['metrics'],scene_review_pending=True))
 (e/f'pair_{pair:02}_partial.json').write_text(json.dumps(rows,indent=2));print(json.dumps(rows[-1]),flush=True)
a=next(x['metrics'] for x in rows if not x['mode']);b=next(x['metrics'] for x in rows if x['mode'])
passed=b['mean_ms']<a['mean_ms'] and b['p95_ms']<a['p95_ms']
output.write_text(json.dumps(dict(rows=rows,performance_gate_pass=passed,scope='Quiet same-executable bounded checkpoint pair, not sustained combat or simulation acceptance. Scene review remains required.'),indent=2))
print('performance_gate_pass',passed,flush=True)
