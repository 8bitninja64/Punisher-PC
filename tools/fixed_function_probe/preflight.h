#pragma once
#include <math.h>
#include <string.h>
#include "nv2a_skinning.h"
/* Preserve the CPU's projection rejection before handing off any draw.
 * The GPU receives this exact w in normal.w, a component the current CPU
 * lighting path does not consume. Position is already in eye space for skin
 * modes 1..6, so its weighted transform is not repeated on the GPU. */
static int fixed_prepare_position(unsigned mode,const float *matrices,
    const float *composite,const float position[4],const float weights[4],
    float prepared[4],float *w) {
    if(mode>=1&&mode<=6)nv2a_skin_transform(mode,matrices,position,weights,prepared);
    else memcpy(prepared,position,16);
    *w=composite[12]*prepared[0]+composite[13]*prepared[1]
       +composite[14]*prepared[2]+composite[15]*prepared[3];
    return !(fabsf(*w)<=1e-6f);
}
