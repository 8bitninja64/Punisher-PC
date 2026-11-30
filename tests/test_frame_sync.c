/* Guest vsync switch: parsing, clears only when asked and only a set byte. */
#include <stdio.h>
#include <stdlib.h>
#include "patches/frame_sync/frame_sync.h"

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); ++failures; } } while (0)

int main(void)
{
    uint8_t *m = calloc(1, 0x00C00000u);
    if (!m) return 2;
    CHECK(punisher_frame_sync_mode(NULL) == PUNISHER_GUEST_VSYNC_GAME);
    CHECK(punisher_frame_sync_mode("1") == PUNISHER_GUEST_VSYNC_GAME);
    CHECK(punisher_frame_sync_mode("0") == PUNISHER_GUEST_VSYNC_OFF);
    CHECK(punisher_frame_sync_mode("off") == PUNISHER_GUEST_VSYNC_INVALID);
    m[0x00BA7BA1u] = 1;
    CHECK(punisher_frame_sync_apply(m, PUNISHER_GUEST_VSYNC_GAME) == 0 && m[0x00BA7BA1u] == 1);
    CHECK(punisher_frame_sync_apply(m, PUNISHER_GUEST_VSYNC_OFF) == 1 && m[0x00BA7BA1u] == 0);
    CHECK(punisher_frame_sync_apply(m, PUNISHER_GUEST_VSYNC_OFF) == 0);
    m[0x00BA7BA1u] = 1;   /* the game sets it again at device setup */
    CHECK(punisher_frame_sync_apply(m, PUNISHER_GUEST_VSYNC_OFF) == 1 && m[0x00BA7BA1u] == 0);
    CHECK(m[0x00BA7BA0u] == 0 && m[0x00BA7BA2u] == 0);
    free(m);
    printf("frame sync: %d failures\n", failures);
    return failures != 0;
}
