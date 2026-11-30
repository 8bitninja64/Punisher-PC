#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include "d3d8_swizzle.h"

// Walk disjoint Morton masks instead of recalculating each pixel address.
// Constant-size memcpy supports unaligned buffers without aliasing assumptions.
template<unsigned Bytes, bool ToSwizzled>
inline void transfer_swizzled_region(void *destination,const void *source,
                             unsigned width,unsigned height,size_t linear_pitch,
                             unsigned left,unsigned top,unsigned right,unsigned bottom) {
    uint32_t mx,my; xbox_swizzle_masks(width,height,&mx,&my);
    auto dst=static_cast<uint8_t *>(destination);
    auto src=static_cast<const uint8_t *>(source);
    uint32_t oy=swizzle_deposit(top,my),start_x=swizzle_deposit(left,mx);
    for(unsigned y=top;y<bottom;++y) {
        uint32_t ox=start_x;size_t row=size_t(y)*linear_pitch;
        for(unsigned x=left;x<right;++x) {
            size_t swizzled=size_t(ox|oy)*Bytes,linear=row+size_t(x)*Bytes;
            if constexpr(ToSwizzled)std::memcpy(dst+swizzled,src+linear,Bytes);
            else std::memcpy(dst+linear,src+swizzled,Bytes);
            ox=(ox-mx)&mx;
        }
        oy=(oy-my)&my;
    }
}

template<unsigned Bytes, bool ToSwizzled>
inline void transfer_swizzled(void *destination,const void *source,
                             unsigned width,unsigned height,size_t linear_pitch) {
    transfer_swizzled_region<Bytes,ToSwizzled>(destination,source,width,height,linear_pitch,0,0,width,height);
}
