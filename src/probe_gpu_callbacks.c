/* Run the hash-gated title's translated pushbuffer fixup routine on the GPU
 * worker, with a private guest stack and preserved translated CPU state. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "recomp_types.h"
extern uint32_t xbox_HeapAlloc(uint32_t size, uint32_t alignment);
extern void sub_00321950(void);

void probe_apply_gpu_fixups(uint32_t record) {
    static uint32_t stack;
    uint32_t saved[] = {g_eax, g_ebx, g_ecx, g_edx, g_esi, g_edi,
                        g_ebp, g_esp, g_seh_ebp, g_eflags};
    int saved_df = g_df;
    if (!stack) stack = xbox_HeapAlloc(4096, 16);
    if (!stack) { fputs("[STOP] GPU callback stack allocation failed\n", stderr); exit(94); }
    g_esp = stack + 4096;
    g_ebp = g_seh_ebp = 0;
    g_eax = record;
    g_df = 0;
    PUSH32(g_esp, 0);
    sub_00321950();
    if (g_esp != stack + 4096) {
        fputs("[STOP] GPU fixup callback stack mismatch\n", stderr); exit(94);
    }
    g_eax = saved[0]; g_ebx = saved[1]; g_ecx = saved[2]; g_edx = saved[3];
    g_esi = saved[4]; g_edi = saved[5]; g_ebp = saved[6]; g_esp = saved[7];
    g_seh_ebp = saved[8]; g_eflags = saved[9]; g_df = saved_df;
}
