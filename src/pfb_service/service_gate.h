/* Experimental host permission gate. No production references. Owner closes
 * before final GET publication/flip polling; helper never reads flip state. */
#ifndef PFB_SERVICE_GATE_H
#define PFB_SERVICE_GATE_H
#include <windows.h>
typedef struct { SRWLOCK lock; int permitted; } PfbServiceGate;
static void pfb_gate_init(PfbServiceGate *gate){InitializeSRWLock(&gate->lock);gate->permitted=0;}
static void pfb_gate_set(PfbServiceGate *gate,int permitted){
    AcquireSRWLockExclusive(&gate->lock);
    gate->permitted=permitted;
    ReleaseSRWLockExclusive(&gate->lock);
}
/* Permission remains locked through the atomic clear, so closing permission
 * waits out an already admitted acknowledgment. No stale permission snapshot. */
static int pfb_gate_ack(PfbServiceGate *gate,volatile LONG *request){
    int cleared=0;
    AcquireSRWLockShared(&gate->lock);
    if(gate->permitted){
#ifdef PFB_SERVICE_TEST_ADMITTED
        PFB_SERVICE_TEST_ADMITTED();
#endif
        cleared=(InterlockedAnd(request,~0x10000L)&0x10000L)!=0;
    }
    ReleaseSRWLockShared(&gate->lock);
    return cleared;
}
#endif
