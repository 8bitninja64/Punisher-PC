/* Exercise the production recorder, not a second sparse implementation. */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../../src/probe_pfb_capture.inc"
static volatile LONG request_flag,stop_flag;
static HANDLE ack_event;
static unsigned request_count;
static DWORD WINAPI game(void *unused){
    (void)unused;
    while(!stop_flag){
        probe_pfb_request();InterlockedExchange(&request_flag,1);
        if(WaitForSingleObject(ack_event,5000)!=WAIT_OBJECT_0)return 1;
        ++request_count;Sleep(2);
    }
    return 0;
}
static int stress(const char *path){
    DWORD id,code;HANDLE thread;unsigned long long loops=0;
    ack_event=CreateEvent(NULL,FALSE,FALSE,NULL);
    thread=CreateThread(NULL,0,game,NULL,CREATE_SUSPENDED,&id);
    if(!ack_event||!thread||!probe_pfb_start(path,id))return 10;
    ResumeThread(thread);ULONGLONG begin=GetTickCount64();
    while(WaitForSingleObject(thread,0)!=WAIT_OBJECT_0){
        if(GetTickCount64()-begin>35000)return 11;
        probe_pfb_observe(2,5);SwitchToThread();probe_pfb_observe(2,0);++loops;
        if(request_flag){
            unsigned prior=probe_pfb_phase(1);probe_pfb_phase(3);
            probe_pfb_event(7,probe_pfb_ticks());probe_pfb_event(8,probe_pfb_ticks());probe_pfb_event(9,probe_pfb_ticks());
            probe_pfb_phase(prior);probe_pfb_observe(3,0);
            InterlockedExchange(&request_flag,0);probe_pfb_observe(1,0);SetEvent(ack_event);
        }
        if(GetTickCount64()-begin>=30000)InterlockedExchange(&stop_flag,1);
    }
    if(WaitForSingleObject(thread,5000)!=WAIT_OBJECT_0)return 11;
    GetExitCodeThread(thread,&code);CloseHandle(thread);CloseHandle(ack_event);
    unsigned rows=pfb_used;int okay=probe_pfb_finish();
    printf("{\"seconds\":%.3f,\"loops\":%llu,\"requests\":%u,\"rows\":%u,\"complete\":%d}\n",(GetTickCount64()-begin)/1000.0,loops,request_count,rows,okay);
    return okay&&code==0&&request_count>100?0:12;
}
static FILE *reference;
static unsigned long long tick;
static void both(unsigned k,unsigned v){
    tick+=1;fprintf(reference,"%llu,%u,%u\n",tick,k,v);pfb_record(k,v,tick);
}
static int deterministic(const char *path){
    char full[2048];snprintf(full,sizeof full,"%s.full.csv",path);
    if(!probe_pfb_start(path,GetCurrentThreadId()))return 20;
    LARGE_INTEGER frequency;QueryPerformanceFrequency(&frequency);
    reference=fopen(full,"wx");if(!reference)return 21;
    fprintf(reference,"# frequency=%llu game=1 worker=1 complete=1 flip_pacing=unset\nticks,kind,value\n",frequency.QuadPart);
    tick=pfb_events[0].ticks;fprintf(reference,"%llu,11,0\n",tick);
    for(unsigned n=0;n<100;++n){
        for(unsigned i=0;i<100;++i){both(2,5);both(2,0);}
        both(2,5);both(0,0);both(2,0);both(2,1);both(2,2);both(2,3);
        both(7,0);both(8,0);both(9,0);both(2,0);both(3,0);
        /* Next entry can precede the previous post-clear callback. */
        if(n&1){both(0,0);both(1,0);both(2,6);both(2,0);both(3,0);}
        both(1,0);
    }
    fprintf(reference,"%llu,12,0\n",++tick);fclose(reference);
    while(probe_pfb_ticks()<=tick)SwitchToThread();
    return probe_pfb_finish()?0:22;
}
int main(int argc,char **argv){if(argc!=3)return 2;return !strcmp(argv[1],"stress")?stress(argv[2]):deterministic(argv[2]);}
