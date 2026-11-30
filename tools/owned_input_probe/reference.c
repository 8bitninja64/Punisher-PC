#include <stdint.h>
#include <stddef.h>
#include <string.h>
static const uint8_t *base;
static ptrdiff_t xbox_GetMemoryOffset(void){return (ptrdiff_t)base;}
static struct {unsigned inline_active,inline_count;uint32_t inline_buf[2048];} s_gpu;
#include "reference.h"
void reference_decode(const void *packet,float *output){
    /* Two address-key words precede the reconstructed 24-byte source packet. */
    base=(const uint8_t*)packet;
    const VertexAttr attrs[3]={{8,2,3,32},{20,0,4,32},{24,2,2,32}};
    for(unsigned a=0;a<3;++a)fetch_attr(&attrs[a],0,output+a*4);
}
void reference_decode_split(const void *memory,uint32_t position,uint32_t color,float *output){
    base=(const uint8_t*)memory;
    const VertexAttr attrs[3]={{position,2,3,20},{color,0,4,4},{position+12,2,2,20}};
    for(unsigned a=0;a<3;++a)fetch_attr(&attrs[a],0,output+a*4);
}
