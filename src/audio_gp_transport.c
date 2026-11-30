/* SPDX-License-Identifier: GPL-2.0-or-later
   GP register, reset and scatter/gather behavior adapted from xemu gp_ep.c
   (espes, Jannik Vogel, Matt Borgerson; LGPL-2.0-or-later), with the unmodified
   GPL DSP core linked separately. No QEMU machine or title-specific state here. */
#include "audio_gp_transport.h"
#include "dsp.h"
#include "apu_regs.h"
#include <stdlib.h>
#include <string.h>

struct PunisherGp { DSPState *dsp; PunisherGpBus bus; uint32_t registers[0x4000]; unsigned fault; };
static void fail(PunisherGp *gp, unsigned reason) {
    if (!gp->fault) gp->fault=reason;
    if (gp->dsp) dsp_set_halt_requested(gp->dsp,true);
}
static int physical(PunisherGp *gp,uint32_t address,void *buffer,size_t count,int write) {
    if (count>UINT32_MAX-address || !gp->bus.physical(gp->bus.opaque,address,buffer,count,write)) {
        fail(gp,1);return 0;
    }
    return 1;
}
static int scatter(PunisherGp *gp,uint32_t table,uint32_t maximum,uint8_t *buffer,uint32_t address,size_t length,int write) {
    if (length>UINT32_MAX-address) {fail(gp,2);return 0;}
    while (length) {
        uint32_t page=address>>12,offset=address&0xfff;
        uint64_t entry=(uint64_t)table+(uint64_t)page*8;
        uint32_t target; size_t count=0x1000-offset;
        if (page>maximum || entry>UINT32_MAX-4) {fail(gp,2);return 0;}
        if (!physical(gp,(uint32_t)entry,&target,4,0)) return 0;
        if (target>UINT32_MAX-offset) {fail(gp,2);return 0;}
        if (count>length) count=length;
        if (!physical(gp,target+offset,buffer,count,write)) return 0;
        length-=count;buffer+=count;address+=(uint32_t)count;
    }
    return 1;
}
static uint32_t reg(PunisherGp *gp,uint32_t address) {return gp->bus.register_read(gp->bus.opaque,address);}
static void scratch(void *opaque,uint8_t *buffer,uint32_t address,size_t length,bool write) {
    PunisherGp *gp=opaque;
    if (!scatter(gp,reg(gp,NV_PAPU_GPSADDR),reg(gp,NV_PAPU_GPSMAXSGE),buffer,address,length,write) && !write)
        memset(buffer,0,length); /* fault remains sticky; never report completion */
}
static void fifo(void *opaque,uint8_t *buffer,unsigned index,size_t length,bool write) {
    PunisherGp *gp=opaque;
    if (index>=(write?4u:2u)) {fail(gp,3);return;}
    uint32_t slot=(write?NV_PAPU_GPOFBASE0:NV_PAPU_GPIFBASE0)+index*16;
    uint32_t base=reg(gp,slot)&0xffffff,end=reg(gp,slot+4)&0xffffff,cur=reg(gp,slot+8)&0xffffff;
    if (base>=end || cur>=end) {fail(gp,3);return;}
    if (cur<base) cur=base;
    while (length) {
        size_t count=end-cur;if(count>length)count=length;
        if (!scatter(gp,reg(gp,NV_PAPU_GPFADDR),reg(gp,NV_PAPU_GPFMAXSGE),buffer,cur,count,write)) return;
        buffer+=count;length-=count;cur+=(uint32_t)count;if(cur==end)cur=base;
    }
    gp->bus.register_write(gp->bus.opaque,slot+8,(reg(gp,slot+8)&0xff000000)|cur);
}
PunisherGp *punisher_gp_create(PunisherGpBus bus) {
    if (!bus.physical || !bus.register_read || !bus.register_write) return NULL;
    PunisherGp *gp=calloc(1,sizeof(*gp));if(!gp)return NULL;
    gp->bus=bus;gp->dsp=dsp_init(gp,scratch,fifo,true);
    if (!gp->dsp) {free(gp);return NULL;}return gp;
}
void punisher_gp_destroy(PunisherGp *gp) {if(gp){dsp_destroy(gp->dsp);free(gp);}}
static int window(uint32_t offset,char *space,uint32_t *word) {
    if(offset<0x4000){*space='X';*word=offset/4;return 1;}
    if(offset>=0x5000&&offset<0x6000){*space='X';*word=0x1400+(offset-0x5000)/4;return 1;}
    if(offset>=0x6000&&offset<0x8000){*space='Y';*word=(offset-0x6000)/4;return 1;}
    if(offset>=0xa000&&offset<0xe000){*space='P';*word=(offset-0xa000)/4;return 1;}
    return 0;
}
int punisher_gp_read(PunisherGp *gp,uint32_t offset,uint32_t *value) {
    if(!gp||!value||offset>=0x10000||(offset&3))return 0;
    char space;uint32_t word;
    *value=window(offset,&space,&word)?dsp_read_memory(gp->dsp,space,word):gp->registers[offset/4];return 1;
}
int punisher_gp_write(PunisherGp *gp,uint32_t offset,uint32_t value) {
    if(!gp||offset>=0x10000||(offset&3))return 0;
    char space;uint32_t word;
    if(window(offset,&space,&word)) {
        if(value&0xff000000)return 0; /* match donor's 24-bit CPU-write contract */
        dsp_write_memory(gp->dsp,space,word,value);return 1;
    }
    uint32_t old=gp->registers[offset/4];gp->registers[offset/4]=value;
    if(offset==NV_PAPU_GPRST) {
        if((value&3)!=3){dsp_reset(gp->dsp);gp->fault=0;}
        else if((old&3)!=3)dsp_bootstrap(gp->dsp);
    }
    return !gp->fault;
}
int punisher_gp_frame(PunisherGp *gp,const int32_t input[1024],int32_t output[1024],uint32_t budget) {
    if(!gp||!input||!output||!budget||gp->fault)return -1;
    if((gp->registers[NV_PAPU_GPRST/4]&3)!=3)return 0;
    for(unsigned i=0;i<1024;++i)dsp_write_memory(gp->dsp,'X',0x1400+i,(uint32_t)input[i]&0xffffff);
    dsp_start_frame(gp->dsp);dsp_set_halt_requested(gp->dsp,false);dsp_set_cycle_count(gp->dsp,0);
    while(!dsp_get_halt_requested(gp->dsp)) {
        uint32_t used=dsp_get_cycle_count(gp->dsp);
        if(used>=budget){fail(gp,4);return -1;}
        uint32_t count=budget-used;if(count>1000)count=1000;
        dsp_run(gp->dsp,(int)count);
        if(gp->fault)return -1;
    }
    for(unsigned i=0;i<1024;++i){uint32_t v=dsp_read_memory(gp->dsp,'X',0x1400+i);output[i]=(v&0x800000)?(int32_t)(v|0xff000000):(int32_t)v;}
    return 1;
}
unsigned punisher_gp_fault(const PunisherGp *gp){return gp?gp->fault:1;}
uint32_t punisher_gp_cycles(const PunisherGp *gp){return gp?dsp_get_cycle_count(gp->dsp):0;}
