/* Exercise the actual executor through its registered consumer capability.
 * No game or graphics driver is involved. Reference records are expanded by
 * the original path; compact records must agree byte for byte on every lane. */
#define main upstream_backend_main
#include "nv2a_ffp_backend_test.c"
#undef main
#include "nv2a_vsh_interp.h"
#include <windows.h>

typedef struct {
    uint32_t count,vertices,instructions,program[136][4],indices[65532];
    float constants[192][4],scale[4],legacy[4],inputs[21844][16][4];
    Nv2aSurface surface;Nv2aRenderState state;Nv2aTexture textures[4];
} Snapshot;
static Snapshot reference,observed;
static unsigned mode,calls,mask,expected_compact,bench_mode,accept=1;
static uint64_t checked_bytes,transport_bytes;
static float transport[21844*64];
static uint32_t transport_indices[65532];
static unsigned mask_lanes(unsigned bits){unsigned n=0;for(;bits;bits>>=1)n+=bits&1;return n;}

static int receive(const Nv2aSurface *s,const Nv2aBatch *b,const Nv2aProgramBatch *r) {
    ++calls;
    CHECK(!!r->compact_inputs==(expected_compact && mask!=0xFFFF));
    CHECK(r->vertex_count<=21844 && r->count<=65532);
    if(r->compact_inputs)CHECK(!r->inputs && r->input_mask==(mask?mask:1));
    else CHECK(r->inputs && !r->input_mask);
    if(bench_mode){
        size_t bytes=(size_t)r->vertex_count*(r->compact_inputs?mask_lanes(r->input_mask):16)*16;
        memcpy(transport,r->compact_inputs?r->compact_inputs:(const float *)r->inputs,bytes);
        memcpy(transport_indices,r->indices,r->count*4);transport_bytes+=bytes+r->count*4;
        return accept;
    }
    Snapshot *out=mode?&observed:&reference;memset(out,0,sizeof *out);
    out->count=r->count;out->vertices=r->vertex_count;out->instructions=r->instructions;
    memcpy(out->program,r->program,r->instructions*16);
    memcpy(out->indices,r->indices,r->count*4);memcpy(out->constants,r->constants,sizeof out->constants);
    memcpy(out->scale,r->scale,16);memcpy(out->legacy,r->legacy,16);
    out->surface=*s;out->state=*b->state;memcpy(out->textures,b->textures,sizeof out->textures);
    if(r->compact_inputs){const float *p=r->compact_inputs;
        for(unsigned v=0;v<r->vertex_count;++v)for(unsigned a=0;a<16;++a)if(r->input_mask&(1u<<a)){
            memcpy(out->inputs[v][a],p,16);p+=4;}
    } else memcpy(out->inputs,r->inputs,r->vertex_count*256);
    return accept;
}
static void capability(unsigned compact){
    expected_compact=compact;
    if(compact)nv2a_backend_register_compact_program_callback(receive);
    else nv2a_backend_register_program_callback(receive);
}
static void program(unsigned inputs){
    mask=inputs;unsigned instruction=0;
    for(unsigned a=0;a<16;++a)if(inputs&(1u<<a)){
        uint32_t words[4]={0,(1u<<21)|(a<<9)|0x1b,2u<<26,(15u<<12)|(1u<<11)};
        if(!(inputs&~((1u<<(a+1))-1)))words[3]|=1;
        nv2a_vsh_set_instruction(instruction++,words);
    }
    if(!inputs){uint32_t words[4]={0,(1u<<21)|0x1b,3u<<26,(15u<<12)|(1u<<11)|1};
        nv2a_vsh_set_instruction(0,words);}
    nv2a_vsh_set_start_slot(0);
}
static void submit(unsigned primitive,unsigned n,unsigned unique){
    m(0x17FC,primitive);
    for(unsigned i=0;i<n;++i)m(0x1808,i%unique);
    m(0x17FC,0);
}
static void attributes(unsigned scenario){
    for(unsigned a=0;a<16;++a){
        unsigned type=(scenario+a)%7,size=1+(scenario+a)%4;
        unsigned current=(scenario>>(a%5))&1;
        m(0x1720+a*4,0x2000+a*4);
        m(0x1760+a*4,current?0:type|(size<<4)|(64<<8));
        for(unsigned j=0;j<4;++j)mf(0x1A00+a*16+j*4,(float)(a*17+j+scenario)/8.0f);
    }
    for(unsigned i=0x2000;i<0xB000;i+=4)put32(i,0x3F000000u+(i*977u)^scenario*0x10001u);
    for(unsigned i=0;i<192;++i){float c[4]={(float)i,(float)scenario,-(float)i,1};nv2a_vsh_set_constant(i,c);}
}
static void compare(unsigned prim,unsigned n,unsigned unique){
    unsigned before=calls;mode=0;capability(0);submit(prim,n,unique);
    mode=1;capability(1);submit(prim,n,unique);
    CHECK(calls==before+2);
    CHECK(!memcmp(&reference,&observed,sizeof reference));
    checked_bytes+=sizeof reference;
}
static uint64_t hash_bytes(const void *data,size_t bytes){
    const unsigned char *p=data;uint64_t h=14695981039346656037ull;
    while(bytes--)h=(h^*p++)*1099511628211ull;return h;
}
static void benchmark(void){
    LARGE_INTEGER frequency,start,end;QueryPerformanceFrequency(&frequency);
    const unsigned masks[]={0x209,0xA5A5,0xFFFF};
    const unsigned vertex_counts[]={4,16,512},index_counts[]={9,48,1536};
    attributes(3);bench_mode=1;
    for(unsigned size=0;size<3;++size)for(unsigned workload=0;workload<3;++workload){
        unsigned vertices=vertex_counts[size],indices=index_counts[size],iterations=size<2?200000:10000;
        program(masks[workload]);
        for(unsigned pair=0;pair<3;++pair)for(unsigned order=0;order<2;++order){
            unsigned compact=order^(pair&1);capability(compact);transport_bytes=0;
            for(unsigned i=0;i<50;++i)submit(5,indices,vertices);
            unsigned before=calls;transport_bytes=0;QueryPerformanceCounter(&start);
            for(unsigned i=0;i<iterations;++i)submit(5,indices,vertices);
            QueryPerformanceCounter(&end);CHECK(calls==before+iterations);
            /* Expand after timing, so the measurement includes only the real
             * executor plus one owning memcpy and identical index transport. */
            memset(observed.inputs,0,vertices*256);
            if(compact&&mask!=0xFFFF){const float *p=transport;
                for(unsigned v=0;v<vertices;++v)for(unsigned a=0;a<16;++a)if(mask&(1u<<a)){
                    memcpy(observed.inputs[v][a],p,16);p+=4;}
            } else memcpy(observed.inputs,transport,vertices*256);
            printf("[COMPACT] {\"mask\":%u,\"pair\":%u,\"compact\":%u,\"batches\":%u,\"vertices\":%u,\"indices\":%u,\"ms\":%.6f,\"copied_bytes\":%llu,\"input_digest\":\"%016llX\",\"index_digest\":\"%016llX\"}\n",
                mask,pair,compact,iterations,vertices,indices,1000.0*(end.QuadPart-start.QuadPart)/frequency.QuadPart,
                (unsigned long long)transport_bytes,(unsigned long long)hash_bytes(observed.inputs,vertices*256),
                (unsigned long long)hash_bytes(transport_indices,indices*4));
        }
    }
}
int main(int argc,char **argv){
    _putenv_s("RECOMP_STRIP_ALT_WINDING","1");
    if(upstream_backend_main())return 1;
    nv2a_backend_register(&s_backend);m(0x1E94,2);m(0x1E98,0);m(0x02A4,0);
    if(argc>1&&!strcmp(argv[1],"--bench")){benchmark();return s_fail?1:0;}
    for(unsigned scenario=0;scenario<128;++scenario){
        attributes(scenario);
        for(unsigned layout=0;layout<20;++layout){
            program(layout==0?0:layout==1?0xFFFF:layout<18?1u<<(layout-2):layout==18?0x209:0xA5A5);
            for(unsigned prim=5;prim<=7;++prim)compare(prim,9,4);
        }
    }
    // No stale unused lanes when switching full/compact and dense/sparse plans.
    attributes(0);program(0xFFFF);compare(5,1536,512);program(1);compare(5,1536,512);
    // Inline-array and immediate methods use temporary executor layouts. Both
    // registrations must see the same data and restore the original formats.
    for(unsigned immediate=0;immediate<2;++immediate){
        for(unsigned a=0;a<16;++a)m(0x1760+a*4,(a==0||a==3)?2|(4<<4)|(32<<8):0);
        program(9);unsigned previous=calls;
        for(mode=0;mode<2;++mode){
            capability(mode);m(0x17FC,5);
            for(unsigned v=0;v<3;++v){
                if(immediate){for(unsigned j=0;j<4;++j)mf(0x1A30+j*4,(float)(v+j));
                    for(unsigned j=0;j<4;++j)mf(0x1A00+j*4,(float)(v*7+j));}
                else for(unsigned j=0;j<8;++j)mf(0x1818,(float)(v*7+j));
            }
            m(0x17FC,0);
        }
        CHECK(calls==previous+2);CHECK(!memcmp(&reference,&observed,sizeof reference));checked_bytes+=sizeof reference;
        compare(5,9,4);
    }
    // Maximum batch/triangle-list capacities and hash collisions, using current
    // attributes so no deliberately large index addresses the 64-KiB fixture.
    for(unsigned a=0;a<16;++a)m(0x1760+a*4,0);
    program(0x209);compare(6,21844,21844);compare(7,21844,21844);
    observed.inputs[0][0][0]+=1;CHECK(memcmp(&reference,&observed,sizeof reference)!=0);
    // Unregistering and ordinary registration revoke compact capability.
    unsigned before=calls;nv2a_backend_register(&s_backend);submit(5,3,3);CHECK(calls==before);
    capability(0);mode=0;submit(5,3,3);CHECK(calls==before+1);
    // A nondegenerate, in-front triangle makes rejected-handoff fallback
    // observable; the preceding all-current capacity fixture is degenerate.
    program(1);m(0x1720,0x2000);m(0x1760,2|(4<<4)|(16<<8));
    {const float zero[4]={0};nv2a_vsh_set_constant(59,zero);}
    for(unsigned i=0;i<3;++i){putf(0x2000+i*16,i==1?32:8);putf(0x2004+i*16,i==2?32:8);
        putf(0x2008+i*16,100);putf(0x200C+i*16,1);}
    capability(1);accept=0;before=s_be.draws;submit(5,3,3);nv2a_pb_exec_flush();CHECK(s_be.draws>before);
    accept=1;before=calls;
    m(0x1E98,1);submit(5,3,3);m(0x1E98,0);
    m(0x02A4,1);submit(5,3,3);m(0x02A4,0);CHECK(calls==before);
    printf("compact input equivalence: calls=%u compared_bytes=%llu failures=%d\n",calls,(unsigned long long)checked_bytes,s_fail);
    return s_fail?1:0;
}
