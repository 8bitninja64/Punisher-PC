"""Compare native monitor/device PCM with retained complete-graph DSP output."""
import argparse
from array import array
import json
import os
from pathlib import Path
import re
import subprocess
import sys
from benchmark_checkpoint import ROOT,digest
from gp_backend import gp_backend_settings


def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--name',required=True);ap.add_argument('--reference',type=Path,required=True)
    ap.add_argument('--dll',type=Path,required=True);args=ap.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+',args.name):raise ValueError('Invalid name')
    out=ROOT/'private/test_evidence'/args.name;out.mkdir(exist_ok=False)
    reference=json.loads((args.reference/'report.json').read_text())
    if not all(not c['differences'] and all(c['byte_comparisons'].values())for c in reference['comparisons']):
        raise ValueError('Complete-graph reference did not pass')
    jit=gp_backend_settings(args.dll)
    exe=ROOT/'build/native/RelWithDebInfo/probe_gp_native_output.exe'
    native=ROOT/'build/native/RelWithDebInfo/punisher_probe.exe';native_hash=digest(native)
    base_env={k:v for k,v in os.environ.items()if not k.startswith(('RECOMP_','PUNISHER_'))}
    report=dict(probe_sha256=digest(exe),native_executable_sha256=native_hash,
                dll_sha256=digest(args.dll),reference_report_sha256=digest(args.reference/'report.json'),
                physical_device_opened=False,runs=[],sources={})
    for source in ('tools/audio_gp_probe/native_output.c','scripts/verify_gp_output.py','src/audio_gp_runtime.c',
                   'external/xboxrecomp/src/apu/apu_core.c','external/xboxrecomp/src/apu/apu_dsp.c'):
        report['sources'][source]=digest(ROOT/source)
    passed=True
    for scenario in ('impulse','noise'):
        old=next(r for r in reference['runs']if r['backend']=='interpreter'and r['scenario']==scenario)
        mix=args.reference/('interpreter_'+scenario+'_state.bin.mix.bin')
        if digest(mix)!=old['artifact_sha256'][mix.name]:raise ValueError('Changed reference output')
        words=array('i');words.frombytes(mix.read_bytes())
        if sys.byteorder!='little':words.byteswap()
        frames=old['execution']['frames']
        if len(words)!=frames*1024:raise ValueError('Wrong reference size')
        pcm=array('h')
        for frame in range(frames):
            for sample in range(32):
                pcm.extend((words[frame*1024+sample]//256,words[frame*1024+32+sample]//256))
        if sys.byteorder!='little':pcm.byteswap()
        expected=pcm.tobytes();(out/(scenario+'_expected.pcm')).write_bytes(expected)
        modes=['c','jit']+(['jit_muted','jit_clear_control']if scenario=='noise'else[])
        for mode in modes:
            output=out/(scenario+'_'+mode+'.pcm')
            command=[str(exe),*old['command'][1:3],str(output),str(frames)]
            if scenario=='noise':command.append('--noise')
            if mode=='jit_muted':command.append('--mute')
            if mode=='jit_clear_control':command.append('--clear-before-submit')
            env=dict(base_env,PUNISHER_GP_DSP='1')
            if mode.startswith('jit'):env.update(jit)
            result=subprocess.run(command,env=env,capture_output=True,text=True,timeout=30)
            (out/(scenario+'_'+mode+'.log')).write_text(result.stdout+result.stderr)
            run=dict(mode=mode,scenario=scenario,command=command,exit_code=result.returncode)
            if result.returncode==0:
                run['execution']=json.loads(next(line for line in result.stdout.splitlines()if line.startswith('{')))
                actual=output.read_bytes();run['pcm_sha256']=digest(output)
                run['expected_sha256']=digest(out/(scenario+'_expected.pcm'))
                run['same_length']=len(actual)==len(expected);run['bytes_differ']=sum(a!=b for a,b in zip(actual,expected))
                run['nonzero_bytes']=sum(b!=0 for b in actual)
                if mode=='jit_muted':run['accepted']=run['same_length']and not any(actual)
                elif mode=='jit_clear_control':run['accepted']=run['same_length']and run['bytes_differ']>0
                else:run['accepted']=actual==expected and any(actual)
            else:run['accepted']=False
            passed&=run['accepted'];report['runs'].append(run)
            print(mode,scenario,result.returncode,run.get('execution'),run['accepted'],flush=True)
            report['accepted']=passed;report['native_executable_unchanged']=digest(native)==native_hash
            (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    return 0 if passed and report['native_executable_unchanged']else 1


if __name__=='__main__':raise SystemExit(main())
