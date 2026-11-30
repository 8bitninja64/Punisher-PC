/*
 * Optional restoration: full-colour environmental kills.
 *
 * The supplied retail XBE (SHA-256 890b2343..., checked by
 * scripts/prepare_native_probe.py before this host is generated) keeps a
 * one-byte global at guest VA 0x0038E3C8, initialised to 1 in .data. The
 * game's own debug console command "Env_kill_black_and_white" (registration
 * at 0x0028EC30, handler 0x0011F840) is the only direct writer; seven code
 * paths read it and skip the black-and-white treatment when it is zero.
 * Setting it to 0 is therefore the game's own switch, not an inserted
 * behaviour. See docs/UNCENSOR_ANALYSIS.md.
 *
 * Mode selection (environment, read once at startup). Uncensored is the
 * default (user decision 2026-11-26); retail stays one setting away:
 *   unset / empty / 1          write 0 (full colour, uncensored)
 *   PUNISHER_ENV_KILL_COLOR=0  leave the retail value untouched
 * The same byte also gates the 15 "+Pal" effects in env_kills.tbl (parsed
 * only when it is 0) and the censored kill-time render skips.
 * Any other value is rejected so a typo cannot silently select a mode.
 */
#include "env_kill_color.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int punisher_env_kill_color_mode(const char *value)
{
    if (value == NULL || value[0] == '\0' || strcmp(value, "1") == 0)
        return PUNISHER_ENV_KILL_COLOR;
    if (strcmp(value, "0") == 0)
        return PUNISHER_ENV_KILL_RETAIL;
    return PUNISHER_ENV_KILL_INVALID;
}

int punisher_env_kill_color_patch(uint8_t *guest_base, size_t mapped, int mode)
{
    if (mode == PUNISHER_ENV_KILL_RETAIL)
        return PUNISHER_PATCH_SKIPPED;
    if (mode != PUNISHER_ENV_KILL_COLOR)
        return PUNISHER_PATCH_BAD_MODE;
    if (guest_base == NULL || mapped <= PUNISHER_ENV_KILL_BW_VA)
        return PUNISHER_PATCH_UNMAPPED;
    uint8_t *flag = guest_base + PUNISHER_ENV_KILL_BW_VA;
    /* Refuse anything but the retail initial value: a different byte means a
     * different image or an earlier writer, and the patch would be blind. */
    if (*flag != PUNISHER_ENV_KILL_BW_RETAIL)
        return PUNISHER_PATCH_UNEXPECTED;
    *flag = 0;
    return PUNISHER_PATCH_APPLIED;
}

/* The in-game Uncensored toggle writes the same byte the game's own debug
 * command does, at any time. It acts only when the boot-time check saw the
 * retail image (s_flag set), and only writes the two values the game uses. */
static volatile uint8_t *s_flag;

int punisher_env_kill_color_available(void) { return s_flag != NULL; }

int punisher_env_kill_color_live(void) { return s_flag ? *s_flag == 0 : 0; }

void punisher_env_kill_color_set(int colour)
{
    if (s_flag)
        *s_flag = colour ? 0 : PUNISHER_ENV_KILL_BW_RETAIL;
}

int punisher_env_kill_color_apply(uint8_t *guest_base, size_t mapped)
{
    const char *value = getenv("PUNISHER_ENV_KILL_COLOR");
    int mode = punisher_env_kill_color_mode(value);
    int result = punisher_env_kill_color_patch(guest_base, mapped, mode);
    /* Arm the in-game toggle only on a verified image: applied (the patch saw
     * the retail value), or retail mode with the retail value still there. */
    if (guest_base != NULL && mapped > PUNISHER_ENV_KILL_BW_VA
            && (result == PUNISHER_PATCH_APPLIED
                || (result == PUNISHER_PATCH_SKIPPED
                    && guest_base[PUNISHER_ENV_KILL_BW_VA] == PUNISHER_ENV_KILL_BW_RETAIL)))
        s_flag = guest_base + PUNISHER_ENV_KILL_BW_VA;
    switch (result) {
    case PUNISHER_PATCH_SKIPPED:
        fputs("[UNCENSOR] env-kill colour: retail (black and white kept)\n", stderr);
        break;
    case PUNISHER_PATCH_APPLIED:
        fprintf(stderr, "[UNCENSOR] env-kill colour: applied (0x%08X 1 -> 0)\n",
               (unsigned)PUNISHER_ENV_KILL_BW_VA);
        break;
    default:
        fprintf(stderr, "[UNCENSOR] env-kill colour: refused (code %d, value '%s')\n",
                result, value ? value : "");
        fflush(stderr);
        /* An explicitly requested restoration that cannot be applied is an
         * error, not a silent fallback to retail behaviour. */
        exit(91);
    }
    /* stderr: the host log shares one file between both streams and the
     * buffered stdout copy interleaves; this line must stay intact. */
    fflush(stderr);
    return result;
}
