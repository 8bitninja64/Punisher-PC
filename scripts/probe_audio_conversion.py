"""Isolate the original converter's GP-state dependency with captured inputs."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import subprocess
import sys
import time

ROOT=Path(__file__).resolve().parents[1]
# Reviewed direct-call closure of 0x002A051A, including the original math helpers.
ADDRESSES={0x29a727,0x29fddd,0x29fe2b,0x29feb9,0x29fef2,0x29ff10,0x29ff48,
           0x29ffe2,0x2a005f,0x2a00ac,0x2a01f5,0x2a0256,0x2a0430,0x2a051a}
def sha(path):return hashlib.sha256(path.read_bytes()).hexdigest()

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--name',required=True)
    parser.add_argument('--native',type=Path,required=True)
    parser.add_argument('--reference',type=Path,required=True)
    parser.add_argument('--image-state',type=Path,help='Optional decoded original reverb state for the same-input check')
    args=parser.parse_args()
    if not re.fullmatch(r'[A-Za-z0-9_]+',args.name):raise ValueError('Invalid evidence name')
    out=ROOT/'private/test_evidence'/args.name;out.mkdir(exist_ok=False)
    xbe=ROOT/'private/extracted/default.xbe'
    if sha(xbe)!='890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3':raise ValueError('Unreviewed XBE')
    for folder in (args.native,args.reference):
        if not folder.resolve().is_relative_to(ROOT/'private'):raise ValueError('Captures must remain private')
        receipt=json.loads((folder/'report.json').read_text())
        files=folder/'capture' if folder==args.native else folder
        for name,digest in receipt['files'].items():
            if sha(files/name)!=digest:raise ValueError('Capture artifact changed: '+name)
    native_report=json.loads((args.native/'report.json').read_text())
    ref_report=json.loads((args.reference/'report.json').read_text())
    native_params=next(e for e in native_report['events'] if e['kind']==4 and e['args'][1]==0x118 and e['args'][3]==0x108)
    native_listener=next(e for e in native_report['events'] if e['kind']==3)
    native_expected=args.native/'capture'/(native_params['id']+'_transfer.bin')
    listener=args.native/'capture'/(native_listener['id']+'_listener.bin')
    if listener.read_bytes()!=(args.reference/'listener.bin').read_bytes():raise ValueError('Listener inputs differ')
    ref_params=next(e for e in ref_report['captures'] if e.get('offset')==0x118 and e.get('length')==0x108)
    reference_expected=args.reference/f"transfer_{ref_params['index']}.bin"
    analysis=ROOT/'private/analysis/xboxrecomp';filtered={}
    for key,source,field in [('functions',analysis/'disasm/functions.json','start'),
                             ('labels',analysis/'disasm/labels.json','address'),
                             ('identified',analysis/'func_id/identified_functions.json','start'),
                             ('abi',analysis/'abi/abi_functions.json','address')]:
        rows=[row for row in json.loads(source.read_text()) if int(row[field],16) in ADDRESSES]
        filtered[key]=out/(key+'.json');filtered[key].write_text(json.dumps(rows,indent=2)+'\n')
        if key=='functions' and len(rows)!=len(ADDRESSES):raise ValueError('Incomplete reviewed function set')
    gen=out/'generated'
    command=[sys.executable,'-m','tools.recomp',str(xbe),'--all','--split','100','--gen-dir',str(gen),
             '-o',str(out/'metadata'),'--disasm-dir',str(analysis/'disasm')]
    for key,path in filtered.items():command.extend(['--'+key,str(path)])
    (out/'generation_command.json').write_text(json.dumps(command,indent=2)+'\n')
    with (out/'generation.log').open('w') as log:
        subprocess.run(command,cwd=ROOT/'external/xboxrecomp',stdout=log,stderr=subprocess.STDOUT,
                       env={**os.environ,'PYTHONIOENCODING':'utf-8'},check=True,timeout=120)
    # Exact original data-section mapping, no converted constants or patched code.
    mapped=bytearray(16*1024*1024);source=xbe.read_bytes()
    for section in json.loads(xbe.with_name('default_analysis.json').read_text())['sections']:
        va,raw,size=(int(section[k],0) if isinstance(section[k],str) else section[k]
                     for k in ('virtual_addr','raw_addr','raw_size'))
        if va+size>len(mapped):raise ValueError('Section outside bounded mapping')
        mapped[va:va+size]=source[raw:raw+size]
    memory=out/'mapped_image.bin';memory.write_bytes(mapped)
    zero=out/'zero_gp.bin';zero.write_bytes(bytes(2216))
    compiler='C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang.exe'
    exe=out/'audio_conversion_probe.exe'
    command=[compiler,'-std=c11','-O2','-g','-D_CRT_SECURE_NO_WARNINGS','-I'+str(gen),
             str(ROOT/'tools/audio_conversion_probe/main.c'),str(gen/'recomp_0000.c'),'-o',str(exe)]
    (out/'build_command.json').write_text(json.dumps(command,indent=2)+'\n')
    with (out/'build.log').open('w') as log:
        subprocess.run(command,stdout=log,stderr=subprocess.STDOUT,check=True,timeout=60)
    report=dict(xbe_sha256=sha(xbe),functions=len(ADDRESSES),listener_identical=True,cases={})
    cases=[('zero_gp',zero,native_expected),('reference_gp',args.reference/'gp_state_0.bin',reference_expected)]
    if args.image_state:
        if not args.image_state.resolve().is_relative_to(ROOT/'private'):raise ValueError('Image state must stay private')
        cases.append(('image_gp',args.image_state,reference_expected))
    for name,state,expected in cases:
        output=out/(name+'_converted.bin');command=[str(exe),str(memory),str(listener.resolve()),str(state.resolve()),str(output)]
        start=time.monotonic()
        with (out/(name+'.log')).open('w') as log:process=subprocess.run(command,stdout=log,stderr=subprocess.STDOUT,timeout=10)
        actual=output.read_bytes() if output.exists() else b'';target=expected.read_bytes()
        report['cases'][name]=dict(command=command,exit_code=process.returncode,seconds=time.monotonic()-start,
            expected_sha256=sha(expected),output_sha256=sha(output) if output.exists() else None,
            exact=actual==target,different_bytes=sum(a!=b for a,b in zip(actual,target))+abs(len(actual)-len(target)))
        report['cases'][name]['input_state_sha256']=sha(state)
    actual=(out/'zero_gp_converted.bin').read_bytes();target=reference_expected.read_bytes()
    different_words=sum(actual[i:i+4]!=target[i:i+4] for i in range(0,len(target),4))
    report['zero_gp_negative_control']=dict(different_words=different_words,rejected=different_words>0)
    report['source_sha256']=sha(ROOT/'tools/audio_conversion_probe/main.c')
    report['generated_sha256']={p.name:sha(p) for p in gen.glob('*') if p.is_file()}
    report['executable_sha256']=sha(exe)
    (out/'report.json').write_text(json.dumps(report,indent=2)+'\n')
    print(json.dumps(report['cases'],indent=2))
    return 0 if different_words and all(c['exact'] and c['exit_code']==0 for c in report['cases'].values()) else 1

if __name__=='__main__':raise SystemExit(main())
