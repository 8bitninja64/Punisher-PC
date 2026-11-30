/* Bounded diagnostic only. Entry precedes the guest store: latency is an upper bound.
 * Ack events bracket the atomic clear, so scheduling uncertainty stays visible. */
#include "probe_pfb_capture.h"
typedef struct { unsigned long long ticks; unsigned kind,value; } PfbEvent;
static SRWLOCK pfb_lock=SRWLOCK_INIT;
static volatile LONG pfb_active;
static PfbEvent *pfb_events;
static unsigned pfb_used,pfb_overflow,pfb_phase_value,pfb_pending;
static DWORD pfb_game,pfb_worker;
static const char *pfb_path;
#define PFB_CAPACITY 1048576u
unsigned long long probe_pfb_ticks(void){LARGE_INTEGER t;if(!pfb_active)return 0;QueryPerformanceCounter(&t);return t.QuadPart;}
static void pfb_append(unsigned kind,unsigned value,unsigned long long ticks){
    if(pfb_used<PFB_CAPACITY)pfb_events[pfb_used++]=(PfbEvent){ticks,kind,value};else pfb_overflow=1;
}
/* Caller holds pfb_lock. The request snapshot makes phase attribution exact
 * inside retained waits; phases outside requests are deliberately not a timeline.
 * Ack callbacks may trail the next request, so use a count, not a boolean. */
static void pfb_record(unsigned kind,unsigned value,unsigned long long ticks){
    if(kind==2){
        if(value==pfb_phase_value)return;
        pfb_phase_value=value;
        if(!pfb_pending)return;
    }
    if(!ticks)ticks=probe_pfb_ticks();
    if(kind==0){pfb_append(2,pfb_phase_value,ticks);++pfb_pending;}
    pfb_append(kind,value,ticks);
    if(kind==1&&pfb_pending)--pfb_pending;
}
void probe_pfb_observe(unsigned kind,unsigned value){
    if(!pfb_active)return;
    AcquireSRWLockExclusive(&pfb_lock);
    if(pfb_active)pfb_record(kind,value,0);
    ReleaseSRWLockExclusive(&pfb_lock);
}
unsigned probe_pfb_phase(unsigned phase){
    unsigned prior;if(!pfb_active||GetCurrentThreadId()!=pfb_worker)return phase;
    prior=pfb_phase_value;probe_pfb_observe(2,phase);return prior;
}
void probe_pfb_request(void){if(pfb_active&&GetCurrentThreadId()==pfb_game)probe_pfb_observe(0,0);}
void probe_pfb_event(unsigned kind,unsigned long long ticks){
    if(!pfb_active||!ticks)return;
    AcquireSRWLockExclusive(&pfb_lock);
    if(pfb_active)pfb_append(kind,0,ticks);
    ReleaseSRWLockExclusive(&pfb_lock);
}
int probe_pfb_start(const char *path,unsigned long game_id){
    if(!path)return 1;
    if(pfb_active||pfb_events||GetFileAttributesA(path)!=INVALID_FILE_ATTRIBUTES)return 0;
    pfb_events=calloc(PFB_CAPACITY,sizeof *pfb_events);if(!pfb_events)return 0;
    pfb_path=path;pfb_game=game_id;pfb_worker=GetCurrentThreadId();pfb_used=pfb_overflow=pfb_phase_value=pfb_pending=0;
    InterlockedExchange(&pfb_active,1);probe_pfb_observe(11,0);return 1;
}
/* Installed during native graphics initialization, before guest execution.
 * Isolated renderer fixtures have no runtime service to stop. */
static void (*pfb_shutdown)(void);
void probe_pfb_set_shutdown(void (*shutdown)(void)){pfb_shutdown=shutdown;}
int probe_pfb_finish(void){
    if(pfb_shutdown){void (*shutdown)(void)=pfb_shutdown;pfb_shutdown=NULL;shutdown();}
    FILE *f;LARGE_INTEGER freq;unsigned i;int ok;
    if(!pfb_events)return 1;
    AcquireSRWLockExclusive(&pfb_lock);pfb_append(12,0,probe_pfb_ticks());InterlockedExchange(&pfb_active,0);ReleaseSRWLockExclusive(&pfb_lock);
    QueryPerformanceFrequency(&freq);f=fopen(pfb_path,"wx");if(!f){free(pfb_events);pfb_events=NULL;return 0;}
    fprintf(f,"# frequency=%llu game=%lu worker=%lu complete=%u phase_scope=requests flip_pacing=%s\n",(unsigned long long)freq.QuadPart,pfb_game,pfb_worker,!pfb_overflow,getenv("RECOMP_FLIP_PACING")?getenv("RECOMP_FLIP_PACING"):"unset");
    fprintf(f,"ticks,kind,value\n");for(i=0;i<pfb_used;++i)fprintf(f,"%llu,%u,%u\n",pfb_events[i].ticks,pfb_events[i].kind,pfb_events[i].value);
    ok=!pfb_overflow;if(fclose(f))ok=0;free(pfb_events);pfb_events=NULL;return ok;
}
