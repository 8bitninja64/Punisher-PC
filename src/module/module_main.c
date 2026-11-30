/*
 * The game module's side of module_abi.h: compiled with the translated code
 * into punisher_game.dll / .so (never into the runtime).
 *
 * It owns the guest register file (recomp_regs_defs.inc, the same definitions
 * a single-executable build has), the memory layout values every translated
 * access reads, and the indirect-call diagnostics, and forwards the runtime
 * services the translated code calls to the table the runtime passes in.
 * module_glue.c (tools/module_split/gen_module_glue.py, from the generated
 * sources) adds the host-function slots, the strict stubs for unresolved
 * functions and the table of wrapped bodies.
 */
#include "recomp_types.h"
#include "kernel/xbox_memory_layout.h"
#include "kernel/recomp_module_regs.h"
#include "module_abi.h"

#include <stdio.h>
#include <stdlib.h>

#if defined(_WIN32)
#  define PUNISHER_MODULE_EXPORT __declspec(dllexport)
#else
#  define PUNISHER_MODULE_EXPORT __attribute__((visibility("default")))
#endif

#include "kernel/recomp_regs_defs.inc"

ptrdiff_t g_xbox_mem_offset = 0;
uint32_t g_xbox_code_lo = 0;
uint32_t g_xbox_code_hi = 0;
volatile uint32_t g_icall_trace[ICALL_TRACE_SIZE] = {0};
volatile uint32_t g_icall_trace_idx = 0;
volatile uint64_t g_icall_count = 0;

static const PunisherRuntimeApi *s_api;

/* ---- runtime services the translated code calls ---------------------- */

void recomp_debug_service(uint32_t service, uint32_t arg_va) { s_api->debug_service(service, arg_va); }
int recomp_guest_longjmp(uint32_t buf_va, uint32_t value) { return s_api->guest_longjmp(buf_va, value); }
jmp_buf *recomp_setjmp_slot(uint32_t buf_va) { return s_api->setjmp_slot(buf_va); }
void recomp_icall_fail_log(uint32_t va) { s_api->icall_fail_log(va); }
void recomp_icall_not_code_log(uint32_t va) { s_api->icall_not_code_log(va); }
recomp_func_t recomp_lookup_kernel(uint32_t va) { return (recomp_func_t)s_api->lookup_kernel(va); }
recomp_func_t recomp_lookup_manual(uint32_t va) { return (recomp_func_t)s_api->lookup_manual(va); }
void recomp_unimpl(const char *text, uint32_t va) { s_api->unimpl(text, va); }
void xbox_CpuSetInterruptFlag(int enabled) { s_api->cpu_set_interrupt_flag(enabled); }
void xbox_Cpuid(uint32_t leaf, uint32_t subleaf, uint32_t out[4]) { s_api->cpuid(leaf, subleaf, out); }
uint32_t xbox_PortIn(uint32_t port, int width) { return s_api->port_in(port, width); }
void xbox_PortOut(uint32_t port, uint32_t value, int width) { s_api->port_out(port, value, width); }
uint64_t xbox_ReadTimeStampCounter(void) { return s_api->read_time_stamp_counter(); }

/* ---- the module table -------------------------------------------------- */

static void *reg_addr(int id)
{
    switch (id) {
#define RECOMP_REG_CASE(type, name, dims) case RECOMP_REG_##name: return (void *)&name;
    RECOMP_REG_LIST(RECOMP_REG_CASE)
#undef RECOMP_REG_CASE
    default: return NULL;
    }
}

static void set_memory(ptrdiff_t mem_offset, uint32_t code_lo, uint32_t code_hi)
{
    g_xbox_mem_offset = mem_offset;
    g_xbox_code_lo = code_lo;
    g_xbox_code_hi = code_hi;
}

extern int recomp_dispatch_init(void);
extern void xbe_entry_point(void);

/* module_glue.c */
extern const char *const g_punisher_host_names[];
extern punisher_func_t g_punisher_host_slots[];
extern const uint32_t g_punisher_host_count;
extern const char *const g_punisher_gen_names[];
extern const punisher_func_t g_punisher_gen_funcs[];
extern const uint32_t g_punisher_gen_count;
extern const char g_punisher_xbe_sha256[];

static PunisherModule s_module;

PUNISHER_MODULE_EXPORT const PunisherModule *punisher_module_init(const PunisherRuntimeApi *api)
{
    if (!api || api->abi != PUNISHER_MODULE_ABI || api->size != sizeof(PunisherRuntimeApi))
        return NULL;
    s_api = api;
    s_module.abi = PUNISHER_MODULE_ABI;
    s_module.size = sizeof(PunisherModule);
    s_module.reg_count = RECOMP_REG_COUNT;
    s_module.xbe_sha256 = g_punisher_xbe_sha256;
    s_module.reg_addr = reg_addr;
    s_module.set_memory = set_memory;
    s_module.dispatch_init = recomp_dispatch_init;
    s_module.lookup = (punisher_func_t (*)(uint32_t))recomp_lookup;
    s_module.entry_point = xbe_entry_point;
    s_module.host_names = g_punisher_host_names;
    s_module.host_slots = g_punisher_host_slots;
    s_module.host_count = g_punisher_host_count;
    s_module.gen_names = g_punisher_gen_names;
    s_module.gen_funcs = g_punisher_gen_funcs;
    s_module.gen_count = g_punisher_gen_count;
    return &s_module;
}
