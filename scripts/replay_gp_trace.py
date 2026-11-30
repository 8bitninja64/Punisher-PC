"""Verify a recorded native GP bus stream with both independent DSP backends."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
from benchmark_checkpoint import ROOT,digest
from gp_backend import gp_backend_settings


def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--name',required=True)
    ap.add_argument('--capture',type=Path,required=True);ap.add_argument('--dll',type=Path,required=True);args=ap.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+',args.name):raise ValueError('Invalid name')
    capture=json.loads((args.capture/'report.json').read_text());trace=args.capture/'gp_trace.bin'
    if digest(trace)!=capture['gp_trace']['sha256']:raise ValueError('Trace changed after capture')
    out=ROOT/'private/test_evidence'/args.name;out.mkdir(exist_ok=False)
    env={k:v for k,v in os.environ.items()if not k.startswith(('RECOMP_','PUNISHER_'))}
    env.update(gp_backend_settings(args.dll));runs=[]
    report=dict(trace_sha256=digest(trace),captured_executable_sha256=capture['executable_sha256'],
                dll_sha256=digest(args.dll),runs=runs)
    for backend,target in (('c','replay_gp_trace.exe'),('jit','replay_gp_trace_dll.exe')):
        exe=ROOT/'build/native/RelWithDebInfo'/target
        baseline_ok=False
        for negative in (False,True):
            command=[str(exe),str(trace.resolve())]+(['--zero-input']if negative else[])
            result=subprocess.run(command,env=env,capture_output=True,text=True,timeout=60)
            (out/(backend+('_zero'if negative else'')+'.log')).write_text(result.stdout+result.stderr)
            run=dict(backend=backend,zero_input=negative,command=command,exit_code=result.returncode,executable_sha256=digest(exe))
            if result.returncode==0:run['execution']=json.loads(result.stdout)
            run['accepted']=(baseline_ok and result.returncode==2 and 'Trace mismatch'in result.stderr)if negative else result.returncode==0
            if negative:run['control_inconclusive']=not baseline_ok
            else:baseline_ok=run['accepted']
            runs.append(run);report['accepted']=all(r['accepted']for r in runs)
            (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
            print(backend,'zero_input='+str(negative),result.returncode,run.get('execution',result.stderr[-200:]),flush=True)
    return 0 if report['accepted']else 1


if __name__=='__main__':raise SystemExit(main())
