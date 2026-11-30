"""Exercise alias watches, new threads, exception forwarding and bounded detach."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
import sys
import time

ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/'tools'))
from minidump_memory import Dump


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--output',type=Path,required=True)
    args=ap.parse_args();args.output.mkdir(parents=True,exist_ok=False)
    directory=ROOT/'build/write_watch/RelWithDebInfo'
    report={'binaries':{p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in directory.glob('*.exe')},'cases':[]}
    for mode in ('primary','tiled','private','rearm','timeout','exception','breakpoint'):
        fixture=subprocess.Popen([str(directory/'write_watch_fixture.exe'),mode],stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,text=True,creationflags=subprocess.CREATE_NO_WINDOW)
        watcher=None
        try:
            ready=fixture.stdout.readline().split()
            assert ready[0]=='READY' and int(ready[1])==fixture.pid,ready
            dump=args.output/f'{mode}.dmp';log=args.output/f'{mode}.log'
            with log.open('w') as output:
                watcher=subprocess.Popen([str(directory/'write_watch.exe'),str(fixture.pid),'0x20010000','0x10000','0x'+ready[2],'0','6','2' if mode=='timeout' else '15',str(dump.resolve())],stdout=output,stderr=subprocess.STDOUT,creationflags=subprocess.CREATE_NO_WINDOW)
                deadline=time.monotonic()+10
                while 'ATTACHED' not in log.read_text():
                    assert watcher.poll() is None and time.monotonic()<deadline,'Attach failed/timed out'
                    time.sleep(.02)
                fixture.stdin.write('\n');fixture.stdin.flush()
                watch_exit=watcher.wait(timeout=25)
            fixture_exit=fixture.wait(timeout=5)
            text=log.read_text()
            case=dict(mode=mode,watch_exit=watch_exit,fixture_exit=fixture_exit,dump_bytes=dump.stat().st_size)
            if mode in ('primary','tiled','private','rearm'):
                assert watch_exit==0 and fixture_exit==0,text
                assert 'DUMP complete=1' in text and 'failed=0' in text,text
                with Dump(dump) as memory:
                    assert memory.u32(0x80010000)==0x12345678
                    assert memory.u32(0xf0010000)==0x12345678
                    case['writer_thread'],case['registers']=memory.exception()
                    assert case['writer_thread']!=fixture.pid
                if mode=='rearm':assert 'REARM thread=' in text,text
            else:
                assert watch_exit==1 and dump.stat().st_size==0,text
                assert 'failed=0' in text,text
                assert fixture_exit=={'timeout':0,'exception':0xc0000005,'breakpoint':0x80000003}[mode],case
            report['cases'].append(case)
            print(json.dumps(case),flush=True)
        finally:
            # These are only children created by this test. Never terminate an
            # unrelated debugger or target, and let the debugger detach first.
            if watcher and watcher.poll() is None:watcher.wait(timeout=25)
            if fixture.poll() is None:fixture.terminate();fixture.wait(timeout=5)
    report['passed']=True
    (args.output/'report.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__=='__main__':main()
