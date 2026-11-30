#pragma once
#include <string.h>
#include <math.h>
#ifdef __cplusplus
extern "C" {
#endif
#include "nv2a_backend.h"
#ifdef __cplusplus
}
#endif
#include "nv2a_skinning.h"
/* Shared 68-float4 layout, also consumed by fixed_function.hlsl:
 * 0..3 composite, 4 offset, 5 AA/normal-flip, 6 uint controls,
 * 7 scene ambient/material alpha, 8..10 modelview rows, 11 reserved,
 * 12..27 normal matrices, 28..67 five float4s per light. */
static void nv2a_fixed_state(float out[NV2A_FIXED_CONSTANTS][4],
    const uint32_t *registers,const float composite[16],const float offset[4],
    float aa_x,float aa_y,int flip) {
    memset(out,0,NV2A_FIXED_CONSTANTS*16);
    memcpy(out,composite,64);memcpy(out[4],offset,16);
    out[5][0]=aa_x;out[5][1]=aa_y;out[5][2]=(float)flip;
    const unsigned controls[4]={0x328,0x314,0x3bc,0x298};
    for(unsigned i=0;i<4;++i)memcpy(&out[6][i],registers+controls[i]/4,4);
    memcpy(out[7],registers+0xa10/4,12);memcpy(&out[7][3],registers+0x3b4/4,4);
    memcpy(out[8],registers+0x480/4,48);memcpy(out[12],registers+0x580/4,256);
    for(unsigned light=0;light<8;++light){unsigned b=0x1000+light*128,slot=28+light*5;
        memcpy(out[slot],registers+b/4,12);memcpy(&out[slot][3],registers+(b+0x24)/4,4);
        memcpy(out[slot+1],registers+(b+0xc)/4,12);
        memcpy(out[slot+2],registers+(b+0x34)/4,12);
        memcpy(out[slot+3],registers+(b+0x5c)/4,12);
        memcpy(out[slot+4],registers+(b+0x68)/4,12);
    }
}
static int nv2a_fixed_prepare(unsigned mode,const float *matrices,
    const float *composite,const float position[4],const float weights[4],
    float prepared[4],float *w) {
    if(mode>=1&&mode<=6)nv2a_skin_transform(mode,matrices,position,weights,prepared);
    else memcpy(prepared,position,16);
    *w=composite[12]*prepared[0]+composite[13]*prepared[1]
       +composite[14]*prepared[2]+composite[15]*prepared[3];
    return !(fabsf(*w)<=1e-6f);
}
