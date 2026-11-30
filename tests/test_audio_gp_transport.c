/* White-box access only triggers real DSP DMA; observations use public MMIO
   and physical bus bytes. No game, audio device or guest success stub. */
#include "../src/audio_gp_transport.c"
#include "dsp_dma_regs.h"
#include <stdio.h>
typedef struct Bus {uint8_t memory[65536];uint32_t registers[0x5000/4];unsigned reads,writes;int reject;} Bus;
static unsigned checks,failures;
#define CHECK(x) do{++checks;if(!(x)){++failures;printf("GP FAIL line %d: %s\n",__LINE__,#x);}}while(0)
static uint32_t word(const void *p){uint32_t v;memcpy(&v,p,4);return v;}
static void put(void *p,uint32_t v){memcpy(p,&v,4);}
static int bus_memory(void *opaque,uint32_t address,void *buffer,size_t count,int write){
    Bus *b=opaque;if(b->reject||address>sizeof(b->memory)||count>sizeof(b->memory)-address)return 0;
    if(write){++b->writes;memcpy(b->memory+address,buffer,count);}else{++b->reads;memcpy(buffer,b->memory+address,count);}return 1;
}
static uint32_t bus_read(void *opaque,uint32_t address){return ((Bus *)opaque)->registers[address/4];}
static void bus_write(void *opaque,uint32_t address,uint32_t value){((Bus *)opaque)->registers[address/4]=value;}
static void transfer(PunisherGp *gp,uint32_t control,uint32_t count,uint32_t dsp_address,uint32_t offset,uint32_t base,uint32_t length){
    const uint32_t desc[]={NODE_POINTER_EOL,control,count,dsp_address,offset,base,length};
    for(unsigned i=0;i<7;++i)dsp_write_memory(gp->dsp,'X',0x100+i,desc[i]);
    dsp_write_memory(gp->dsp,'X',0xffffd4,0x100);
    dsp_write_memory(gp->dsp,'X',0xffffd6,DMA_CONTROL_ACTION_START);
}
int main(int argc,char **argv){
    int omit=argc>1&&!strcmp(argv[1],"--omit-bootstrap");
    Bus *bus=calloc(1,sizeof(*bus));if(!bus)return 2;
    PunisherGp *gp=punisher_gp_create((PunisherGpBus){bus,bus_memory,bus_read,bus_write});if(!gp)return 2;
    const uint32_t offsets[]={0,0x3ffc,0x5000,0x5ffc,0x6000,0x7ffc,0xa000,0xdffc};
    uint32_t value;
    for(unsigned i=0;i<8;++i){CHECK(punisher_gp_write(gp,offsets[i],0x123400+i));CHECK(punisher_gp_read(gp,offsets[i],&value)&&value==0x123400+i);}
    CHECK(punisher_gp_write(gp,0x3000,0x765432));CHECK(punisher_gp_read(gp,0x5000,&value)&&value==0x765432);
    CHECK(!punisher_gp_write(gp,0,0xff123456));CHECK(!punisher_gp_read(gp,1,&value));CHECK(!punisher_gp_write(gp,0x10000,0));
    CHECK(punisher_gp_write(gp,0x8000,0xfedcba98));CHECK(punisher_gp_read(gp,0x8000,&value)&&value==0xfedcba98);
    bus_write(bus,NV_PAPU_GPSADDR,0x1000);bus_write(bus,NV_PAPU_GPSMAXSGE,1);
    put(bus->memory+0x1000,0x5000);put(bus->memory+0x1008,0x9000);
    /* MOVEP #1,X:$FFFFC4; JMP 0. Verified donor decode: halt each frame. */
    put(bus->memory+0x5000,0xff08f484);put(bus->memory+0x5004,1);put(bus->memory+0x5008,0x0c0000);
    CHECK(punisher_gp_write(gp,0xfffc,0));
    if(!omit)CHECK(punisher_gp_write(gp,0xfffc,3));
    CHECK(bus->reads==4);CHECK(punisher_gp_read(gp,0xa000,&value)&&value==0x08f484);
    int32_t input[1024],output[1024];for(unsigned i=0;i<1024;++i)input[i]=(int32_t)(i*16384)-8388608;
    CHECK(punisher_gp_frame(gp,input,output,10000)==1);
    if(!omit)CHECK(!memcmp(input,output,sizeof(input)));
    CHECK(punisher_gp_frame(gp,input,output,10000)==1);
    /* Repeat run write must not bootstrap again; partial reset must hold it. */
    unsigned before=bus->reads;CHECK(punisher_gp_write(gp,0xfffc,3));if(!omit)CHECK(bus->reads==before);
    CHECK(punisher_gp_write(gp,0xfffc,1));CHECK(punisher_gp_frame(gp,input,output,10000)==0);
    CHECK(punisher_gp_write(gp,0xfffc,3));
    /* Actual DMA reads across noncontiguous physical pages and masks host words. */
    put(bus->memory+0x5ffc,0xff123456);put(bus->memory+0x9000,0xff234567);put(bus->memory+0x9004,0xff345678);
    transfer(gp,(0xf<<5)|(6<<10),3,0x1807,0,0xffc,12);
    CHECK(punisher_gp_read(gp,0x601c,&value)&&value==0x123456);
    CHECK(punisher_gp_read(gp,0x6020,&value)&&value==0x234567);
    CHECK(punisher_gp_read(gp,0x6024,&value)&&value==0x345678);
    /* Output FIFO crosses the SG page, wraps to its base, and preserves high bits. */
    bus_write(bus,NV_PAPU_GPFADDR,0x1100);bus_write(bus,NV_PAPU_GPFMAXSGE,1);
    put(bus->memory+0x1100,0xb000);put(bus->memory+0x1108,0xd000);
    bus_write(bus,NV_PAPU_GPOFBASE0,0xff0);bus_write(bus,NV_PAPU_GPOFEND0,0x1010);bus_write(bus,NV_PAPU_GPOFCUR0,0xab001008);
    for(unsigned i=0;i<3;++i)dsp_write_memory(gp->dsp,'X',0x180+i,0x556600+i);
    transfer(gp,NODE_CONTROL_DIRECTION|(6<<10),3,0x180,0,0,12);
    CHECK(word(bus->memory+0xd008)==0x556600);CHECK(word(bus->memory+0xd00c)==0x556601);
    CHECK(word(bus->memory+0xbff0)==0x556602);CHECK(bus_read(bus,NV_PAPU_GPOFCUR0)==0xab000ff4);
    /* Invalid SG coverage and bus failures stop work; reset permits recovery. */
    bus_write(bus,NV_PAPU_GPSMAXSGE,0);transfer(gp,(0xf<<5)|(6<<10),1,0x1807,0,0x1000,4);
    CHECK(punisher_gp_fault(gp)==2);CHECK(punisher_gp_frame(gp,input,output,1000)==-1);
    CHECK(punisher_gp_write(gp,0xfffc,0));CHECK(!punisher_gp_fault(gp));
    bus->reject=1;CHECK(!punisher_gp_write(gp,0xfffc,3));CHECK(punisher_gp_fault(gp)==1);bus->reject=0;
    CHECK(punisher_gp_write(gp,0xfffc,0));bus_write(bus,NV_PAPU_GPSMAXSGE,1);CHECK(punisher_gp_write(gp,0xfffc,3));
    /* A non-halting guest program exhausts a real execution budget. */
    CHECK(punisher_gp_write(gp,0xa000,0x0c0000));CHECK(punisher_gp_frame(gp,input,output,1000)==-1);CHECK(punisher_gp_fault(gp)==4);
    punisher_gp_destroy(gp);free(bus);
    printf("GP device transport: %u checks, %u failures%s\n",checks,failures,omit?" (intentional omitted-bootstrap control)":"");return failures?1:0;
}
