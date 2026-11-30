"""Qualify the isolated IFcc correction with synthetic cases and retained bus traces."""
import argparse
import json
from pathlib import Path
import re
import subprocess
from benchmark_checkpoint import ROOT, digest
from prepare_dsp_ifcc import prepare


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--name',required=True)
    parser.add_argument('--capture',type=Path,action='append',required=True)
    args=parser.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+',args.name):raise ValueError('Invalid evidence name')
    out=ROOT/'private/test_evidence'/args.name;out.mkdir(exist_ok=False)
    corrected=prepare(out/'generated')
    source=ROOT/'external/xemu-reference/hw/xbox/mcpx/apu/dsp'
    compat=ROOT/'tools/xemu_dsp_probe/compat'
    compiler=Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang.exe')
    base=[str(compiler),'-std=c11','-O2','-g','-D_CRT_SECURE_NO_WARNINGS','-D_USE_MATH_DEFINES',
          '-I'+str(compat),'-I'+str(source),'-I'+str(source/'interp'),'-I'+str(ROOT/'src'),
          '-I'+str(ROOT/'external/xboxrecomp/src/apu'),'-include',str(compat/'qemu/osdep.h')]
    builds={
        'original':[ROOT/'tests/test_dsp_conditional.c',source/'interp/dsp_cpu.c',source/'interp/debug.c'],
        'corrected':[ROOT/'tests/test_dsp_conditional.c',corrected,source/'interp/debug.c'],
        'replay':[ROOT/'tools/audio_gp_probe/replay_trace.c',ROOT/'src/audio_gp_transport.c',
                  ROOT/'tools/xemu_dsp_probe/c_backend_only.c',corrected,source/'interp/debug.c',
                  source/'dsp.c',source/'dsp_c.c',source/'dsp_dma.c']}
    report=dict(native_runtime_modified=False,builds={},runs=[])
    for name,files in builds.items():
        command=base+list(map(str,files))+['-o',str(out/(name+'.exe'))]
        result=subprocess.run(command,capture_output=True,text=True,timeout=60)
        (out/(name+'_build.log')).write_text(result.stdout+result.stderr)
        report['builds'][name]=dict(command=command,exit_code=result.returncode,
            inputs={str(p):digest(p) for p in files})
        if result.returncode:raise RuntimeError('Build failed: '+name)
        report['builds'][name]['exe_sha256']=digest(out/(name+'.exe'))
    for name in ('original','corrected'):
        result=subprocess.run([str(out/(name+'.exe'))],capture_output=True,text=True,timeout=20)
        (out/(name+'.log')).write_text(result.stdout+result.stderr)
        report['runs'].append(dict(name=name,exit_code=result.returncode,accepted=result.returncode==(1 if name=='original' else 0)))
        print(name,result.returncode,result.stdout[-200:],flush=True)
    for capture in args.capture:
        manifest=json.loads((capture/'report.json').read_text());trace=capture/'gp_trace.bin'
        if digest(trace)!=manifest['gp_trace']['sha256']:raise ValueError('Trace changed')
        baseline_ok=False
        for negative in (False,True):
            name=capture.name+('_zero' if negative else '')
            command=[str(out/'replay.exe'),str(trace.resolve())]+(['--zero-input'] if negative else [])
            result=subprocess.run(command,capture_output=True,text=True,timeout=30)
            (out/(name+'.log')).write_text(result.stdout+result.stderr)
            accepted=(baseline_ok and result.returncode==2 and 'Trace mismatch' in result.stderr) if negative else result.returncode==0
            if not negative:baseline_ok=accepted
            entry=dict(name=name,trace_sha256=digest(trace),command=command,exit_code=result.returncode,accepted=accepted)
            if not result.returncode:entry['execution']=json.loads(result.stdout)
            report['runs'].append(entry)
            print(name,result.returncode,result.stderr[-200:],flush=True)
    report['accepted']=all(r['accepted'] for r in report['runs'])
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    return 0 if report['accepted'] else 1


if __name__=='__main__':raise SystemExit(main())
