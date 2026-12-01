/* Observe actual walker state and compare every delivered word/GET publication
 * with its optional survey enabled and disabled. No renderer or title assets. */
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint8_t memory[65536];
static volatile uint32_t get_register;
static uint32_t events[4096][4],reference_events[4096][4];
static unsigned event_count,bench_mode,checks,failures;
static uint64_t delivery_digest,submits;
ptrdiff_t xbox_GetMemoryOffset(void){return (ptrdiff_t)memory-(ptrdiff_t)0x80000000u;}
volatile uint32_t *xbox_Nv2aRegPtr(uint32_t at){return at==0x800044?&get_register:NULL;}
__declspec(noinline) void nv2a_pb_exec_method(uint32_t sub,uint32_t method,uint32_t param){
    if(!bench_mode&&event_count<4096){events[event_count][0]=sub;events[event_count][1]=method;events[event_count][2]=param;events[event_count][3]=get_register;}
    ++event_count;delivery_digest=(delivery_digest^((uint64_t)sub<<48)^((uint64_t)method<<32)^param)*1099511628211ull;
}
__declspec(noinline) int nv2a_pb_exec_constant_word(uint32_t method,uint32_t param){(void)method;(void)param;return 0;}
unsigned nv2a_pb_exec_register_span(unsigned s,unsigned m,const uint32_t *p,unsigned n){(void)s;(void)m;(void)p;(void)n;return 0;}
unsigned nv2a_pb_exec_run(unsigned s,unsigned m,int ni,const uint32_t *p,unsigned n){(void)s;(void)m;(void)ni;(void)p;(void)n;return 0;}
void nv2a_pb_exec_submit(void){++submits;}
void nv2a_pb_exec_report(void){}
void xbox_Nv2aAckBusyBits(void){}
void nv2a_pb_exec_walk_begin(void){}
#include "nv2a_pb_scan.c"
#define CHECK(x) do{++checks;if(!(x)){if(++failures<10)printf("FAIL %u %s\n",__LINE__,#x);}}while(0)
static uint32_t make_stream(void){
    uint32_t at=0x1000;
    for(unsigned sub=0;sub<8;++sub){
        uint32_t header=(512u<<18)|(sub<<13)|0x100;memcpy(memory+at,&header,4);at+=4;
        for(unsigned n=0;n<512;++n){uint32_t value=(sub*512+n)*977u^0x37ab45cd;memcpy(memory+at,&value,4);at+=4;}
    }
    return at;
}
static void reset(unsigned survey){
    s_scan_enabled=survey;s_exec_enabled=1;s_seen_count=0;memset(s_seen,0,sizeof s_seen);memset(s_seen_slot,0,sizeof s_seen_slot);
    event_count=0;delivery_digest=14695981039346656037ull;submits=0;
    s_tot_words=s_tot_unknown=s_tot_jumps=s_tot_calls=s_tot_segments=0;
    get_register=0x1000;nv2a_pb_resync(0x1000);
}
static void walk(unsigned segment,uint32_t end){
    if(segment)nv2a_pb_scan_segment(0x80001000u,0x80000000u+end);
    else {get_register=0x1000;nv2a_pb_resync(0x1000);nv2a_pb_scan(end);}
}
static void measure(unsigned survey,unsigned segment,unsigned round,uint32_t end){
    LARGE_INTEGER frequency,begin,finish;QueryPerformanceFrequency(&frequency);
    reset(survey);walk(segment,end);event_count=0;delivery_digest=14695981039346656037ull;submits=0;
    QueryPerformanceCounter(&begin);for(unsigned n=0;n<5000;++n)walk(segment,end);QueryPerformanceCounter(&finish);
    printf("{\"survey\":%u,\"segment\":%u,\"round\":%u,\"commands\":%u,\"submits\":%llu,\"digest\":\"%016llx\",\"ms\":%.6f}\n",survey,segment,round,event_count,(unsigned long long)submits,(unsigned long long)delivery_digest,(finish.QuadPart-begin.QuadPart)*1000.0/frequency.QuadPart);
}
int main(int argc,char **argv){
    _putenv_s("RECOMP_PB_WALK","dma");uint32_t end=make_stream();
    for(unsigned segment=0;segment<2;++segment){uint64_t expected=0;
        for(int survey=1;survey>=0;--survey){
            reset((unsigned)survey);walk(segment,end);CHECK(event_count==4096);CHECK(submits==1);CHECK(s_tot_unknown==0);
            CHECK(s_seen_count==(survey?4096:0));
            for(unsigned sub=0;sub<8;++sub)for(unsigned n=0;n<512;++n){
                unsigned slot=s_seen_slot[sub][(0x100+n*4)/4];CHECK(survey?(slot>0&&s_seen[slot-1].count==1):slot==0);}
            if(survey){memcpy(reference_events,events,sizeof events);expected=delivery_digest;}
            else {CHECK(delivery_digest==expected);CHECK(!memcmp(events,reference_events,sizeof events));}
            if(!segment)CHECK(get_register==end);
        }
        /* An altered parameter must be detected without changing delivery size. */
        memory[0x1004]^=1;reset(0);walk(segment,end);CHECK(event_count==4096&&delivery_digest!=expected);memory[0x1004]^=1;
    }
    printf("{\"checks\":%u,\"failures\":%u}\n",checks,failures);if(failures)return 1;
    if(argc==2&&!strcmp(argv[1],"--bench")){bench_mode=1;
        for(unsigned segment=0;segment<2;++segment)for(unsigned round=0;round<3;++round)for(unsigned order=0;order<2;++order)
            measure(order^(round&1),segment,round,end);}
    return 0;
}

/* Isolated fixture: no runtime service is installed. */
void punisher_pfb_service_scope(int open) {(void)open;}
