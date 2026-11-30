#define main upstream_backend_main
#include "nv2a_ffp_backend_test.c"
#undef main
#include "nv2a_vsh_interp.h"
#include <windows.h>

static Nv2aVertex captured[12];
static unsigned captured_count;
static unsigned capture_calls;
static unsigned program_calls,program_accept;
static unsigned program_expected_count=9;
static unsigned expected_near_clip=1;
static const unsigned *program_expected_indices;
static int capture_program(const Nv2aSurface *s,const Nv2aBatch *b,const Nv2aProgramBatch *raw) {
    (void)s;(void)b;++program_calls;
    CHECK(raw->count==program_expected_count && raw->instructions==2);
    CHECK(raw->vertex_count==4 && raw->indices);
    if(program_expected_count==9)CHECK(raw->inputs[raw->indices[0]][0][0]==12 && raw->inputs[raw->indices[3]][0][0]==8 && raw->inputs[raw->indices[6]][0][0]==12);
    else for(unsigned i=0;i<6;++i)CHECK(raw->indices[i]==program_expected_indices[i]);
    CHECK(raw->inputs[0][1][3]==1); // current attribute, not a memory array
    CHECK(raw->constants[0][0]==0);
    CHECK(raw->scale[3]==(float)expected_near_clip);
    return program_accept;
}
static void capture(const Nv2aSurface *s,const Nv2aBatch *b) {
    (void)s;++capture_calls;captured_count=b->count;
    if(captured_count<=12)memcpy(captured,b->vertices,captured_count*sizeof *captured);
}
static const Nv2aBackend capture_backend={be_clear,capture,be_flip};
static const unsigned indices[]={0,1,2,256,1,2,0,1,2};
static void draw_repeated(void) {
    captured_count=0;m(0x17FC,5);
    for(unsigned i=0;i<9;++i)m(0x1808,indices[i]);
    m(0x17FC,0);CHECK(captured_count==9);
}
static void transport_bench(void) {
    // Executor CPU transport only: a validating callback receives the result;
    // no host renderer, driver, GPU or game code participates in these timings.
    const unsigned iterations=50000;
    LARGE_INTEGER frequency,start,end;QueryPerformanceFrequency(&frequency);
    double fixed[3],program[3];uint64_t digest=14695981039346656037ull;
    for(unsigned round=0;round<3;++round)for(unsigned kind=0;kind<2;++kind){
        m(0x1E94,kind?2:0);m(0x1E98,0);m(0x02A4,0);nv2a_backend_register(&capture_backend);
        if(kind)nv2a_backend_register_program_callback(capture_program);
        program_accept=1;program_expected_count=9;
        unsigned before=kind?program_calls:capture_calls;
        QueryPerformanceCounter(&start);
        for(unsigned draw=0;draw<iterations;++draw){
            m(0x17FC,5);for(unsigned i=0;i<9;++i)m(0x1808,indices[i]);m(0x17FC,0);
        }
        QueryPerformanceCounter(&end);
        CHECK((kind?program_calls:capture_calls)-before==iterations);
        (kind?program:fixed)[round]=1000.0*(end.QuadPart-start.QuadPart)/frequency.QuadPart;
        if(!kind){CHECK(captured_count==9 && captured[0].x==16 && captured[3].x==12);
            const unsigned char *bytes=(const unsigned char *)captured;
            for(unsigned i=0;i<9*sizeof captured[0];++i)digest=(digest^bytes[i])*1099511628211ull;}
    }
    printf("{\"scope\":\"executor CPU transport, synthetic validating sink\",\"batches\":%u,\"fixed_ms\":[%.6f,%.6f,%.6f],\"program_ms\":[%.6f,%.6f,%.6f],\"fixed_digest\":\"%016llX\",\"failures\":%d}\n",
        iterations,fixed[0],fixed[1],fixed[2],program[0],program[1],program[2],(unsigned long long)digest,s_fail);
}
int main(int argc,char **argv) {
    int capture_fallback=argc>1 && !strcmp(argv[1],"--capture-fallback");
    if(capture_fallback){char folder[MAX_PATH],trigger[MAX_PATH];
        if(!GetTempPathA(sizeof folder,folder)||!GetTempFileNameA(folder,"pvc",0,trigger))return 2;
        remove(trigger);_putenv_s("PUNISHER_VERTEX_CAPTURE",trigger);_putenv_s("PUNISHER_VERTEX_TRIGGER",trigger);}
    if(argc>1 && !strcmp(argv[1],"--clip-disabled")){
        _putenv_s("RECOMP_CLIP_NEAR_Z","0");expected_near_clip=0;}
    if(argc>1 && !strcmp(argv[1],"--strip"))_putenv_s("RECOMP_STRIP_ALT_WINDING","1");
    if(argc>1 && strcmp(argv[1],"--transport-bench"))_putenv_s("RECOMP_XF_CACHE","0");
    if(upstream_backend_main())return 1;
    nv2a_backend_register(&capture_backend);
    m(0x0208,8);m(0x0200,64<<16);m(0x0204,64<<16);m(0x020C,(256<<16)|256);
    m(0x0314,0);m(0x0328,0);m(0x1E94,0);m(0x1E98,0);
    const float matrix[16]={1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1};
    for(unsigned i=0;i<16;++i)mf(0x0680+i*4,matrix[i]);
    const float zero[4]={0};nv2a_vsh_set_constant(59,zero);
    m(0x1720,0x2000);m(0x1760,2|(4<<4)|(16<<8));
    const unsigned ids[]={0,1,2,256};
    for(unsigned i=0;i<4;++i) {
        unsigned at=0x2000+ids[i]*16;
        putf(at,i==1?30:5+i);putf(at+4,i==2?30:5);putf(at+8,1);putf(at+12,1);
    }
    draw_repeated();
    CHECK(captured[0].x==5 && captured[3].x==8 && captured[6].x==5);
    CHECK(!memcmp(&captured[0],&captured[6],sizeof captured[0]));
    // A fresh draw must see both changed vertex memory and changed state.
    putf(0x2000,12);mf(0x068C,4);draw_repeated();
    CHECK(captured[0].x==16 && captured[3].x==12 && captured[6].x==16);

    // MOV oPos,v0; ADD c[0].x,c[0].x,v1.w. Repeated indices must still
    // execute every side effect when context writes are enabled.
    uint32_t position[4]={0,1u<<21,(2u<<26),0xF800};
    position[1]|=0x1B;
    uint32_t increment[4]={0,(3u<<21)|(1u<<9),(3u<<26)|(0xFFu<<2),(2u<<28)|(8u<<12)|1};
    nv2a_vsh_set_instruction(0,position);nv2a_vsh_set_instruction(1,increment);
    nv2a_vsh_set_start_slot(0);nv2a_vsh_set_constant(0,zero);
    m(0x1764,0);mf(0x1A10,0);mf(0x1A14,0);mf(0x1A18,0);mf(0x1A1C,1);
    m(0x1E94,2);m(0x1E98,1);draw_repeated();
    CHECK(nv2a_vsh_constant(0)[0]==9);
    m(0x1E98,0);nv2a_vsh_set_constant(0,zero);draw_repeated();
    CHECK(nv2a_vsh_constant(0)[0]==0);
    CHECK(captured[0].x==12 && captured[3].x==8 && captured[6].x==12);
    nv2a_backend_register_program_callback(capture_program);
    if(capture_fallback){draw_repeated();CHECK(program_calls==0 && captured[0].x==12);
        puts("Configured diagnostic capture retains scalar execution while its trigger is absent");return s_fail?1:0;}
    draw_repeated();CHECK(program_calls==1); // rejected handoff runs the normal CPU path
    program_accept=1;captured_count=0;m(0x17FC,5);
    for(unsigned i=0;i<9;++i)m(0x1808,indices[i]);
    m(0x17FC,0);CHECK(program_calls==2 && captured_count==0);
    m(0x1E98,1);draw_repeated();CHECK(program_calls==2);CHECK(nv2a_vsh_constant(0)[0]==9);
    m(0x1E98,0);nv2a_vsh_set_constant(0,zero);m(0x02A4,1);draw_repeated();CHECK(program_calls==2);
    m(0x02A4,0);nv2a_backend_register(&capture_backend);draw_repeated();CHECK(program_calls==2);
    if(argc>1 && !strcmp(argv[1],"--strip")) {
        static const unsigned strip[6]={0,1,2,2,1,3},fan[6]={0,1,2,0,2,3};
        nv2a_backend_register_program_callback(capture_program);program_expected_count=6;
        for(unsigned prim=6;prim<=7;++prim) {
            program_expected_indices=prim==6?strip:fan;m(0x17FC,prim);
            for(unsigned i=0;i<4;++i)m(0x1808,indices[i]);m(0x17FC,0);
        }
        CHECK(program_calls==4);
    }
    if(argc>1 && !strcmp(argv[1],"--transport-bench"))transport_bench();
    printf("vertex reuse checks: %d failures\n",s_fail);
    return s_fail?1:0;
}
