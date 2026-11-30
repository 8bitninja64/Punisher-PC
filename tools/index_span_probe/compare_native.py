"""One ordered quiet native pair, using an explicitly qualified isolated build."""
from pathlib import Path
import hashlib,json,os,subprocess,sys,argparse
r=Path(__file__).resolve().parents[2];ap=argparse.ArgumentParser();ap.add_argument('evidence',type=Path);ap.add_argument('--pair',type=int,choices=[1,2],required=True);args=ap.parse_args();o=args.evidence.resolve();assert o.is_relative_to(r/'private/test_evidence')
exe=o/'native/punisher_probe.exe'
def sha(p):
 with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
receipt=json.loads(exe.with_suffix('.exe.build.json').read_text());assert receipt['sha256']==sha(exe) and receipt['index_packet_spans'] is True
admission=json.loads((o/'admission.json').read_text());assert admission['clean'] and not admission['scene_review_pending'] and admission['executable_sha256']==sha(exe)
if args.pair==2:assert json.loads((o/'pair_01.json').read_text())['passes'],'First pair failed; do not repeat unchanged candidate'
plan=dict(pair=args.pair,executable_sha256=sha(exe),frames=600,order=['control','candidate'] if args.pair==1 else ['candidate','control'],gate='Both mean and p95 must improve in both orders; clean unchanged fixture and reviewed live scenes. No fixed FPS or sustained claim.',no_concurrent_gpu_or_build=True)
(o/f'pair_{args.pair:02d}_plan.json').open('x').write(json.dumps(plan,indent=2))
helper=r/'private/test_evidence/register_span_native_01/compare_active.py';ns={};exec(compile(helper.read_text().split('exe=evidence/')[0],str(helper),'exec'),ns)
results={}
for mode in plan['order']:
 size=sum(p.stat().st_size for p in r.rglob('*') if p.is_file());projected=size+5243404288+104000000+500000000;assert projected<100000000000
 name=f'index_span_{mode}_{args.pair:02d}'
 cmd=[sys.executable,str(o/'runner.py'),'--name',name,'--executable',str(exe),'--frames','600','--unpaused','--compact-inputs','--protection-leases','--gp-jit',str(r/'private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll'),'--hrtf-reference','--register-spans','--indexed-fixed','--fixed-index-epochs','--indexed-programs']
 env={k:v for k,v in os.environ.items() if not k.startswith(('PUNISHER_','RECOMP_'))}
 if mode=='candidate':env['PUNISHER_INDEX_SPANS']='1'
 (o/f'{name}_command.json').write_text(json.dumps(dict(command=cmd,projected_bytes=projected),indent=2))
 with (o/f'{name}.log').open('w') as log:result=subprocess.run(cmd,cwd=r,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=190)
 p=r/'private/test_evidence'/name;d=json.loads((p/'report.json').read_text());assert result.returncode==0 and d['exit_code']==0 and d['measurement_complete'] and d['fixture_unchanged'] and not d['fault_lines']
 assert d['executable_sha256']==sha(exe) and not d['profile'] and not d['renderdoc_capture'] and d['index_packet_spans']==(mode=='candidate')
 ns['archive'](name);results[mode]=dict(name=name,metrics=d['metrics'],scene=d['measurement_scene_capture']);(o/f'pair_{args.pair:02d}_partial.json').write_text(json.dumps(results,indent=2));print(mode,d['metrics'],flush=True)
reduction={k:100*(1-results['candidate']['metrics'][k]/results['control']['metrics'][k]) for k in ['mean_ms','p95_ms']}
d=dict(results=results,reduction_percent=reduction,passes=all(x>0 for x in reduction.values()),scene_review_pending=True);(o/f'pair_{args.pair:02d}.json').write_text(json.dumps(d,indent=2));print(json.dumps(d,indent=2),flush=True)
