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
#  include <pthread.h>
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
static void thread_dump_start(void);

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
    thread_dump_start();
    return m;
}

/* Every bound thread's register table, for diagnostics that look at other threads
 * (PUNISHER_THREAD_DUMP_SECS). Appended once per thread; never freed. */
#define MAX_BOUND_THREADS 256
static struct { unsigned long tid; void **table; } s_bound[MAX_BOUND_THREADS];
static volatile long s_bound_count;

static unsigned long current_thread_id(void)
{
#if defined(_WIN32)
    return (unsigned long)GetCurrentThreadId();
#else
    return (unsigned long)pthread_self();
#endif
}

void **recomp_module_regs_bind(void)
{
    const PunisherModule *m = punisher_module();
    void **table = (void **)malloc(sizeof(void *) * RECOMP_REG_COUNT);
    if (!table) fatal("out of memory", NULL);
    for (int i = 0; i < RECOMP_REG_COUNT; i++)
        if (!(table[i] = m->reg_addr(i))) fatal("game module lacks a register", NULL);
    recomp_module_regs_tls = table;
#if defined(_WIN32)
    long slot = InterlockedIncrement(&s_bound_count) - 1;
#else
    long slot = __sync_fetch_and_add(&s_bound_count, 1);
#endif
    if (slot < MAX_BOUND_THREADS) {
        s_bound[slot].tid = current_thread_id();
        s_bound[slot].table = table;
    }
    return table;
}

/* PUNISHER_THREAD_DUMP_SECS=N (diagnostic): after N seconds, print every guest thread's
 * esp and the code addresses on its guest stack (return addresses, most recent first),
 * then again every N seconds. A stuck loader shows up as the thread whose addresses stop
 * changing. Map addresses to functions offline with the generated recomp_funcs.h. */
static void thread_dump_once(void)
{
    const uint8_t *mem = (const uint8_t *)g_xbox_mem_offset;
    long n = s_bound_count < MAX_BOUND_THREADS ? s_bound_count : MAX_BOUND_THREADS;
    fprintf(stderr, "[THREADS] %ld guest threads\n", n);
    {   /* The GPU command pointers: a walk looping in a static buffer shows GET moving there. */
        extern volatile uint32_t *xbox_Nv2aRegPtr(uint32_t offset);
        volatile uint32_t *put = xbox_Nv2aRegPtr(0x800040u), *get = xbox_Nv2aRegPtr(0x800044u);
        fprintf(stderr, "[THREADS] NV2A USER PUT=%08X GET=%08X\n", put ? (unsigned)*put : 0u, get ? (unsigned)*get : 0u);
    }
    for (long i = 0; i < n; i++) {
        uint32_t esp = *(volatile uint32_t *)s_bound[i].table[RECOMP_REG_g_esp];
        fprintf(stderr, "[THREADS] tid=%lu esp=%08X:", s_bound[i].tid, (unsigned)esp);
        /* Only a stack inside guest RAM (64 MB): an exited or never-run thread's
         * table can hold any value, and reading it faulted (fvv3_04). */
        if (esp >= 0x04000000u - 4096u) { fputs(" (outside guest RAM)\n", stderr); continue; }
        /* Copy the stack window without touching it directly: guest pages can be
         * protected for deferred readback, and a fault here would run the renderer's
         * handler on this thread (the dump went silent after one pass). */
        static uint32_t window[1024];
        uint32_t words = 0;
        if (mem && esp) {
#if defined(_WIN32)
            SIZE_T got = 0;
            for (uint32_t bytes = sizeof window; bytes >= 64 && !got; bytes /= 2)
                if (!ReadProcessMemory(GetCurrentProcess(), mem + esp, window, bytes, &got)) got = 0;
            words = (uint32_t)(got / 4);
#else
            memcpy(window, mem + esp, sizeof window); words = 1024;
#endif
        }
        for (uint32_t k = 0, shown = 0; k < words && shown < 24; k++) {
            uint32_t v = window[k];
            if (v >= g_xbox_code_lo && v < g_xbox_code_hi) { fprintf(stderr, " %08X", (unsigned)v); shown++; }
        }
        fputc('\n', stderr);
    }
    fflush(stderr);
}

#if defined(_WIN32)
#include <tlhelp32.h>
#include <psapi.h>
/* Every host thread's native stack (Windows): suspend, unwind with the PE tables,
 * print module+offset per frame. Symbolize offline (tools/cpu_profile). */
static void host_stacks_once(void)
{
    DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    THREADENTRY32 te;
    if (snap == INVALID_HANDLE_VALUE) return;
    te.dwSize = sizeof te;
    for (BOOL ok = Thread32First(snap, &te); ok; ok = Thread32Next(snap, &te)) {
        if (te.th32OwnerProcessID != pid || te.th32ThreadID == self) continue;
        HANDLE th = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);
        if (!th) continue;
        DWORD64 pcs[24]; int depth = 0;
        if (SuspendThread(th) != (DWORD)-1) {
            CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_FULL;
            if (GetThreadContext(th, &c)) {
                while (c.Rip && depth < 24) {
                    DWORD64 image = 0; pcs[depth++] = c.Rip;
                    PRUNTIME_FUNCTION f = RtlLookupFunctionEntry(c.Rip, &image, NULL);
                    if (f) { void *data; DWORD64 frame; RtlVirtualUnwind(UNW_FLAG_NHANDLER, image, c.Rip, f, &c, &data, &frame, NULL); }
                    else { c.Rip = *(DWORD64 *)c.Rsp; c.Rsp += 8; }
                }
            }
            ResumeThread(th);
        }
        CloseHandle(th);
        fprintf(stderr, "[HOST STACK] tid=%lu", (unsigned long)te.th32ThreadID);
        for (int i = 0; i < depth; i++) {
            HMODULE mod = NULL; char name[MAX_PATH] = "?";
            if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                   (LPCSTR)(uintptr_t)pcs[i], &mod) && mod) {
                char path[MAX_PATH]; GetModuleFileNameA(mod, path, MAX_PATH);
                const char *b = strrchr(path, '\\'); snprintf(name, sizeof name, "%s", b ? b + 1 : path);
                fprintf(stderr, " %s+0x%llX", name, (unsigned long long)(pcs[i] - (DWORD64)(uintptr_t)mod));
            } else fprintf(stderr, " ?%llX", (unsigned long long)pcs[i]);
        }
        fputc('\n', stderr);
    }
    CloseHandle(snap);
    fflush(stderr);
}
static DWORD WINAPI thread_dump_main(LPVOID arg)
{
    for (;;) {
        Sleep((DWORD)(uintptr_t)arg * 1000u);
        thread_dump_once();
        if (getenv("PUNISHER_THREAD_DUMP_HOST")) host_stacks_once();
    }
}
#else
static void *thread_dump_main(void *arg)
{
    for (;;) { sleep((unsigned)(uintptr_t)arg); thread_dump_once(); }
}
#endif

static void thread_dump_start(void)
{
    const char *v = getenv("PUNISHER_THREAD_DUMP_SECS");
    unsigned secs = v ? (unsigned)strtoul(v, NULL, 10) : 0;
    if (!secs) return;
#if defined(_WIN32)
    CloseHandle(CreateThread(NULL, 0, thread_dump_main, (LPVOID)(uintptr_t)secs, 0, NULL));
#else
    pthread_t t; pthread_create(&t, NULL, thread_dump_main, (void *)(uintptr_t)secs); pthread_detach(t);
#endif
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
