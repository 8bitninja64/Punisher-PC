/*
 * Host graphics glue shared by both hosts, so Windows and Linux behave
 * identically: included by src/probe_graphics.c (Windows) and
 * platform/linux/probe_graphics_posix.c (Linux).
 *
 * The including file supplies only what fault containment and the platform
 * need, before including this:
 *   static int readable_span(uintptr_t address, unsigned bytes);  contained read check
 *   static uint32_t semaphore_target(void);                        contained device walk
 *   static void host_default_env(const char *name, const char *value);
 *   HOST_MEMORY_BARRIER()                                          full fence
 * and the renderer interface (renderer/d3d11_renderer.h on Windows; the
 * Linux renderers answer it as a synchronous renderer, linux_support.c).
 *
 * Hash-gated XDK device layout, independently observed in the guest fence
 * wait. Only actual submitted semaphore releases update completion, never a
 * timer.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "runtime/image_blit.h"
#include "patches/widescreen/widescreen.h"
#include "patches/cheats/cheats.h"
#include "patches/frame_sync/frame_sync.h"

extern void nv2a_pb_exec_flush(void);
extern void nv2a_pb_set_subchannel_handler(int (*handler)(uint32_t, uint32_t, uint32_t));
extern void nv2a_pb_exec_finish(void);
extern ptrdiff_t xbox_GetMemoryOffset(void);
extern void nv2a_pb_set_semaphore_resolver(uint32_t (*resolver)(void));
extern void nv2a_pb_set_software_method_handler(int (*handler)(uint32_t));
extern void nv2a_pb_set_semaphore_publisher(int (*publisher)(uint32_t, uint32_t));
extern void nv2a_pb_set_idle_hook(void (*hook)(void));
extern int xbox_SignalGuestEvent(uint32_t guest_va);
extern void probe_apply_gpu_fixups(uint32_t record);
extern void probe_renderer_drain_releases(void);
extern void probe_renderer_poll_releases(void);
extern int probe_renderer_take_release(unsigned int va, unsigned int value);
extern void probe_renderer_set_event_signal(int (*signal)(unsigned int event));
extern int probe_renderer_defer_event(unsigned int event);
extern int probe_renderer_async_fence(void);
extern void probe_renderer_idle(void);
extern int probe_renderer_prepare_copy(unsigned source, unsigned source_bytes, unsigned destination, unsigned destination_bytes);
extern void probe_renderer_note_write(unsigned destination, unsigned bytes);

/* PUNISHER_SWMETHOD_STATS: cumulative software-method counts by low 5 bits,
 * every 5 s on stderr. Diagnostic only. */
static void software_method_stats(uint32_t param) {
    static int on = -1;
    static unsigned long long counts[32];
    static ULONGLONG last;
    if (on < 0) on = getenv("PUNISHER_SWMETHOD_STATS") != NULL;
    if (!on) return;
    ++counts[param & 31u];
    ULONGLONG now = GetTickCount64();
    if (now - last < 5000) return;
    last = now;
    fputs("[SWMETHOD]", stderr);
    for (unsigned i = 0; i < 32; ++i) if (counts[i]) fprintf(stderr, " %u=%llu", i, counts[i]);
    fputs(" (cumulative)\n", stderr);
}

/* The game's own switches the host keeps applied: the widescreen projection
 * aspect after any device (re)initialisation, F1 cheats, and the vsync switch.
 * Each is a no-op unless its option is on. */
static void host_switch_tick(uintptr_t base) {
    if (punisher_widescreen_tick((uint8_t *)base) < 0) {
        fputs("[STOP] PUNISHER_WIDESCREEN must be 0 or 1\n", stderr); exit(94);
    }
    if (punisher_cheats_tick((uint8_t *)base) < 0) {
        fputs("[STOP] PUNISHER_CHEATS must list invulnerable, slaughter, env_actions, ammo or all\n", stderr); exit(94);
    }
    if (punisher_frame_sync_tick((uint8_t *)base) < 0) {
        fputs("[STOP] PUNISHER_GUEST_VSYNC must be 0 or 1\n", stderr); exit(94);
    }
}

/* Device-poller idle hook: the renderer's release publication, then the host
 * switches about every 8 ms, so they apply even while the title submits no
 * swaps or fences (loading screens with its own vsync switch off). */
static void graphics_idle(void) {
    static ULONGLONG last;
    ULONGLONG now;
    probe_renderer_idle();
    now = GetTickCount64();
    if (now - last < 8) return;
    last = now;
    host_switch_tick((uintptr_t)xbox_GetMemoryOffset());
}

#include "patches/fixup_throttle.inc"

/* This XDK's method 5 signals miniport+0x1A4, which is device+0x1DCC.
 * Verified from the supplied binary's software-method dispatch and wait.
 * Called only after the command is consumed, in GPU submission order. */
static int software_method(uint32_t param) {
    uintptr_t base = (uintptr_t)xbox_GetMemoryOffset();
    uint32_t device, event;
    software_method_stats(param);
    /* On the console the GPU reaches this trap only after every earlier
     * semaphore release has been written; the method-5 waiter re-reads it.
     * A valid method 5 may instead queue its signal behind those releases
     * (PUNISHER_ASYNC_FENCE). Under that option only methods with a
     * guest-visible effect here are ordering points: 13 (fixups) drains, 5 is
     * queued; NOP (0) is no trap on the console and other methods are no-ops
     * in this runtime. Without it every method drains first. A synchronous
     * renderer has nothing queued, so draining is a no-op. */
    if (param != 5 && (param == 13u || !probe_renderer_async_fence())) probe_renderer_drain_releases();
    else if (param != 5) probe_renderer_poll_releases();
    /* Software method 13 dispatches an indexed fixup record. The original
     * routine updates return jumps and copies the title's fixup data. */
    if ((param & 31u) == 13u) {
        uint64_t record = 0x0032C6E4ull + (uint64_t)(param >> 5) * 20u;
        if (record > 0x03FFFFECu || !readable_span(base + (uintptr_t)record, 20) ||
            !readable_span(base + 0x0032C4D0u, 4)) {
            fputs("[STOP] invalid GPU fixup record\n", stderr); exit(94);
        }
        --*(volatile uint32_t *)(base + 0x0032C4D0u);
        probe_apply_gpu_fixups((uint32_t)record);
        HOST_MEMORY_BARRIER(); /* Host RAM is coherent; no emulated WC flush is needed. */
        return 1;
    }
    /* Host switches are re-applied on method 1 (the XDK swap, once per
     * present), method 5 (fence interrupt) and the device poller's idle pass. */
    if (param == 1 || param == 5)
        host_switch_tick(base);
    if (param != 5) return 0;
    if (!readable_span(base + 0x0032E928u, 4)) { probe_renderer_drain_releases(); return 0; }
    device = *(volatile uint32_t *)(base + 0x0032E928u);
    if (device < 0x10000u || device > 0x03FFE220u) { probe_renderer_drain_releases(); return 0; }
    event = device + 0x1DCCu;
    if (!readable_span(base + event, 16)) { probe_renderer_drain_releases(); return 0; }
    if (probe_renderer_defer_event(event)) return 1;
    probe_renderer_drain_releases();
    return xbox_SignalGuestEvent(event);
}

static void image_prepare(uint32_t source, uint32_t source_bytes, uint32_t destination, uint32_t destination_bytes) {
    nv2a_pb_exec_flush();
    if (!probe_renderer_prepare_copy(source, source_bytes, destination, destination_bytes)) nv2a_pb_exec_finish();
}
static int image_method(uint32_t sub, uint32_t method, uint32_t param) {
    static ProbeImageBlit state;
    int result = probe_image_blit(&state, sub, method, param,
        (uint8_t *)((uintptr_t)xbox_GetMemoryOffset() + 0x80000000u), 64u * 1024u * 1024u,
        image_prepare, probe_renderer_note_write);
    if (result < 0) {
        fprintf(stderr, "[STOP] unsupported image copy sub=%u method=%X param=%08X format=%X operation=%u\n",
                sub, method, param, state.format, state.operation);
        exit(94);
    }
    return result;
}

/* Everything probe_graphics_init does on both hosts. */
static void probe_graphics_core_init(void) {
    extern void probe_pfb_set_shutdown(void (*)(void));
    extern void punisher_pfb_service_shutdown(void);
    probe_pfb_set_shutdown(punisher_pfb_service_shutdown);
    if (getenv("PUNISHER_PFB_CAPTURE")) {
        extern void xbox_SetPfbObserver(void (*)(unsigned, unsigned));
        extern void probe_pfb_observe(unsigned, unsigned);
        xbox_SetPfbObserver(probe_pfb_observe);
    }
    /* These enable implemented hardware paths; no completion counter is forged. */
    host_default_env("RECOMP_PB_EXEC", "1");
    host_default_env("RECOMP_PB_WALK", "dma");
    host_default_env("RECOMP_TITLE_KEVENTS", "1");
    host_default_env("RECOMP_VBLANK", "paced");
    host_default_env("RECOMP_AC97_READY", "1");
    host_default_env("RECOMP_USB", "1");
    host_default_env("RECOMP_HEAP_RECLAIM", "1");
    /* Static movie PCM lives in image BSS. Give it unique physical pages;
     * mode 2 refuses pressure-induced overlap instead of silently aliasing. */
    host_default_env("RECOMP_CONTIG_AVOID_IMAGE", "2");
    /* XInput stores pending status while raised; its completion DPC must wait
     * until that critical section lowers IRQL. */
    host_default_env("RECOMP_DISPATCH_GATE", "1");
    nv2a_pb_set_semaphore_resolver(semaphore_target);
    /* Async releases are inert unless the renderer enables them
     * (PUNISHER_ASYNC_SEMAPHORE): the publisher then returns zero. */
    nv2a_pb_set_semaphore_publisher(probe_renderer_take_release);
    nv2a_pb_set_idle_hook(graphics_idle);
    probe_renderer_set_event_signal(xbox_SignalGuestEvent);
    {   /* The window's GPU frame hand-off (framework: gpu_present.c on Windows,
         * fb_present_sdl.c on Linux); inert unless the renderer enables
         * PUNISHER_GPU_PRESENT. */
        extern int (*g_fb_gpu_frame)(uint32_t, uint32_t, uint32_t, uint32_t, void **);
        extern int probe_renderer_gpu_frame(unsigned int, unsigned int, unsigned int, unsigned int, void **);
        g_fb_gpu_frame = probe_renderer_gpu_frame;
    }
    nv2a_pb_set_software_method_handler(software_method);
    nv2a_pb_set_subchannel_handler(image_method);
}
