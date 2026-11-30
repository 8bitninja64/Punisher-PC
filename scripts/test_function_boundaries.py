"""Compile a synthetic overlapping-entry regression and its old-boundary control."""
from pathlib import Path
import argparse
import json
import subprocess
import sys
import unittest

ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'tests'))
sys.path.insert(0,str(ROOT/'external/xboxrecomp'))
from test_function_boundaries import detect,FunctionBoundaryTests
from tools.recomp import config
from tools.recomp.translator import FunctionTranslator


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--compiler',type=Path,default=Path('C:/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/VC/Tools/Llvm/x64/bin/clang.exe'))
    args=parser.parse_args()
    result=unittest.TextTestRunner(verbosity=2).run(unittest.defaultTestLoader.loadTestsFromTestCase(FunctionBoundaryTests))
    if not result.wasSuccessful():return 1
    code=bytes.fromhex('55 8bec 8845f4 33c0 c9 c20400')
    detector,_=detect(code,[0,5]);base=0x10000
    config._install([config.Section('.text',base,len(code),0,len(code),True)],
                    entry_point=base,kernel_thunk_addr=0,origin='synthetic-overlapping-entry')
    folder=ROOT/'private/test_evidence/function_boundaries_native';folder.mkdir(exist_ok=True)
    preamble='''#include <stdint.h>
static uint32_t eax,esp,g_ebp,g_seh_ebp,words[1024];
#define MEM32(a) words[(uint32_t)(a)/4]
#define MEM8(a) ((uint8_t *)words)[(uint32_t)(a)]
#define LO8(a) ((uint8_t)(a))
#define PUSH32(s,v) do { (s)-=4; MEM32(s)=(v); } while(0)
#define POP32(s,v) do { (v)=MEM32(s); (s)+=4; } while(0)
'''
    harness='''
int main(void) {
    esp=256; eax=0xAA; g_ebp=g_seh_ebp=0x12345678;
    MEM32(esp)=0xFEED1234; MEM32(esp+4)=0x42;
    sub_00010000();
    return esp!=264 || eax!=0 || g_ebp!=0x12345678 || g_seh_ebp!=0x12345678;
}
'''
    outcomes={}
    for old in (True,False):
        db={a:dict(f.to_dict(),_addr=a,end=f.end) for a,f in detector.functions.items()}
        if old:
            # The previous builder used the first candidate unconditionally.
            # This produces the exact old boundary, without altering emitted C.
            db[base]['end']=detector._find_function_end(base,base+5,base+len(code))
            db[base]['size']=db[base]['end']-base
        generated=FunctionTranslator(code,db).translate_function(base,db[base])
        name='old_boundary' if old else 'corrected_boundary'
        source=folder/(name+'.c');exe=folder/(name+'.exe')
        source.write_text(preamble+generated+harness)
        subprocess.run([str(args.compiler),'-O2',str(source),'-o',str(exe)],check=True)
        process=subprocess.run([str(exe)],timeout=3)
        outcomes[name]=dict(function_bytes=db[base]['end']-base,exit_code=process.returncode)
        if process.returncode!=(1 if old else 0):raise RuntimeError('Unexpected native result: '+name)
    (folder/'report.json').write_text(json.dumps(outcomes,indent=2)+'\n')
    print(json.dumps(outcomes,indent=2))
    return 0


if __name__=='__main__':raise SystemExit(main())
