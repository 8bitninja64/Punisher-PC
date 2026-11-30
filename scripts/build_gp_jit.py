"""Build an isolated, versioned GP DLL using xemu's pinned official JIT release."""
import argparse
import json
import os
from pathlib import Path
import re
import subprocess
import tarfile
from benchmark_checkpoint import ROOT, digest

# The two release files the DLL links (dsp56300 v0.1.3, x86_64-pc-windows-gnu).
HEADER_SHA256='ce78831788ec91c41d92e89c91f12dd999aa0d552d77aafbb66e21916e75372c'
LIBRARY_SHA256='31dc79cdf53cf969788b207f9ad44f2f354144e16bdefc7c7ca74891a40aef8f'


def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--name',required=True);ap.add_argument('--tools',type=Path,default=ROOT.parent/'_Tools');ap.add_argument('--archive',type=Path,help='pinned release archive (scripts/fetch_pinned.py) instead of the --tools package');ap.add_argument('--compiler',type=Path,help='MSYS2 mingw64 gcc.exe instead of --tools');args=ap.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+',args.name):raise ValueError('Invalid name')
    out=ROOT/'private/test_evidence'/args.name;out.mkdir(exist_ok=False)
    tools=args.tools;package_root=tools/'dsp56300-0.1.3'
    archive=args.archive or package_root/'dsp56300-0.1.3-x86_64-pc-windows-gnu.tar.gz'
    expected='ff031c6daf89f4c2c78a5943920bf483b044e8ec805feaf1efe32c80f991b09c'
    if digest(archive)!=expected:raise ValueError('JIT archive hash mismatch')
    if args.archive:  # unpack the verified archive; the two files used must match the release
        package_root=out/'dsp56300';package=package_root/archive.name.removesuffix('.tar.gz')
        with tarfile.open(archive) as tar:tar.extractall(package_root,filter='data')
    else:package=package_root/archive.name.removesuffix('.tar.gz')
    for p,want in ((package/'include/dsp56300.h',HEADER_SHA256),(package/'lib/libdsp56300_emu_ffi.a',LIBRARY_SHA256)):
        if digest(p)!=want:raise ValueError('Changed release file: '+str(p))
    donor=ROOT/'external/xemu-reference';pin='aa54c34cae1c09410d74c69a44210a9867fe2d16'
    if subprocess.check_output(['git','-C',str(donor),'rev-parse','HEAD'],text=True).strip()!=pin:raise ValueError('Wrong donor')
    subprocess.run(['git','-C',str(donor),'diff','--exit-code','HEAD','--','hw/xbox/mcpx/apu/dsp'],check=True)
    source=donor/'hw/xbox/mcpx/apu/dsp';compat=ROOT/'tools/xemu_dsp_probe/compat'
    files=[ROOT/'src/audio_gp_transport.c',ROOT/'src/audio_gp_api.c',ROOT/'tools/audio_gp_probe/jit_backend_select.c',
           *[source/p for p in ('dsp.c','dsp_c.c','dsp_jit.c','dsp_dma.c','interp/dsp_cpu.c','interp/debug.c')]]
    compiler=args.compiler or tools/'msys64/mingw64/bin/gcc.exe';dll=out/'punisher_gp_jit.dll'
    env=dict(os.environ,PATH=str(compiler.parent)+os.pathsep+os.environ['PATH'])
    command=[str(compiler),'-std=c11','-O2','-g','-shared','-DWIN32_LEAN_AND_MEAN','-D_CRT_SECURE_NO_WARNINGS',
             '-DPUNISHER_GP_BACKEND_NAME="xemu-jit-0.1.3"',
             '-I'+str(compat),'-I'+str(source),'-I'+str(source/'interp'),'-I'+str(ROOT/'src'),
             '-I'+str(ROOT/'external/xboxrecomp/src/apu'),'-I'+str(package/'include'),
             '-include',str(compat/'qemu/osdep.h'),*map(str,files),str(ROOT/'tools/audio_gp_probe/gp_backend.def'),
             str(package/'lib/libdsp56300_emu_ffi.a'),'-lws2_32','-lbcrypt','-lntdll','-luserenv','-static-libgcc','-o',str(dll)]
    (out/'command.json').write_text(json.dumps(command,indent=2)+'\n')
    with (out/'build.log').open('w')as log:p=subprocess.run(command,env=env,stdout=log,stderr=subprocess.STDOUT,timeout=90)
    inputs=[Path(__file__),*files,ROOT/'src/audio_gp_transport.h',ROOT/'tools/audio_gp_probe/gp_backend.def',
            *[p for p in compat.rglob('*')if p.is_file()]]
    report=dict(exit_code=p.returncode,donor_commit=pin,jit_tag='v0.1.3',archive_sha256=expected,
                compiler_sha256=digest(compiler),compiler=subprocess.check_output([str(compiler),'--version'],env=env,text=True),
                source_sha256={str(p.relative_to(ROOT)):digest(p)for p in inputs},native_runtime_modified=False)
    if p.returncode==0:report['dll_sha256']=digest(dll)
    dll.with_suffix('.dll.build.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps({k:v for k,v in report.items()if k!='source_sha256'},indent=2));return p.returncode


if __name__=='__main__':raise SystemExit(main())
