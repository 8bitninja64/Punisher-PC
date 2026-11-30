"""Build and test the real DSP core behind the project GP device boundary."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess

ROOT=Path(__file__).resolve().parents[1]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument('--name',required=True);args=parser.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+',args.name):raise ValueError('Invalid evidence name')
    donor=ROOT/'external/xemu-reference';pin='aa54c34cae1c09410d74c69a44210a9867fe2d16';subtree='hw/xbox/mcpx/apu/dsp'
    if subprocess.check_output(['git','-C',str(donor),'rev-parse','HEAD'],text=True).strip()!=pin:raise ValueError('Unexpected donor')
    subprocess.run(['git','-C',str(donor),'diff','--exit-code','HEAD','--',subtree],check=True)
    out=ROOT/'private/test_evidence'/args.name;out.mkdir(exist_ok=False)
    probe=ROOT/'tools/xemu_dsp_probe';source=donor/subtree;exe=out/'gp_transport.exe'
    compiler='C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang.exe'
    command=[compiler,'-std=c11','-O2','-g','-D_CRT_SECURE_NO_WARNINGS',
             '-I'+str(probe/'compat'),'-I'+str(source),'-I'+str(source/'interp'),
             '-I'+str(ROOT/'external/xboxrecomp/src/apu'),'-include',str(probe/'compat/qemu/osdep.h'),
             str(ROOT/'tests/test_audio_gp_transport.c'),str(probe/'c_backend_only.c'),
             *[str(source/p)for p in ('dsp.c','dsp_c.c','dsp_dma.c','interp/dsp_cpu.c','interp/debug.c')],'-o',str(exe)]
    (out/'command.json').write_text(json.dumps(command,indent=2)+'\n')
    with (out/'build.log').open('w') as log:subprocess.run(command,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=60)
    runs=[]
    for label,flags in [('normal',[]),('omit_bootstrap',['--omit-bootstrap'])]:
        process=subprocess.run([str(exe),*flags],capture_output=True,text=True,timeout=10)
        (out/(label+'.log')).write_text(process.stdout+process.stderr)
        runs.append(dict(name=label,exit_code=process.returncode,stdout=process.stdout,stderr=process.stderr))
    paths=[ROOT/'src/audio_gp_transport.c',ROOT/'src/audio_gp_transport.h',ROOT/'tests/test_audio_gp_transport.c',ROOT/'external/xboxrecomp/src/apu/apu_regs.h']
    report=dict(donor_commit=pin,game_runtime_modified=False,executable_sha256=sha(exe),runs=runs,
                source_sha256={str(p.relative_to(ROOT)):sha(p)for p in paths},
                donor_sha256={str(p.relative_to(donor)):sha(p)for p in source.rglob('*')if p.is_file()})
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    for run in runs:print(run['name'],run['exit_code'],run['stdout'],run['stderr'])
    return 0 if [r['exit_code']for r in runs]==[0,1] else 1
if __name__=='__main__':raise SystemExit(main())
