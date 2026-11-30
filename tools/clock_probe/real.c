#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#ifdef CANDIDATE
#include "candidate.h"
#else
#include "baseline.h"
#endif
int main(void){
 LARGE_INTEGER f;QueryPerformanceFrequency(&f);xbox_ReadTimeStampCounter();
 unsigned failed=0;
 for(unsigned i=0;i<4;++i){
  LARGE_INTEGER a,b,c,d;QueryPerformanceCounter(&a);uint64_t x=xbox_ReadTimeStampCounter();QueryPerformanceCounter(&b);
  Sleep(100);QueryPerformanceCounter(&c);uint64_t y=xbox_ReadTimeStampCounter();QueryPerformanceCounter(&d);
  double lo=(double)(c.QuadPart-b.QuadPart)/f.QuadPart;
  double hi=(double)(d.QuadPart-a.QuadPart)/f.QuadPart;
  double observed=(double)(y-x)/733333333.0;
  int okay=y>=x&&observed>=lo-2.0/733333333.0&&observed<=hi+2.0/733333333.0;
  printf("window=%u host_lower=%.9f guest=%.9f host_upper=%.9f pass=%d\n",i,lo,observed,hi,okay);if(!okay)++failed;
 }
 return failed?1:0;
}
