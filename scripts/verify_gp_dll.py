"""Verify the MSVC caller boundary against recorded complete-graph C/JIT outputs."""
import argparse
import filecmp
import json
import os
from pathlib import Path
import re
import subprocess
from benchmark_checkpoint import ROOT, digest


def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--name',required=True)
    ap.add_argument('--dll',type=Path,required=True);ap.add_argument('--reference',type=Path,required=True);args=ap.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+',args.name):raise ValueError('Invalid name')
    out=ROOT/'private/test_evidence'/args.name;out.mkdir(exist_ok=False)
    dll=args.dll.resolve();build=json.loads(dll.with_suffix('.dll.build.json').read_text())
    if build['exit_code'] or digest(dll)!=build['dll_sha256']:raise ValueError('DLL receipt mismatch')
    reference=json.loads((args.reference/'report.json').read_text())
    if not all(not c['differences'] and all(c['byte_comparisons'].values()) for c in reference['comparisons']):
        raise ValueError('Reference comparison did not pass')
    results=[]
    env=dict(os.environ,PUNISHER_GP_DLL=str(dll))
    for backend,target in [('msvc_c','probe_title_gp.exe'),('msvc_jit_dll','probe_title_gp_dll.exe')]:
        exe=ROOT/'build/native/RelWithDebInfo'/target
        for scenario in ('impulse','noise'):
            old=next(r for r in reference['runs'] if r['backend']=='interpreter' and r['scenario']==scenario)
            state=out/(backend+'_'+scenario+'_state.bin')
            command=[str(exe),*old['command'][1:4],str(state),*old['command'][5:]]
            p=subprocess.run(command,env=env,capture_output=True,text=True,timeout=60)
            (out/(backend+'_'+scenario+'.log')).write_text(p.stdout+p.stderr)
            run=dict(backend=backend,scenario=scenario,command=command,exit_code=p.returncode,executable_sha256=digest(exe))
            if p.returncode==0:
                run['execution']=json.loads(p.stdout)
                run['metadata_differences']={k:[v,run['execution'][k]] for k,v in old['execution'].items()
                                             if k!='graph_ms' and v!=run['execution'][k]}
                run['byte_comparisons']={}
                run['artifact_sha256']={}
                for suffix in ('','.mix.bin','.x.bin','.y.bin','.scratch.bin'):
                    expected=args.reference/('interpreter_'+scenario+'_state.bin'+suffix)
                    if digest(expected)!=old['artifact_sha256'][expected.name]:raise ValueError('Reference artifact changed')
                    actual=Path(str(state)+suffix)
                    run['byte_comparisons'][suffix]=filecmp.cmp(actual,expected,shallow=False)
                    run['artifact_sha256'][actual.name]=digest(actual)
            results.append(run)
            report=dict(dll_sha256=digest(dll),native_game_executable_sha256=digest(ROOT/'build/native/RelWithDebInfo/punisher_probe.exe'),
                        native_runtime_modified=False,results=results)
            (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
            print(backend,scenario,p.returncode,run.get('execution'),run.get('byte_comparisons'))
            if p.returncode:
                print(p.stderr[-3000:]);return 1
    exact=all(not r['metadata_differences'] and all(r['byte_comparisons'].values())for r in results)
    print('All complete-graph outputs/states exact:',exact);return 0 if exact else 1


if __name__=='__main__':raise SystemExit(main())
