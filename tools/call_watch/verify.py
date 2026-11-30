"""Bounded synthetic verification; no title launch or proprietary data."""
from pathlib import Path
import subprocess,json,time,sys
root=Path(__file__).resolve().parents[2]
out=root/sys.argv[1];out.mkdir(parents=True,exist_ok=False)
bin=root/'build/call_watch/RelWithDebInfo';fixture=bin/'call_watch_fixture.exe';watch=bin/'call_watch.exe';reports=[]
for mode in ('normal','timeout','exception','breakpoint','limit'):
 target=subprocess.Popen([str(fixture),mode],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
 observer=None
 try:
  ready=target.stdout.readline();assert ready.startswith('READY '),ready
  result=out/(mode+'.jsonl')
  observer=subprocess.Popen([str(watch),str(target.pid),'1' if mode=='timeout' else '5',str(fixture),'fixture_entry_a','fixture_entry_b','0',str(result)],stdout=subprocess.PIPE,stderr=subprocess.PIPE,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
  deadline=time.monotonic()+8
  while not result.exists() or 'attached' not in result.read_text():
   if observer.poll() is not None:raise AssertionError(observer.communicate())
   if time.monotonic()>deadline:raise TimeoutError('No observer attachment')
   time.sleep(.05)
  if mode!='timeout':target.stdin.write('\n');target.stdin.flush()
  stdout,stderr=observer.communicate(timeout=10);assert observer.returncode==0,(stdout,stderr)
  rows=[json.loads(line) for line in result.read_text().splitlines()];finish=rows[-1];assert not finish['failed']
  entries=[x for x in rows if x['kind']=='entry']
  if mode=='normal':
   assert len(entries)==4,entries
   assert len({x['thread'] for x in entries})==2
   assert [(x['slot'],x['stack'][0]) for x in entries]==[(0,1),(1,1),(0,2),(1,2)]
   assert all(x['stack_ok'] and x['collision_ok'] and x['stack'][1]==0x12345678 and x['collision'][11]==0xcafe0000+x['stack'][0] for x in entries)
  elif mode=='limit':
   assert len(entries)==32 and finish['reason']=='event_limit'
  elif mode=='timeout':
   assert not entries and finish['reason']=='timeout';assert target.poll() is None
   target.stdin.write('\n');target.stdin.flush()
  else:assert not entries and finish['reason']=='target_exit'
  rc=target.wait(timeout=6)
  assert rc==({'exception':0xc0000005,'breakpoint':0x80000003}.get(mode,0)),(mode,rc)
  reports.append(dict(mode=mode,entries=len(entries),target_exit=rc,finish=finish,stderr=stderr))
 finally:
  for child in (observer,target):
   if child is not None and child.poll() is None:child.kill();child.wait(timeout=5)
(out/'report.json').write_text(json.dumps(reports,indent=2));print(json.dumps(reports,indent=2))
