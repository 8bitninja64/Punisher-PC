#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "probe_cpu_capture.h"
#include "probe_pfb_capture.h"
static __declspec(thread) volatile uint64_t sink;
__declspec(noinline) void capture_hot_a(unsigned duration){
    ULONGLONG end=GetTickCount64()+duration;uint64_t value=3;
    do {for(unsigned i=0;i<100000;++i)value=value*1664525u+1013904223u;sink=value;}while(GetTickCount64()<end);
}
__declspec(noinline) void capture_hot_b(unsigned duration){
    ULONGLONG end=GetTickCount64()+duration;uint64_t value=7;
    do {for(unsigned i=0;i<100000;++i)value=(value^0x53a917u)*6364136223846793005ull;sink=value;}while(GetTickCount64()<end);
}
static DWORD WINAPI other_thread(void *unused){(void)unused;capture_hot_a(1000);return 0;}
static unsigned shutdown_calls;
static void service_shutdown(void){++shutdown_calls;}
int main(int argc,char **argv){
    if(argc!=3)return 2;
    if(!strcmp(argv[1],"pfb")){
        probe_pfb_set_shutdown(service_shutdown);
        if(!probe_pfb_start(NULL,GetCurrentThreadId())||!probe_pfb_finish()||shutdown_calls!=1)return 20;
        if(!probe_pfb_finish()||shutdown_calls!=1)return 26;
        if(!probe_pfb_start(argv[2],GetCurrentThreadId()))return 21;
        probe_pfb_request();unsigned prior=probe_pfb_phase(1);
        probe_pfb_phase(prior);probe_pfb_observe(3,0);probe_pfb_observe(1,0);
        if(GetFileAttributesA(argv[2])!=INVALID_FILE_ATTRIBUTES)return 22;
        return probe_pfb_finish()?0:23;
    }
    if(!strcmp(argv[1],"pfb-overflow")){
        if(!probe_pfb_start(argv[2],GetCurrentThreadId()))return 24;
        for(unsigned i=0;i<1048577;++i)probe_pfb_request();
        return probe_pfb_finish()?25:0;
    }
    if(!strcmp(argv[1],"disabled")){
        if(!probe_cpu_capture_start(NULL,8,128)||!probe_cpu_capture_finish())return 3;
        return GetFileAttributesA(argv[2])==INVALID_FILE_ATTRIBUTES?0:4;
    }
    if(!strcmp(argv[1],"pair")){
        DWORD id;HANDLE other=CreateThread(NULL,0,other_thread,NULL,0,&id);
        char game[2048];snprintf(game,sizeof game,"%s.game.json",argv[2]);
        if(!other)return 10;
        if(probe_cpu_capture_start_pair(argv[2],argv[2],id,5,256))return 11;
        if(!probe_cpu_capture_start_pair(argv[2],game,id,5,256))return 12;
        capture_hot_b(600);
        if(!probe_cpu_capture_finish())return 13;
        if(WaitForSingleObject(other,3000)!=WAIT_OBJECT_0)return 14;
        CloseHandle(other);return 0;
    }
    unsigned limit=!strcmp(argv[1],"limit")?4:256;
    if(!probe_cpu_capture_start(argv[2],5,limit))return 5;
    if(probe_cpu_capture_start(argv[2],5,limit))return 6;
    capture_hot_a(250);capture_hot_b(250);
    if(!probe_cpu_capture_finish())return !strcmp(argv[1],"invalid-path")?0:7;
    if(!strcmp(argv[1],"invalid-path"))return 8;
    uint64_t before=sink;capture_hot_b(10);if(sink==before)return 9;
    printf("capture target resumed: thread=%lu\n",GetCurrentThreadId());return 0;
}
