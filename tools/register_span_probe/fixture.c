#define main upstream_main
#include "nv2a_ffp_backend_test.c"
#undef main
#include <windows.h>
unsigned probe_register_span(unsigned,unsigned,const uint32_t*,unsigned);
uint32_t probe_register_snapshot(uint32_t*);
static uint32_t expected[2048],observed[2048],words[128];
static void baseline(void){for(unsigned i=0;i<128;++i)m(0x480+4*i,0xfeed0000+i);}
static void reference(unsigned start,unsigned count){for(unsigned i=0;i<count;++i)m(start+4*i,words[i]);}
int main(void){
    if(upstream_main())return 1;
    unsigned cases=0;
    for(unsigned start=0;start<128;++start)for(unsigned count=1;count<=128-start;++count){
        for(unsigned i=0;i<count;++i)words[i]=(0x9e3779b9u*(i+1))^(start<<16)^count;
        baseline();uint32_t before=probe_register_snapshot(observed);
        reference(0x480+start*4,count);uint32_t delta=probe_register_snapshot(expected)-before;
        baseline();before=probe_register_snapshot(observed);
        CHECK(probe_register_span(0,0x480+start*4,words,count)==count);
        CHECK(probe_register_snapshot(observed)-before==delta);
        CHECK(!memcmp(expected,observed,sizeof expected));++cases;
    }
    probe_register_snapshot(expected);
    CHECK(!probe_register_span(1,0x480,words,16));
    CHECK(!probe_register_span(0,0x47c,words,16));
    CHECK(!probe_register_span(0,0x481,words,16));
    CHECK(!probe_register_span(0,0x680,words,1));
    CHECK(!probe_register_span(0,0x67c,words,2));
    CHECK(!probe_register_span(0,0x480,words,0));
    CHECK(!probe_register_span(0,0x480,NULL,1));
    probe_register_snapshot(observed);CHECK(!memcmp(expected,observed,sizeof expected));
    if(s_fail)return 1;
    printf("span_equivalence_cases=%u all_register_bytes=%u\n",cases,(unsigned)sizeof expected);
    LARGE_INTEGER frequency,a,b;QueryPerformanceFrequency(&frequency);
    const unsigned sizes[]={1,4,12,16,32,64,128};
    for(unsigned size=0;size<sizeof sizes/sizeof sizes[0];++size){
        unsigned n=sizes[size],iterations=100000;
        for(unsigned order=0;order<8;++order){
            unsigned candidate=(order%4==1||order%4==2);
            QueryPerformanceCounter(&a);
            for(unsigned i=0;i<iterations;++i){
                words[0]=i;
                if(candidate)probe_register_span(0,0x480,words,n);else reference(0x480,n);
            }
            QueryPerformanceCounter(&b);probe_register_snapshot(observed);
            CHECK(observed[0x480/4]==iterations-1);
            printf("timing,%u,%u,%u,%.9f\n",n,order,candidate,1000.0*(b.QuadPart-a.QuadPart)/frequency.QuadPart);
        }
    }
    return s_fail?1:0;
}
