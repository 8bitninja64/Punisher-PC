"""Generate a copied-executor comparison without changing production sources."""
import argparse,hashlib,json,re
from pathlib import Path
ROOT=Path(__file__).resolve().parents[2]
p=argparse.ArgumentParser();p.add_argument('output',type=Path);args=p.parse_args();out=args.output;out.mkdir(parents=True,exist_ok=True)
sdk=ROOT/'external/xboxrecomp';original=(sdk/'src/kernel/nv2a_pb_exec.c').read_text()
helper='''
/* Float descriptor preparation only. Guest data remains fetched in the original
 * vertex-major, attribute-major and lane order. No cached guest bytes. */
typedef struct {const VertexAttr *attr;const uint8_t *mem;unsigned n,bytes;} PreparedFloatAttr;
static PreparedFloatAttr prepare_float_attr(const VertexAttr*a,const uint8_t*mem){
 PreparedFloatAttr p={a,mem,0,0};
 if(a->type==2 && a->size && a->stride){p.n=a->size<4?a->size:4;p.bytes=attr_elem_bytes(a);}return p;
}
static __forceinline int fetch_prepared_float(const PreparedFloatAttr*d,uint32_t index,float out[4]){
 const VertexAttr*a=d->attr;const uint8_t*p;
 if(!d->n)return fetch_attr(a,index,out);
 out[0]=out[1]=out[2]=0.0f;out[3]=1.0f;
 uint64_t at=(uint64_t)a->offset+(uint64_t)index*a->stride;
 if(s_gpu.inline_active){if(at+4>(size_t)s_gpu.inline_count*4)return 0;p=(const uint8_t*)s_gpu.inline_buf+(size_t)at;}
 else {if(!a->offset||!guest_span_ok(at,d->bytes))return 0;p=d->mem+at;}
 switch(d->n){
'''
for n in range(1,5):
 helper+=f'case {n}:\n'
 for lane in range(n):helper+=f' memcpy(&out[{lane}],p+{lane*4},4);\n'
 helper+=' break;\n'
helper+=' }return 1;\n}\n'
anchor='static uint32_t surface_bpp(void);';assert original.count(anchor)==1
candidate=original.replace(anchor,helper+'\n'+anchor)
start=candidate.index('static int try_program_backend(void) {');end=candidate.index('\nstatic void raster_batch_program',start);body=candidate[start:end]
anchor='    memset(cache_slot,0xFF,sizeof cache_slot);';assert body.count(anchor)==1
setup='''    PreparedFloatAttr prepared[16];
    if(compact){const uint8_t*mem=(const uint8_t*)xbox_GetMemoryOffset();
        for(unsigned lane=0;lane<attribute_count;++lane)prepared[lane]=prepare_float_attr(&s_gpu.attr[attributes[lane]],mem);}
'''
body=body.replace(anchor,setup+anchor)
anchor='else fetch_attr(&s_gpu.attr[attr],index,destination);';assert body.count(anchor)==1
body=body.replace(anchor,'else fetch_prepared_float(&prepared[lane],index,destination);')
candidate=candidate[:start]+body+candidate[end:]
fixture=(ROOT/'tests/test_compact_inputs.c').read_text()
# Keep correctness corpus unchanged; time the complete existing executor/owning
# sink with shorter bounded batches. Compare binaries in both orders separately.
fixture=fixture.replace('iterations=size<2?200000:10000','iterations=size<2?20000:1000')
(out/'reference.c').write_text(original);(out/'candidate.c').write_text(candidate);(out/'fixture.c').write_text(fixture)
(out/'LICENSE.xboxrecomp').write_bytes((sdk/'LICENSE').read_bytes())
files={'reference.c':original,'candidate.c':candidate,'fixture.c':fixture}
(out/'receipt.json').write_text(json.dumps({'files':{k:hashlib.sha256(v.encode()).hexdigest() for k,v in files.items()},'scope':'Copied real executor, preserved vertex/attribute/lane read order; compact float descriptor preparation only. No production patch.'},indent=2))
