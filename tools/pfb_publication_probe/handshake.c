/* Actual privately extracted guest routines, deterministic synthetic GPU/kernel
 * boundaries. No claim that a simulated successful wait is a real event. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static uint32_t mem[0x1000000/4];
static uint32_t eax,ebx,ecx,edx,esi,edi,esp,g_esp,g_ebp,g_seh_ebp;
static unsigned accesses,checks,failures,flushes,waits,missed;
static unsigned post_get,event_available,off_ring;
#define CHECK(x) do{++checks;if(!(x)){++failures;printf("FAIL %d %s\n",__LINE__,#x);}}while(0)
static uint32_t *at(uint32_t address){
    address&=0x7fffffff;
    if(++accesses>1000000 || address>=sizeof(mem) || (address&3)){fprintf(stderr,"invalid/unbounded guest access %x\n",address);exit(2);}
    return &mem[address/4];
}
#define MEM32(a) (*at(a))
#define PUSH32(s,v) do{uint32_t value_=(v);(s)-=4;MEM32(s)=value_;}while(0)
#define POP32(s,v) do{(v)=MEM32(s);(s)+=4;}while(0)
#define CMP_A(a,b) ((uint32_t)(a)>(uint32_t)(b))
#define CMP_AE(a,b) ((uint32_t)(a)>=(uint32_t)(b))
#define CMP_B(a,b) ((uint32_t)(a)<(uint32_t)(b))
#define CMP_BE(a,b) ((uint32_t)(a)<=(uint32_t)(b))
#define CMP_EQ(a,b) ((a)==(b))
#define CMP_NE(a,b) ((a)!=(b))
#define TEST_NZ(a,b) (((a)&(b))!=0)
#define TEST_Z(a,b) (((a)&(b))==0)
#define LO8(v) ((v)&255u)
#define SET_LO8(r,v) ((r)=((r)&~255u)|((v)&255u))
static void boundary_wait(uint32_t target);
#define RECOMP_ABI_CALL(address,fn) fn()
#define RECOMP_ICALL_SAFE_AT(target,stack,site) boundary_wait(target)
#define RECOMP_ICALL_SAFE_AT_CC(target,stack,site) boundary_wait(target)
void sub_00322A70(void);void sub_00322AA0(void);void sub_00322C20(void);void sub_00322C90(void);
static void sub_003229A0(void){CHECK(0);exit(3);} /* insertion is not this fixture */
static void sub_00323100(void){
    ++flushes;
    /* The first flush observes published patches, then models walker progress.
     * Later flushes are the guest's restoration of NOPs. */
    if(flushes==1){
        CHECK(MEM32(0x3418)==0x40100 && MEM32(0x341c)==5);
        MEM32(0x600044)=post_get;
        MEM32(0x900b10)=off_ring==2?0:8;MEM32(0x30000)=off_ring==2?0:2;
        if(off_ring==1){
            /* completed+2 == current selects the real reader's cursor fallback */
            MEM32(0x10000)=0x80008000;
        }
    }
    if(flushes==2){MEM32(0x30000)=2;MEM32(0x900b10)=8;}
    esp+=4;
}
static void boundary_wait(uint32_t target){
    CHECK(target==0x12345678);++waits;
    CHECK(MEM32(esp+4)==0x11dcc);
    if(!event_available)++missed;
    /* Record whether an event exists before simulating the kernel return.
     * This intentionally does not equate success here with real completion. */
    eax=0;esp+=24;
}
#include "handshake.inc"
static void run(unsigned get,unsigned event,unsigned expect_wait,unsigned expect_restore,unsigned outside){
    memset(mem,0,sizeof(mem));accesses=flushes=waits=missed=0;
    eax=ebx=ecx=edx=esi=edi=g_ebp=g_seh_ebp=0;esp=0x200000;g_esp=esp;
    post_get=get;event_available=event;off_ring=outside;
    MEM32(0x32e928)=0x10000;MEM32(0x3386b0)=0x12345678;
    MEM32(0x10000)=0x80008000;MEM32(0x10024)=0x80001000;MEM32(0x10028)=0x80011000;
    MEM32(0x1002c)=4;MEM32(0x10030)=0x30000;MEM32(0x10044)=0x10000;
    MEM32(0x1006c)=2;MEM32(0x10070)=0x80003400; /* fence2, short list slot1 */
    MEM32(0x10934)=0x500000;MEM32(0x11c20)=0x600000;
    MEM32(0x600044)=0x1000;MEM32(0x30000)=0;
    PUSH32(esp,0);PUSH32(esp,2);PUSH32(esp,0);sub_00322C90();
    CHECK(esp==0x200000);CHECK(waits==expect_wait);
    CHECK(flushes==(expect_restore?2u:1u));
    CHECK(missed==((expect_wait&&!event)?1u:0u));
    CHECK(MEM32(0x341c)==(expect_restore?0u:5u));
}
int main(void){
    run(0x1000,1,1,0,0); /* sufficiently ahead, event eventually delivered */
    run(0x3428,0,0,1,0); /* delayed patch: real guest recheck avoids sleeping */
    run(0x2000,0,0,1,0); /* maximum packet lag still below recheck threshold */
    run(0x1400,1,1,0,0); /* exact0x2000 recheck admission */
    run(0x1404,0,0,1,0); /* one DWORD below recheck admission */
    run(0x1000,0,1,0,0); /* excessive stale GET: deliberately missing wakeup */
    run(0x18000,0,0,1,1); /* off-ring GET, completed+2=current fallback */
    run(0x18000,0,0,1,2); /* off-ring GET resolves actual fence-list entry */
    printf("{\"checks\":%u,\"failures\":%u,\"cases\":8,\"actual_guest_recheck\":true,\"kernel_gpu_synthetic\":true}\n",checks,failures);
    return failures?1:0;
}
