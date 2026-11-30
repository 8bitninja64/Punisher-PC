/* SPDX-License-Identifier: GPL-2.0-or-later
 * Offline C-interpreter watchpoint. No native-runtime or donor edits.
 * All ordinary frames use the same transport; one selected frame is stepped. */
#define punisher_gp_frame regular_gp_frame
#include "../../src/audio_gp_transport.c"
#undef punisher_gp_frame
#include "interp/dsp_cpu.h"
#include <stdio.h>

typedef struct StepRecord {
    unsigned step,pc,opcode,before,after,next_pc;
    uint32_t registers[DSP_REG_MAX];
} StepRecord;

int punisher_gp_frame(PunisherGp *gp,const int32_t input[1024],int32_t output[1024],uint32_t budget)
{
    static unsigned frame;
    ++frame;
    const char *selected=getenv("PUNISHER_GP_STEP_FRAME");
    if(!selected || frame!=strtoul(selected,NULL,0))return regular_gp_frame(gp,input,output,budget);
    const char *word=getenv("PUNISHER_GP_STEP_WORD"),*path=getenv("PUNISHER_GP_STEP_LOG");
    if(!word || !path || !gp || gp->fault || (gp->registers[NV_PAPU_GPRST/4]&3)!=3)return -1;
    unsigned watched=(unsigned)strtoul(word,NULL,0);
    if(watched>=DSP_XRAM_SIZE)return -1;
    FILE *log=fopen(path,"w");if(!log)return -1;
    dsp_core_t *core=(dsp_core_t *)gp->dsp->backend; /* This target links C only. */
    StepRecord ring[32];unsigned step=0;
    for(unsigned i=0;i<1024;++i)dsp_write_memory(gp->dsp,'X',0x1400+i,(uint32_t)input[i]&0xffffff);
    dsp_start_frame(gp->dsp);dsp_set_halt_requested(gp->dsp,false);dsp_set_cycle_count(gp->dsp,0);
    while(!dsp_get_halt_requested(gp->dsp)){
        if(step>=budget || gp->fault){fclose(log);return -1;}
        StepRecord *r=&ring[step%32];r->step=step;r->pc=core->pc;
        r->opcode=dsp_read_memory(gp->dsp,'P',core->pc);
        memcpy(r->registers,core->registers,sizeof(r->registers));
        r->before=dsp_read_memory(gp->dsp,'X',watched);
        dsp_step(gp->dsp);core->cycle_count+=core->instr_cycle;
        r->after=dsp_read_memory(gp->dsp,'X',watched);r->next_pc=core->pc;
        if(r->before!=r->after){
            fprintf(log,"WATCH frame=%u X:%04x %06x -> %06x\n",frame,watched,r->before,r->after);
            unsigned first=step<31?0:step-31;
            for(unsigned j=first;j<=step;++j){
                StepRecord *s=&ring[j%32];
                fprintf(log,"%u PC=%04x OP=%06x NEXT=%04x X=%06x/%06x REGS",s->step,s->pc,s->opcode,s->next_pc,s->before,s->after);
                for(unsigned k=0;k<DSP_REG_MAX;++k)fprintf(log," %06x",s->registers[k]);
                fputc('\n',log);
            }
        }
        ++step;
    }
    fprintf(log,"END frame=%u steps=%u cycles=%u\n",frame,step,core->cycle_count);fclose(log);
    for(unsigned i=0;i<1024;++i){uint32_t v=dsp_read_memory(gp->dsp,'X',0x1400+i);output[i]=(v&0x800000)?(int32_t)(v|0xff000000):(int32_t)v;}
    return 1;
}
