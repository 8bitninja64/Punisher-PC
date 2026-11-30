"""Generate an isolated actual-executor batch decoder experiment."""
from pathlib import Path
import hashlib,json,subprocess,sys
root=Path(__file__).resolve().parents[2]
out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
subprocess.run([sys.executable,str(root/'tools/executor_lto_probe/prepare.py'),str(out)],check=True)
source=(out/'executor.c').read_text()
sys.path.insert(0,str(root/'tools/attribute_fetch_probe'))
from prepare import function
import re
typedef=re.search(r'typedef struct \{[^{}]+\} VertexAttr;',source).group()
constants='\n'.join(re.findall(r'^#define XBOX_CONTIG_(?:BASE|SIZE)\s+[^\r\n]+',(root/'external/xboxrecomp/src/kernel/kernel.h').read_text(),re.M))
guard=constants+'\n'+typedef+'\nstatic struct {VertexAttr attr[16];unsigned inline_active,inline_count;uint32_t inline_buf[2048];} s_gpu;\n'
for name in ('static int guest_span_ok(', 'static uint32_t attr_elem_bytes(', 'static int fetch_attr('):guard+=function(source,name)
guard+=Path(__file__).with_name('decode.inc').read_text()
(out/'guard_functions.h').write_text(guard)
anchor='static int try_program_backend(void) {'
assert source.count(anchor)==1
batch='''static int probe_decode_enabled=-1;
#ifdef BATCH_DECODE_FIXTURE
void probe_set_decode(int value){probe_decode_enabled=value;}
#endif
static __declspec(noinline) unsigned probe_batch7(const uint8_t *mem, float *inputs, uint32_t *stream, uint32_t n) {
    uint32_t cache_index[4096],cache_slot[4096],vertices=0;
    memset(cache_slot,0xFF,sizeof cache_slot);
    for(uint32_t i=0;i<n;++i){
        uint32_t index=s_gpu.idx[i],hash=index&4095u;
        if(cache_slot[hash]!=UINT32_MAX && cache_index[hash]==index){stream[i]=cache_slot[hash];continue;}
        probe_decode7(mem,index,inputs+vertices*12);
        cache_index[hash]=index;cache_slot[hash]=vertices;stream[i]=vertices++;
    }
    return vertices;
}
'''
candidate=source.replace(anchor,Path(__file__).with_name('decode.inc').read_text()+'\n'+batch+anchor)
start=candidate.index(anchor);end=candidate.index('\nstatic void raster_batch_program',start)
body=candidate[start:end]
body=body.replace('    static int no_rc=-1,capture_enabled=-1,near_clip_enabled=-1;','''    static int no_rc=-1,capture_enabled=-1,near_clip_enabled=-1;
    if(probe_decode_enabled<0){const char *v=getenv("PUNISHER_BATCH_DECODE");probe_decode_enabled=v&&!strcmp(v,"1");}''')
body=body.replace('    memset(cache_slot,0xFF,sizeof cache_slot);','''    const uint8_t *decode_base=NULL;
    if(probe_decode_enabled && compact && used_inputs==7 && !s_gpu.inline_active
       && s_gpu.attr[0].type==2 && s_gpu.attr[0].size==3 && s_gpu.attr[0].stride
       && s_gpu.attr[1].type==0 && s_gpu.attr[1].size==4 && s_gpu.attr[1].stride
       && s_gpu.attr[2].type==2 && s_gpu.attr[2].size==2 && s_gpu.attr[2].stride)
        decode_base=(const uint8_t *)xbox_GetMemoryOffset();
    if(decode_base)vertices=probe_batch7(decode_base,(float *)inputs,stream,n);
    else {
    memset(cache_slot,0xFF,sizeof cache_slot);''')
needle='    for(uint32_t i=0;i+2<n;i+='
assert body.count(needle)==1
body=body.replace(needle,'    }\n'+needle)
candidate=candidate[:start]+body+candidate[end:]
(out/'reference.c').write_text(source+'\nvoid probe_set_decode(int value){(void)value;}\n');(out/'candidate.c').write_text(candidate)
fixture=(out/'fixture.c').read_text()
helper='''static void layout7(void){
    attributes(3);
    m(0x1720,0x2000);m(0x1760,2|(3<<4)|(32<<8));
    m(0x1724,0x200C);m(0x1764,0|(4<<4)|(32<<8));
    m(0x1728,0x2010);m(0x1768,2|(2<<4)|(32<<8));
}
static void decode_cases(void){
    layout7();program(7);
    for(unsigned iteration=0;iteration<64;++iteration){
        put32(0x2000+iteration*32,iteration*0x87654321u);
        for(unsigned prim=5;prim<=7;++prim)compare(prim,1536,512);
    }
    for(unsigned attr=0;attr<3;++attr){
        const unsigned offsets[]={0,0x4000000,0x84000000,0xFFFFFFFC};
        for(unsigned i=0;i<4;++i){layout7();program(7);m(0x1720+attr*4,offsets[i]);compare(5,9,4);}
        for(unsigned type=0;type<7;++type)for(unsigned size=0;size<5;++size){
            layout7();program(7);m(0x1760+attr*4,type|(size<<4)|(32<<8));compare(5,9,4);
        }
        layout7();program(7);m(0x1760+attr*4,2|(3<<4));compare(5,9,4);
    }
    layout7();program(7);for(unsigned attr=3;attr<16;++attr)m(0x1760+attr*4,0);unsigned previous=calls;
    for(mode=0;mode<2;++mode){
        capability(mode);m(0x17FC,5);
        for(unsigned v=0;v<3;++v)for(unsigned j=0;j<6;++j)mf(0x1818,(float)(v*7+j));
        m(0x17FC,0);
    }
    CHECK(calls==previous+2);CHECK(!memcmp(&reference,&observed,sizeof reference));
    digest_snapshot(&reference);checked_bytes+=sizeof reference;
}
'''
fixture=fixture.replace('static void benchmark(void){',helper+'static void benchmark(void){')
fixture=fixture.replace('const unsigned masks[]={0x209,0xA5A5,0xFFFF};','const unsigned masks[]={7,0xA5A5,0xFFFF};')
fixture=fixture.replace('attributes(3);bench_mode=1;','layout7();bench_mode=1;')
fixture=fixture.replace('    // No stale unused lanes','    decode_cases();\n    // No stale unused lanes')
if len(sys.argv)>2:
    import struct
    from collections import Counter
    sys.path.insert(0,str(root/'tools/input_footprint_probe'))
    from analyze import records
    capture=Path(sys.argv[2]);rows,_=records(capture.read_bytes())
    eligible=[r for r in rows if r['mask']==7 and not r['inline'] and
              [(a[2],a[3]) for a in r['attrs'][:3]]==[(2,3),(0,4),(2,2)] and
              all(a[1] for a in r['attrs'][:3])]
    if not eligible:raise ValueError('No retained eligible layout')
    code=Counter(r['program'] for r in eligible).most_common(1)[0][0]
    words=struct.unpack('<'+str(len(code)//4)+'I',code)
    title='static void title_program(void){static const uint32_t words[][4]={'
    title+=','.join('{'+','.join(str(x)+'u' for x in words[i:i+4])+'}' for i in range(0,len(words),4))
    title+='};mask=7;for(unsigned i=0;i<sizeof(words)/16;++i)nv2a_vsh_set_instruction(i,words[i]);nv2a_vsh_set_start_slot(0);}\n'
    fixture=fixture.replace('static void benchmark(void){',title+'static void benchmark(void){')
    fixture=fixture.replace('program(masks[workload]);','if(workload==0)title_program();else program(masks[workload]);')
    (out/'capture_receipt.json').write_text(json.dumps({'capture_sha256':hashlib.sha256(capture.read_bytes()).hexdigest(),'eligible':len(eligible),'total':len(rows),'program_sha256':hashlib.sha256(code).hexdigest(),'scope':'Historical applicability and program only; synthetic memory/index workload.'},indent=2))
bench=Path(__file__).with_name('interleaved.inc').read_text()
if len(sys.argv)>2:bench=bench.replace('program(masks[workload]);','if(workload==0)title_program();else program(masks[workload]);')
fixture=fixture.replace('int main(int argc,char **argv){',bench+'\nint main(int argc,char **argv){')
fixture=fixture.replace('    if(argc>1&&!strcmp(argv[1],"--bench"))','    if(argc>1&&!strcmp(argv[1],"--interleaved")){interleaved();return s_fail?1:0;}\n    if(argc>1&&!strcmp(argv[1],"--bench"))')
(out/'fixture.c').write_text(fixture)
(out/'batch_receipt.json').write_text(json.dumps({'generated':{n:hashlib.sha256((out/n).read_bytes()).hexdigest() for n in ['reference.c','candidate.c','fixture.c']},'scope':'Actual CPU producer plus owning sink, synthetic formats and indices. No D3D or native performance claim.'},indent=2))
