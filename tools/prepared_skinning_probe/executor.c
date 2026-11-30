#define main upstream_backend_main
#include "nv2a_ffp_backend_test.c"
#undef main
#include "fixture_setup.h"
#include <windows.h>
void probe_skin_select(int,int);
unsigned probe_skin_refreshes(void);
static Nv2aVertex captured[64];static uint32_t captured_count;
static void capture(const Nv2aSurface *surface,const Nv2aBatch *batch){
    (void)surface;CHECK(batch->count<=64);captured_count=batch->count;
    if(batch->count<=64)memcpy(captured,batch->vertices,batch->count*sizeof captured[0]);
}
static const Nv2aBackend capture_backend={be_clear,capture,be_flip};
static void strip(unsigned n){
    captured_count=0;
    m(0x17fc,6);for(unsigned v=0;v<n;++v)m(0x1808,v%3);m(0x17fc,0);
}
static uint64_t digest(const void *data,size_t bytes){
    const unsigned char *p=data;uint64_t h=14695981039346656037ull;
    while(bytes--)h=(h^*p++)*1099511628211ull;return h;
}
int main(int argc,char **argv){
    int bench=argc==2&&!strcmp(argv[1],"--bench");if(argc>1&&!bench)return 2;
    if(upstream_backend_main())return 1;
    nv2a_backend_register(&capture_backend);
    m(0x0208,8);m(0x0200,64<<16);m(0x0204,64<<16);m(0x020c,(256<<16)|256);
    unsigned comparisons=0,negative=0;
    if(!bench){
        for(unsigned sample=1;sample<=128;++sample)for(unsigned mode=1;mode<7;++mode){
            for(unsigned enabled=0;enabled<2;++enabled){
                probe_skin_select(enabled,0);setup(mode,sample);
                for(unsigned mutation=0;mutation<128;++mutation){
                    unsigned method=0x480+mutation*4;
                    mf(method,.015625f*(float)((int)((sample+mutation)%31)-15));
                    strip(4);
                    // Keep every intermediate output, so stale values cannot be
                    // hidden by another write before the final comparison.
                    static Nv2aVertex reference[128][64];static uint32_t counts[128];
                    if(!enabled){memcpy(reference[mutation],captured,captured_count*sizeof captured[0]);counts[mutation]=captured_count;}
                    else {CHECK(captured_count==counts[mutation]);CHECK(!memcmp(reference[mutation],captured,captured_count*sizeof captured[0]));++comparisons;}
                }
            }
        }
        // Negative control: omit invalidation after a known visible position edit.
        for(unsigned broken=0;broken<2;++broken){probe_skin_select(1,broken);setup(6,0);strip(3);mf(0x048c,7);strip(3);
            static Nv2aVertex reference[64];if(!broken)memcpy(reference,captured,captured_count*sizeof captured[0]);else negative=captured_count&&memcmp(reference,captured,captured_count*sizeof captured[0])!=0;}
        CHECK(negative);printf("{\"exact_comparisons\":%u,\"stale_control_detected\":%u,\"failures\":%d}\n",comparisons,negative,s_fail);
    }else{
        LARGE_INTEGER frequency,start,end;QueryPerformanceFrequency(&frequency);
        const unsigned sizes[]={3,4,6},periods[]={1,6,16,256};
        for(unsigned pair=0;pair<3;++pair)for(unsigned mode=1;mode<=6;mode+=5)
            for(unsigned size=0;size<3;++size)for(unsigned period=0;period<4;++period)for(unsigned order=0;order<2;++order){
                unsigned cached=order^(pair&1),n=sizes[size],reuse=periods[period],iterations=60000;
                probe_skin_select(cached,0);setup(mode,0);strip(n);
                QueryPerformanceCounter(&start);
                for(unsigned batch=0;batch<iterations;++batch){
                    if(batch%reuse==0){mf(0x048c,.125f*(batch/reuse%7));mf(0x0580,1+.03125f*(batch/reuse%5));}
                    strip(n);
                }
                QueryPerformanceCounter(&end);
                printf("{\"pair\":%u,\"mode\":%u,\"indices\":%u,\"reuse\":%u,\"cached\":%u,\"batches\":%u,\"refreshes\":%u,\"ms\":%.6f,\"digest\":\"%016llx\"}\n",
                    pair,mode,n,reuse,cached,iterations,probe_skin_refreshes(),1000.*(end.QuadPart-start.QuadPart)/frequency.QuadPart,(unsigned long long)digest(captured,captured_count*sizeof captured[0]));
            }
    }
    return s_fail?1:0;
}
