/* Real host threads, actual flip state machine, synthetic register/event peers.
 * This tests ordering, not native throughput or GPU correctness. */
#include <windows.h>
#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include "nv2a_flip_hold.h"
static HANDLE admitted,release_ack,closed,close_started;
static int pause_admitted;
static unsigned checks,failures;
#define CHECK(x) do{++checks;if(!(x)){++failures;printf("FAIL %d %s\n",__LINE__,#x);}}while(0)
static void hook(void){if(pause_admitted){SetEvent(admitted);if(WaitForSingleObject(release_ack,2000)!=WAIT_OBJECT_0)ExitProcess(3);}}
#define PFB_SERVICE_TEST_ADMITTED() hook()
#include "service_gate.h"
static PfbServiceGate gate;
static volatile LONG request;
static DWORD WINAPI helper(void *unused){(void)unused;return pfb_gate_ack(&gate,&request)?0:1;}
static DWORD WINAPI closer(void *unused){(void)unused;SetEvent(close_started);pfb_gate_set(&gate,0);SetEvent(closed);return 0;}
static void join(HANDLE thread){DWORD result=99;CHECK(thread!=NULL);CHECK(WaitForSingleObject(thread,2000)==WAIT_OBJECT_0);CHECK(GetExitCodeThread(thread,&result)&&result==0);CloseHandle(thread);}
int main(void){
    pfb_gate_init(&gate);
    admitted=CreateEvent(NULL,FALSE,FALSE,NULL);release_ack=CreateEvent(NULL,FALSE,FALSE,NULL);
    closed=CreateEvent(NULL,FALSE,FALSE,NULL);close_started=CreateEvent(NULL,FALSE,FALSE,NULL);
    CHECK(admitted&&release_ack&&closed&&close_started);
    for(unsigned trial=0;trial<64;++trial){
        /* Closed permission preserves request and unrelated status bits. */
        request=0x81234567;CHECK(!pfb_gate_ack(&gate,&request));CHECK((uint32_t)request==0x81234567u);
        pfb_gate_set(&gate,1);pause_admitted=1;
        HANDLE worker=CreateThread(NULL,0,helper,NULL,0,NULL);
        CHECK(WaitForSingleObject(admitted,2000)==WAIT_OBJECT_0);
        HANDLE owner=CreateThread(NULL,0,closer,NULL,0,NULL);
        CHECK(WaitForSingleObject(close_started,2000)==WAIT_OBJECT_0);
        CHECK(WaitForSingleObject(closed,0)==WAIT_TIMEOUT);
        /* Concurrent unrelated update must survive the PFB-only atomic AND. */
        InterlockedOr(&request,0x80);
        SetEvent(release_ack);join(worker);join(owner);
        CHECK(WaitForSingleObject(closed,0)==WAIT_OBJECT_0);
        CHECK((uint32_t)request==(0x812345e7u&~0x10000u));
        InterlockedOr(&request,0x10000);pause_admitted=0;
        CHECK(!pfb_gate_ack(&gate,&request));CHECK(request&0x10000);
    }
    /* Owner runs the real flip policy; helper only sees permission. */
    XboxFlipHold flip;memset(&flip,0,sizeof(flip));
    CHECK(!xbox_FlipHoldStall(&flip,100,1000,1));
    CHECK(xbox_FlipHoldSwap(&flip,(1u<<5)|1u));
    CHECK(xbox_FlipHoldStall(&flip,100,2000,1));
    request=0x10000;CHECK(!pfb_gate_ack(&gate,&request));
    CHECK(xbox_FlipHoldPoll(&flip,100,3000,1));CHECK(request==0x10000);
    CHECK(!xbox_FlipHoldPoll(&flip,101,4000,1));
    pfb_gate_set(&gate,1);CHECK(pfb_gate_ack(&gate,&request));CHECK(request==0);
    CHECK(!pfb_gate_ack(&gate,&request));pfb_gate_set(&gate,0);
    CloseHandle(admitted);CloseHandle(release_ack);CloseHandle(closed);CloseHandle(close_started);
    printf("{\"checks\":%u,\"failures\":%u,\"concurrent_close_trials\":64,\"native_performance_measured\":false}\n",checks,failures);
    return failures?1:0;
}
