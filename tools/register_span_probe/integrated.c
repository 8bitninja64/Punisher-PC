#include <windows.h>
#include "backend_fixture.h"
void nv2a_pb_resync(uint32_t);
void nv2a_pb_scan(uint32_t);
void probe_span_enable(int);
uint32_t probe_register_snapshot(uint32_t*);
static uint32_t *stream;
static unsigned used,patch_index,callback_calls;
typedef struct {Nv2aSurface surface;Nv2aRenderState state;unsigned count;Nv2aVertex vertices[8];} Draw;
static Draw trace[16],expected_trace[16];
static unsigned trace_count,capture_trace,suppress_patch;
void probe_observe_draw(const Nv2aSurface *s,const Nv2aBatch *b){
    if(!capture_trace)return;
    CHECK(trace_count<16 && b->count<=8 && callback_calls==trace_count+1);
    if(trace_count>=16 || b->count>8)return;
    Draw *d=&trace[trace_count++];memset(d,0,sizeof *d);
    d->surface=*s;d->state=*b->state;d->count=b->count;
    memcpy(d->vertices,b->vertices,b->count*sizeof *b->vertices);
}
static void packet(unsigned method,const uint32_t *values,unsigned n){
    CHECK(used+n+1<4096);stream[used++]=(n<<18)|method;
    memcpy(stream+used,values,n*4);used+=n;
}
static void one(unsigned method,uint32_t value){packet(method,&value,1);}
static int software(uint32_t value){
    if(value!=0x13579)return 0;
    ++callback_calls;if(!suppress_patch)stream[patch_index]=0x3f800000;return 1;
}
static void build(unsigned n,int mixed){
    uint32_t values[128];for(unsigned i=0;i<128;++i)values[i]=0;
    values[0]=values[5]=values[10]=values[15]=0x3f800000;
    used=0;
    for(unsigned i=0;i<16;++i) {
        packet(0x480,values,n);
        if(mixed) {
            one(0x100,0x13579);
            patch_index=used+1;
            packet(0x580,values,16);stream[patch_index]=0; /* callback must refresh it */
            one(0x17fc,5);one(0x1810,2u<<24);one(0x17fc,0);
        }
    }
    /* One callback target for the mixed stream: only the final packet changes.
     * All callbacks still execute in order, before that target is consumed. */
    if(mixed){one(0x1d90,0xff102030);one(0x1d94,0xf0);one(0x1d70,0xabcdef01);}
}
static void run(unsigned split){
    s_get_reg=0x8000;nv2a_pb_resync(0x8000);
    if(split){nv2a_pb_scan(0x8000+split*4);CHECK(s_get_reg==0x8000+split*4);}
    nv2a_pb_scan(0x8000+used*4);CHECK(s_get_reg==0x8000+used*4);
}
int main(void){
    _putenv_s("RECOMP_PB_EXEC","1");_putenv_s("RECOMP_PB_WALK","dma");
    /* Sparse address reservation, not a 2GB committed allocation or disk image. */
    s_mem=VirtualAlloc(NULL,0x80010000ull,MEM_RESERVE,PAGE_NOACCESS);
    if(!s_mem)return 2;
    if(!VirtualAlloc(s_mem,MEM_BYTES,MEM_COMMIT,PAGE_READWRITE) ||
       !VirtualAlloc(s_mem+0x80000000ull,MEM_BYTES,MEM_COMMIT,PAGE_READWRITE))return 2;
    stream=(uint32_t*)(s_mem+0x80008000ull);
    if(upstream_backend_main())return 1;
    nv2a_pb_set_software_method_handler(software);m(0x0314,1);
    static uint32_t expected[2048],observed[2048];
    unsigned char expected_backend[sizeof s_be];unsigned cases=0;
    for(unsigned n=1;n<=128;n*=2)for(unsigned mixed=0;mixed<2;++mixed) {
        build(n,mixed);unsigned length=used;
        for(unsigned split=0;split<=length;++split) {
            uint32_t expected_delta=0;
            for(unsigned mode=0;mode<2;++mode) {
                for(unsigned i=0;i<128;++i)m(0x480+i*4,0);
                build(n,mixed);memset(&s_be,0,sizeof s_be);callback_calls=0;put32(0x5000,0);
                capture_trace=1;trace_count=0;memset(trace,0,sizeof trace);
                uint32_t before=probe_register_snapshot(observed);
                probe_span_enable(mode);run(split);
                uint32_t delta=probe_register_snapshot(observed)-before;
                CHECK(callback_calls==(mixed?16:0));
                if(mixed){CHECK(s_be.draws==16 && trace_count==16 && s_be.count==3 && s_be.clears==1);CHECK(*(uint32_t*)(s_mem+0x5000)==0xabcdef01);CHECK(observed[0x580/4]==0x3f800000);}
                if(!mode){memcpy(expected,observed,sizeof expected);memcpy(expected_backend,&s_be,sizeof s_be);memcpy(expected_trace,trace,sizeof trace);expected_delta=delta;}
                else {CHECK(!memcmp(expected,observed,sizeof expected));CHECK(!memcmp(expected_backend,&s_be,sizeof s_be));CHECK(!memcmp(expected_trace,trace,sizeof trace));CHECK(delta==expected_delta);}
                if(s_fail)return 1;
            }
            ++cases;
        }
    }
    capture_trace=0;suppress_patch=1;build(16,1);run(0);probe_register_snapshot(observed);
    CHECK(observed[0x580/4]==0);suppress_patch=0;
    if(s_fail)return 1;
    printf("integrated_cases=%u registers_backend_callbacks_fence_PASS\n",cases);
    LARGE_INTEGER f,a,b;QueryPerformanceFrequency(&f);
    for(unsigned n=1;n<=128;n*=2)for(unsigned mixed=0;mixed<2;++mixed) {
        build(n,mixed);
        for(unsigned order=0;order<8;++order){
            unsigned mode=order%4==1||order%4==2;probe_span_enable(mode);
            QueryPerformanceCounter(&a);
            for(unsigned i=0;i<1000;++i){if(mixed)stream[patch_index]=0;run(0);}
            QueryPerformanceCounter(&b);
            printf("integrated_timing,%u,%u,%u,%u,%.9f\n",n,mixed,order,mode,1000.0*(b.QuadPart-a.QuadPart)/f.QuadPart);
        }
    }
    VirtualFree(s_mem,0,MEM_RELEASE);return s_fail?1:0;
}
