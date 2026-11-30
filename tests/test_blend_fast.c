#include <stdio.h>
#include <stdint.h>
#include "nv2a_blend_fast.h"

static uint32_t reference(unsigned mode,unsigned src,unsigned dst,unsigned alpha)
{
    float s=(float)src/255.0f,d=(float)dst/255.0f,a=(float)alpha/255.0f;
    float sf=mode==1?1.0f:a,df=mode==0?1.0f-a:1.0f;
    float x=s*sf,y=d*df,v=mode==3?y-x:x+y;
    v=v<0.0f?0.0f:(v>1.0f?1.0f:v);
    return (uint32_t)(v*255.0f+0.5f);
}
int main(void)
{
    for(unsigned mode=0;mode<4;++mode)
        for(unsigned a=0;a<256;++a) for(unsigned s=0;s<256;++s) for(unsigned d=0;d<256;++d)
            if(nv2a_blend_channel(mode,s,d,a)!=reference(mode,s,d,a)) {
                printf("Mismatch mode %u alpha %u src %u dst %u\n",mode,a,s,d);return 1;
            }
    uint32_t seed=12345;
    for(unsigned i=0;i<100000;++i) {
        seed=seed*1664525u+1013904223u;uint32_t s=seed;
        seed=seed*1664525u+1013904223u;uint32_t d=seed;
        for(unsigned mode=0;mode<4;++mode) {
            uint32_t out,expected=0;
            if(!nv2a_blend_fast(s,d,mode==1?1:0x302,mode==0?0x303:1,mode==3?0x800B:0x8006,&out))return 2;
            for(unsigned shift=0;shift<32;shift+=8)
                expected|=reference(mode,(s>>shift)&255,(d>>shift)&255,s>>24)<<shift;
            if(out!=expected)return 3;
        }
    }
    uint32_t unchanged=123;
    if(nv2a_blend_fast(0,0,0x304,1,0x8006,&unchanged)||unchanged!=123)return 4;
    puts("All 67,108,864 channel blends and packed random samples match float reference");
    return 0;
}
