#ifndef PUNISHER_NV2A_BLEND_FAST_H
#define PUNISHER_NV2A_BLEND_FAST_H
#include <stdint.h>

/* Exact UNORM8 results for the common ADD / reverse-subtract pairs.
 * Exhaustively compared with the existing float blend and pack path. */
static inline uint32_t nv2a_blend_channel(unsigned mode, int src, int dst, int alpha)
{
    int n;
    if (mode == 0) n=src*alpha+dst*(255-alpha);
    else if (mode == 1) n=(src+dst)*255;
    else if (mode == 2) n=src*alpha+dst*255;
    else n=dst*255-src*alpha;
    return n<=0 ? 0u : (n>=65025 ? 255u : (uint32_t)(n+127)/255u);
}

static inline int nv2a_blend_fast(uint32_t src, uint32_t dst, uint32_t sf,
                                uint32_t df, uint32_t equation, uint32_t *out)
{
    unsigned mode;
    if (sf==0x302 && df==0x303 && equation==0x8006) mode=0;
    else if (sf==1 && df==1 && equation==0x8006) mode=1;
    else if (sf==0x302 && df==1 && equation==0x8006) mode=2;
    else if (sf==0x302 && df==1 && equation==0x800B) mode=3;
    else return 0;
    uint32_t result=0;
    for(unsigned shift=0;shift<32;shift+=8)
        result |= nv2a_blend_channel(mode,(src>>shift)&255,(dst>>shift)&255,src>>24)<<shift;
    *out=result;
    return 1;
}
#endif
