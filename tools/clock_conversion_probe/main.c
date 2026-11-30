#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
static int live;
static LONGLONG test_frequency;
static BOOL frequency(LARGE_INTEGER *v){v->QuadPart=test_frequency;return TRUE;}
static LONGLONG ticks;
static BOOL counter(LARGE_INTEGER *v){if(live)return QueryPerformanceCounter(v);v->QuadPart=ticks;return TRUE;}
#define QueryPerformanceFrequency frequency
#define QueryPerformanceCounter counter
#include "functions.h"
#undef QueryPerformanceCounter
#undef QueryPerformanceFrequency
static volatile long long sink;
int main(int argc,char **argv){
 LARGE_INTEGER f,a,b;QueryPerformanceFrequency(&f);test_frequency=argc>1?_strtoi64(argv[1],NULL,10):f.QuadPart;unsigned checks=0;
 uint64_t state=0x123456789abc;
 for(unsigned i=0;i<2000000;++i){state^=state<<13;state^=state>>7;state^=state<<17;
 ticks=(LONGLONG)(state&0x7fffffffffffffffULL);
 if(i<40000)ticks=(LONGLONG)i;
 if(i>=40000&&i<40100)ticks=0x7fffffffffffffffLL-(i-40000);
 if(reference_clock()!=candidate_clock()){printf("mismatch %lld\n",ticks);return 1;}++checks;}
 printf("checks=%u frequency=%lld\n",checks,test_frequency);live=1; if(test_frequency!=f.QuadPart)return 0;
 for(unsigned round=0;round<4;++round){double ms[2];for(unsigned j=0;j<2;++j){unsigned mode=j^(round&1);QueryPerformanceCounter(&a);
 for(unsigned i=0;i<2000000;++i)sink=mode?candidate_clock():reference_clock();
 QueryPerformanceCounter(&b);ms[mode]=(b.QuadPart-a.QuadPart)*1000.0/f.QuadPart;}
 printf("round=%u reference_ms=%.6f candidate_ms=%.6f\n",round,ms[0],ms[1]);}
 return 0;
}
