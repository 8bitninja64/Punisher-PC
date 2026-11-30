/* Real reserved guest window, page protection and VEH route. Synthetic XBE. */
#include "apu_state.h"
#include "apu.h"
#include "kernel.h"
#include "xbox_memory_layout.h"
#include "audio_gp_runtime.h"
#include <stdio.h>
#include <stdlib.h>
void *recomp_lookup(unsigned long address){(void)address;abort();}
void *recomp_lookup_manual(unsigned long address){(void)address;abort();}
extern MCPXAPUState *g_apu_state;
static unsigned checks,failures,faults;
#define CHECK(x) do{++checks;if(!(x)){++failures;printf("GP trapped MMIO FAIL line %d: %s\n",__LINE__,#x);}}while(0)
static LONG CALLBACK handler(EXCEPTION_POINTERS *ep){
    if(xbox_VehMmioFault(ep)){++faults;return EXCEPTION_CONTINUE_EXECUTION;}return EXCEPTION_CONTINUE_SEARCH;
}
static DWORD protection(const void *pointer){MEMORY_BASIC_INFORMATION info={0};return VirtualQuery(pointer,&info,sizeof(info))?info.Protect:0;}
int main(int argc,char **argv){
    if(argc<2)return 2;int legacy=argc>2;
    FILE *file=fopen(argv[1],"rb");if(!file)return 2;
    fseek(file,0,SEEK_END);long count=ftell(file);rewind(file);void *xbe=malloc(count);
    if(!xbe||fread(xbe,1,count,file)!=(size_t)count)return 2;fclose(file);
    if(!xbox_MemoryLayoutInit(xbe,count))return 2;free(xbe);
    uint8_t *base=(uint8_t *)(uintptr_t)xbox_GetMemoryOffset();
    volatile uint32_t *gp=(volatile uint32_t *)(base+0xfe830000u);
    CHECK(protection((const void *)gp)==(legacy?PAGE_READWRITE:PAGE_NOACCESS));
    CHECK(protection((const void *)(gp+0x3fff))==(legacy?PAGE_READWRITE:PAGE_NOACCESS));
    CHECK(protection(base+0xfe850000u)==PAGE_READWRITE);
    if(!legacy){
        MCPXAPUState *d=calloc(1,sizeof(*d));if(!d)return 2;
        g_apu_ram_ptr=base;d->ram_ptr=base;g_apu_state=d;
        qemu_mutex_init(&d->lock);qemu_cond_init(&d->cond);mcpx_apu_dsp_init(d);
        void *veh=AddVectoredExceptionHandler(1,handler);if(!veh)return 2;
        gp[0xfffc/4]=1;CHECK(gp[0xfffc/4]==1);
        gp[0x200/4]=0x123456;CHECK(gp[0x200/4]==0x123456);
        gp[0x3000/4]=0x234567;CHECK(gp[0x5000/4]==0x234567);
        /* Same volatile scalar loop as translated MMIO rep movsd. */
        uint32_t copied[70];for(unsigned i=0;i<70;++i)gp[0x200/4+i]=i+0x100;
        for(unsigned i=0;i<70;++i)copied[i]=gp[0x200/4+i];
        for(unsigned i=0;i<70;++i)CHECK(copied[i]==i+0x100);
        CHECK(faults==146);
        RemoveVectoredExceptionHandler(veh);mcpx_apu_dsp_finalize(d);g_apu_state=NULL;
        qemu_cond_destroy(&d->cond);qemu_mutex_destroy(&d->lock);free(d);
    }
    xbox_MemoryLayoutShutdown();
    printf("GP trapped MMIO: %u checks, %u failures, %u decoded faults\n",checks,failures,faults);return failures?1:0;
}
