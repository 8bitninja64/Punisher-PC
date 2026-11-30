#include <stdio.h>
#include <stdint.h>
#include <string.h>
#include <math.h>
#include "nv2a_combiner.h"
#include "d3d8_swizzle.h"
#include "nv2a_texture_wrap.h"

void nv2a_rc_eval_reference(const Nv2aCombiner *, const float *, const float *,
                             const float *, const float [4][4], float *);
static uint32_t seed = 0xB39871;
static uint32_t next(void) { seed = seed * 1664525u + 1013904223u; return seed; }
int main(void) {
    for (unsigned wx=0; wx<=16; ++wx) for (unsigned hy=0; hy<=16; ++hy) {
        uint32_t w=1u<<wx,h=1u<<hy,mx,my;
        XboxSwizzleLayout layout; xbox_swizzle_layout(&layout,w,h);
        xbox_swizzle_masks(w,h,&mx,&my);
        for (unsigned i=0;i<2048;++i) {
            uint32_t x=next(),y=next();
            uint32_t ref=swizzle_deposit(x,mx)|swizzle_deposit(y,my);
            if (swizzle_offset(x,y,w,h)!=ref || xbox_swizzle_prepared(&layout,x,y)!=ref) return 1;
        }
    }
    for (uint32_t w=1;w<70;w+=3) for(uint32_t h=1;h<70;h+=5) {
        XboxSwizzleLayout layout; uint32_t mx,my;
        xbox_swizzle_layout(&layout,w,h); xbox_swizzle_masks(w,h,&mx,&my);
        for(unsigned i=0;i<1024;++i) {
            uint32_t x=next(),y=next(),ref=swizzle_deposit(x,mx)|swizzle_deposit(y,my);
            if(xbox_swizzle_prepared(&layout,x,y)!=ref) return 4;
        }
    }
    const uint32_t sizes[]={1,2,3,7,16,24,32,48,64,256,512,640,1024,4096,65536};
    for (unsigned si=0;si<sizeof sizes/sizeof sizes[0];++si)
        for (unsigned mode=1;mode<=5;++mode) for(unsigned i=0;i<4096;++i) {
            uint32_t c=next(),size=sizes[si],ref;
            int32_t sc=(int32_t)c,n=(int32_t)size;
            if(mode==1) ref=(uint32_t)(((sc%n)+n)%n);
            else if(mode==2) {int32_t m=((sc%(2*n))+2*n)%(2*n);ref=m<n?m:2*n-1-m;}
            else ref=sc<0?0u:(sc>=n?size-1:c);
            if(nv2a_wrap_coord(c,size,mode)!=ref) return 2;
        }
    for (unsigned kind=0;kind<4;++kind) for(unsigned i=0;i<30000;++i) {
        Nv2aCombiner rc={0}; float v[4],v1[4]={0},fog[4]={0},t[4][4]={{0}},a[4],b[4];
        rc.control=1;rc.final0=0xC;rc.final1=0x1C80;rc.stage_program=1;
        rc.color_icw[0]=kind==0?0x04200000:0x08040000;
        rc.alpha_icw[0]=kind==0?0x14200000:0x18140000;
        rc.color_ocw[0]=kind==2?0x10C00:0xC00;rc.alpha_ocw[0]=0xC00;
        if(kind==3) rc.color_icw[0]^=0x20000000; /* must use generic fallback */
        for(unsigned j=0;j<4;++j) {
            v[j]=(float)(int32_t)(next()%2049-1024)/256.0f;
            t[0][j]=(float)(int32_t)(next()%2049-1024)/256.0f;
        }
        if (i < 100) {
            const uint32_t edge[] = {0,0x80000000u,1,0x80000001u,0x3F800000u,
                0xBF800000u,0x7F800000u,0xFF800000u,0x7FC12345u,0xFFC12345u};
            for (unsigned j=0;j<4;++j) {
                memcpy(v+j,&edge[i/10],4); memcpy(t[0]+j,&edge[i%10],4);
            }
        }
        nv2a_rc_eval(&rc,v,v1,fog,t,a);
        nv2a_rc_eval_reference(&rc,v,v1,fog,t,b);
        for (unsigned j=0;j<4;++j)
            if(memcmp(a+j,b+j,4) && !(isnan(a[j]) && isnan(b[j]))) {
                printf("combiner mismatch kind %u iteration %u channel %u\n",kind,i,j);return 3;
            }
    }
    puts("Addressing and combiner fast paths match scalar references");
    return 0;
}
