/*
 * Native Linux host for The Punisher recompilation (experimental).
 *
 * The same boot sequence as the Windows host (private/native_probe/main.c,
 * generated from the framework template by scripts/prepare_native_probe.py),
 * minus the Windows-only diagnostics:
 *   - VEH -> a SIGSEGV/SIGBUS sigaction handler that forwards hardware
 *     register traps to the framework's xbox_PosixMmioFault, else reports
 *     the crash (guest registers and fault VA) and re-raises;
 *   - DbgHelp symbolisation and minidumps are not available.
 * Rendering defaults to the OpenGL back end in gl_renderer.cpp (a port of the
 * project's D3D11 renderer, per-draw verified against it);
 * PUNISHER_RENDERER=software keeps the framework's CPU NV2A executor. Either
 * way the framework's SDL framebuffer presenter shows the result, with the
 * shared in-game F1 menu (f1_menu_sdl.cpp) drawn over it.
 *
 * The XBE SHA-256 is checked before anything is mapped: the fixed guest
 * addresses used by the uncensor hooks are only valid for that image.
 */
#define _GNU_SOURCE
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ucontext.h>
#include <unistd.h>

#include <xbox/xboxrecomp.h>
#include "recomp_types.h"

#define PUNISHER_ENTRY_POINT 0x001CAF64u
#define PUNISHER_XBE_PATH "private/extracted/default.xbe"
#define PUNISHER_GAME_DIR "private/extracted"

extern ptrdiff_t g_xbox_mem_offset;
extern void xbe_entry_point(void);
extern int recomp_dispatch_init(void);
extern void xbox_WatchdogStart(void);
extern void xbox_OhciInit(void);
extern void xbox_path_init(const char *game_dir, const char *save_dir);
extern int xbox_PosixMmioFault(void *ucv, uintptr_t fault);
typedef struct MCPXAPUState MCPXAPUState;
extern MCPXAPUState *mcpx_apu_init_standalone(uint8_t *ram_ptr);
extern MCPXAPUState *g_apu_state;
extern void probe_graphics_init(void);
extern int punisher_env_kill_color_apply(unsigned char *, size_t);
extern int punisher_asset_overlay_install(void);
extern int punisher_sha256_file(const char *path, char out_hex[65]);
extern int punisher_gl_renderer_init(void);
extern void punisher_f1_menu_install(void);

static const char kExpectedXbe[] =
    "890b23438f510c2b716eadc0da98040dcd927059d63a292fbe11a557771b5aa3";

static struct sigaction s_prev_segv, s_prev_bus;

static void fault_handler(int sig, siginfo_t *si, void *ucv)
{
    uintptr_t fault = (uintptr_t)si->si_addr;
    /* The renderer's page-protection faults first (the D3D11 renderer's
     * vectored handlers, as on Windows); REG_ERR bit 1 is a write. */
    {
        extern int punisher_linux_offer_fault(void *address, int write);
        const ucontext_t *context = (const ucontext_t *)ucv;
        if (sig == SIGSEGV && punisher_linux_offer_fault((void *)fault, (context->uc_mcontext.gregs[REG_ERR] & 2) != 0))
            return;
    }
    int handled = xbox_PosixMmioFault(ucv, fault);
    static volatile int traced;
    static int trace = -1;
    if (trace < 0)
        trace = getenv("PUNISHER_TRACE_MMIO") != NULL;
    if (trace && traced < 64) {
        traced++;
        fprintf(stderr, "[MMIO] fault VA 0x%08X %s\n",
                (uint32_t)(fault - (uintptr_t)g_xbox_mem_offset), handled ? "handled" : "NOT handled");
    }
    if (handled)
        return; /* emulated register access; resume after the instruction */
    ucontext_t *uc = (ucontext_t *)ucv;
    fprintf(stderr, "[CRASH] signal %d at RIP=0x%llX, fault addr=0x%llX\n", sig,
            (unsigned long long)uc->uc_mcontext.gregs[REG_RIP], (unsigned long long)fault);
    fprintf(stderr, "  Xbox regs: eax=0x%08X ecx=0x%08X edx=0x%08X esp=0x%08X\n",
            g_eax, g_ecx, g_edx, g_esp);
    fprintf(stderr, "  Xbox regs: ebx=0x%08X esi=0x%08X edi=0x%08X\n", g_ebx, g_esi, g_edi);
    fprintf(stderr, "  Xbox VA of fault: 0x%08X\n", (uint32_t)(fault - (uintptr_t)g_xbox_mem_offset));
    fflush(stderr);
    /* Chain to whatever was installed before (the framework's own watch
     * handlers), else take the default action. */
    struct sigaction *prev = sig == SIGBUS ? &s_prev_bus : &s_prev_segv;
    if ((prev->sa_flags & SA_SIGINFO) && prev->sa_sigaction) {
        prev->sa_sigaction(sig, si, ucv);
        return;
    }
    signal(sig, SIG_DFL);
    raise(sig);
}

static void *load_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    void *data = n > 0 ? malloc((size_t)n) : NULL;
    if (data && fread(data, 1, (size_t)n, f) != (size_t)n) {
        free(data);
        data = NULL;
    }
    fclose(f);
    *size = data ? (size_t)n : 0;
    return data;
}

static void *s_xbe;

/* Kernel boot and the title run on the guest thread that xbox_HostWindowMain
 * starts: the guest register file is thread-local, and SDL keeps the process
 * main thread for the window. */
static int guest_main(void)
{
    if (getenv("RECOMP_AC97_READY")) {
        g_apu_state = mcpx_apu_init_standalone((uint8_t *)xbox_GetMemoryBase());
        fprintf(stderr, "[BOOT] emulated APU %s\n", g_apu_state ? "up" : "FAILED to initialise");
    }
    xbox_kernel_init();
    xbox_path_init(PUNISHER_GAME_DIR, getenv("PUNISHER_SAVE_DIR") ? getenv("PUNISHER_SAVE_DIR") : "private/saves");
    xbox_kernel_bridge_init();
    xbox_OhciInit();
    g_esp = XBOX_STACK_TOP;
    printf("Entry point: 0x%08X  ESP: 0x%08X\n", PUNISHER_ENTRY_POINT, g_esp);
    if (!recomp_dispatch_init())
        fprintf(stderr, "[BOOT] flat dispatch unavailable; indirect calls use the binary search\n");
    xbox_WatchdogStart();
    printf("Starting game...\n");
    xbe_entry_point();
    printf("Game returned. Cleaning up...\n");
    xbox_kernel_shutdown();
    xbox_MemoryLayoutShutdown();
    free(s_xbe);
    return 0;
}

extern int xbox_HostWindowMain(int (*guest_main)(void));

int main(void)
{
    setvbuf(stdout, NULL, _IONBF, 0);
    setvbuf(stderr, NULL, _IONBF, 0);
    printf("=== The Punisher - native Linux host (experimental) ===\n");

    char hex[65];
    if (!punisher_sha256_file(PUNISHER_XBE_PATH, hex) || strcmp(hex, kExpectedXbe) != 0) {
        fprintf(stderr, "Unsupported or missing XBE at %s (run scripts/setup_from_iso.py)\n", PUNISHER_XBE_PATH);
        return 1;
    }
    size_t xbe_size = 0;
    s_xbe = load_file(PUNISHER_XBE_PATH, &xbe_size);
    if (!s_xbe) {
        fprintf(stderr, "Cannot read %s\n", PUNISHER_XBE_PATH);
        return 1;
    }
    printf("XBE loaded: %zu bytes\n", xbe_size);
    probe_graphics_init();

    /* Reserve the guest address space before SDL/OpenGL start: their
     * mappings otherwise land inside the 4 GB guest range and the
     * contiguous window and device apertures fail to map. */
    if (!xbox_MemoryLayoutInit(s_xbe, xbe_size)) {
        fprintf(stderr, "Failed to initialize the Xbox memory layout\n");
        return 1;
    }
    g_xbox_mem_offset = xbox_GetMemoryOffset();
    punisher_env_kill_color_apply((unsigned char *)g_xbox_mem_offset, xbox_GetMappedSize());
    punisher_asset_overlay_install();
    /* OpenGL back end by default, as Windows uses its GPU renderer; its EGL
     * context is created lazily on the NV2A thread, after the guest range is
     * reserved. PUNISHER_RENDERER=software (or cpu) selects the CPU path. */
    {
        const char *r = getenv("PUNISHER_RENDERER");
        if (!r || !*r)
            setenv("PUNISHER_RENDERER", "gl", 1);
        else if (strcmp(r, "gl") && strcmp(r, "software") && strcmp(r, "cpu") && strcmp(r, "d3d11")) {
            fprintf(stderr, "PUNISHER_RENDERER must be d3d11, gl, software or cpu\n");
            return 1;
        }
    }
    if (!strcmp(getenv("PUNISHER_RENDERER"), "gl") && !punisher_gl_renderer_init()) {
        fprintf(stderr, "OpenGL renderer could not be registered\n");
        return 1;
    }
    /* d3d11: the Windows D3D11 renderer itself (src/renderer), on DXVK-native
     * (docs/LINUX_DXVK.md). Its device is created on the NV2A thread at the
     * first draw, after the guest range is reserved. */
    if (!strcmp(getenv("PUNISHER_RENDERER"), "d3d11")) {
#ifdef PUNISHER_HAVE_D3D11
        extern void probe_renderer_init(void);
        probe_renderer_init();
#else
        fprintf(stderr, "PUNISHER_RENDERER=d3d11: this build has no DXVK renderer (platform/linux/tools/setup_dxvk_deps.sh)\n");
        return 1;
#endif
    }
    punisher_f1_menu_install();
    printf("Xbox memory mapped. Offset: 0x%llX\n", (unsigned long long)g_xbox_mem_offset);

    struct sigaction sa;
    memset(&sa, 0, sizeof(sa));
    sa.sa_sigaction = fault_handler;
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGSEGV, &sa, &s_prev_segv);
    sigaction(SIGBUS, &sa, &s_prev_bus);

    /* Show the framebuffer window unless the caller asked for headless;
     * scale 1 keeps automated runs small. */
    setenv("RECOMP_FB_WINDOW", "1", 0);
    setenv("RECOMP_WINDOW_SCALE", "1", 0);
    return xbox_HostWindowMain(guest_main);
}
