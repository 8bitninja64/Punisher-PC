#include <stdint.h>
#include <stddef.h>
#include "recomp_types.h"
RECOMP_TLS uint32_t g_eax, g_ebx, g_ecx, g_edx, g_esi, g_edi, g_ebp, g_esp;
RECOMP_TLS uint32_t g_seh_ebp, g_eflags;
RECOMP_TLS int g_df;
ptrdiff_t g_xbox_mem_offset;
static uint8_t memory[8192];
static int failed, allocations, calls;
uint32_t xbox_HeapAlloc(uint32_t size, uint32_t alignment) {
    if (size != 4096 || alignment != 16) failed = 1;
    allocations++;
    return 4096;
}
void sub_00321950(void) {
    if (g_eax != 0x1234 || g_df || g_esp != 8188 || MEM32(g_esp)) failed = 1;
    MEM32(128) = ++calls;
    g_eax = g_ebx = g_ecx = g_edx = g_esi = g_edi = g_ebp = g_seh_ebp = 0;
    g_eflags = 0; g_df = 1;
    g_esp += 4;
}
extern void probe_apply_gpu_fixups(uint32_t);
int main(void) {
    g_xbox_mem_offset = (ptrdiff_t)memory;
    g_eax=1; g_ebx=2; g_ecx=3; g_edx=4; g_esi=5; g_edi=6;
    g_ebp=7; g_esp=8; g_seh_ebp=9; g_eflags=0x602; g_df=1;
    for (int i=0; i<2; ++i) {
        probe_apply_gpu_fixups(0x1234);
        if (g_eax!=1 || g_ebx!=2 || g_ecx!=3 || g_edx!=4 || g_esi!=5 ||
            g_edi!=6 || g_ebp!=7 || g_esp!=8 || g_seh_ebp!=9 ||
            g_eflags!=0x602 || g_df!=1) failed=1;
    }
    return failed || allocations!=1 || MEM32(128)!=2;
}
