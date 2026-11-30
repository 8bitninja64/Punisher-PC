/* Native APU integration. Lifecycle/frame/idle calls require the APU lock;
   public MMIO calls acquire it. Finalize requires the frame thread joined. */
#pragma once
#include <stdint.h>
typedef struct MCPXAPUState MCPXAPUState;
void punisher_apu_gp_init(MCPXAPUState *d);
void punisher_apu_gp_finalize(MCPXAPUState *d);
int punisher_apu_gp_enabled(const MCPXAPUState *d);
uint32_t punisher_apu_gp_read(MCPXAPUState *d,uint32_t offset,unsigned size);
void punisher_apu_gp_write(MCPXAPUState *d,uint32_t offset,uint32_t value,unsigned size);
void punisher_apu_gp_idle(MCPXAPUState *d);
int punisher_apu_gp_frame(MCPXAPUState *d,float mixbins[32][32]);
