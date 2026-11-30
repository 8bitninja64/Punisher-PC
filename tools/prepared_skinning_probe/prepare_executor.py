"""Build an isolated candidate from the actual executor; never edit the SDK."""
from pathlib import Path
import hashlib
import json
import sys

root = Path(__file__).resolve().parents[2]
output = Path(sys.argv[1]); output.mkdir(parents=True, exist_ok=True)
path = root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c'
source = path.read_text()
assert source.count('nv2a_skin_transform(') == 3
source = source.replace('nv2a_skin_transform(', 'probe_skin_transform(')
source = source.replace('#include "../d3d/d3d8_swizzle.h"',
    '#include "'+(root/'external/xboxrecomp/src/d3d/d3d8_swizzle.h').as_posix()+'"')
anchor = 'static uint32_t s_reg[0x2000 / 4];'
assert source.count(anchor) == 1
helper = r'''
#include "prepared_skinning.h"
static Nv2aSkinPrepared probe_prepared[2];
static int probe_valid[2],probe_cached,probe_broken;
static unsigned probe_refreshes;
void probe_skin_select(int enabled,int broken){
    probe_cached=enabled;probe_broken=broken;probe_valid[0]=probe_valid[1]=0;probe_refreshes=0;
}
unsigned probe_skin_refreshes(void){return probe_refreshes;}
static void probe_matrix_write(uint32_t method,uint32_t param){
    method&=0x1ffc;
    if(!probe_broken && method>=0x480 && method<0x680 && s_reg[method/4]!=param)
        probe_valid[(method-0x480)/256]=0;
}
static void probe_skin_transform(unsigned mode,const float *matrices,
    const float position[4],const float weights[4],float out[4]){
    if(!probe_cached){nv2a_skin_transform(mode,matrices,position,weights,out);return;}
    unsigned slot=matrices==(const float *)&s_reg[0x580/4];
    if(!probe_valid[slot]){nv2a_skin_prepare(matrices,&probe_prepared[slot]);probe_valid[slot]=1;++probe_refreshes;}
    nv2a_skin_transform_prepared(mode,&probe_prepared[slot],position,weights,out);
}
'''
source = source.replace(anchor, anchor+'\n'+helper)
store = 's_reg[(method & 0x1FFCu) / 4] = param;'
assert source.count(store) == 2
source = source.replace(store, '{ probe_matrix_write(method,param); '+store+' }')
(output/'executor.c').write_text(source)
fixture_path = root/'tests/test_ffp_lighting.c'
fixture = fixture_path.read_text(); start = fixture.index('static void setup(')
setup = fixture[start:fixture.index('\n}\n',start)+3]
(output/'fixture_setup.h').write_text(setup)
(output/'receipt.json').write_text(json.dumps(dict(
    executor_sha256=hashlib.sha256(path.read_bytes()).hexdigest(),
    generated_sha256=hashlib.sha256(source.encode()).hexdigest(),
    fixture_sha256=hashlib.sha256(fixture_path.read_bytes()).hexdigest()),indent=2)+'\n')
