#pragma once
#include <string>
#include <cstdint>
std::string resident_vertex_source(const uint32_t* program,unsigned instructions,uint16_t inputs=0xffff);
// Conservative: includes input operands even when their instruction field is
// inactive. Never removes an attribute that the program can read.
inline uint16_t resident_input_mask(const uint32_t *program,unsigned instructions) {
    uint16_t mask=0;
    for(unsigned i=0;i<instructions;++i){const auto *p=program+i*4;
        if(((p[2]>>26)&3)==2||((p[2]>>11)&3)==2||((p[3]>>28)&3)==2)mask|=uint16_t(1u<<((p[1]>>9)&15));
    }
    return mask;
}
