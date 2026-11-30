#include <stdint.h>
#include <stddef.h>
#include <string.h>
static const uint8_t *base;
static ptrdiff_t xbox_GetMemoryOffset(void){return (ptrdiff_t)base;}
static struct {unsigned inline_active,inline_count;uint32_t inline_buf[2048];} s_gpu;
#include "reference.h"
int decode(const void *input,unsigned count,float *output){
    base=(const uint8_t*)input;
    const VertexAttr attributes[3]={{16,2,3,24},{28,0,4,24},{32,2,2,24}};
    for(unsigned i=0;i<count;++i)for(unsigned a=0;a<3;++a)
        if(!fetch_attr(&attributes[a],i,output+i*12+a*4))return 0;
    return 1;
}
