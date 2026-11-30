/*
 * The runtime's side of module_abi.h (built with RECOMP_REGS_IN_MODULE): loads
 * the game module, binds its host-function slots by name, gives each thread its
 * register addresses, and provides the entry points the runtime calls
 * (recomp_dispatch_init, recomp_lookup, xbe_entry_point). runtime_glue.c
 * (tools/module_split/gen_runtime_glue.py, from the runtime's own sources)
 * adds the registry of host functions and forwarders for the translated
 * functions the runtime calls.
 *
 * The module is PUNISHER_GAME_MODULE, else punisher_game.dll / .so beside the
 * executable. A missing or mismatched module stops the process with a message.
 */
#include "recomp_types.h"
#include "kernel/recomp_module_regs.h"
#include "module_abi.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32)
#  include <windows.h>
#else
#  include <dlfcn.h>
#  include <limits.h>
#  include <unistd.h>
#endif

#ifndef PUNISHER_XBE_SHA256
#  define PUNISHER_XBE_SHA256 "890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3"
#endif

/* runtime_glue.c */
typedef struct { const char *name; punisher_func_t func; } PunisherHostEntry;
extern const PunisherHostEntry g_punisher_runtime_hosts[];

RECOMP_MODREG_TLS void **recomp_module_regs_tls;
static const PunisherModule *s_module;

static void fatal(const char *what, const char *detail)
{
    fprintf(stderr, "[MODULE] %s%s%s\n", what, detail ? ": " : "", detail ? detail : "");
    fflush(stderr);
    exit(91);
}

static void module_path(char *out, size_t size)
{
    const char *env = getenv("PUNISHER_GAME_MODULE");
    if (env && *env) {
        snprintf(out, size, "%s", env);
        return;
    }
#if defined(_WIN32)
    DWORD n = GetModuleFileNameA(NULL, out, (DWORD)size);
    char *slash = n ? strrchr(out, '\\') : NULL;
    if (!slash) fatal("cannot find the executable folder", NULL);
    snprintf(slash + 1, size - (size_t)(slash + 1 - out), "punisher_game.dll");
#else
    ssize_t n = readlink("/proc/self/exe", out, size - 1);
    if (n <= 0) fatal("cannot find the executable folder", NULL);
    out[n] = 0;
    char *slash = strrchr(out, '/');
    if (!slash) fatal("cannot find the executable folder", NULL);
    snprintf(slash + 1, size - (size_t)(slash + 1 - out), "punisher_game.so");
#endif
}

static const PunisherRuntimeApi s_api = {
    PUNISHER_MODULE_ABI, sizeof(PunisherRuntimeApi),
    recomp_debug_service, recomp_guest_longjmp, recomp_setjmp_slot,
    recomp_icall_fail_log, recomp_icall_not_code_log,
    (punisher_func_t (*)(uint32_t))recomp_lookup_kernel, (punisher_func_t (*)(uint32_t))recomp_lookup_manual,
    recomp_unimpl, xbox_CpuSetInterruptFlag, xbox_Cpuid, xbox_PortIn, xbox_PortOut,
    xbox_ReadTimeStampCounter,
};

const PunisherModule *punisher_module(void)
{
    if (s_module)
        return s_module;
    char path[4096];
    module_path(path, sizeof path);
    PunisherModuleInit init = NULL;
#if defined(_WIN32)
    HMODULE lib = LoadLibraryA(path);
    if (!lib) {
        char why[32];
        snprintf(why, sizeof why, "error %lu", (unsigned long)GetLastError());
        fprintf(stderr, "[MODULE] %s\n", path);
        fatal("cannot load the game module", why);
    }
    init = (PunisherModuleInit)(void *)GetProcAddress(lib, PUNISHER_MODULE_INIT);
#else
    void *lib = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!lib) fatal("cannot load the game module", dlerror());
    init = (PunisherModuleInit)dlsym(lib, PUNISHER_MODULE_INIT);
#endif
    if (!init) fatal("not a game module", path);
    const PunisherModule *m = init(&s_api);
    if (!m || m->abi != PUNISHER_MODULE_ABI || m->size != sizeof(PunisherModule) || m->reg_count != RECOMP_REG_COUNT)
        fatal("game module built for another runtime version; rebuild it", path);
    if (strcmp(m->xbe_sha256, PUNISHER_XBE_SHA256) != 0)
        fatal("game module was translated from a different default.xbe", m->xbe_sha256);
    for (uint32_t i = 0; i < m->host_count; i++) {
        const PunisherHostEntry *e = g_punisher_runtime_hosts;
        while (e->name && strcmp(e->name, m->host_names[i]) != 0)
            e++;
        if (!e->name)
            fatal("the runtime does not provide a function the game module needs", m->host_names[i]);
        m->host_slots[i] = e->func;
    }
    fprintf(stderr, "[MODULE] %s: %u host functions bound\n", path, m->host_count);
    s_module = m;
    return m;
}

void **recomp_module_regs_bind(void)
{
    const PunisherModule *m = punisher_module();
    void **table = (void **)malloc(sizeof(void *) * RECOMP_REG_COUNT);
    if (!table) fatal("out of memory", NULL);
    for (int i = 0; i < RECOMP_REG_COUNT; i++)
        if (!(table[i] = m->reg_addr(i))) fatal("game module lacks a register", NULL);
    recomp_module_regs_tls = table;
    return table;
}

static void publish_memory(const PunisherModule *m)
{
    m->set_memory(g_xbox_mem_offset, g_xbox_code_lo, g_xbox_code_hi);
}

int recomp_dispatch_init(void)
{
    const PunisherModule *m = punisher_module();
    publish_memory(m);
    return m->dispatch_init();
}

recomp_func_t recomp_lookup(uint32_t va)
{
    return (recomp_func_t)punisher_module()->lookup(va);
}

void xbe_entry_point(void)
{
    const PunisherModule *m = punisher_module();
    publish_memory(m);
    m->entry_point();
}

/* For runtime_glue.c's forwarders: a translated function by name (wrapped
 * bodies) or guest address. */
punisher_func_t punisher_module_function(const char *name, uint32_t va)
{
    const PunisherModule *m = punisher_module();
    if (strstr(name, "_gen")) {
        for (uint32_t i = 0; i < m->gen_count; i++)
            if (strcmp(m->gen_names[i], name) == 0)
                return m->gen_funcs[i];
    } else {
        punisher_func_t f = m->lookup(va);
        if (f) return f;
    }
    fatal("the game module has no such function", name);
    return NULL;
}
