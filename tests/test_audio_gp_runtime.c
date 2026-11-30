/* Actual APU MMIO/lifecycle/frame integration, synthetic memory and GP code.
   No physical audio device or commercial input is required. */
#include "apu_state.h"
#include "apu.h"
#include "audio_gp_runtime.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
void *recomp_lookup(unsigned long address){(void)address;abort();}
void *recomp_lookup_manual(unsigned long address){(void)address;abort();}
extern size_t g_xbox_total_ram,g_xbox_map_size;
static unsigned checks,failures;
#define CHECK(x) do{++checks;if(!(x)){++failures;printf("GP runtime FAIL line %d: %s\n",__LINE__,#x);}}while(0)
static void put(uint8_t *p,uint32_t value){memcpy(p,&value,4);}
typedef struct Worker {MCPXAPUState *d;uint32_t address;unsigned failures;} Worker;
static DWORD WINAPI cpu_worker(void *opaque){
    Worker *w=opaque;
    for(unsigned i=0;i<500;++i){
        mcpx_apu_mmio_write(w->d,w->address,i+1,4);
        if(mcpx_apu_mmio_read(w->d,w->address,4)!=i+1)++w->failures;
    }
    return 0;
}
int main(void){
    MCPXAPUState *d=calloc(1,sizeof(*d));uint8_t *ram=calloc(1,0x10000);
    if(!d||!ram)return 2;
    g_apu_ram_ptr=ram;d->ram_ptr=ram;g_xbox_total_ram=g_xbox_map_size=0x10000;
    qemu_mutex_init(&d->lock);qemu_cond_init(&d->cond);
    for(unsigned instance=0;instance<3;++instance){
        qemu_mutex_lock(&d->lock);mcpx_apu_dsp_init(d);qemu_mutex_unlock(&d->lock);
        CHECK(punisher_apu_gp_enabled(d));
        d->regs[NV_PAPU_GPSADDR]=0x1000;d->regs[NV_PAPU_GPSMAXSGE]=1;
        put(ram+0x1000,0x5000);put(ram+0x1008,0x9000);
        put(ram+0x5000,0x08f484);put(ram+0x5004,1);put(ram+0x5008,0x0c0000);
        mcpx_apu_mmio_write(d,0x3fffc,1,4);mcpx_apu_mmio_write(d,0x3fffc,3,4);
        CHECK(mcpx_apu_mmio_read(d,0x3a000,4)==0x08f484);
        CHECK(mcpx_apu_mmio_read(d,0x3fffc,4)==3);
        mcpx_apu_mmio_write(d,0x30200,0x556677,4);
        CHECK(mcpx_apu_mmio_read(d,0x30200,4)==0x556677);
        put(ram+0x5810,42);qemu_mutex_lock(&d->lock);mcpx_apu_dsp_ack_poll(d);qemu_mutex_unlock(&d->lock);
        CHECK(*(uint32_t *)(ram+0x5810)==42); /* legacy ack must stay disabled */
        float bins[32][32]={{0}};bins[0][0]=0.5f;bins[1][0]=-0.5f;bins[2][0]=0.75f;
        d->monitor.point=MCPX_APU_DEBUG_MON_GP;d->ep_frame_div=2;
        qemu_mutex_lock(&d->lock);mcpx_apu_dsp_frame(d,bins);qemu_mutex_unlock(&d->lock);
        CHECK(d->monitor.frame_buf[64][0]==16384&&d->monitor.frame_buf[64][1]==-16384);
        CHECK(g_dbg.gp.cycles>0);
        CHECK(*(uint32_t *)(ram+0x5810)==42); /* synthetic program did not ack */
        Worker a={d,0x30204,0},b={d,0x30208,0};
        HANDLE workers[2]={CreateThread(NULL,0,cpu_worker,&a,0,NULL),CreateThread(NULL,0,cpu_worker,&b,0,NULL)};
        CHECK(workers[0]&&workers[1]);if(!workers[0]||!workers[1])return 2;
        for(unsigned i=0;i<500;++i){qemu_mutex_lock(&d->lock);punisher_apu_gp_idle(d);qemu_mutex_unlock(&d->lock);}
        CHECK(WaitForMultipleObjects(2,workers,TRUE,5000)==WAIT_OBJECT_0);CHECK(!a.failures&&!b.failures);
        CloseHandle(workers[0]);CloseHandle(workers[1]);
        mcpx_apu_mmio_write(d,0x3fffc,1,4);
        qemu_mutex_lock(&d->lock);mcpx_apu_dsp_frame(d,bins);qemu_mutex_unlock(&d->lock);
        CHECK(d->monitor.frame_buf[64][0]==0&&d->monitor.frame_buf[64][1]==0);
        mcpx_apu_dsp_finalize(d);CHECK(!punisher_apu_gp_enabled(d));mcpx_apu_dsp_finalize(d);
    }
    qemu_cond_destroy(&d->cond);qemu_mutex_destroy(&d->lock);free(ram);free(d);
    printf("GP runtime integration: %u checks, %u failures\n",checks,failures);return failures?1:0;
}
