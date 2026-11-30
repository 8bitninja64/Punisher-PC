"""Isolate actual-executor raw snapshots and byte-equivalence corpus."""
from pathlib import Path
import sys,subprocess,json,hashlib
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
subprocess.run([sys.executable,str(root/'tools/batch_decode_probe/prepare.py'),str(out)],check=True)
def patch(s,a,b):
    assert s.count(a)==1,a
    return s.replace(a,b)
h=(root/'external/xboxrecomp/src/kernel/nv2a_backend.h').read_text()
h=patch(h,'} Nv2aProgramBatch;','    const unsigned char *raw_inputs;\n} Nv2aProgramBatch;')
(out/'nv2a_backend.h').write_text(h)
s=(out/'reference.c').read_text()
helper='''/* Same attribute order and defaults as fetch_attr; never cache guest bytes. */
static void raw_snapshot7(uint32_t index,unsigned char *out) {
    const unsigned char *mem=(const unsigned char *)xbox_GetMemoryOffset();
    static const unsigned sizes[3]={12,4,8},offsets[3]={0,12,16};
    memset(out,0,24);out[15]=255; /* missing color is (0,0,0,1) */
    for(unsigned attr=0;attr<3;++attr){const VertexAttr *a=&s_gpu.attr[attr];
        uint64_t at=(uint64_t)a->offset+(uint64_t)index*a->stride;
        if(a->offset&&guest_span_ok(at,sizes[attr]))memcpy(out+offsets[attr],mem+at,sizes[attr]);
    }
}
'''
guard=(out/'guard_functions.h').read_text().replace('static void probe_decode7(', 'static void unused_decode7(')
guard+=helper+'''
static void probe_decode7(const unsigned char *ignored,uint32_t index,float *out){
    unsigned char p[24];(void)ignored;raw_snapshot7(index,p);
    memset(out,0,48);memcpy(out,p,12);out[3]=1;memcpy(out+8,p+16,8);out[11]=1;
    out[4]=(float)p[14]/255.0f;out[5]=(float)p[13]/255.0f;
    out[6]=(float)p[12]/255.0f;out[7]=(float)p[15]/255.0f;
}
'''
(out/'guard_functions.h').write_text(guard)
s=patch(s,'static int try_program_backend(void) {',helper+'\nstatic int try_program_backend(void) {')
start=s.index('static int try_program_backend(void) {');end=s.index('\nstatic void raster_batch_program',start)
b=s[start:end]
b=patch(b,'    memset(cache_slot,0xFF,sizeof cache_slot);','''    static int raw_enabled=-1;
    if(raw_enabled<0){const char *v=getenv("PUNISHER_RAW_PROGRAM");raw_enabled=v&&!strcmp(v,"1");}
    unsigned use_raw=raw_enabled&&compact&&used_inputs==7&&!s_gpu.inline_active
        &&s_gpu.attr[0].type==2&&s_gpu.attr[0].size==3&&s_gpu.attr[0].stride
        &&s_gpu.attr[1].type==0&&s_gpu.attr[1].size==4&&s_gpu.attr[1].stride
        &&s_gpu.attr[2].type==2&&s_gpu.attr[2].size==2&&s_gpu.attr[2].stride;
    memset(cache_slot,0xFF,sizeof cache_slot);''')
b=patch(b,'        if(compact) {\n            float *destination=', '        if(use_raw)raw_snapshot7(index,(unsigned char *)inputs+vertices*24);\n        else if(compact) {\n            float *destination=')
anchor='    if(compact){raw.inputs=NULL;raw.compact_inputs=(const float *)inputs;raw.input_mask=used_inputs?used_inputs:1;}'
b=patch(b,anchor,anchor+'\n    if(use_raw){raw.raw_inputs=(const unsigned char *)inputs;raw.compact_inputs=NULL;}')
s=s[:start]+b+s[end:];(out/'candidate.c').write_text(s)
s=(out/'fixture.c').read_text()
s=patch(s,'static unsigned mode,calls,mask,expected_compact,bench_mode,accept=1;', 'static unsigned mode,calls,mask,expected_compact,bench_mode,accept=1,raw_calls;')
s=patch(s,'CHECK(!!r->compact_inputs==', 'CHECK(!!(r->compact_inputs||r->raw_inputs)==')
s=patch(s,'    if(r->compact_inputs)CHECK(!r->inputs', '    if(r->raw_inputs){++raw_calls;CHECK(!r->inputs&&!r->compact_inputs&&r->input_mask==7);}\n    else if(r->compact_inputs)CHECK(!r->inputs')
s=patch(s,'        size_t bytes=(size_t)r->vertex_count*(r->compact_inputs?mask_lanes(r->input_mask):16)*16;', '        size_t bytes=(size_t)r->vertex_count*(r->raw_inputs?24:(r->compact_inputs?mask_lanes(r->input_mask):16)*16);')
s=patch(s,'memcpy(transport,r->compact_inputs?r->compact_inputs:(const float *)r->inputs,bytes);','memcpy(transport,r->raw_inputs?(const void *)r->raw_inputs:r->compact_inputs?r->compact_inputs:(const float *)r->inputs,bytes);')
s=patch(s,'    if(r->compact_inputs){const float *p=r->compact_inputs;', '''    if(r->raw_inputs){for(unsigned v=0;v<r->vertex_count;++v){
        const unsigned char *p=r->raw_inputs+v*24;float (*a)[4]=out->inputs[v];
        memcpy(a[0],p,12);a[0][3]=1;memcpy(a[2],p+16,8);a[2][3]=1;
        a[1][0]=(float)p[14]/255.0f;a[1][1]=(float)p[13]/255.0f;a[1][2]=(float)p[12]/255.0f;a[1][3]=(float)p[15]/255.0f;
    }} else if(r->compact_inputs){const float *p=r->compact_inputs;''')
# decode_cases runs after the broad corpus. Assert admission at final output.
s=patch(s,'    decode_cases();','''    decode_cases();
    /* Full-capacity raw batches with collisions and overlapping, unaligned streams. */
    layout7();program(7);
    m(0x1760,2|(3<<4)|(1<<8));m(0x1764,0|(4<<4)|(1<<8));m(0x1768,2|(2<<4)|(1<<8));
    compare(6,21844,21844);compare(7,21844,21844);''')
s=patch(s,'    printf("compact input equivalence:', '''#ifdef RAW_PRODUCER_TEST
    CHECK(raw_calls>0);
#endif
    /* Reject an actually admitted raw handoff and require software rendering. */
    layout7();program(7);
    for(unsigned a=0;a<3;++a){uint32_t words[4]={0,(1u<<21)|((2-a)<<9)|0x1b,2u<<26,(15u<<12)|(1u<<11)|(a==2)};nv2a_vsh_set_instruction(a,words);}
    {const float zero[4]={0};nv2a_vsh_set_constant(59,zero);}
    for(unsigned i=0;i<3;++i){putf(0x2000+i*32,i==1?32:8);putf(0x2004+i*32,i==2?32:8);putf(0x2008+i*32,100);}
    capability(1);mode=1;accept=0;unsigned old_raw=raw_calls,old_draws=s_be.draws;
    submit(5,3,3);nv2a_pb_exec_flush();CHECK(s_be.draws>old_draws);accept=1;
#ifdef RAW_PRODUCER_TEST
    CHECK(raw_calls==old_raw+1);
#endif
    printf("raw_snapshot_calls=%u\\n",raw_calls);
    printf("compact input equivalence:''')
(out/'fixture.c').write_text(s)
(out/'raw_executor_receipt.json').write_text(json.dumps({p.name:hashlib.sha256(p.read_bytes()).hexdigest() for p in out.iterdir() if p.suffix in ['.c','.h']},indent=2))
