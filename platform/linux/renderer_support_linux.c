/*
 * Linux: host pieces the D3D11 renderer links against, alongside
 * src/probe_gpu_callbacks.c and the framework.
 *  - PFB capture and timing: the same src/probe_pfb_capture.inc Windows
 *    compiles (src/probe_cpu_capture.c), over the framework's Win32 layer.
 *  - The CPU wall-stack sampler (src/probe_cpu_capture.c, Windows thread
 *    suspension and unwind tables) is a Windows diagnostic: unavailable here.
 *  - The renderer's vectored fault handlers (fault_record.h): registered here,
 *    offered every access fault by the host's SIGSEGV handler.
 */
#include <windows.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "probe_cpu_capture.h"
#include "probe_pfb_capture.inc"
#include "d3d11_compat/fault_record.h"

int probe_cpu_capture_start(const char *path, unsigned interval_ms, unsigned limit)
{
    (void)path; (void)interval_ms; (void)limit;
    fputs("[CPU CAPTURE] not available on Linux\n", stderr);
    return 0;
}
int probe_cpu_capture_start_pair(const char *worker_path, const char *game_path, unsigned long game_id,
                                 unsigned interval_ms, unsigned limit)
{
    (void)worker_path; (void)game_path; (void)game_id;
    return probe_cpu_capture_start(NULL, interval_ms, limit);
}
int probe_cpu_capture_finish(void) { return 0; }

/* The F1 menu draws into the Linux window presenter's back buffer through
 * these (src/renderer/window_present_linux.inc; platform/linux/f1_menu_sdl.cpp). */
void (*punisher_gpu_overlay_init)(void *window, void *device, void *context);
int (*punisher_gpu_overlay_draw)(void *render_target, uint32_t width, uint32_t height);

static PunisherFaultHandler fault_handlers[8];
static volatile int fault_handler_count;

void *punisher_add_fault_handler(uint32_t first, PunisherFaultHandler handler)
{
    (void)first;
    int n = fault_handler_count;
    if (!handler || n >= 8)
        return NULL;
    fault_handlers[n] = handler;
    __atomic_store_n(&fault_handler_count, n + 1, __ATOMIC_RELEASE);
    return (void *)&fault_handlers[n];
}

int punisher_linux_offer_fault(void *address, int write)
{
    int n = __atomic_load_n(&fault_handler_count, __ATOMIC_ACQUIRE);
    PunisherFaultRecord record;
    PunisherFaultPointers pointers = {&record, NULL};
    memset(&record, 0, sizeof record);
    record.ExceptionCode = 0xC0000005u; /* EXCEPTION_ACCESS_VIOLATION */
    record.NumberParameters = 2;
    record.ExceptionInformation[0] = write ? 1u : 0u;
    record.ExceptionInformation[1] = (uintptr_t)address;
    for (int i = 0; i < n; i++)
        if (fault_handlers[i](&pointers) == -1) /* EXCEPTION_CONTINUE_EXECUTION */
            return 1;
    return 0;
}
