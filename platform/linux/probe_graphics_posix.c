/*
 * Linux counterpart of src/probe_graphics.c. Both include the same host glue,
 * src/probe_graphics_core.inc; this file supplies only fault containment.
 *
 * Same hash-gated GPU hooks for the supplied XBE: the semaphore-release
 * target resolver, software methods 5 (guest event) and 13 (pushbuffer fixup
 * record), and the image-copy subchannel, plus the same framework runtime
 * options. Only fault containment differs: Windows uses SEH around probing
 * reads; here every probing read goes through process_vm_readv on this
 * process, which reports EFAULT for an unreadable range instead of faulting.
 * Linux has no guard pages to preserve, so nothing else is needed.
 */
#define _GNU_SOURCE
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/uio.h>
#include <unistd.h>
#include <windows.h>  /* framework Win32 layer: GetTickCount64, SwitchToThread */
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
extern int xbox_SignalGuestEvent(uint32_t guest_va);
extern void probe_apply_gpu_fixups(uint32_t record);
extern int probe_renderer_prepare_copy(unsigned, unsigned, unsigned, unsigned);
extern void probe_renderer_note_write(unsigned, unsigned);

/* Contained read: 1 and *out filled when [address, address+bytes) is readable. */
static int safe_read(uintptr_t address, void *out, size_t bytes)
{
    struct iovec local = { out, bytes }, remote = { (void *)address, bytes };
    return process_vm_readv(getpid(), &local, 1, &remote, 1, 0) == (ssize_t)bytes;
}

static int readable_span(uintptr_t address, unsigned bytes)
{
    uint8_t scratch[64];
    while (bytes) {
        unsigned n = bytes < sizeof scratch ? bytes : (unsigned)sizeof scratch;
        if (!safe_read(address, scratch, n))
            return 0;
        address += n;
        bytes -= n;
    }
    return 1;
}

static uint32_t semaphore_target(void)
{
    uintptr_t base = (uintptr_t)xbox_GetMemoryOffset();
    uint32_t device, target, probe;
    if (!safe_read(base + 0x0032E928u, &device, 4))
        return 0;
    if (!device || device > 0xFFFFFFCBu) return 0;
    if (!safe_read(base + device + 0x30u, &target, 4))
        return 0;
    if ((target & 3u) || target < 0x80000000u || target >= 0x84000000u) return 0;
    if (!safe_read(base + target, &probe, 4))
        return 0;
    return target;
}

static void host_default_env(const char *name, const char *value)
{
    if (!getenv(name)) setenv(name, value, 0);
}
#define HOST_MEMORY_BARRIER() __sync_synchronize()

/* Everything else is shared with the Windows host. */
#include "probe_graphics_core.inc"

void probe_graphics_init(void)
{
    probe_graphics_core_init();
}
