/* Hash-gated XDK device layout, independently observed in the guest fence wait.
 * Only actual submitted semaphore releases update completion, never a timer.
 */
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include "runtime/image_blit.h"
#include "renderer/d3d11_renderer.h"
#include "patches/widescreen/widescreen.h"
#include "patches/cheats/cheats.h"
#include "patches/frame_sync/frame_sync.h"
extern void nv2a_pb_exec_flush(void);
extern void nv2a_pb_set_subchannel_handler(int (*handler)(uint32_t,uint32_t,uint32_t));
extern void nv2a_pb_exec_finish(void);
extern ptrdiff_t xbox_GetMemoryOffset(void);
extern void nv2a_pb_set_semaphore_resolver(uint32_t (*resolver)(void));
extern void nv2a_pb_set_software_method_handler(int (*handler)(uint32_t));
extern void nv2a_pb_set_semaphore_publisher(int (*publisher)(uint32_t, uint32_t));
extern void nv2a_pb_set_idle_hook(void (*hook)(void));
extern int xbox_SignalGuestEvent(uint32_t guest_va);
extern void probe_apply_gpu_fixups(uint32_t record);

static int semaphore_read_fault(EXCEPTION_POINTERS *fault) {
    DWORD code=fault->ExceptionRecord->ExceptionCode;
    if(code==EXCEPTION_GUARD_PAGE && fault->ExceptionRecord->NumberParameters>=2) {
        /* Reading a guard page clears its one-shot flag. Reject the target and
         * restore that flag so validation does not change guest protection. */
        uintptr_t address=(uintptr_t)fault->ExceptionRecord->ExceptionInformation[1];
        MEMORY_BASIC_INFORMATION info;SYSTEM_INFO system;DWORD old;
        GetSystemInfo(&system);
        uintptr_t page=address-address%system.dwPageSize;
        if(!VirtualQuery((void *)address,&info,sizeof info) ||
           !VirtualProtect((void *)page,system.dwPageSize,info.Protect|PAGE_GUARD,&old))
            return EXCEPTION_CONTINUE_SEARCH;
        return EXCEPTION_EXECUTE_HANDLER;
    }
    return code==EXCEPTION_ACCESS_VIOLATION || code==EXCEPTION_IN_PAGE_ERROR ?
           EXCEPTION_EXECUTE_HANDLER : EXCEPTION_CONTINUE_SEARCH;
}

/* Validate the small software-method records with actual contained reads.
 * Never retain an address/protection result across a guest ownership change. */
static int readable_span(uintptr_t address, unsigned bytes) {
    __try {
        for(unsigned i=0;i<bytes;++i)(void)*(volatile uint8_t *)(address+i);
        return 1;
    } __except(semaphore_read_fault(GetExceptionInformation())) {
        return 0;
    }
}

static uint32_t semaphore_target(void) {
    uintptr_t base = (uintptr_t)xbox_GetMemoryOffset();
    uint32_t device, target;
    /* Probe the actual words, with fault containment, instead of making three
     * kernel VirtualQuery calls for every release. Values remain live: a new
     * device or semaphore allocation must be observed immediately. */
    __try {
        device = *(volatile uint32_t *)(base + 0x0032E928u);
        if (!device || device > 0xFFFFFFCBu) return 0;
        target = *(volatile uint32_t *)(base + device + 0x30u);
        if ((target & 3u) || target < 0x80000000u || target >= 0x84000000u) return 0;
        (void)*(volatile uint32_t *)(base + target);
        return target;
    } __except(semaphore_read_fault(GetExceptionInformation())) {
        return 0;
    }
}

static void host_default_env(const char *name, const char *value) {
    if (!getenv(name)) _putenv_s(name, value);
}
#define HOST_MEMORY_BARRIER() MemoryBarrier()

/* Everything else is shared with the Linux host. */
#include "probe_graphics_core.inc"

void probe_graphics_init(void) {
    probe_graphics_core_init();
}
