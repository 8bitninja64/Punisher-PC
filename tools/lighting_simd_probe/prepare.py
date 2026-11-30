"""Generate an isolated exact-order RGB lighting candidate from the pinned executor."""
from pathlib import Path
import hashlib,json,sys
root=Path(__file__).resolve().parents[2]
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
source_path=root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c'
source=source_path.read_text()
source=source.replace('#include "../d3d/d3d8_swizzle.h"','#include "'+(root/'external/xboxrecomp/src/d3d/d3d8_swizzle.h').as_posix()+'"')
start=source.index('static int lit_color(');end=source.index('/* One fixed-function vertex',start)
body=source[start:end]
anchor='    out[0] = reg_f(0x0A10); out[1] = reg_f(0x0A14); out[2] = reg_f(0x0A18);'
assert body.count(anchor)==1
body=body.replace(anchor,'    __m128 rgb = _mm_set_ps(0,reg_f(0x0A18),reg_f(0x0A14),reg_f(0x0A10));')
a=body.index('        for (k = 0; k < 3; k++) {');b=body.index('\n        }',a)+len('\n        }')
body=body[:a]+r'''        __m128 ambient = _mm_set_ps(0,reg_f(b+8),reg_f(b+4),reg_f(b));
        __m128 diffuse = _mm_set_ps(0,reg_f(b+0x14),reg_f(b+0x10),reg_f(b+0x0C));
        if(have_vc && ((colmat>>2)&3)==1) ambient=_mm_mul_ps(ambient,_mm_loadu_ps(vc));
        if(have_vc && ((colmat>>4)&3)==1) diffuse=_mm_mul_ps(diffuse,_mm_loadu_ps(vc));
        __m128 sum=_mm_add_ps(ambient,_mm_mul_ps(diffuse,_mm_set1_ps(ndl)));
        rgb=_mm_add_ps(rgb,_mm_mul_ps(_mm_set1_ps(att),sum));'''+body[b:]
anchor='    out[3] = (have_vc'
assert body.count(anchor)==1
body=body.replace(anchor,'    float packed_rgb[4];_mm_storeu_ps(packed_rgb,rgb);\n    for(i=0;i<3;++i)out[i]=packed_rgb[i];\n'+anchor)
(out/'reference.c').write_text(source)
(out/'candidate.c').write_text(source[:start]+body+source[end:])
fixture=(root/'tests/test_ffp_lighting.c').read_text()
# Extend the existing mutation corpus to all eight lights, retaining its original
# hand-calculated sample0 setup and each vertex's original arithmetic order.
anchor='    mf(0x10E8,.75f);mf(0x10EC,.125f);mf(0x10F0,.03125f);'
assert fixture.count(anchor)==1
fixture=fixture.replace(anchor,anchor+r'''
    unsigned mask=0;
    for(unsigned light=0;light<8;++light){
        unsigned base=0x1000+128*light;
        mask|=((sample+light)%4)<<(light*2);
        for(unsigned k=0;k<3;++k){
            mf(base+4*k,((int)((sample+light+k)%11)-3)*.03125f);
            mf(base+0x0c+4*k,((int)((sample+3*light+k)%17)-4)*.0625f);
            mf(base+0x34+4*k,k==2?1:.125f*light);
            mf(base+0x5c+4*k,k==2?3:.5f*light);
        }
        mf(base+0x24,sample%3==0?.5f:100);
        mf(base+0x68,sample%7==0?0:.75f);mf(base+0x6c,.125f);mf(base+0x70,.03125f);
    }
    m(0x03bc,mask);
''')
(out/'fixture.c').write_text(fixture)
license_path=root/'external/xboxrecomp/LICENSE'
(out/'UPSTREAM_LICENSE').write_bytes(license_path.read_bytes())
(out/'receipt.json').write_text(json.dumps({'executor_sha256':hashlib.sha256(source_path.read_bytes()).hexdigest(),'generated':{f:hashlib.sha256((out/f).read_bytes()).hexdigest() for f in ['reference.c','candidate.c','fixture.c']}},indent=2))
