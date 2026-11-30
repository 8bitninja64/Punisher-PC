/*
 * The boundary between the runtime (punisher_probe.exe / punisher_linux, which
 * contains no game code) and the game module (punisher_game.dll / .so: the code
 * translated from the player's own default.xbe). Modeled on the Tenchu Z and
 * NFL Blitz 2003 ports (docs/RELEASE_MODEL_TENCHU.md).
 *
 * The module exports one C function, punisher_module_init. The runtime passes
 * the services the translated code calls (PunisherRuntimeApi) and gets back the
 * module's table (PunisherModule):
 *   - the guest registers are the module's thread-local variables; reg_addr
 *     returns the calling thread's address of one (recomp_module_regs.h);
 *   - host functions the translated code calls by name (hand-written overrides
 *     "sub_XXXXXXXX" and entry hooks "sub_XXXXXXXX_enter") are listed in
 *     host_names; the runtime stores each one in host_slots before any guest
 *     code runs, and refuses to start if one is missing;
 *   - the runtime reaches translated functions by guest address (lookup) and
 *     the bodies its overrides wrap by name (gen_names/gen_funcs).
 *
 * Bump PUNISHER_MODULE_ABI whenever this header, the register list
 * (recomp_module_regs.h) or the runtime functions below change.
 */
#ifndef PUNISHER_MODULE_ABI_H
#define PUNISHER_MODULE_ABI_H

#include <stddef.h>
#include <stdint.h>
#include <setjmp.h>

#define PUNISHER_MODULE_ABI 1u
#define PUNISHER_MODULE_INIT "punisher_module_init"

#ifdef __cplusplus
extern "C" {
#endif

typedef void (*punisher_func_t)(void);

typedef struct PunisherRuntimeApi {
    uint32_t abi;
    uint32_t size;  /* sizeof(PunisherRuntimeApi) */
    void (*debug_service)(uint32_t service, uint32_t arg_va);
    int (*guest_longjmp)(uint32_t buf_va, uint32_t value);
    jmp_buf *(*setjmp_slot)(uint32_t buf_va);
    void (*icall_fail_log)(uint32_t va);
    void (*icall_not_code_log)(uint32_t va);
    punisher_func_t (*lookup_kernel)(uint32_t va);
    punisher_func_t (*lookup_manual)(uint32_t va);
    void (*unimpl)(const char *text, uint32_t va);
    void (*cpu_set_interrupt_flag)(int enabled);
    void (*cpuid)(uint32_t leaf, uint32_t subleaf, uint32_t out[4]);
    uint32_t (*port_in)(uint32_t port, int width);
    void (*port_out)(uint32_t port, uint32_t value, int width);
    uint64_t (*read_time_stamp_counter)(void);
} PunisherRuntimeApi;

typedef struct PunisherModule {
    uint32_t abi;
    uint32_t size;          /* sizeof(PunisherModule) */
    uint32_t reg_count;     /* RECOMP_REG_COUNT */
    const char *xbe_sha256; /* the default.xbe the module was translated from */
    void *(*reg_addr)(int id);
    /* Memory layout values the translated code reads on every access; the
     * runtime sets them once the layout is initialised, before guest code. */
    void (*set_memory)(ptrdiff_t mem_offset, uint32_t code_lo, uint32_t code_hi);
    int (*dispatch_init)(void);
    punisher_func_t (*lookup)(uint32_t va);
    punisher_func_t entry_point;
    const char *const *host_names;
    punisher_func_t *host_slots;
    uint32_t host_count;
    const char *const *gen_names;
    const punisher_func_t *gen_funcs;
    uint32_t gen_count;
} PunisherModule;

typedef const PunisherModule *(*PunisherModuleInit)(const PunisherRuntimeApi *api);

#ifdef __cplusplus
}
#endif
#endif
