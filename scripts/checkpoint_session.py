"""Bounded diagnostic session using existing runtime controller/capture hooks.
No automatic gameplay acceptance: review the retained frames and fired-input log.
"""
import argparse,json,os,shutil,subprocess,time
from pathlib import Path
from benchmark_checkpoint import ROOT,FIXTURE,inventory,digest
from capture_trigger import release_trigger

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--name',required=True)
p.add_argument('--reference-manifest',type=Path,required=True)
p.add_argument('--renderdoc',type=Path,help='Optional diagnostic DLL; capture only when renderdoc.trigger is created')
def session_seconds(value):
 seconds=int(value)
 if not 120<=seconds<=1800:
  raise argparse.ArgumentTypeError('Session duration must be 120-1800 seconds')
 return seconds

p.add_argument('--seconds',type=session_seconds,default=240,
               help='Explicit process ceiling, 120-1800 seconds (default: 240)')
p.add_argument('--capture-interval',type=int,choices=range(4,61),default=4,
               metavar='SECONDS',help='Automatic frame request interval, 4-60 seconds')
p.add_argument('--capture-limit',type=int,choices=range(1,181),default=60,
               metavar='COUNT',help='Maximum frame request cycles, 1-180 (default: 60)')
a=p.parse_args()
if not a.name.replace('_','').isalnum():raise ValueError('Invalid name')
r=json.loads(a.reference_manifest.read_text());exe=Path(r['executable_path'])
if digest(exe)!=r['executable_sha256']:raise ValueError('Native executable changed')
expected=json.loads(FIXTURE.with_suffix('.json').read_text())
if inventory(FIXTURE)!=expected:raise ValueError('Fixture changed')
out=ROOT/'private/test_evidence'/a.name;out.mkdir(exist_ok=False)
shutil.copytree(FIXTURE,out/'saves')
old=a.reference_manifest.resolve().parent
settings={k:v.replace(str(old),str(out)) for k,v in r['environment'].items()}
settings['RECOMP_WATCHDOG_SECS']=str(a.seconds)
settings['RECOMP_PAD_SCRIPT']=settings['RECOMP_PAD_SCRIPT'].split(',92000:')[0]
settings['RECOMP_PAD_LIVE']=str(out/'input.txt');(out/'input.txt').touch()
settings['PUNISHER_BENCH_FRAMES']='30'
settings['RECOMP_FB_DUMP_FLIPS']=str(out/'capture.trigger')
if a.renderdoc:
 settings.update(PUNISHER_RENDERDOC_DLL=str(a.renderdoc.resolve(strict=True)),PUNISHER_RENDERDOC_OUTPUT=str(out/'frame'),PUNISHER_RENDERDOC_TRIGGER=str(out/'renderdoc.trigger'))
env={k:v for k,v in os.environ.items() if not k.startswith(('RECOMP_','PUNISHER_'))};env.update(settings)
report=dict(executable_sha256=digest(exe),reference_manifest=str(a.reference_manifest),settings=settings,limit_seconds=a.seconds,scope='Bounded functional session, not performance acceptance')
report.update(capture_interval_seconds=a.capture_interval,capture_cycle_limit=a.capture_limit)
if a.renderdoc:report['renderdoc_dll_sha256']=digest(a.renderdoc)
(out/'manifest.json').write_text(json.dumps(report,indent=2)+'\n')
start=time.monotonic();last_capture=0;pending=None;count=0;release_started=None
with (out/'run.log').open('w') as log:
 child=subprocess.Popen([str(exe)],cwd=ROOT,env=env,stdout=log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
 try:
  report['process_id']=child.pid
  (out/'manifest.json').write_text(json.dumps(report,indent=2)+'\n')
  while child.poll() is None and time.monotonic()-start<a.seconds+5:
   elapsed=time.monotonic()-start
   if pending is None and elapsed>=80 and elapsed-last_capture>=a.capture_interval and count<a.capture_limit:
    pending=time.time_ns();(out/'capture.trigger').touch();last_capture=elapsed
   if pending is not None:
    fresh=[x for x in out.glob('scene*.bmp') if x.stat().st_mtime_ns>=pending and x.stat().st_size==921654]
    if fresh:
     if release_trigger(out/'capture.trigger'):
      pending=None;count+=1;release_started=None
     elif release_started is None:release_started=time.monotonic()
     elif time.monotonic()-release_started>=2:raise TimeoutError('Capture trigger remained locked for two seconds')
   if (out/'finish.trigger').exists():(out/'measure.trigger').touch(exist_ok=True)
   time.sleep(.05)
 except Exception as error:
  report['orchestration_error']=f'{type(error).__name__}: {error}'
 finally:
  if child.poll() is None:
   child.kill()
   report['forced_stop_reason']='orchestration_error' if report.get('orchestration_error') else 'outer_timeout'
   report['outer_timeout']=not bool(report.get('orchestration_error'))
  report['exit_code']=child.wait()
report['elapsed_seconds']=time.monotonic()-start;report['fixture_unchanged']=inventory(FIXTURE)==expected
report['frames']={x.name:digest(x) for x in out.glob('scene*.bmp')}
(out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps({k:v for k,v in report.items() if k not in ('settings','frames')},indent=2))

# Session completion is distinct from gameplay acceptance, which remains manual.
text=(out/'run.log').read_text(errors='replace')
report['renderdoc_captures']={x.name:digest(x) for x in out.glob('frame*.rdc')}
report['renderdoc_requested']=(out/'renderdoc.trigger').exists()
report['renderdoc_complete']=(len(report['renderdoc_captures'])==1 and '[RENDERDOC] complete=1 captures=1' in text)
if report['exit_code']:
 from play_native import preserve_failed_build
 report['failed_build']=preserve_failed_build(exe,report['executable_sha256'],r.get('build_receipt',{}).get('pdb_sha256'),out/'failed_build')
report['controlled_exit']='[BENCH] completed 30 flip intervals; controlled exit' in text
report['fault_lines']=[line for line in text.splitlines() if any(mark in line for mark in ('[CRASH]', '[FAULT]', 'unresolved indirect call', 'Unhandled exception'))]
(out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
raise SystemExit(0 if report['exit_code']==0 and report['fixture_unchanged'] and report['controlled_exit'] and not report.get('orchestration_error') and not report['fault_lines'] and (not report['renderdoc_requested'] or report['renderdoc_complete']) else 1)
