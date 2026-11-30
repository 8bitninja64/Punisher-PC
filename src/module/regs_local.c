/*
 * The guest register file inside the process, for programs that link the
 * runtime libraries without a game module: the tests and probes. With
 * PUNISHER_GAME_MODULE the framework libraries reach the registers through
 * recomp_module_regs_bind() (recomp_module_regs.h); here that binding returns
 * these local definitions, the same ones a single-executable build has, so a
 * test's own `extern RECOMP_TLS uint32_t g_eax` and the libraries' accesses
 * see the same per-thread variables.
 *
 * Built without RECOMP_REGS_IN_MODULE. The game runtime defines
 * recomp_module_regs_bind itself (module_host.c), so the linker never takes
 * this object from the library for it.
 */
#include "recomp_types.h"
#include "kernel/xbox_memory_layout.h"
#include "kernel/recomp_module_regs.h"

#include <stdlib.h>

#include "kernel/recomp_regs_defs.inc"

#if defined(_MSC_VER)
__declspec(thread) void **recomp_module_regs_tls;
#else
__thread void **recomp_module_regs_tls;
#endif

void **recomp_module_regs_bind(void)
{
    void **table = (void **)malloc(sizeof(void *) * RECOMP_REG_COUNT);
    if (!table)
        abort();
#define RECOMP_REG_ADDR(type, name, dims) table[RECOMP_REG_##name] = (void *)&name;
    RECOMP_REG_LIST(RECOMP_REG_ADDR)
#undef RECOMP_REG_ADDR
    recomp_module_regs_tls = table;
    return table;
}
