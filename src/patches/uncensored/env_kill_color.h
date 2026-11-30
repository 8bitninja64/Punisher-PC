#ifndef PUNISHER_ENV_KILL_COLOR_H
#define PUNISHER_ENV_KILL_COLOR_H

#include <stddef.h>
#include <stdint.h>

#define PUNISHER_ENV_KILL_BW_VA     0x0038E3C8u
#define PUNISHER_ENV_KILL_BW_RETAIL 1u

enum { PUNISHER_ENV_KILL_RETAIL = 0, PUNISHER_ENV_KILL_COLOR = 1, PUNISHER_ENV_KILL_INVALID = -1 };
enum {
    PUNISHER_PATCH_SKIPPED = 0,
    PUNISHER_PATCH_APPLIED = 1,
    PUNISHER_PATCH_BAD_MODE = -1,
    PUNISHER_PATCH_UNMAPPED = -2,
    PUNISHER_PATCH_UNEXPECTED = -3
};

int punisher_env_kill_color_mode(const char *value);
int punisher_env_kill_color_patch(uint8_t *guest_base, size_t mapped, int mode);
/* Reads PUNISHER_ENV_KILL_COLOR, logs the outcome, exits 91 on refusal. */
/* In-game toggle: available after a successful apply (retail image seen). */
int punisher_env_kill_color_available(void);
int punisher_env_kill_color_live(void);
void punisher_env_kill_color_set(int colour);
int punisher_env_kill_color_apply(uint8_t *guest_base, size_t mapped);

#endif
