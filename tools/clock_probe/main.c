#include <windows.h>
#include <stdint.h>
#include <stdio.h>
static HANDLE frequency_written, release_initializer;
static volatile LONG frequency_calls;
static BOOL mock_frequency(LARGE_INTEGER *f){
 f->QuadPart=10000000;InterlockedIncrement(&frequency_calls);
 SetEvent(frequency_written);
 return WaitForSingleObject(release_initializer,5000)==WAIT_OBJECT_0;
}
static BOOL mock_counter(LARGE_INTEGER *q){q->QuadPart=10000000000000LL;return TRUE;}
#define QueryPerformanceFrequency mock_frequency
#define QueryPerformanceCounter mock_counter
#ifdef CANDIDATE
#include "candidate.h"
#else
#include "baseline.h"
#endif
#undef QueryPerformanceFrequency
#undef QueryPerformanceCounter
static uint64_t values[2];
static DWORD WINAPI worker(void *p){values[(uintptr_t)p]=xbox_ReadTimeStampCounter();return 0;}
int main(void){
 frequency_written=CreateEventW(NULL,TRUE,FALSE,NULL);
 release_initializer=CreateEventW(NULL,TRUE,FALSE,NULL);
 if(!frequency_written||!release_initializer)return 2;
 HANDLE first=CreateThread(NULL,0,worker,(void*)0,0,NULL);
 if(!first||WaitForSingleObject(frequency_written,5000)!=WAIT_OBJECT_0)return 2;
 HANDLE second=CreateThread(NULL,0,worker,(void*)1,0,NULL);if(!second)return 2;
 DWORD early=WaitForSingleObject(second,100);
 SetEvent(release_initializer);
 HANDLE threads[]={first,second};if(WaitForMultipleObjects(2,threads,TRUE,5000)!=WAIT_OBJECT_0)return 2;
 uint64_t after=xbox_ReadTimeStampCounter();
 int okay=values[0]==0&&values[1]==0&&after==0&&frequency_calls==1;
 printf("second_returned_during_initialization=%d first=%llu second=%llu after=%llu frequency_calls=%ld pass=%d\n",early==WAIT_OBJECT_0,values[0],values[1],after,frequency_calls,okay);
 for(unsigned i=0;i<2;++i)CloseHandle(threads[i]);CloseHandle(frequency_written);CloseHandle(release_initializer);
 return okay?0:1;
}
