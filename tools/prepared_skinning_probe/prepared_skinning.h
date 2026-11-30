#ifndef PUNISHER_PREPARED_SKINNING_PROBE_H
#define PUNISHER_PREPARED_SKINNING_PROBE_H
#include "nv2a_skinning.h"

/* Optional prepared layout for repeated transforms under immutable matrix
 * state. The caller owns invalidation; the existing runtime path is unchanged.
 * Each column contains the same four output rows used by the SIMD transform. */
typedef struct { float columns[4][4][4]; } Nv2aSkinPrepared;
static void nv2a_skin_prepare(const float *matrices,Nv2aSkinPrepared *prepared)
{
    for(unsigned matrix=0;matrix<4;++matrix)
        for(unsigned column=0;column<4;++column)
            for(unsigned row=0;row<4;++row)
                prepared->columns[matrix][column][row]=matrices[matrix*16+row*4+column];
}
static void nv2a_skin_transform_prepared(unsigned mode,const Nv2aSkinPrepared *prepared,
    const float position[4],const float weights[4],float out[4])
{
    float remaining=1;
    unsigned count=mode?(mode+3)/2:1;
#if (defined(_M_X64) || defined(__SSE2__)) && !defined(PUNISHER_SCALAR_SKINNING)
    __m128 result=_mm_setzero_ps();
    for(unsigned k=0;k<count;++k){
        float w=mode?weights[k]:1;if((mode&1)&&k==count-1)w=remaining;remaining-=w;
        const float (*m)[4]=prepared->columns[k];
        __m128 v=_mm_mul_ps(_mm_loadu_ps(m[0]),_mm_set1_ps(position[0]));
        v=_mm_add_ps(v,_mm_mul_ps(_mm_loadu_ps(m[1]),_mm_set1_ps(position[1])));
        v=_mm_add_ps(v,_mm_mul_ps(_mm_loadu_ps(m[2]),_mm_set1_ps(position[2])));
        v=_mm_add_ps(v,_mm_mul_ps(_mm_loadu_ps(m[3]),_mm_set1_ps(position[3])));
        result=_mm_add_ps(result,_mm_mul_ps(_mm_set1_ps(w),v));
    }
    _mm_storeu_ps(out,result);
#else
    for(unsigned row=0;row<4;++row)out[row]=0;
    for(unsigned k=0;k<count;++k){
        float w=mode?weights[k]:1;if((mode&1)&&k==count-1)w=remaining;remaining-=w;
        const float (*m)[4]=prepared->columns[k];
        for(unsigned row=0;row<4;++row)out[row]+=w*(m[0][row]*position[0]+m[1][row]*position[1]
            +m[2][row]*position[2]+m[3][row]*position[3]);
    }
#endif
}
#endif
