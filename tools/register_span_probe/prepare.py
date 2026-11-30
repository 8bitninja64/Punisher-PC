"""Generate an isolated executor copy; never modify the pinned dependency."""
from pathlib import Path
import hashlib,json,sys
root=Path(__file__).resolve().parents[2];out=Path(sys.argv[1]);out.mkdir(parents=True,exist_ok=True)
source=root/'external/xboxrecomp/src/kernel/nv2a_pb_exec.c'
text=source.read_text().replace('#include "../d3d/d3d8_swizzle.h"',
    '#include "'+(root/'external/xboxrecomp/src/d3d/d3d8_swizzle.h').as_posix()+'"')
integrated='unsigned nv2a_pb_exec_register_span(' in text
span=(Path(__file__).parent/'span.inc').read_text()
if integrated:
    span='unsigned probe_register_span(unsigned s,unsigned m,const uint32_t *p,unsigned n){return nv2a_pb_exec_register_span(s,m,p,n); }\n'+span[span.index('uint32_t probe_register_snapshot'): ]
text+='\n'+span
(out/'executor.c').write_text(text)
scan=root/'external/xboxrecomp/src/kernel/nv2a_pb_scan.c'
scanner=scan.read_text()
if integrated:
    scanner=scanner.replace('register_span_enabled=-1,register_span_audit=-1','register_span_enabled=1,register_span_audit=0')
    scanner+='\nvoid probe_span_enable(int value){register_span_enabled=value;register_span_audit=0;}\n'
else:
    scanner+='\n'  # Keep generated controls separate from the pinned source.
    scanner='static int probe_span_enabled=1;\nvoid probe_span_enable(int value){probe_span_enabled=value;}\n'+scanner
    anchor='    while (s_pend_left && s_get < PB_RAM_BYTES && s_get != put) {'
    assert scanner.count(anchor)==1
    scanner=scanner.replace(anchor,anchor+'''
            /* Isolated DMA-walk experiment. Never cross PUT, RAM, a packet or
             * the explicitly supported plain-register range. */
            if(probe_span_enabled && s_exec_enabled && !s_pend_noninc && s_pend_subch==0) {
                uint32_t method=s_pend_method+s_pend_i*4;
                if(method>=0x480 && method<0x680) {
                    uint32_t available=(PB_RAM_BYTES-s_get)/4;
                    if(put>=s_get && (put-s_get)/4<available)available=(put-s_get)/4;
                    if(s_pend_left<available)available=s_pend_left;
                    if((0x680-method)/4<available)available=(0x680-method)/4;
                    extern unsigned probe_register_span(unsigned,unsigned,const uint32_t*,unsigned);
                    unsigned done=available>1?probe_register_span(0,method,(const uint32_t*)(mem+(0x80000000u|s_get)),available):0;
                    if(done) {
                        if(s_scan_enabled)for(unsigned i=0;i<done;++i)note(0,method+i*4);
                        s_get=(s_get+done*4)&PB_PHYS_MASK;s_pend_i+=done;
                        s_pend_left-=done;*words+=done;continue;
                    }
                }
            }
    ''')
(out/'scanner.c').write_text(scanner)
walk=(root/'external/xboxrecomp/tests/nv2a_pb_walk/nv2a_pb_walk_test.c').read_text()
walk=walk.replace('int main(', 'int upstream_walk_main(')
walk+='''
static unsigned span_calls,span_words;
unsigned probe_register_span(unsigned subch,unsigned method,const uint32_t *words,unsigned count) {
    if(subch || method<0x480 || method>=0x680 || count>(0x680-method)/4)return 0;
    ++span_calls;span_words+=count;
    for(unsigned i=0;i<count;++i)nv2a_pb_exec_method(subch,method+i*4,words[i]);
    return count;
}
int main(void) {
    if(upstream_walk_main())return 1;
    const unsigned starts[]={0x47c,0x480,0x660,0x680};
    unsigned cases=0;
    for(unsigned sub=0;sub<2;++sub)for(unsigned noninc=0;noninc<2;++noninc)
    for(unsigned which=0;which<4;++which)for(unsigned split=1;split<=32;++split) {
        unsigned start=0x3000,method=starts[which];
        uint32_t header=(32u<<18)|(sub<<13)|method|(noninc?0x40000000u:0);
        memcpy(s_mem+start,&header,4);
        for(unsigned i=0;i<32;++i){uint32_t value=0x12340000+i;memcpy(s_mem+start+4+i*4,&value,4);}
        s_n=0;s_release_after=0;s_title_moves_get_at=0;s_get_reg=start;
        nv2a_pb_resync(start);nv2a_pb_scan(start+4+split*4);
        CHECK(s_n==(int)split && s_get_reg==start+4+split*4);
        nv2a_pb_scan(start+4+32*4);
        CHECK(s_n==32 && s_get_reg==start+4+32*4);
        for(unsigned i=0;i<32;++i) {
            CHECK(s_seen[i].subch==sub);
            CHECK(s_seen[i].method==method+(noninc?0:i*4));
            CHECK(s_seen[i].param==0x12340000+i);
            CHECK(s_seen[i].get==(i<split?start:start+4+split*4));
        }
        ++cases;
    }
    CHECK(span_calls>0 && span_words>span_calls);
    printf("span_walk_cases=%u calls=%u words=%u\\n",cases,span_calls,span_words);
    return s_fail?1:0;
}
'''
if integrated:
    stub='unsigned nv2a_pb_exec_register_span(unsigned s,unsigned m,const uint32_t *p,unsigned n){(void)s;(void)m;(void)p;(void)n;return 0;}'
    assert walk.count(stub)==1
    walk=walk.replace(stub,'').replace('unsigned probe_register_span(', 'unsigned nv2a_pb_exec_register_span(')
(out/'walk.c').write_text(walk)
backend=(root/'external/xboxrecomp/tests/nv2a_ffp_backend/nv2a_ffp_backend_test.c').read_text()
backend=backend.replace('static uint8_t s_mem[MEM_BYTES];','static uint8_t *s_mem;')
backend='\n'.join(line for line in backend.splitlines() if not line.startswith(('int nv2a_pb_dma_walk(', 'int nv2a_pb_scan_in_call(')))+'\n'
backend=backend.replace('static volatile uint32_t s_pgraph_400b10;',
    'static volatile uint32_t s_pgraph_400b10,s_get_reg;\nstatic unsigned ack_calls;\nvoid xbox_Nv2aAckBusyBits(void){++ack_calls;}')
backend=backend.replace('return offset == 0x400B10u ?', 'if(offset==0x800044u)return &s_get_reg;\n    return offset == 0x400B10u ?')
backend=backend.replace('int main(', 'int upstream_backend_main(')
backend=backend.replace('/* ---- the fake back end',
    'void probe_observe_draw(const Nv2aSurface*,const Nv2aBatch*);\n/* ---- the fake back end')
backend=backend.replace('        s_be.v[i] = b->vertices[i];',
    '        s_be.v[i] = b->vertices[i];\n    probe_observe_draw(s,b);')
(out/'backend_fixture.h').write_text(backend)
(out/'UPSTREAM_LICENSE').write_bytes((root/'external/xboxrecomp/LICENSE').read_bytes())
(out/'receipt.json').write_text(json.dumps({'source_sha256':hashlib.sha256(source.read_bytes()).hexdigest(),
    'scanner_source_sha256':hashlib.sha256(scan.read_bytes()).hexdigest(),
    'generated':{name:hashlib.sha256((out/name).read_bytes()).hexdigest() for name in ['executor.c','scanner.c','walk.c','backend_fixture.h']}},indent=2))
