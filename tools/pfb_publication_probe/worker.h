/* Isolated event-driven experiment. The normal GPU owner remains the fallback.
 * Wake precedes the guest request store: bounded polling may miss a delayed
 * store, in which case only the normal owner acknowledges that request. */
#include "service_gate.h"
#include <stdio.h>
static SRWLOCK pfb_lifetime=SRWLOCK_INIT;
static PfbServiceGate pfb_permission;
static HANDLE pfb_wake,pfb_stop_event,pfb_service_thread;
static volatile LONG *pfb_request_word;
static LARGE_INTEGER pfb_frequency;
static volatile LONG pfb_service_enabled;
static LONG pfb_wakes,pfb_clears,pfb_expired;
static void pfb_service_error(void){fprintf(stderr,"[PFB SERVICE ERROR] win32=%lu\n",GetLastError());ExitProcess(92);}
static DWORD WINAPI pfb_service_main(void *ignored){
    HANDLE events[2]={pfb_stop_event,pfb_wake};(void)ignored;
    for(;;){
        DWORD result=WaitForMultipleObjects(2,events,FALSE,INFINITE);
        if(result==WAIT_OBJECT_0)return 0;
        if(result!=WAIT_OBJECT_0+1)pfb_service_error();
        ++pfb_wakes;
        LARGE_INTEGER start,now;if(!QueryPerformanceCounter(&start))pfb_service_error();
        for(unsigned spins=0;;++spins){
            if(pfb_gate_ack(&pfb_permission,pfb_request_word)){++pfb_clears;break;}
            if((spins&31u)==0){
                if(WaitForSingleObject(pfb_stop_event,0)==WAIT_OBJECT_0)return 0;
                if(!QueryPerformanceCounter(&now))pfb_service_error();
                if(now.QuadPart-start.QuadPart>=pfb_frequency.QuadPart/10000){
                    ++pfb_expired;
#ifdef PFB_WORKER_EXPIRED
                    PFB_WORKER_EXPIRED();
#endif
                    break;
                }
            }
            YieldProcessor();
        }
    }
}
static void pfb_service_start(volatile LONG *word){
    AcquireSRWLockExclusive(&pfb_lifetime);
    pfb_gate_init(&pfb_permission);pfb_request_word=word;
    pfb_wakes=pfb_clears=pfb_expired=0;
    pfb_wake=CreateEvent(NULL,FALSE,FALSE,NULL);pfb_stop_event=CreateEvent(NULL,TRUE,FALSE,NULL);
    if(!word||!pfb_wake||!pfb_stop_event||!QueryPerformanceFrequency(&pfb_frequency)||pfb_frequency.QuadPart<10000)pfb_service_error();
    pfb_service_thread=CreateThread(NULL,0,pfb_service_main,NULL,0,NULL);
    if(!pfb_service_thread)pfb_service_error();
    InterlockedExchange(&pfb_service_enabled,1);
    ReleaseSRWLockExclusive(&pfb_lifetime);
}
void punisher_pfb_service_request(void){
    if(!InterlockedCompareExchange(&pfb_service_enabled,0,0))return;
    AcquireSRWLockShared(&pfb_lifetime);
    if(pfb_service_enabled&&!SetEvent(pfb_wake))pfb_service_error();
    ReleaseSRWLockShared(&pfb_lifetime);
}
void punisher_pfb_service_scope(int open){
    if(!InterlockedCompareExchange(&pfb_service_enabled,0,0))return;
    AcquireSRWLockShared(&pfb_lifetime);
    if(pfb_service_enabled)pfb_gate_set(&pfb_permission,open);
    ReleaseSRWLockShared(&pfb_lifetime);
}
static void pfb_service_stop(void){
    AcquireSRWLockExclusive(&pfb_lifetime);
    if(pfb_service_enabled){
        InterlockedExchange(&pfb_service_enabled,0);pfb_gate_set(&pfb_permission,0);
        if(!SetEvent(pfb_stop_event)||WaitForSingleObject(pfb_service_thread,2000)!=WAIT_OBJECT_0)pfb_service_error();
        DWORD code=99;if(!GetExitCodeThread(pfb_service_thread,&code)||code)pfb_service_error();
        if(!CloseHandle(pfb_service_thread)||!CloseHandle(pfb_wake)||!CloseHandle(pfb_stop_event))pfb_service_error();
        pfb_request_word=NULL;
        fprintf(stderr,"[PFB SERVICE] wakes=%ld clears=%ld expired=%ld\n",pfb_wakes,pfb_clears,pfb_expired);
    }
    ReleaseSRWLockExclusive(&pfb_lifetime);
}
