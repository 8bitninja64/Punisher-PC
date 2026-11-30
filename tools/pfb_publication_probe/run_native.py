"""Run one bounded trial; keep scenes for review and verify before archival."""
from pathlib import Path
import argparse,hashlib,json,os,re,subprocess,sys
r=Path(__file__).resolve().parents[2]
p=argparse.ArgumentParser();p.add_argument('evidence',type=Path);p.add_argument('--name',required=True);p.add_argument('--frames',type=int,choices=[120,600],required=True);p.add_argument('--enabled',action='store_true');p.add_argument('--audit',action='store_true');a=p.parse_args()
o=a.evidence.resolve();assert o.is_relative_to(r/'private/test_evidence')
assert a.name.startswith('pfb_service_') and Path(a.name).name==a.name
assert not a.audit or (a.enabled and a.frames==120)
exe=o/'native/punisher_probe.exe'
sha=lambda path:hashlib.sha256(path.read_bytes()).hexdigest()
receipt=json.loads(exe.with_suffix('.exe.build.json').read_text());assert receipt['sha256']==sha(exe) and receipt['pfb_service'] is True
if a.frames==600:
    prior=o/'pair_01.json'
    if prior.exists():assert json.loads(prior.read_text())['passes'],'First pair failed; do not repeat unchanged candidate'
    admission=json.loads((o/'admission.json').read_text())
    assert admission['clean'] and not admission['scene_review_pending'] and admission['executable_sha256']==sha(exe)
size=sum(path.stat().st_size for path in r.rglob('*') if path.is_file())
projected=size+5243404288+104000000+500000000;assert projected<100000000000,projected
cmd=[sys.executable,str(o/'runner.py'),'--name',a.name,'--executable',str(exe),'--frames',str(a.frames),'--unpaused','--compact-inputs','--protection-leases','--gp-jit',str(r/'private/test_evidence/gp_jit_dll_01/punisher_gp_jit.dll'),'--hrtf-reference','--register-spans','--indexed-fixed','--fixed-index-epochs','--indexed-programs']
env={k:v for k,v in os.environ.items() if not k.startswith(('PUNISHER_','RECOMP_'))}
if a.enabled:env['PUNISHER_PFB_SERVICE']='1'
if a.audit:env['PUNISHER_PFB_SERVICE_AUDIT']='1'
(o/(a.name+'_command.json')).open('x').write(json.dumps(dict(command=cmd,projected_bytes=projected,enabled=a.enabled,audit=a.audit,exe_sha256=sha(exe)),indent=2))
with (o/(a.name+'.log')).open('w') as log:result=subprocess.run(cmd,cwd=r,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=190)
out=r/'private/test_evidence'/a.name;report=json.loads((out/'report.json').read_text())
assert result.returncode==0 and report['exit_code']==0 and report['measurement_complete'] and report['fixture_unchanged'] and not report['fault_lines']
assert report['executable_sha256']==sha(exe) and report['pfb_service']==a.enabled and report['profile']==a.audit and not report['renderdoc_capture']
matches=re.findall(r'\[PFB SERVICE\] wakes=(\d+) clears=(\d+) expired=(\d+)',(out/'run.log').read_text(errors='replace'))
service=None
if a.enabled:
    assert len(matches)==1,'Missing joined-worker report; do not qualify admission'
    service=dict(zip(['wakes','clears','expired'],map(int,matches[0])))
    assert service['clears']>0 and service['clears']+service['expired']<=service['wakes']
else:assert not matches,'Disabled run unexpectedly started the service'
helper=r/'private/test_evidence/register_span_native_01/compare_active.py';ns={};exec(compile(helper.read_text().split('exe=evidence/')[0],str(helper),'exec'),ns);ns['archive'](a.name)
summary=dict(name=a.name,clean=True,scene_review_pending=True,executable_sha256=sha(exe),metrics=report['metrics'],scene=report['measurement_scene_capture'],service=service)
(o/(a.name+'_summary.json')).write_text(json.dumps(summary,indent=2));print(json.dumps(summary,indent=2),flush=True)
