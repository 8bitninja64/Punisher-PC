#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern ptrdiff_t probe_memory_offset;
extern ptrdiff_t xbox_GetMemoryOffset(void);
static struct { unsigned inline_active,inline_count;uint32_t inline_buf[2048]; } s_gpu;
#include "functions.h"
static unsigned checks,failures;
static uint32_t state=0x184abd23;
static uint32_t random_word(void){state^=state<<13;state^=state>>17;state^=state<<5;return state;}
#define CHECK(x) do{++checks;if(!(x)){if(++failures<12)printf("FAIL %u %s\n",__LINE__,#x);}}while(0)
static void compare(const VertexAttr *a,uint32_t index){
    struct {uint32_t before;float out[4];uint32_t after;} ref={0xdeadbeef,{9,8,7,6},0xa73fc012},cand=ref;
    int r=reference_fetch(a,index,ref.out),c=candidate_fetch(a,index,cand.out);
    CHECK(r==c);CHECK(!memcmp(&ref,&cand,sizeof ref));CHECK(ref.before==0xdeadbeef&&ref.after==0xa73fc012);
}
static uint64_t hash(const void *p,size_t bytes){const unsigned char *b=p;uint64_t h=14695981039346656037ull;while(bytes--)h=(h^*b++)*1099511628211ull;return h;}
typedef int(*Fetch)(const VertexAttr*,uint32_t,float*);
static float outputs[1024][4];
static void measure(const char *label,Fetch fetch,unsigned mode,unsigned round,VertexAttr a,unsigned inlined){
    LARGE_INTEGER frequency,begin,end;QueryPerformanceFrequency(&frequency);
    s_gpu.inline_active=inlined;s_gpu.inline_count=2048;
    uint64_t successes=0;unsigned calls=4194304;
    for(unsigned j=0;j<1024;++j)fetch(&a,j&63,outputs[j]);
    QueryPerformanceCounter(&begin);
    for(unsigned j=0;j<calls;++j)successes+=fetch(&a,j&63,outputs[j&1023]);
    QueryPerformanceCounter(&end);
    printf("{\"workload\":\"%s\",\"candidate\":%u,\"round\":%u,\"calls\":%u,\"ms\":%.6f,\"successes\":%llu,\"digest\":\"%016llx\"}\n",label,mode,round,calls,(end.QuadPart-begin.QuadPart)*1000.0/frequency.QuadPart,(unsigned long long)successes,(unsigned long long)hash(outputs,sizeof outputs));
}
int main(void){
    size_t reserve=(size_t)XBOX_CONTIG_BASE+XBOX_CONTIG_SIZE+65536;
    uint8_t *mem=VirtualAlloc(NULL,reserve,MEM_RESERVE,PAGE_NOACCESS);if(!mem)return 2;
    const size_t starts[]={0,XBOX_CONTIG_SIZE-65536,(size_t)XBOX_CONTIG_BASE,(size_t)XBOX_CONTIG_BASE+XBOX_CONTIG_SIZE-65536};
    for(unsigned n=0;n<4;++n){if(!VirtualAlloc(mem+starts[n],65536,MEM_COMMIT,PAGE_READWRITE))return 3;
        for(unsigned j=0;j<65536;j+=4){uint32_t word=random_word();memcpy(mem+starts[n]+j,&word,4);}}
    probe_memory_offset=(ptrdiff_t)mem;
    for(unsigned j=0;j<2048;++j)s_gpu.inline_buf[j]=random_word();
    for(unsigned type=0;type<16;++type)for(unsigned size=0;size<16;++size)for(unsigned stride=0;stride<4;++stride){
        VertexAttr a={4096,type,size,stride?stride*16:0};
        for(unsigned j=0;j<64;++j)compare(&a,j);
        a.offset+=XBOX_CONTIG_BASE;for(unsigned j=0;j<16;++j)compare(&a,j);
        a.offset=0;compare(&a,0);compare(&a,UINT32_MAX);
        a.offset=4096;compare(&a,UINT32_MAX);a.stride=UINT32_MAX;compare(&a,UINT32_MAX);
        /* Actual guarded ends catch a widened float read beyond the validated
         * element, including three-lane values ending exactly at the boundary. */
        a.stride=16;uint32_t bytes=attr_elem_bytes(&a);
        for(unsigned region=0;region<2;++region){uint32_t end=XBOX_CONTIG_SIZE+(region?XBOX_CONTIG_BASE:0);
            for(int delta=-1;delta<=1;++delta){a.offset=end-bytes+delta;compare(&a,0);}}
        s_gpu.inline_active=1;s_gpu.inline_count=128;a.offset=0;a.stride=stride?stride*16:0;
        for(unsigned j=0;j<40;++j)compare(&a,j);
        s_gpu.inline_active=0;
    }
    /* Preserve every float bit, including sNaN/qNaN, infinities and signed zero. */
    const uint32_t bits[]={0,0x80000000,0x7f800000,0xff800000,0x7fc12345,0x7fa12345,1,0x80000001,0x7f7fffff};
    for(unsigned n=0;n<65536;++n){uint32_t values[4];for(unsigned j=0;j<4;++j)values[j]=n<9?bits[(n+j)%9]:random_word();
        memcpy(mem+4096,values,16);for(unsigned size=1;size<=4;++size){VertexAttr a={4096,2,size,16};compare(&a,0);
            float out[4];CHECK(candidate_fetch(&a,0,out)==1);CHECK(!memcmp(out,values,size*4));}}
    /* A deliberately changed output must fail the byte oracle. */
    {VertexAttr a={4096,2,4,16};float x[4],y[4];reference_fetch(&a,0,x);candidate_fetch(&a,0,y);((uint32_t*)y)[2]^=1;CHECK(memcmp(x,y,16)!=0);}
    printf("{\"checks\":%u,\"failures\":%u}\n",checks,failures);if(failures)return 1;
    const struct{const char *name;unsigned type,size,inline_active;} work[]={
        {"float1",2,1,0},{"float2",2,2,0},{"float3",2,3,0},{"float4",2,4,0},
        {"color",0,4,0},{"ubyte4",4,4,0},{"short3",1,3,0},{"packed_normal",6,3,0},
        {"absent",2,0,0},{"inline_float3",2,3,1}};
    for(unsigned k=0;k<sizeof work/sizeof work[0];++k)for(unsigned round=0;round<3;++round)for(unsigned order=0;order<2;++order){
        unsigned mode=order^(round&1);VertexAttr a={work[k].inline_active?0:4096,work[k].type,work[k].size,16};
        measure(work[k].name,mode?candidate_fetch:reference_fetch,mode,round,a,work[k].inline_active);}
    VirtualFree(mem,0,MEM_RELEASE);return 0;
}
