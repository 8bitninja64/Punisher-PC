/*
 * Optional: the game's own "vsync" switch off, so it does not wait for the GPU
 * after every frame.
 *
 * In the supplied retail XBE (hash-gated by scripts/prepare_native_probe.py)
 * the byte at 0x00BA7BA1 is the debug-console "vsync" switch (registration
 * 0x0028F2F0, toggle handler 0x0016F880). D3D device setup (0x0016FD10) sets
 * it to 1. Every present site (0x00095730, 0x001318C7, 0x0016CEDD,
 * 0x0016FDEB, 0x0017003D, 0x001C327D, 0x001C32F2, 0x001C333C) then does, when
 * it is set:
 *     fence = sub_003229A0(0); sub_00322C90(fence, 4);   (insert, block on it)
 * i.e. the title waits for the GPU to finish each frame before building the
 * next. The present-parameter builder (0x00176ED0) also turns it into the
 * presentation interval, which this runtime does not enforce.
 * The game clears the byte itself around loading (0x000BBD40 saves it, clears
 * it and resets the device; 0x000BCA26 restores it), so 0 is a state its own
 * code runs in.
 *
 * Here the host window presents finished frames on its own vsync without
 * tearing, so the guest's per-frame wait only serialises the game and the
 * renderer. PUNISHER_GUEST_VSYNC=0 keeps the byte at 0, re-applied on every
 * tick because the game sets it again. Unset or 1 leaves the game alone. The
 * engine's variable timestep (minimum 1/120 s) keeps simulation time correct.
 */
#include "frame_sync.h"

#include <stdlib.h>
#include <string.h>

#define FRAME_SYNC_VSYNC_VA 0x00BA7BA1u

static int s_mode = -1;

int punisher_frame_sync_mode(const char *value)
{
    if (value == NULL || value[0] == '\0' || strcmp(value, "1") == 0)
        return PUNISHER_GUEST_VSYNC_GAME;
    if (strcmp(value, "0") == 0)
        return PUNISHER_GUEST_VSYNC_OFF;
    return PUNISHER_GUEST_VSYNC_INVALID;
}

int punisher_frame_sync_apply(uint8_t *guest_base, int mode)
{
    if (mode != PUNISHER_GUEST_VSYNC_OFF || guest_base == NULL)
        return 0;
    if (guest_base[FRAME_SYNC_VSYNC_VA] == 0)
        return 0;
    guest_base[FRAME_SYNC_VSYNC_VA] = 0;
    return 1;
}

int punisher_frame_sync_tick(uint8_t *guest_base)
{
    if (s_mode < 0)
        s_mode = punisher_frame_sync_mode(getenv("PUNISHER_GUEST_VSYNC"));
    if (s_mode == PUNISHER_GUEST_VSYNC_INVALID)
        return -1;
    return punisher_frame_sync_apply(guest_base, s_mode);
}
