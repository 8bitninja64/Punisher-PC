#include "image_blit.h"
#include <stdio.h>
#include <string.h>
static unsigned char memory[4096];
static int failures, finishes;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static int writes;
static void prepare(uint32_t source,uint32_t source_bytes,uint32_t dest,uint32_t dest_bytes) {
 CHECK(source==132 && source_bytes==76 && dest==600 && dest_bytes==92);
 finishes++; memory[132]=0xAB;
}
static void written(uint32_t dest,uint32_t bytes) {CHECK(dest==600&&bytes==92);CHECK(memory[600]==0xAB);writes++;}
int main(void) {
    ProbeImageBlit s={0};
#define M(sub,m,p) probe_image_blit(&s,sub,m,p,memory,sizeof memory,prepare,written)
    CHECK(M(2,0x308,0x10001)==0); /* unbound objects do not execute */
    CHECK(M(3,0,0x11)==1);CHECK(M(2,0,0x10)==1);
    CHECK(M(2,0x2FC,3)==1);CHECK(M(3,0x300,0xA)==1);
    CHECK(M(3,0x304,(40<<16)|32)==1);
    CHECK(M(3,0x308,96)==1);CHECK(M(3,0x30C,512)==1);
    CHECK(M(2,0x300,(1<<16)|1)==1);CHECK(M(2,0x304,(2<<16)|2)==1);
    for(unsigned i=0;i<sizeof memory;i++)memory[i]=(unsigned char)(i*7);
    unsigned char expected[4096];memcpy(expected,memory,sizeof memory);
    expected[132]=0xAB;
    for(unsigned y=0;y<3;y++)memcpy(expected+600+y*40,expected+132+y*32,12);
    CHECK(M(2,0x308,(3<<16)|3)==1);
    CHECK(finishes==1 && writes==1);CHECK(memcmp(memory,expected,sizeof memory)==0);
    CHECK(memory[600]==0xAB); /* finish/readback occurs before copying */
    CHECK(M(2,0x308,0)==1 && finishes==1);
    CHECK(M(2,0x308,0xFFFFFFFF)==-1 && finishes==1);
    CHECK(M(3,0x30C,0xFFFFFFF0)==1);CHECK(M(2,0x308,0x10001)==-1);
    CHECK(M(3,0x30C,512)==1);CHECK(M(2,0x2FC,2)==1);
    CHECK(M(2,0x308,0x10001)==-1); /* never silently replace blending */
    CHECK(M(2,0x2FC,3)==1);CHECK(M(3,0x300,7)==1);
    CHECK(M(2,0x308,0x10001)==-1); /* unimplemented X8 alpha semantics */
    CHECK(M(3,0,0x99)==0);CHECK(M(2,0x308,0x10001)==-1);
    CHECK(finishes==1 && writes==1);
    puts(failures?"image-copy checks failed":"image-copy bounds, strides and completion checks passed");
    return failures!=0;
}
