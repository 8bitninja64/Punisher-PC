/* Real allocator/APU resolution, synthetic title and distinct physical backings.
 * Expected bytes come from resolving each byte independently, not a page rule. */
#include "kernel.h"
#include "xbox_memory_layout.h"
#include "audio_gp_memory.h"
#include <stdio.h>
#include <stdlib.h>
typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup(uint32_t va){(void)va;return NULL;}
recomp_func_t recomp_lookup_manual(uint32_t va){(void)va;return NULL;}
static unsigned checks,failures;
#define CHECK(x) do{++checks;if(!(x)){if(++failures<=20)printf("FAIL line %d: %s\n",__LINE__,#x);}}while(0)
static void transfer(uint32_t start,size_t bytes)
{
    uint8_t expected[8192],actual[8192],input[8192];
    uint32_t base=start&~4095u,end=(uint32_t)(start+bytes+4095)&~4095u;
    if(bytes>sizeof expected)abort();
    memset(g_apu_ram_ptr+base,0x35,end-base);
    memset(g_apu_ram_ptr+XBOX_CONTIG_BASE+base,0xa7,end-base);
    for(size_t i=0;i<bytes;++i){expected[i]=*mcpx_apu_phys(start+i);input[i]=(uint8_t)(i*13+9);}
    CHECK(punisher_gp_physical_copy(start,actual,bytes,0));
    CHECK(!memcmp(expected,actual,bytes));
    CHECK(punisher_gp_physical_copy(start,input,bytes,1));
    for(size_t i=0;i<bytes;++i)CHECK(*mcpx_apu_phys(start+i)==input[i]);
    /* Neither backing outside the selected destination may be overwritten. */
    for(size_t i=0;i<bytes;++i){
        uint8_t *resolved=mcpx_apu_phys(start+i);
        uint8_t *ram=g_apu_ram_ptr+start+i,*window=g_apu_ram_ptr+XBOX_CONTIG_BASE+start+i;
        CHECK(resolved==ram ? *window==0xa7 : *ram==0x35);
    }
}
int main(int argc,char **argv)
{
    if(argc!=2)return 2;
    _putenv_s("RECOMP_HEAP_RECLAIM","1");
    FILE *file=fopen(argv[1],"rb");if(!file)return 2;
    fseek(file,0,SEEK_END);long size=ftell(file);rewind(file);
    if(size<=0||size>1048576){fclose(file);return 2;}
    uint8_t *xbe=malloc(size);
    if(!xbe||fread(xbe,1,size,file)!=(size_t)size){fclose(file);free(xbe);return 2;}
    fclose(file);int initialized=xbox_MemoryLayoutInit(xbe,size);free(xbe);if(!initialized)return 2;
    g_apu_ram_ptr=(uint8_t *)(uintptr_t)xbox_GetMemoryOffset();
    uint32_t a=xbox_HeapAlloc(0x400,4096),b=xbox_HeapAlloc(0x400,16),c=xbox_HeapAlloc(0x1800,16);
    if(!a||b!=a+0x400||c!=b+0x400||c+0x1800>XBOX_CONTIG_SIZE)return 2;
    xbox_ContiguousClaim(XBOX_CONTIG_BASE+a,0x2000);
    xbox_PhysNoteRamName(b);
    CHECK(mcpx_apu_phys(b-1)==g_apu_ram_ptr+XBOX_CONTIG_BASE+b-1);
    CHECK(mcpx_apu_phys(b)==g_apu_ram_ptr+b);
    CHECK(mcpx_apu_phys(c)==g_apu_ram_ptr+XBOX_CONTIG_BASE+c);
    transfer(b-16,32); /* window -> RAM within one page */
    transfer(c-16,32); /* RAM -> window within one page */
    transfer(b-5,0x414); /* unaligned, both transitions, same start/end backing */
    transfer(a+0xff0,64); /* ordinary page boundary */
    xbox_PhysNoteRamName(c);xbox_PhysNoteRamName(c+0x1000);
    transfer(b-16,0x1830); /* multiple pages and named blocks */
    xbox_HeapFree(b);
    transfer(b-16,0x430); /* free/rearmed mapping, live named neighbour */
    /* Exact image bounds may also fall within a page. Give this page a window
     * high-water fallback but no live contiguous allocation, then exercise
     * both image edges without modifying the original fixture image. */
    uint32_t page=a+0x4000;
    uint32_t window=xbox_ContiguousAllocEx(4096,4096,page,page+4095);
    CHECK(window==XBOX_CONTIG_BASE+page);if(!window)return 2;
    CHECK(xbox_ContiguousFree(window));
    uint32_t old_lo=g_xbox_image_lo,old_hi=g_xbox_image_hi;
    g_xbox_image_lo=page+0x40;g_xbox_image_hi=page+0x80;
    transfer(page+0x30,32);transfer(page+0x70,32);transfer(page+0x30,96);
    g_xbox_image_lo=old_lo;g_xbox_image_hi=old_hi;
    CHECK(!punisher_gp_physical_copy(0x10000000,&a,4,0));
    CHECK(!punisher_gp_physical_copy(0x0ffffffe,&a,4,1));
    printf("GP physical transfers: %u checks, %u failures\n",checks,failures);
    return failures?1:0;
}
