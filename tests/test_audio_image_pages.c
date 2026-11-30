/* Actual allocator/APU/ordinal-166 regression; synthetic XBE only.
 * A range containing only an image page must fail in strict mode. The older
 * preference mode deliberately reproduces its fallback into that page. */
#include "kernel.h"
#include "xbox_memory_layout.h"
#include "apu_shim.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup(uint32_t va) { (void)va; return NULL; }
recomp_func_t recomp_lookup_manual(uint32_t va) { (void)va; return NULL; }
extern recomp_func_t recomp_lookup_kernel(uint32_t va);
extern RECOMP_TLS uint32_t g_eax, g_esp;
static int failures, checks;
static void check(int condition, const char *message)
{
    ++checks;
    printf("%s: %s\n", condition ? "PASS" : "FAIL", message);
    if (!condition) ++failures;
}
static uint32_t pinned(recomp_func_t fn, uint32_t stack, uint32_t physical)
{
    uint32_t *words = (uint32_t *)(g_apu_ram_ptr + stack);
    words[0]=0; words[1]=4096; words[2]=physical; words[3]=physical+4095;
    words[4]=4096; words[5]=4;
    g_esp=stack; g_eax=0xdeadbeef; fn();
    return g_eax;
}
int main(int argc, char **argv)
{
    if (argc!=3) return 2;
    int mode=atoi(argv[2]);
    if (mode<0 || mode>2) return 2;
    _putenv_s("RECOMP_CONTIG_AVOID_IMAGE",argv[2]);
    _putenv_s("RECOMP_HEAP_RECLAIM","1");
    FILE *f=fopen(argv[1],"rb"); if(!f)return 2;
    fseek(f,0,SEEK_END); long size=ftell(f); rewind(f);
    if(size<=0 || size>1048576){fclose(f);return 2;}
    unsigned char *xbe=malloc((size_t)size);
    if(!xbe || fread(xbe,1,(size_t)size,f)!=(size_t)size){fclose(f);free(xbe);return 2;}
    fclose(f);
    if(!xbox_MemoryLayoutInit(xbe,(size_t)size)){free(xbe);return 2;}
    free(xbe);
    g_apu_ram_ptr=(uint8_t *)(uintptr_t)xbox_GetMemoryOffset();
    uint32_t source=g_xbox_image_lo, page=source&~4095u;
    if(g_xbox_image_hi-source<16 || page+4096>XBOX_CONTIG_SIZE)return 2;
    memset(g_apu_ram_ptr+source,128,16); /* U8 silence in synthetic image. */
    memset(g_apu_ram_ptr+XBOX_CONTIG_BASE+page,0x5a,4096);
    uint32_t block=xbox_ContiguousAllocEx(4096,4096,page,page+4095);
    check(mode==2 ? !block : block==XBOX_CONTIG_BASE+page,
          "image-only physical range: strict refusal, legacy/preference fallback");
    check(g_apu_ram_ptr[source]==128,"allocator preserves image CPU bytes");
    uint32_t physical=(uint32_t)xbox_MmGetPhysicalAddress((PVOID)(uintptr_t)source);
    check(physical==source,"image physical address remains unchanged");
    check(mcpx_apu_phys(physical)==g_apu_ram_ptr+(mode==2?source:XBOX_CONTIG_BASE+source),
          "APU reaches the image only when it has a unique physical page");
    check(*mcpx_apu_phys(physical)==(mode==2?128:0),
          "strict mode preserves U8 silence; overlap reproduces negative full scale");

    uint32_t scratch=xbox_HeapAlloc(8192,4096);
    if(!scratch)return 2;
    *(uint32_t *)(g_apu_ram_ptr+scratch)=0x80000000u|166;
    xbox_kernel_set_thunk_address(scratch,1); xbox_kernel_bridge_init();
    recomp_func_t fn=recomp_lookup_kernel(*(uint32_t *)(g_apu_ram_ptr+scratch));
    if(!fn)return 2;
    uint32_t result=pinned(fn,scratch+4096,page);
    check(mode==2 ? !result : result==XBOX_CONTIG_BASE+page,
          "ordinal 166 exact-address request cannot bypass strict exclusion");
    check(mode!=2 || g_apu_ram_ptr[XBOX_CONTIG_BASE+page]==0x5a,
          "refused pinned request does not zero or claim a backing page");
    check(mode!=2 || !xbox_ContiguousPageMap()[page>>12],
          "image exclusion does not mark image as live window metadata");

    uint32_t outside=(g_xbox_image_hi+4095u)&~4095u;
    result=pinned(fn,scratch+4096,outside);
    check(result==XBOX_CONTIG_BASE+outside,"exact address outside image is honoured");
    if(!result)return 1;
    g_apu_ram_ptr[result]=0x37;
    check(mcpx_apu_phys(outside)==g_apu_ram_ptr+result && *mcpx_apu_phys(outside)==0x37,
          "legitimate window metadata retains its backing page");
    if(mode==2){
        check(!pinned(fn,scratch+4096,outside),"strict pinned request refuses an occupied page");
        check(g_apu_ram_ptr[result]==0x37,"occupied-page refusal preserves metadata");
    }
    check(xbox_ContiguousFree(result),"window allocation can be freed");
    check(xbox_ContiguousAllocEx(4096,4096,outside,outside+4095)==result,
          "freed window page can be reused without image overlap");
    printf("image page policy %d: %d checks, %d failures\n",mode,checks,failures);
    return failures?1:0;
}
