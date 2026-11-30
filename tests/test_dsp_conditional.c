/* Synthetic IFcc/IFcc.U instructions, no title code or state.
 * Architectural condition table and instruction formats: DSP56300FM Rev. 5,
 * table 12-18 and pp. 13-74/75. Check all CCR combinations and both forms. */
#include "dsp_cpu.h"
#include <stdlib.h>
#include <string.h>
static unsigned checks,failures;
static int condition(unsigned sr,unsigned cc)
{
    unsigned c=sr&1,v=(sr>>1)&1,z=(sr>>2)&1,n=(sr>>3)&1;
    unsigned u=(sr>>4)&1,e=(sr>>5)&1,l=(sr>>6)&1;
    int value;
    switch(cc&7){
    case 0:value=!c;break;case 1:value=n==v;break;case 2:value=!z;break;
    case 3:value=!n;break;case 4:value=!(z||(!u&&!e));break;
    case 5:value=!e;break;case 6:value=!l;break;default:value=!z&&n==v;break;
    }
    return cc&8?!value:value;
}
int main(void)
{
    dsp_core_t *core=calloc(1,sizeof(*core)),*plain=calloc(1,sizeof(*plain));
    if(!core||!plain)return 2;
    /* CLR A/B plus TFR Y1,A/B also exercise side-effect-free register moves. */
    const unsigned operations[]={0x13,0x1b,0x71,0x79};
    for(unsigned op=0;op<4;++op)for(unsigned update=0;update<2;++update)
    for(unsigned cc=0;cc<16;++cc)for(unsigned flags=0;flags<256;++flags){
        memset(core,0,sizeof(*core));dsp56k_reset_cpu(core);
        for(unsigned r=0;r<16;++r)core->registers[r]=(r+1)*0x123;
        core->registers[DSP_REG_A2]=0;core->registers[DSP_REG_B2]=0;
        core->registers[DSP_REG_SR]=0x300|flags;
        memcpy(plain,core,sizeof(*plain));
        dsp56k_write_memory(core,DSP_SPACE_P,0,0x202000|(update<<12)|(cc<<8)|operations[op]);
        dsp56k_write_memory(plain,DSP_SPACE_P,0,0x200000|operations[op]);
        if(condition(flags,cc)){
            dsp56k_execute_instruction(plain);
            if(!update)plain->registers[DSP_REG_SR]=(plain->registers[DSP_REG_SR]&~255u)|flags;
        }else plain->pc=1;
        dsp56k_execute_instruction(core);
        ++checks;
        if(core->pc!=plain->pc || memcmp(core->registers,plain->registers,sizeof(core->registers))){
            if(failures<8)printf("FAIL op=%02x update=%u cc=%u CCR=%02x A=%06x/%06x SR=%06x/%06x\n",operations[op],update,cc,flags,core->registers[DSP_REG_A1],plain->registers[DSP_REG_A1],core->registers[DSP_REG_SR],plain->registers[DSP_REG_SR]);
            ++failures;
        }
    }
    printf("DSP conditional execution: %u checks, %u failures\n",checks,failures);
    free(core);free(plain);return failures?1:0;
}
