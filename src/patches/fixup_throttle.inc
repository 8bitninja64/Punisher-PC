/*
 * Shared by both hosts so Windows and Linux behave identically: included by
 * src/probe_graphics.c (Windows) and platform/linux/manual_hooks_posix.c
 * (Linux). Uses the framework's Win32 layer (GetTickCount64, SwitchToThread).
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
extern ptrdiff_t xbox_GetMemoryOffset(void);

/* RunPushBuffer fixup throttle (PUNISHER_FIXUP_THROTTLE=<n>; =stats only counts).
 *
 * XDK RunPushBuffer (0x003219F0) defers a busy static pushbuffer's patch to
 * software method 13 with a record in a 64-slot table at device+0x264
 * (20 bytes; slot = counter at device+0x4C & 63) and reuses slots without
 * waiting. The fixup routine (0x00321950) marks a record done by setting its
 * word 4 to 0xFFFFFFFF. When the pushbuffer walk is more than 64 deferred runs
 * behind -- only possible with the game's vsync wait off -- a pending record is
 * overwritten: its return jump (handled in the walk, runpb-return) and the
 * fixup data it copies into the block (vertex constants: black or false-colour
 * characters) then belong to a later run. Here, at each kick (game thread,
 * before DMA_PUT), the game waits while more than n records are pending, until
 * the walk catches up with the PUT already written -- the stall a GPU that far
 * behind imposes on it. */
static int fixup_pending(uintptr_t base, uint32_t table) {
    int pending = 0;
    for (unsigned i = 0; i < 64; i++) {
        const volatile uint32_t *r = (const volatile uint32_t *)(base + table + i * 20u);
        if (r[0] && r[1] != 0xFFFFFFFFu) pending++;
    }
    return pending;
}
void probe_fixup_throttle(void) {
    static int limit = -1, stats;
    static uint32_t last_counter;
    static int max_pending, max_delta;
    static unsigned long long kicks, waits, timeouts;
    static ULONGLONG last_report;
    uintptr_t base = (uintptr_t)xbox_GetMemoryOffset();
    uint32_t device, counter, regs;
    int pending;
    if (limit < 0) {
        const char *v = getenv("PUNISHER_FIXUP_THROTTLE");
        stats = v && !strcmp(v, "stats");
        limit = v && !stats ? atoi(v) : 0;
        if (limit < 0 || limit > 63) { fputs("[STOP] PUNISHER_FIXUP_THROTTLE must be 1..63 or stats\n", stderr); exit(94); }
        if (limit || stats) fprintf(stderr, "[FIXUP THROTTLE] limit=%d stats=%d\n", limit, stats);
    }
    if (!limit && !stats) return;
    device = *(volatile uint32_t *)(base + 0x0032E928u);
    if (device < 0x10000u || device > 0x03FF0000u) return;
    pending = fixup_pending(base, device + 0x264u);
    counter = *(volatile uint32_t *)(base + device + 0x4Cu);
    ++kicks;
    if ((int)(counter - last_counter) > max_delta && last_counter) max_delta = (int)(counter - last_counter);
    last_counter = counter;
    if (pending > max_pending) max_pending = pending;
    if (limit && pending > limit) {
        /* Wait for the walk; stop once it has caught up with the kicked PUT
         * (records still pending then are in this unkicked segment). */
        ULONGLONG start = GetTickCount64();
        regs = *(volatile uint32_t *)(base + device + 0x1C20u);
        ++waits;
        while ((pending = fixup_pending(base, device + 0x264u)) > limit) {
            if (regs && *(volatile uint32_t *)(base + regs + 0x44u) == *(volatile uint32_t *)(base + regs + 0x40u)) break;
            if (GetTickCount64() - start > 250) { ++timeouts; break; }
            SwitchToThread();
        }
    }
    if (GetTickCount64() - last_report > 5000) {
        last_report = GetTickCount64();
        fprintf(stderr, "[FIXUP THROTTLE] kicks=%llu max_pending=%d max_allocs_per_kick=%d waits=%llu timeouts=%llu\n",
                kicks, max_pending, max_delta, waits, timeouts);
    }
}

