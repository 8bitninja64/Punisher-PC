"""Write an explicit diagnostic patch; never edit the dependency automatically."""
import argparse
import difflib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
parser = argparse.ArgumentParser()
parser.add_argument('output', type=Path)
args = parser.parse_args()
original = (ROOT/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c').read_text(encoding='utf-8')
include = '#include "nv2a_skinning.h"'
hook = '    if(!s_program_draw(&surf,&batch,&raw))return 0;'
if original.count(include) != 1 or original.count(hook) != 1 or 'input_trace_ready' in original:
    raise ValueError('Unexpected/already-instrumented executor; preserve existing source')
candidate = original.replace(include, include+'\n#include "../../../../tools/input_footprint_probe/capture.h"')
candidate = candidate.replace(hook, hook+'''
    if(input_trace_ready()){
        uint32_t attributes_trace[16][4];
        for(unsigned a=0;a<16;++a){attributes_trace[a][0]=s_gpu.attr[a].offset;attributes_trace[a][1]=s_gpu.attr[a].stride;attributes_trace[a][2]=s_gpu.attr[a].type;attributes_trace[a][3]=s_gpu.attr[a].size;}
        input_trace_record(s_gpu.prim,used_inputs,compact,s_gpu.inline_active,attributes_trace,n,s_gpu.idx,stream,vertices,compact?attribute_count:16,(const float*)inputs,instructions,&program[0][0],&constants[0][0]);
    }''')
patch = ''.join(difflib.unified_diff(original.splitlines(True), candidate.splitlines(True),
                                   fromfile='a/src/kernel/nv2a_pb_exec.c',
                                   tofile='b/src/kernel/nv2a_pb_exec.c'))
with args.output.open('xb') as stream:
    stream.write(patch.encode('utf-8'))
