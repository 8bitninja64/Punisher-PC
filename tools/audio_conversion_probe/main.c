/* Execute the original translated coefficient converter with controlled GP
   input. Title code/data and captured parameters stay in private artifacts. */
#include "recomp_types.h"
#include <stdio.h>
#include <stdlib.h>
RECOMP_TLS uint32_t g_eax,g_ebx,g_ecx,g_edx,g_esi,g_edi,g_ebp,g_esp,g_seh_ebp,g_eflags,g_fs_base;
RECOMP_TLS int g_df,g_fp_top,g_fp_cmp;
RECOMP_TLS double g_fp_stack[8];
RECOMP_TLS uint16_t g_fp_control_word=0x037f,g_fp_cc;
ptrdiff_t g_xbox_mem_offset;
extern void sub_002A051A(void);
static void require(int condition,const char *message) {
    if (!condition) {fprintf(stderr,"%s\n",message);exit(2);}
}
static void read_exact(const char *path,void *out,size_t count) {
    FILE *f=fopen(path,"rb"); require(f!=NULL,"Cannot open private input");
    require(fread(out,1,count,f)==count && fgetc(f)==EOF,"Unexpected input size");fclose(f);
}
int main(int argc,char **argv) {
    require(argc==5,"Usage: probe MAPPED_IMAGE LISTENER GP_STATE OUTPUT");
    uint8_t *memory=calloc(1,64u*1024*1024);require(memory!=NULL,"Allocation failed");
    read_exact(argv[1],memory,16u*1024*1024);
    g_xbox_mem_offset=(ptrdiff_t)memory;
    const uint32_t state=0x2001000,listener=0x2003000,object=0x2004000,stack=0x3fff000;
    uint8_t gp_state[2216];read_exact(argv[3],gp_state,sizeof(gp_state));
    /* Original GetEffectData supplies only the leading 0x118 bytes. */
    memcpy(memory+state,gp_state,0x118);
    MEM32(state-4)=0x12345678;MEM32(state+0x220)=0xabcdef01;
    MEM32(listener)=0xfff;read_exact(argv[2],memory+listener+4,48);
    g_ecx=object;g_esp=stack;g_ebp=g_seh_ebp=0x314159;
    g_ebx=0x123;g_esi=0x456;g_edi=0x789;
    MEM32(stack)=0xf00d;MEM32(stack+4)=listener;MEM32(stack+8)=state;
    sub_002A051A();
    require(g_esp==stack+12 && g_ebp==0x314159 && g_ebx==0x123 && g_esi==0x456 && g_edi==0x789,
            "Converter violated original stack/register contract");
    require(MEM32(state-4)==0x12345678 && MEM32(state+0x220)==0xabcdef01,"Converter escaped bounded state");
    FILE *file=fopen(argv[4],"wb");require(file!=NULL,"Cannot open private output");
    require(fwrite(memory+state+0x118,1,0x108,file)==0x108,"Cannot save converted parameters");fclose(file);
    printf("Original converter completed; FP stack index=%d control=%04x\n",g_fp_top,g_fp_control_word);
    free(memory);return 0;
}
