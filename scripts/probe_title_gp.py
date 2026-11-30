"""Replay the original GP bootstrap and decoded complete effect graph offline."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import struct
import subprocess
import time

ROOT=Path(__file__).resolve().parents[1]
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def main():
    ap=argparse.ArgumentParser(description=__doc__);ap.add_argument('--name',required=True);ap.add_argument('--decoded',type=Path,required=True);ap.add_argument('--reference',type=Path,required=True);ap.add_argument('--trace',action='store_true');args=ap.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+',args.name):raise ValueError('Invalid name')
    out=ROOT/'private/test_evidence'/args.name;out.mkdir(exist_ok=False)
    xbe=ROOT/'private/extracted/default.xbe';data=xbe.read_bytes()
    if sha(xbe)!='890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3':raise ValueError('Unreviewed XBE')
    for s in json.loads(xbe.with_name('default_analysis.json').read_text())['sections']:
        va,raw=int(s['virtual_addr'],0),int(s['raw_addr'],0)
        if va<=0x2b4ec0 and 0x2b4ec0+0x5cc<=va+s['raw_size']:
            bootstrap=out/'bootstrap.bin';bootstrap.write_bytes(data[raw+0x2b4ec0-va:raw+0x2b4ec0-va+0x5cc]);break
    else:raise ValueError('Original bootstrap not in section map')
    image=ROOT/'private/extracted/data/audio/pun_dspfx.bin';prepared=bytearray(image.read_bytes())
    receipt=json.loads((args.decoded/'report.json').read_text())
    if receipt['image_sha256']!=sha(image):raise ValueError('Decoder receipt image mismatch')
    table=0x818+4*(struct.unpack_from('<I',prepared,0x804)[0]+struct.unpack_from('<I',prepared,0x80c)[0]);count=struct.unpack_from('<I',prepared,table)[0]
    for i in range(count):
        path=args.decoded/f'effect_{i}.code.bin';code=path.read_bytes();offset,length=struct.unpack_from('<2I',prepared,table+8+i*32)
        if len(code)!=length or offset+length>len(prepared) or sha(path)!=receipt['artifact_sha256'][path.name]:raise ValueError('Decoded code changed')
        prepared[offset:offset+length]=code
    payload=out/'prepared_image.bin';payload.write_bytes(prepared)
    donor=ROOT/'external/xemu-reference';pin='aa54c34cae1c09410d74c69a44210a9867fe2d16'
    if subprocess.check_output(['git','-C',str(donor),'rev-parse','HEAD'],text=True).strip()!=pin:raise ValueError('Unexpected donor')
    source=donor/'hw/xbox/mcpx/apu/dsp';subprocess.run(['git','-C',str(donor),'diff','--exit-code','HEAD','--','hw/xbox/mcpx/apu/dsp'],check=True)
    compat=ROOT/'tools/xemu_dsp_probe/compat';exe=out/'title_gp.exe'
    command=['C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang.exe','-std=c11','-O2','-g','-D_CRT_SECURE_NO_WARNINGS',
             '-I'+str(compat),'-I'+str(source),'-I'+str(source/'interp'),'-I'+str(ROOT/'src'),'-I'+str(ROOT/'external/xboxrecomp/src/apu'),'-include',str(compat/'qemu/osdep.h'),
             str(ROOT/'tools/audio_gp_probe/main.c'),str(ROOT/'src/audio_gp_transport.c'),str(ROOT/'tools/xemu_dsp_probe/c_backend_only.c'),
             *[str(source/p)for p in ('dsp.c','dsp_c.c','dsp_dma.c','interp/dsp_cpu.c','interp/debug.c')],'-o',str(exe)]
    if args.trace:command.append('-DPROBE_DSP_TRACE=1')
    (out/'build_command.json').write_text(json.dumps(command,indent=2)+'\n')
    with (out/'build.log').open('w')as log:subprocess.run(command,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=60)
    command=[str(exe),str(bootstrap),str(payload),str(args.reference.resolve()/'gp_state_0.bin'),str(out/'gp_state_0.bin')]
    (out/'run_command.json').write_text(json.dumps(command,indent=2)+'\n')
    start=time.perf_counter()
    p=subprocess.run(command,capture_output=True,text=True,timeout=20);(out/'run.log').write_text(p.stdout+p.stderr)
    elapsed=time.perf_counter()-start
    negative=subprocess.run([*command,'--omit-doorbell'],capture_output=True,text=True,timeout=20)
    (out/'omit_doorbell.log').write_text(negative.stdout+negative.stderr)
    sources=[Path(__file__),ROOT/'tools/audio_gp_probe/main.c',ROOT/'src/audio_gp_transport.c',ROOT/'src/audio_gp_transport.h',ROOT/'tools/xemu_dsp_probe/c_backend_only.c',ROOT/'external/xboxrecomp/src/apu/apu_regs.h',*sorted(p for p in compat.rglob('*')if p.is_file())]
    report=dict(exit_code=p.returncode,command=command,elapsed_seconds=elapsed,donor_commit=pin,xbe_sha256=sha(xbe),image_sha256=sha(image),bootstrap_sha256=sha(bootstrap),prepared_image_sha256=sha(payload),reference_state_sha256=sha(args.reference/'gp_state_0.bin'),executable_sha256=sha(exe),game_runtime_modified=False,
                source_sha256={str(p.relative_to(ROOT)):sha(p)for p in sources},donor_sha256={str(p.relative_to(donor)):sha(p)for p in source.rglob('*')if p.is_file()},
                negative_control=dict(command=[*command,'--omit-doorbell'],exit_code=negative.returncode,expected_failure='Unexpected original upload descriptor'))
    if p.returncode==0:report['execution']=json.loads(p.stdout)
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n');print(p.stdout+p.stderr[-2000:]);print('Omitted-doorbell control:',negative.returncode)
    return 0 if p.returncode==0 and negative.returncode==2 and 'Unexpected original upload descriptor' in negative.stderr else 1
if __name__=='__main__':raise SystemExit(main())
