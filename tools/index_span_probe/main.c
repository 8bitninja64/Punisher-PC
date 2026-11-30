#include <windows.h>
#include "backend_fixture.h"
void nv2a_pb_resync(uint32_t);void nv2a_pb_scan(uint32_t);void probe_index_enable(int);
void probe_index_seed(unsigned,unsigned);void probe_index_reset(void);void probe_index_trace(unsigned);
unsigned probe_index_snapshot(uint32_t*);unsigned probe_index_span(unsigned,unsigned,const uint32_t*,unsigned);
void probe_observe_draw(const Nv2aSurface *s,const Nv2aBatch *b){(void)s;(void)b;}
static uint32_t expected[65536+2048],observed[65536+2048],partial[65536+2048],values[2048];
static uint32_t *stream;static unsigned used,patch_at,calls;
static int callback(uint32_t v){if(v!=0x13579)return 0;++calls;stream[patch_at]=0x76543210;return 1;}
static void build(unsigned method,unsigned n,unsigned mixed){used=0;if(mixed){stream[used++]=(1u<<18)|0x100;stream[used++]=0x13579;}stream[used++]=0x40000000u|(n<<18)|method;patch_at=used;for(unsigned i=0;i<n;++i)stream[used++]=values[i];}
static void begin(void){s_get_reg=0x8000;nv2a_pb_resync(0x8000);}
static void scan(unsigned words){nv2a_pb_scan(0x8000+words*4);CHECK(s_get_reg==0x8000+words*4);}
int main(void){
 _putenv_s("RECOMP_PB_EXEC","1");_putenv_s("RECOMP_PB_WALK","dma");
 s_mem=VirtualAlloc(NULL,0x80010000ull,MEM_RESERVE,PAGE_NOACCESS);if(!s_mem)return 2;
 if(!VirtualAlloc(s_mem,MEM_BYTES,MEM_COMMIT,PAGE_READWRITE)||!VirtualAlloc(s_mem+0x80000000ull,MEM_BYTES,MEM_COMMIT,PAGE_READWRITE))return 2;
 stream=(uint32_t*)(s_mem+0x80008000ull);if(upstream_backend_main())return 1;nv2a_pb_set_software_method_handler(callback);
 for(unsigned i=0;i<2048;++i)values[i]=(i*0x9e3779b9u)^0xf1234567u;
 unsigned sizes[]={1,2,4,16,32,128,2047},seeds[]={0,65532,65533,65534,65535,65536},cases=0;
 for(unsigned method=0x1800;method<=0x1808;method+=8)for(unsigned prim=0;prim<=5;prim+=5)for(unsigned seed=0;seed<6;++seed)for(unsigned size=0;size<7;++size)for(unsigned mixed=0;mixed<2;++mixed){
  unsigned n=sizes[size];build(method,n,mixed);unsigned length=used;
  for(unsigned split=0;split<=length;++split){if(n>32&&split>3&&split!=length/2&&split<length-1)continue;
   unsigned expected_count=0,partial_count=0,expected_calls=0;
   for(unsigned mode=0;mode<2;++mode){probe_index_enable(mode);probe_index_seed(prim,seeds[seed]);calls=0;build(method,n,mixed);begin();scan(split);
    unsigned count=probe_index_snapshot(observed);if(!mode){partial_count=count;memcpy(partial,observed,sizeof partial);}else{CHECK(count==partial_count);CHECK(!memcmp(partial,observed,sizeof partial));}
    scan(length);count=probe_index_snapshot(observed);
    if(!mode){expected_count=count;expected_calls=calls;memcpy(expected,observed,sizeof expected);}else{CHECK(count==expected_count&&calls==expected_calls&&calls==mixed);CHECK(!memcmp(expected,observed,sizeof expected));}
    if(s_fail)return 1;
   }++cases;
  }
 }
 probe_index_seed(5,0);probe_index_snapshot(expected);
 CHECK(!probe_index_span(1,0x1800,values,2));CHECK(!probe_index_span(0,0x1810,values,2));CHECK(!probe_index_span(0,0x1800,NULL,2));CHECK(!probe_index_span(0,0x1800,values,2048));CHECK(!probe_index_span(0,0x1800,values,1));
 CHECK(!probe_index_span(0,0x1800,values,3));probe_index_trace(1);CHECK(!probe_index_span(0,0x1800,values,4));probe_index_trace(0);probe_index_snapshot(observed);CHECK(!memcmp(expected,observed,sizeof expected));
 if(s_fail)return 1;printf("index_equivalence_cases=%u partial_put_full_indices_registers_mutation_saturation=PASS\n",cases);
 LARGE_INTEGER f,a,b;QueryPerformanceFrequency(&f);
 for(unsigned method=0x1800;method<=0x1808;method+=8)for(unsigned size=0;size<7;++size){unsigned n=sizes[size];build(method,n,0);probe_index_seed(5,0);
  for(unsigned order=0;order<8;++order){unsigned mode=order%4==1||order%4==2;probe_index_enable(mode);QueryPerformanceCounter(&a);
   for(unsigned i=0;i<20000;++i){probe_index_reset();begin();scan(used);}QueryPerformanceCounter(&b);
   printf("index_timing,%u,%u,%u,%u,%.9f\n",method,n,order,mode,1000.0*(b.QuadPart-a.QuadPart)/f.QuadPart);
  }
 }
 // No eligible indices: measure the added scanner guard on the constant path.
 for(unsigned n=4;n<=128;n*=4){build(0xb80,n,0);
  for(unsigned order=0;order<8;++order){unsigned mode=order%4==1||order%4==2;probe_index_enable(mode);QueryPerformanceCounter(&a);
   for(unsigned i=0;i<20000;++i){m(0x1ea4,0);begin();scan(used);}QueryPerformanceCounter(&b);
   printf("index_timing,%u,%u,%u,%u,%.9f\n",0xb80,n,order,mode,1000.0*(b.QuadPart-a.QuadPart)/f.QuadPart);
  }
 }
 VirtualFree(s_mem,0,MEM_RELEASE);return s_fail?1:0;
}
