#ifndef PUNISHER_NV2A_TEXTURE_WRAP_H
#define PUNISHER_NV2A_TEXTURE_WRAP_H
#include <stdint.h>
static inline uint32_t nv2a_wrap_coord(uint32_t c, uint32_t size, uint32_t mode)
{
    int32_t sc = (int32_t)c, n = (int32_t)size;
    if (!size) return 0;
    if (!(size & (size - 1u)) && size <= 65536u) {
        if (mode == 1) return c & (size - 1u);
        if (mode == 2) {
            uint32_t m = c & (2u * size - 1u);
            return m < size ? m : 2u * size - 1u - m;
        }
    }
    if (mode == 1) return (uint32_t)(((sc % n) + n) % n);
    if (mode == 2) {
        int32_t m = ((sc % (2*n)) + 2*n) % (2*n);
        return (uint32_t)(m < n ? m : 2*n - 1 - m);
    }
    return sc < 0 ? 0u : (sc >= n ? size - 1u : c);
}
#endif
