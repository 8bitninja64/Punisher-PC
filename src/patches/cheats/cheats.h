#ifndef PUNISHER_CHEATS_H
#define PUNISHER_CHEATS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* The game's own developer cheats (see cheats.c). Off by default. */
enum {
    PUNISHER_CHEAT_INVULNERABLE = 0,   /* player takes no damage */
    PUNISHER_CHEAT_SLAUGHTER = 1,      /* Slaughter Mode meter stays full */
    PUNISHER_CHEAT_ENV_ACTIONS = 2,    /* environmental kills are not used up */
    PUNISHER_CHEAT_AMMO = 3,           /* held weapons' clip and reserve stay full */
    PUNISHER_CHEAT_COUNT = 4
};
const char *punisher_cheat_name(int cheat);
/* Parse a PUNISHER_CHEATS list ("all" or names, comma-separated); -1 if invalid. */
int punisher_cheats_parse(const char *value, int out[PUNISHER_CHEAT_COUNT]);
void punisher_cheat_set(int cheat, int on);   /* thread-safe flag for the UI */
int punisher_cheat_get(int cheat);
/* Unlock all missions: a one-shot request (F1 menu) that the game thread takes
 * at its end-of-frame entry hook (src/probe_audio_capture.c) and answers by
 * running the game's own unlock_all developer command. */
void punisher_unlock_all_request(void);
int punisher_unlock_all_take(void);           /* 1 once per request */
void punisher_unlock_all_note_done(void);
int punisher_unlock_all_state(void);          /* 0 idle, 1 pending, 2 done */
/* Apply on the executor thread: 1 if it wrote, 0 if not, -1 for an invalid
 * PUNISHER_CHEATS setting. guest_base NULL only reads the setting. */
int punisher_cheats_tick(uint8_t *guest_base);
#ifdef __cplusplus
}
#endif
#endif
