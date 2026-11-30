#pragma once
#include <cstdint>
#include <initializer_list>

// Pinned runtime: tiled and contiguous windows share one section; low RAM
// has separate backing. Unknown/cross-window ranges must never prove disjoint.
namespace resource_alias {
struct Range { uint64_t begin=0,end=0; bool known=false; };
inline Range contiguous(uint32_t va,uint64_t bytes) {
    for(uint64_t base:{uint64_t(0x80000000),uint64_t(0xF0000000)}) {
        if(va>=base && uint64_t(va)<base+0x4000000 && bytes &&
           bytes<=base+0x4000000-uint64_t(va))
            return {uint64_t(va)-base,uint64_t(va)-base+bytes,true};
    }
    return {};
}
inline bool may_overlap(Range a,Range b) {
    return !a.known || !b.known || (a.begin<b.end && b.begin<a.end);
}
}
