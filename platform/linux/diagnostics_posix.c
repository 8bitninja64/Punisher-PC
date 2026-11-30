/* Linux counterpart of the strict recompilation diagnostics in
 * src/probe_diagnostics.c (same messages and exit codes; the Windows VEH
 * handle tracer and sampling thread are not ported). Unresolved or non-code
 * indirect calls and unsupported instructions stop the run loudly. */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include "recomp_types.h"

extern ptrdiff_t xbox_GetMemoryOffset(void);

static void guest_context(void)
{
    const uint8_t *base = (const uint8_t *)xbox_GetMemoryOffset();
    fprintf(stderr, "  guest esp=%08X eax=%08X ecx=%08X edx=%08X\n", g_esp, g_eax, g_ecx, g_edx);
    if (g_esp >= 0x01460000u && g_esp <= 0x0165FFC0u)
        for (unsigned i = 0; i < 16; ++i)
            fprintf(stderr, "  stack %08X = %08X\n", g_esp + 4 * i,
                    *(const uint32_t *)(base + g_esp + 4 * i));
}

typedef void (*recomp_func_t)(void);
recomp_func_t recomp_lookup_manual(uint32_t address) { (void)address; return NULL; }

void recomp_icall_fail_log(uint32_t address)
{
    fprintf(stderr, "[STOP] unresolved indirect call 0x%08X\n", address);
    guest_context();
    fflush(stderr);
    exit(91);
}

void recomp_icall_not_code_log(uint32_t address)
{
    fprintf(stderr, "[STOP] non-code indirect call 0x%08X\n", address);
    guest_context();
    fflush(stderr);
    exit(92);
}

void recomp_unimpl(const char *instruction, uint32_t address)
{
    fprintf(stderr, "[STOP] unsupported instruction %s at 0x%08X\n", instruction, address);
    fflush(stderr);
    exit(93);
}
