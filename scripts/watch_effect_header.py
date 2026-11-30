"""One bounded write diagnosis using a retained benchmark's exact executable.

The private spec pins executable/symbol hashes and independently reviewed data
addresses. No guest code is patched. This diagnostic never reports game FPS.
"""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import time

from benchmark_checkpoint import ROOT,FIXTURE,digest,inventory
from play_native import preserve_failed_build


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--manifest',type=Path,required=True)
    ap.add_argument('--spec',type=Path,required=True)
    ap.add_argument('--name',required=True)
    ap.add_argument('--seconds',type=int,default=150,choices=range(1,181),metavar='1..180')
    args=ap.parse_args()
    if not args.name.replace('_','').isalnum():raise ValueError('Invalid output name')
    source=json.loads(args.manifest.read_text());spec=json.loads(args.spec.read_text())
    exe=Path(source['executable_path']);pdb=exe.with_suffix('.pdb')
    if digest(exe)!=spec['executable_sha256'] or digest(pdb)!=spec['pdb_sha256']:
        raise ValueError('Watch addresses are only verified for the pinned build')
    if inventory(FIXTURE)!=source['fixture']:raise ValueError('Fixture changed')
    tool=ROOT/'build/write_watch/RelWithDebInfo/write_watch.exe'
    out=ROOT/'private/test_evidence'/args.name;out.mkdir(exist_ok=False)
    shutil.copytree(FIXTURE,out/'saves')
    settings=source['environment'].copy()
    settings['RECOMP_WATCHDOG_SECS']=str(args.seconds+10)
    for key,name in {
        'PUNISHER_SAVE_DIR':'saves','PUNISHER_BENCH_CSV':'unused_frames.csv',
        'PUNISHER_BENCH_TRIGGER':'unused_measure.trigger','PUNISHER_CRASH_DUMP':'crash.dmp',
        'RECOMP_FB_DUMP':'scene','RECOMP_FB_DUMP_FLIPS':'unused_capture.trigger',
    }.items():settings[key]=str(out/name)
    env={k:v for k,v in os.environ.items() if not k.startswith(('RECOMP_','PUNISHER_'))};env.update(settings)
    report=dict(source_manifest=str(args.manifest.resolve()),source_manifest_sha256=digest(args.manifest),
                spec=spec,tool_sha256=digest(tool),environment=settings,measurement='debugger diagnostic; no performance acceptance')
    (out/'manifest.json').write_text(json.dumps(report,indent=2)+'\n')
    started=time.monotonic();process=None;watcher=None
    with (out/'run.log').open('w') as game_log,(out/'watch.log').open('w') as watch_log:
        try:
            process=subprocess.Popen([str(exe)],cwd=ROOT,env=env,stdout=game_log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
            command=[str(tool),str(process.pid)]+[str(spec[k]) for k in ('pointer_slot','guest_base','renderer_rva','private_offset','expected_word')]+[str(args.seconds),str(out/'write_watch.dmp')]
            watcher=subprocess.Popen(command,cwd=ROOT,stdout=watch_log,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
            report.update(target_pid=process.pid,watcher_pid=watcher.pid,watch_command=command)
            (out/'launch.json').write_text(json.dumps(report,indent=2)+'\n')
            while watcher.poll() is None and process.poll() is None and time.monotonic()-started<args.seconds+5:time.sleep(.1)
            if watcher.poll() is None:watcher.wait(timeout=20) # bounded watcher detaches itself
            report['watch_exit']=watcher.returncode
            report['target_stopped_after_watch']=process.poll() is None
            if process.poll() is None:process.terminate()
            report['target_exit']=process.wait(timeout=20)
        finally:
            # Only our two children; give the debugger its own bounded cleanup
            # before stopping the target. Never leave an experiment running.
            if watcher is not None and watcher.poll() is None:watcher.wait(timeout=args.seconds+25)
            if process is not None and process.poll() is None:process.terminate();process.wait(timeout=20)
    report['elapsed_seconds']=time.monotonic()-started
    report['fixture_unchanged']=inventory(FIXTURE)==source['fixture']
    report['retained_build']=preserve_failed_build(exe,spec['executable_sha256'],spec['pdb_sha256'],out/'diagnostic_build')
    report['write_dump_bytes']=(out/'write_watch.dmp').stat().st_size
    report['watch_complete']=report['watch_exit']==0 and report['write_dump_bytes']>0 and report['fixture_unchanged']
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({k:report[k] for k in ('watch_complete','elapsed_seconds','target_exit','target_stopped_after_watch','fixture_unchanged','write_dump_bytes')},indent=2))
    return 0 if report['watch_complete'] else 1


if __name__=='__main__':raise SystemExit(main())
