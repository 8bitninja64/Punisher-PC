/* Actual allocator/APU routing after merged heap records become empty.
 * The oracle is allocation ownership and explicit RAM naming, not the resolver. */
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
typedef struct Block {uint32_t address,size;int named;} Block;
static void name_block(Block *block){
    for(uint32_t page=block->address&~4095u;page<block->address+block->size;page+=4096)
        xbox_PhysNoteRamName(page<block->address?block->address:page);
    block->named=1;
}
static void check_block(Block block){
    if(!block.address)return;
    for(uint32_t offset=0;offset<block.size;offset+=block.size-1){
        uint32_t a=block.address+offset;
        uint8_t *ram=g_apu_ram_ptr+a,*window=g_apu_ram_ptr+XBOX_CONTIG_BASE+a;
        uint8_t *expected=block.named?ram:window;
        CHECK(mcpx_apu_phys(a)==expected);
        size_t span=block.size-offset;
        CHECK(mcpx_apu_phys_span(a,&span)==expected);
        CHECK(span>0&&span<=block.size-offset);
        *ram=0x35;*window=0xa7;
        uint8_t output=0,input=0xd6;
        CHECK(punisher_gp_physical_copy(a,&output,1,0));
        CHECK(output==(block.named?0x35:0xa7));
        CHECK(punisher_gp_physical_copy(a,&input,1,1));
        CHECK(*expected==input);
        CHECK(block.named?*window==0xa7:*ram==0x35);
    }
}
static uint32_t random_word(void){static uint32_t state=0x296b8a13;state^=state<<13;state^=state>>17;state^=state<<5;return state;}
int main(int argc,char **argv){
    if(argc!=2)return 2;
    _putenv_s("RECOMP_HEAP_RECLAIM","1");
    FILE *file=fopen(argv[1],"rb");if(!file)return 2;
    fseek(file,0,SEEK_END);long bytes=ftell(file);rewind(file);
    if(bytes<=0||bytes>1048576){fclose(file);return 2;}
    uint8_t *xbe=malloc(bytes);if(!xbe||fread(xbe,1,bytes,file)!=(size_t)bytes)return 2;
    fclose(file);int okay=xbox_MemoryLayoutInit(xbe,bytes);free(xbe);if(!okay)return 2;
    g_apu_ram_ptr=(uint8_t *)(uintptr_t)xbox_GetMemoryOffset();
    Block blocks[32]={0};
    for(unsigned i=0;i<5;++i){blocks[i]=(Block){xbox_HeapAlloc(0x400,16),0x400,0};if(!blocks[i].address)return 2;}
    uint32_t start=blocks[0].address&~4095u;
    if(start+0x100000>XBOX_CONTIG_SIZE)return 2;
    xbox_ContiguousClaim(XBOX_CONTIG_BASE+start,0x100000);
    name_block(&blocks[0]);check_block(blocks[0]);
    xbox_HeapFree(blocks[2].address);blocks[2].address=0;
    xbox_HeapFree(blocks[1].address);blocks[1].address=0; // merged record 2 is empty
    check_block(blocks[0]); // original lookup chooses a later free block
    name_block(&blocks[4]);check_block(blocks[4]);
    /* Reuse/split/coalesce at different indices and alignments. Mark every
     * intersected page of named blocks; unnamed neighbors must stay separate. */
    for(unsigned iteration=0;iteration<400;++iteration){
        unsigned slot=random_word()%32;
        if(blocks[slot].address){xbox_HeapFree(blocks[slot].address);blocks[slot].address=0;}
        if(random_word()&3){
            uint32_t size=16+(random_word()%256)*16;
            uint32_t address=xbox_HeapAlloc(size,16u<<(random_word()%5));
            if(!address||address+size>start+0x100000)return 2;
            blocks[slot]=(Block){address,size,0};
            if(random_word()&1)name_block(&blocks[slot]);
        }
        for(unsigned i=0;i<32;++i)check_block(blocks[i]);
    }
    printf("Heap name churn: %u checks, %u failures\n",checks,failures);
    return failures?1:0;
}
