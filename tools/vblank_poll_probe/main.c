/* Isolated real-runtime acknowledgement and QPC comparison, no title data. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void *g_nv2a_memory;
static volatile LONG g_vbl_ack_owned,g_vbl_tick_busy,g_vbl_ack_seen_ms;
enum {VBL_ACK_LATE_MS=1000};
static int timing;
static int s_ack_poll_reference;
static long long fixed_clock;
static unsigned queries,checks,failures;
#include "functions.h"
#define CHECK(x) do{++checks;if(!(x)){if(++failures<=8)printf("FAIL %u %s\n",__LINE__,#x);}}while(0)
static uint32_t random_word(void){static uint32_t s=0x97a3e52d;s^=s<<13;s^=s>>17;s^=s<<5;return s;}
static double measure(void(*ack)(int),unsigned count){
    LARGE_INTEGER frequency,begin,end;QueryPerformanceFrequency(&frequency);
    QueryPerformanceCounter(&begin);for(unsigned i=0;i<count;++i)ack(i&1);QueryPerformanceCounter(&end);
    return (end.QuadPart-begin.QuadPart)*1000.0/frequency.QuadPart;
}
int main(void){
    enum{BYTES=0x601000,N=6};
    uint8_t *reference=malloc(BYTES),*candidate=malloc(BYTES);if(!reference||!candidate)return 2;
    memset(reference,0xa5,BYTES);memcpy(candidate,reference,BYTES);
    /* Boundary ages include unsigned wrap; unrelated words retain sentinels.
     * Helpers are the extracted runtime code, not a duplicated implementation. */
    const uint32_t ages[]={0,1,999,1000,1001,0x7fffffff,0xffffffff};
    uint64_t reference_queries=0,candidate_queries=0;
    for(unsigned iteration=0;iteration<2048;++iteration)for(unsigned flags=0;flags<16;++flags)for(unsigned age=0;age<sizeof ages/sizeof ages[0];++age){
        s_ack_poll_reference=flags>>3;
        g_vbl_ack_owned=flags&1;g_vbl_tick_busy=(flags>>1)&1;
        g_vbl_ack_seen_ms=(LONG)(0xfffffff0u+(iteration&31));fixed_clock=(uint32_t)g_vbl_ack_seen_ms+ages[age];
        for(unsigned i=0;i<N;++i){uint32_t v=random_word();*(uint32_t*)(reference+NV2A_ACK[i].offset)=v;*(uint32_t*)(candidate+NV2A_ACK[i].offset)=v;}
        unsigned flip=(flags>>2)&1;
        g_nv2a_memory=reference;queries=0;reference_ack(flip);reference_queries+=queries;
        CHECK(queries==(flip?5:6));
        g_nv2a_memory=candidate;queries=0;candidate_ack(flip);candidate_queries+=queries;CHECK(queries==(s_ack_poll_reference?(flip?5:6):2));
        for(unsigned i=0;i<N;++i)CHECK(*(uint32_t*)(reference+NV2A_ACK[i].offset)==*(uint32_t*)(candidate+NV2A_ACK[i].offset));
    }
    CHECK(!memcmp(reference,candidate,BYTES));
    /* Deliberately clearing a held vblank bit must be visible to the oracle. */
    s_ack_poll_reference=0;g_vbl_ack_owned=1;g_vbl_tick_busy=1;
    *(uint32_t*)(reference+NV2A_ACK_PMC_INTR_0)=NV2A_ACK_PMC_INTR_PCRTC;
    *(uint32_t*)(candidate+NV2A_ACK_PMC_INTR_0)=NV2A_ACK_PMC_INTR_PCRTC;
    g_nv2a_memory=reference;reference_ack(0);g_vbl_ack_owned=0;
    g_nv2a_memory=candidate;candidate_ack(0);
    CHECK(*(uint32_t*)(reference+NV2A_ACK_PMC_INTR_0)!=*(uint32_t*)(candidate+NV2A_ACK_PMC_INTR_0));
    printf("{\"checks\":%u,\"failures\":%u,\"reference_queries\":%llu,\"candidate_queries\":%llu}\n",checks,failures,(unsigned long long)reference_queries,(unsigned long long)candidate_queries);
    if(failures)return 1;
    timing=1;g_vbl_ack_owned=1;g_vbl_tick_busy=0;g_vbl_ack_seen_ms=(LONG)native_clock_ms();
    memset(candidate,0,BYTES);g_nv2a_memory=candidate;
    for(unsigned round=0;round<3;++round){
        double a,b;
        if(round&1){b=measure(candidate_ack,1000000);a=measure(reference_ack,1000000);}
        else{a=measure(reference_ack,1000000);b=measure(candidate_ack,1000000);}
        printf("{\"round\":%u,\"polls\":1000000,\"reference_ms\":%.6f,\"candidate_ms\":%.6f,\"ratio\":%.6f}\n",round,a,b,a/b);
    }
    free(reference);free(candidate);return 0;
}
