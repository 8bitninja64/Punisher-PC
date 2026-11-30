#ifndef PUNISHER_FRAME_SYNC_H
#define PUNISHER_FRAME_SYNC_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { PUNISHER_GUEST_VSYNC_GAME = 1, PUNISHER_GUEST_VSYNC_OFF = 0, PUNISHER_GUEST_VSYNC_INVALID = -1 };
/* Parse PUNISHER_GUEST_VSYNC: unset/""/"1" leave the game alone, "0" off. */
int punisher_frame_sync_mode(const char *value);
/* OFF: clear the game's vsync byte if set; returns 1 when it wrote. */
int punisher_frame_sync_apply(uint8_t *guest_base, int mode);
/* Environment-selected apply; -1 for an invalid setting. */
int punisher_frame_sync_tick(uint8_t *guest_base);
#ifdef __cplusplus
}
#endif
#endif
