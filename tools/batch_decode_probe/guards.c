#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
static uint8_t *memory;
static ptrdiff_t xbox_GetMemoryOffset(void){return (ptrdiff_t)memory;}
#include "guard_functions.h"
static unsigned checks,failures;
static uint32_t random_state=0x871adc73;
static uint32_t next(void){random_state^=random_state<<13;random_state^=random_state>>17;random_state^=random_state<<5;return random_state;}
static void compare(uint32_t index){
    struct {uint32_t before;float data[12];uint32_t after;} a,b;
    memset(&a,0xA5,sizeof a);b=a;
    for(unsigned i=0;i<3;++i)fetch_attr(&s_gpu.attr[i],index,a.data+i*4);
    probe_decode7(memory,index,b.data);
    ++checks;if(memcmp(&a,&b,sizeof a)){++failures;if(failures<8)printf("mismatch index %u\n",index);}
}
int main(void){
    size_t reserve=(size_t)XBOX_CONTIG_BASE+XBOX_CONTIG_SIZE+65536;
    memory=VirtualAlloc(NULL,reserve,MEM_RESERVE,PAGE_NOACCESS);if(!memory)return 2;
    const size_t starts[]={0,XBOX_CONTIG_SIZE-65536,XBOX_CONTIG_BASE,(size_t)XBOX_CONTIG_BASE+XBOX_CONTIG_SIZE-65536};
    for(unsigned i=0;i<4;++i){
        if(!VirtualAlloc(memory+starts[i],65536,MEM_COMMIT,PAGE_READWRITE))return 2;
        for(unsigned j=0;j<65536;j+=4){uint32_t x=next();memcpy(memory+starts[i]+j,&x,4);}
    }
    s_gpu.attr[0]=(VertexAttr){4096,2,3,32};
    s_gpu.attr[1]=(VertexAttr){4108,0,4,32};
    s_gpu.attr[2]=(VertexAttr){4112,2,2,32};
    for(unsigned region=0;region<2;++region)for(unsigned attr=0;attr<3;++attr){
        VertexAttr saved=s_gpu.attr[attr];uint32_t end=XBOX_CONTIG_SIZE+(region?XBOX_CONTIG_BASE:0);
        for(int delta=-16;delta<=16;++delta){s_gpu.attr[attr].offset=end-attr_elem_bytes(&saved)+delta;compare(0);}
        s_gpu.attr[attr].offset=0;compare(0);compare(UINT32_MAX);
        s_gpu.attr[attr].offset=4096;s_gpu.attr[attr].stride=UINT32_MAX;compare(UINT32_MAX);
        s_gpu.attr[attr]=saved;
    }
    const uint32_t bits[]={0,0x80000000,0x7f800000,0xff800000,0x7fc12345,0x7fa12345,1,0x80000001,0x7f7fffff};
    for(unsigned i=0;i<65536;++i){
        for(unsigned j=0;j<6;++j){uint32_t x=i<9?bits[(i+j)%9]:next();memcpy(memory+4096+j*4,&x,4);}
        compare(0);
    }
    float original[12],changed[12];probe_decode7(memory,0,original);memcpy(changed,original,sizeof changed);
    ((uint32_t *)changed)[6]^=1;++checks;if(!memcmp(original,changed,sizeof changed))++failures;
    VirtualFree(memory,0,MEM_RELEASE);
    printf("guarded batch decoding: checks=%u failures=%u\n",checks,failures);return failures?1:0;
}
