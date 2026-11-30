#include "probe_cpu_capture.h"
#include <windows.h>
#include <tlhelp32.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    uint64_t ticks,held_ticks,cpu_100ns,pc[32];
    unsigned depth,unwind_failed;
} CpuSample;
typedef struct {
    uint64_t base;DWORD size;HMODULE held;
    PRUNTIME_FUNCTION functions;unsigned function_count;
    char path[3*MAX_PATH];
} CpuModule;
typedef struct {
    HANDLE worker,target,stop;
    DWORD target_id;
    CpuSample *samples;
    CpuModule *modules;unsigned module_count;
    unsigned used,limit,interval,failed,attempted,at_limit;
    uint64_t frequency,begin,end,helper_cpu_100ns;
    char *path;
} Capture;
static Capture captures[2];

static int modules(Capture *capture){
    capture->modules=calloc(512,sizeof *capture->modules);if(!capture->modules)return 0;
    HANDLE snapshot=CreateToolhelp32Snapshot(TH32CS_SNAPMODULE|TH32CS_SNAPMODULE32,0);
    if(snapshot==INVALID_HANDLE_VALUE)return 0;
    MODULEENTRY32W entry;memset(&entry,0,sizeof entry);entry.dwSize=sizeof entry;
    int ok=Module32FirstW(snapshot,&entry)!=0;
    if(ok)do {
        if(capture->module_count==512){ok=0;break;}
        CpuModule *m=&capture->modules[capture->module_count++];
        m->base=(uint64_t)(uintptr_t)entry.modBaseAddr;m->size=entry.modBaseSize;
        if(!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS,(LPCWSTR)entry.modBaseAddr,&m->held)
            ||!WideCharToMultiByte(CP_UTF8,0,entry.szExePath,-1,m->path,sizeof m->path,NULL,NULL)){ok=0;break;}
        const IMAGE_DOS_HEADER *dos=(const IMAGE_DOS_HEADER *)entry.modBaseAddr;
        if(dos->e_magic!=IMAGE_DOS_SIGNATURE||dos->e_lfanew<0||(uint64_t)dos->e_lfanew+sizeof(IMAGE_NT_HEADERS64)>m->size){ok=0;break;}
        const IMAGE_NT_HEADERS64 *nt=(const IMAGE_NT_HEADERS64 *)(entry.modBaseAddr+dos->e_lfanew);
        if(nt->Signature!=IMAGE_NT_SIGNATURE||nt->OptionalHeader.Magic!=IMAGE_NT_OPTIONAL_HDR64_MAGIC){ok=0;break;}
        IMAGE_DATA_DIRECTORY directory=nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_EXCEPTION];
        if((uint64_t)directory.VirtualAddress+directory.Size>m->size){ok=0;break;}
        m->functions=(PRUNTIME_FUNCTION)(entry.modBaseAddr+directory.VirtualAddress);
        m->function_count=directory.Size/sizeof(RUNTIME_FUNCTION);
    }while(Module32NextW(snapshot,&entry));
    CloseHandle(snapshot);return ok;
}
/* Read pinned PE unwind tables directly. Do not take loader/dynamic-function
 * table locks while the observed thread is suspended. Unknown JIT code ends
 * the trace explicitly instead of guessing how to unwind its stack. */
static PRUNTIME_FUNCTION unwind_entry(Capture *capture,uint64_t pc,uint64_t *base,int *known){
    *known=0;
    for(unsigned i=0;i<capture->module_count;++i){const CpuModule *m=&capture->modules[i];
        if(pc<m->base||pc-m->base>=m->size)continue;
        *known=1;*base=m->base;uint32_t rva=(uint32_t)(pc-m->base);
        unsigned low=0,high=m->function_count;
        while(low<high){unsigned mid=low+(high-low)/2;PRUNTIME_FUNCTION f=&m->functions[mid];
            if(rva<f->BeginAddress)high=mid;
            else if(rva>=f->EndAddress)low=mid+1;
            else return f;
        }
        return NULL; /* a leaf in a known module */
    }
    return NULL;
}

static uint64_t ticks(void){LARGE_INTEGER v;QueryPerformanceCounter(&v);return (uint64_t)v.QuadPart;}
static uint64_t cpu_time(HANDLE thread){
    FILETIME created,exited,k,u;
    if(!GetThreadTimes(thread,&created,&exited,&k,&u))return 0;
    return ((uint64_t)k.dwHighDateTime<<32)+k.dwLowDateTime+((uint64_t)u.dwHighDateTime<<32)+u.dwLowDateTime;
}
static int sample(Capture *capture,CpuSample *row){
    CONTEXT context;memset(&context,0,sizeof context);context.ContextFlags=CONTEXT_FULL;
    row->ticks=ticks();
    uint64_t begin=ticks();
    if(SuspendThread(capture->target)==(DWORD)-1)return 0;
    int valid=GetThreadContext(capture->target,&context)!=0;
    if(valid){
        __try {
            while(context.Rip&&row->depth<32){
                DWORD64 image=0,frame=0,previous_sp=context.Rsp;PVOID data=NULL;
                int known=0;PRUNTIME_FUNCTION function=unwind_entry(capture,context.Rip,&image,&known);
                row->pc[row->depth++]=context.Rip;
                if(!known){row->unwind_failed=1;break;}
                if(function)RtlVirtualUnwind(UNW_FLAG_NHANDLER,image,context.Rip,function,&context,&data,&frame,NULL);
                else {context.Rip=*(const DWORD64 *)context.Rsp;context.Rsp+=8;}
                if(context.Rsp<=previous_sp){row->unwind_failed=1;break;}
            }
        } __except(EXCEPTION_EXECUTE_HANDLER){row->unwind_failed=1;}
    }
    /* Always undo exactly our own suspension before queries, allocation or IO. */
    if(ResumeThread(capture->target)==(DWORD)-1)valid=0;
    row->held_ticks=ticks()-begin;
    row->cpu_100ns=cpu_time(capture->target);
    return valid&&row->depth;
}
static DWORD WINAPI collect(LPVOID ignored){
    Capture *capture=(Capture *)ignored;uint64_t start_cpu=cpu_time(GetCurrentThread());
    while(WaitForSingleObject(capture->stop,0)==WAIT_TIMEOUT){
        if(WaitForSingleObject(capture->target,0)==WAIT_OBJECT_0)break;
        CpuSample *row=&capture->samples[capture->used];
        ++capture->attempted;
        if(sample(capture,row))++capture->used;else {++capture->failed;memset(row,0,sizeof *row);}
        if(capture->attempted==capture->limit){capture->at_limit=1;break;}
        if(WaitForSingleObject(capture->stop,capture->interval)!=WAIT_TIMEOUT)break;
    }
    capture->end=ticks();capture->helper_cpu_100ns=cpu_time(GetCurrentThread())-start_cpu;
    return 0;
}
static void release(Capture *capture){
    if(capture->worker)CloseHandle(capture->worker);
    if(capture->target)CloseHandle(capture->target);
    if(capture->stop)CloseHandle(capture->stop);
    for(unsigned i=0;i<capture->module_count;++i)if(capture->modules[i].held)FreeLibrary(capture->modules[i].held);
    free(capture->modules);free(capture->samples);free(capture->path);memset(capture,0,sizeof *capture);
}
static int start_target(Capture *capture,const char *path,unsigned interval_ms,unsigned limit,DWORD target_id){
    LARGE_INTEGER frequency;
    if(capture->worker)return 0;
    if(!path||!*path)return 1;
    if(interval_ms<1||interval_ms>100||!limit||limit>16384)return 0;
    if(!QueryPerformanceFrequency(&frequency))return 0;
    capture->frequency=(uint64_t)frequency.QuadPart;
    capture->path=_strdup(path);capture->samples=calloc(limit,sizeof *capture->samples);
    capture->limit=limit;capture->interval=interval_ms;capture->target_id=target_id;
    capture->target=OpenThread(THREAD_SUSPEND_RESUME|THREAD_GET_CONTEXT|THREAD_QUERY_INFORMATION|SYNCHRONIZE,FALSE,capture->target_id);
    capture->stop=CreateEventA(NULL,TRUE,FALSE,NULL);
    if(!capture->path||!capture->samples||!capture->target||!capture->stop||!modules(capture)){release(capture);return 0;}
    capture->begin=ticks();
    capture->worker=CreateThread(NULL,0,collect,capture,0,NULL);
    if(!capture->worker){release(capture);return 0;}return 1;
}
static void json_string(FILE *file,const char *value){
    fputc('"',file);
    for(const unsigned char *p=(const unsigned char *)value;*p;++p){
        if(*p=='"'||*p=='\\'){fputc('\\',file);fputc(*p,file);}
        else if(*p<32)fprintf(file,"\\u%04x",*p);
        else fputc(*p,file);
    }
    fputc('"',file);
}
static int write_capture(Capture *capture){
    /* Refuse to replace evidence. IO happens only after the sampler stops. */
    FILE *file=fopen(capture->path,"wx");if(!file)return 0;
    fprintf(file,"{\"version\":1,\"unwind_source\":\"pinned static PE tables\",\"process_id\":%lu,\"thread_id\":%lu,\"frequency\":%llu,\"begin\":%llu,\"end\":%llu,\"interval_ms\":%u,\"limit\":%u,\"limit_reached\":%u,\"attempts\":%u,\"failed_samples\":%u,\"helper_cpu_100ns\":%llu,\"modules\":[",
        GetCurrentProcessId(),capture->target_id,capture->frequency,capture->begin,capture->end,capture->interval,capture->limit,capture->at_limit,capture->attempted,capture->failed,capture->helper_cpu_100ns);
    int ok=1;
    for(unsigned i=0;i<capture->module_count;++i){const CpuModule *m=&capture->modules[i];
        fprintf(file,"%s{\"base\":%llu,\"size\":%lu,\"path\":",i?",":"",m->base,m->size);
        json_string(file,m->path);fputc('}',file);
    }
    fputs("],\"samples\":[",file);
    for(unsigned i=0;i<capture->used;++i){CpuSample *row=&capture->samples[i];
        fprintf(file,"%s{\"ticks\":%llu,\"held_ticks\":%llu,\"cpu_100ns\":%llu,\"unwind_failed\":%u,\"pc\":[",i?",":"",row->ticks,row->held_ticks,row->cpu_100ns,row->unwind_failed);
        for(unsigned j=0;j<row->depth;++j)fprintf(file,"%s%llu",j?",":"",row->pc[j]);
        fputs("]}",file);
    }
    fprintf(file,"],\"complete\":%s}\n",ok&&capture->used?"true":"false");
    if(ferror(file))ok=0;
    if(fclose(file))ok=0;
    return ok&&capture->used;
}
static int finish_target(Capture *capture){
    if(!capture->worker)return 1;
    SetEvent(capture->stop);
    /* A diagnostic must not hang the game or free storage still in use. */
    if(WaitForSingleObject(capture->worker,5000)!=WAIT_OBJECT_0){
        fputs("[CPU CAPTURE ERROR] sampler did not stop\n",stderr);fflush(stderr);ExitProcess(96);
    }
    int result=write_capture(capture);
    fprintf(stderr,"[CPU CAPTURE] thread=%lu samples=%u failed=%u bounded=%u output=%s\n",capture->target_id,capture->used,capture->failed,capture->at_limit,result?"complete":"failed");
    release(capture);return result;
}

int probe_cpu_capture_start(const char *path,unsigned interval_ms,unsigned limit){
    return start_target(&captures[0],path,interval_ms,limit,GetCurrentThreadId());
}
int probe_cpu_capture_start_pair(const char *worker_path,const char *game_path,unsigned long game_id,unsigned interval_ms,unsigned limit){
    if(captures[0].worker||captures[1].worker)return 0;
    if(game_path&&*game_path&&(!worker_path||!*worker_path||!game_id||game_id==GetCurrentThreadId()||!strcmp(worker_path,game_path)))return 0;
    if(!start_target(&captures[0],worker_path,interval_ms,limit,GetCurrentThreadId()))return 0;
    if(!start_target(&captures[1],game_path,interval_ms,limit,game_id)){
        finish_target(&captures[0]);return 0;
    }
    return 1;
}
int probe_cpu_capture_finish(void){
    /* Stop both before joining or writing either file. Shared QPC timestamps
     * allow alignment; stacks include waits and are not CPU utilization. */
    for(unsigned i=0;i<2;++i)if(captures[i].stop)SetEvent(captures[i].stop);
    int a=finish_target(&captures[0]),b=finish_target(&captures[1]);return a&&b;
}

#include "probe_pfb_capture.inc"
