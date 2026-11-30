#ifndef PUNISHER_NV2A_SKINNING_H
#define PUNISHER_NV2A_SKINNING_H

/* NV097 skin modes: OFF, 2G, 2, 3G, 3, 4G, 4.
 * G generates the final weight as one minus the supplied weights.
 * Matrices are four consecutive row-major 4x4 method register blocks. */
static void nv2a_skin_transform_scalar(unsigned mode, const float *matrices,
                                const float position[4], const float weights[4],
                                float result[4])
{
    unsigned count = mode ? (mode + 3) / 2 : 1;
    float remaining = 1.0f;
    for (unsigned row = 0; row < 4; ++row) result[row] = 0.0f;
    for (unsigned matrix = 0; matrix < count; ++matrix) {
        float weight = mode ? weights[matrix] : 1.0f;
        if ((mode & 1) && matrix == count - 1) weight = remaining;
        remaining -= weight;
        for (unsigned row = 0; row < 4; ++row) {
            const float *m = matrices + matrix * 16 + row * 4;
            result[row] += weight * (m[0]*position[0] + m[1]*position[1]
                                   + m[2]*position[2] + m[3]*position[3]);
        }
    }
}

/* SIMD across output rows, retaining scalar multiply/add order (no FMA).
 * Unaligned source loads are intentional: guest attributes need not be aligned. */
#if (defined(_M_X64) || defined(__SSE2__)) && !defined(PUNISHER_SCALAR_SKINNING)
#include <xmmintrin.h>
static void nv2a_skin_transform(unsigned mode, const float *matrices,
                                const float position[4], const float weights[4],
                                float out[4])
{
    __m128 result=_mm_setzero_ps(); float remaining=1;
    unsigned count=mode ? (mode+3)/2 : 1;
    for (unsigned k=0;k<count;++k) {
        float w=mode ? weights[k] : 1;
        if ((mode&1) && k==count-1) w=remaining;
        remaining-=w;
        const float* m=matrices+k*16;
        __m128 a=_mm_loadu_ps(m), b=_mm_loadu_ps(m+4), c=_mm_loadu_ps(m+8), d=_mm_loadu_ps(m+12);
        _MM_TRANSPOSE4_PS(a,b,c,d);
        __m128 v=_mm_mul_ps(a,_mm_set1_ps(position[0]));
        v=_mm_add_ps(v,_mm_mul_ps(b,_mm_set1_ps(position[1])));
        v=_mm_add_ps(v,_mm_mul_ps(c,_mm_set1_ps(position[2])));
        v=_mm_add_ps(v,_mm_mul_ps(d,_mm_set1_ps(position[3])));
        result=_mm_add_ps(result,_mm_mul_ps(_mm_set1_ps(w),v));
    }
    _mm_storeu_ps(out,result);
}
#else
#define nv2a_skin_transform nv2a_skin_transform_scalar
#endif
#endif
