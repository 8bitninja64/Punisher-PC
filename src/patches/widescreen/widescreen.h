#ifndef PUNISHER_WIDESCREEN_H
#define PUNISHER_WIDESCREEN_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum { PUNISHER_WIDESCREEN_OFF = 0, PUNISHER_WIDESCREEN_ON = 1, PUNISHER_WIDESCREEN_INVALID = -1 };
/* Parse PUNISHER_WIDESCREEN: unset/""/"0" off, "1" on, anything else invalid. */
int punisher_widescreen_mode(const char *value);
/* ON: replace the game's 4:3 projection aspect with its own widescreen value
 * when the float holds the 4:3 result. OFF: put the 4:3 value back where the
 * widescreen value is. Returns 1 when it wrote. */
int punisher_widescreen_apply(uint8_t *guest_base, int mode);
/* Environment-selected apply; -1 for an invalid setting. Cheap when off. */
int punisher_widescreen_tick(uint8_t *guest_base);
/* Live toggle (F1 menu): overrides PUNISHER_WIDESCREEN from now on. */
void punisher_widescreen_set(int on);
int punisher_widescreen_get(void);
#ifdef __cplusplus
}
#endif
#endif
