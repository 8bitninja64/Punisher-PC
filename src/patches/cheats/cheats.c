/*
 * The game's own developer cheats, as F1-menu toggles.
 *
 * The supplied retail XBE (hash-gated by scripts/prepare_native_probe.py)
 * registers debug-console commands through sub_00186A00. Three of them are
 * plain switches whose handlers were read from the binary:
 *
 *   invulnerable           (registration 0x0028E723, handler 0x000FEBE0)
 *       toggles bit 0x4 of the dword at +0x80 of the local player entity;
 *       the local player is the pointer at 0x0040506C (handle -999), the
 *       same object the handler selects;
 *   slaughter_cheat        (0x0028E963, handler 0x000FF270)
 *       byte 0x00BA7A14; when set, each player update refills the Slaughter
 *       Mode meter (+0x1460 from the constant at 0x0038DC4C, 0x00101287);
 *   Unlimited_env_actions  (0x0028EA83, handler 0x0010FE20)
 *       byte 0x00BA7A44; when set, the environmental-kill action counter is
 *       not consumed (0x00111070).
 *
 * Unlimited ammo has no switch; it uses what the set_ammo_clip / set_ammo_reserve
 * console commands (handlers 0x000FEF90 / 0x000FF020) write:
 *
 *   the player's weapons are at +0x4D0 (right hand) and +0x4D4 (left,
 *   dual wield) of the local player (sub_0005A4C0); a weapon keeps its type
 *   at +0x8 and its clip at +0x30 (sub_0015E490);
 *   the reserve for a type is the dword at player +0x508 + type * 4
 *   (sub_0015E5F0);
 *   both are clamped to the game's own maxima, read from the weapon table at
 *   0x00C91640 (0x1D0 bytes per type): clip +0xC, or +0x10 with the upgrade
 *   test of sub_0015DF80; reserve +0x18, scaled by sub_0015E000's upgrade
 *   factor. The host computes the same maxima and tops both up to them.
 *
 * The host writes exactly what those handlers write. A cheat that is on is
 * re-applied on every tick (the player entity changes with levels and
 * respawns; the game may rewrite its own byte); turning one off clears it
 * once. Nothing else is changed, and everything is off by default.
 *
 * PUNISHER_CHEATS=<comma list of invulnerable,slaughter,env_actions,ammo or all>
 * turns cheats on at startup (scripted tests); the F1 menu toggles them.
 */
#include "cheats.h"

#include <stdlib.h>
#include <string.h>

#define CHEAT_PLAYER_PTR_VA   0x0040506Cu
#define CHEAT_PLAYER_FLAGS    0x80u
#define CHEAT_INVULNERABLE    0x4u
#define CHEAT_SLAUGHTER_VA    0x00BA7A14u
#define CHEAT_ENV_ACTIONS_VA  0x00BA7A44u
#define CHEAT_WEAPON_SLOT_0   0x4D0u
#define CHEAT_WEAPON_SLOT_1   0x4D4u
#define CHEAT_WEAPON_TYPE     0x8u
#define CHEAT_WEAPON_CLIP     0x30u
#define CHEAT_RESERVE         0x508u
#define CHEAT_WEAPON_TABLE    0x00C91640u
#define CHEAT_WEAPON_STRIDE   0x1D0u
#define CHEAT_WEAPON_TYPES    64u
/* Low guest RAM, where the title's heap objects live. */
#define CHEAT_RAM_LOW         0x00010000u
#define CHEAT_RAM_HIGH        0x04000000u

static volatile int s_on[PUNISHER_CHEAT_COUNT];
static int s_applied[PUNISHER_CHEAT_COUNT];
static int s_env_read;

static const char *const s_names[PUNISHER_CHEAT_COUNT] = {"invulnerable", "slaughter", "env_actions", "ammo"};

const char *punisher_cheat_name(int cheat)
{
    return cheat >= 0 && cheat < PUNISHER_CHEAT_COUNT ? s_names[cheat] : "";
}

int punisher_cheats_parse(const char *value, int out[PUNISHER_CHEAT_COUNT])
{
    char buffer[128];
    char *token, *next;
    int i;
    for (i = 0; i < PUNISHER_CHEAT_COUNT; i++)
        out[i] = 0;
    if (value == NULL || value[0] == '\0')
        return 0;
    if (strlen(value) >= sizeof buffer)
        return -1;
    strcpy(buffer, value);
    for (token = buffer; token; token = next) {
        int found = 0;
        next = strchr(token, ',');
        if (next) *next++ = '\0';
        if (strcmp(token, "all") == 0) {
            for (i = 0; i < PUNISHER_CHEAT_COUNT; i++) out[i] = 1;
            continue;
        }
        for (i = 0; i < PUNISHER_CHEAT_COUNT; i++)
            if (strcmp(token, s_names[i]) == 0) { out[i] = 1; found = 1; }
        if (!found)
            return -1;
    }
    return 0;
}

void punisher_cheat_set(int cheat, int on)
{
    if (cheat >= 0 && cheat < PUNISHER_CHEAT_COUNT)
        s_on[cheat] = on ? 1 : 0;
}

int punisher_cheat_get(int cheat)
{
    return cheat >= 0 && cheat < PUNISHER_CHEAT_COUNT ? s_on[cheat] : 0;
}

/* 0 idle, 1 requested, 2 done (the game thread ran the handler). */
static volatile long s_unlock_all;
void punisher_unlock_all_request(void) { s_unlock_all = 1; }
int punisher_unlock_all_take(void) { return s_unlock_all == 1; }
void punisher_unlock_all_note_done(void) { s_unlock_all = 2; }
int punisher_unlock_all_state(void) { return (int)s_unlock_all; }

static uint8_t *player_flags(uint8_t *guest_base)
{
    uint32_t player;
    memcpy(&player, guest_base + CHEAT_PLAYER_PTR_VA, 4);
    /* Low RAM or its contiguous alias at 0x80000000; anything else (null in
     * menus, garbage) is never dereferenced. */
    if (!((player >= CHEAT_RAM_LOW && player <= CHEAT_RAM_HIGH - CHEAT_PLAYER_FLAGS - 4u) ||
          (player >= 0x80000000u + CHEAT_RAM_LOW && player <= 0x80000000u + CHEAT_RAM_HIGH - CHEAT_PLAYER_FLAGS - 4u)))
        return NULL;
    return guest_base + player + CHEAT_PLAYER_FLAGS;
}

/* A guest object of `size` bytes at va: low RAM or its contiguous alias, or
 * NULL. Nothing outside those is ever dereferenced. */
static uint8_t *guest_object(uint8_t *guest_base, uint32_t va, uint32_t size)
{
    if ((va >= CHEAT_RAM_LOW && va <= CHEAT_RAM_HIGH - size) ||
        (va >= 0x80000000u + CHEAT_RAM_LOW && va <= 0x80000000u + CHEAT_RAM_HIGH - size))
        return guest_base + va;
    return NULL;
}

static uint32_t get32(const uint8_t *p, uint32_t offset)
{
    uint32_t v;
    memcpy(&v, p + offset, 4);
    return v;
}

/* sub_0015DF80: the clip size of a weapon type for this owner. */
static int32_t clip_max(uint8_t *guest_base, const uint8_t *player, uint32_t type)
{
    uint32_t row = CHEAT_WEAPON_TABLE + type * CHEAT_WEAPON_STRIDE;
    if ((player[0x80] & 8) && get32(player, 0x260)) {
        uint8_t *global = guest_object(guest_base, get32(guest_base, 0x0038E3CCu), 0x74C0u);
        if (global && get32(global, 0x74BC) && (get32(guest_base, 0x0047B4ACu) & (1u << (type & 31u))))
            return (int32_t)get32(guest_base, row + 0x10u);
    }
    return (int32_t)get32(guest_base, row + 0xCu);
}

/* sub_0015E000: the reserve limit of a weapon type for this owner. */
static int32_t reserve_max(uint8_t *guest_base, const uint8_t *player, uint32_t type)
{
    int32_t base = (int32_t)get32(guest_base, CHEAT_WEAPON_TABLE + type * CHEAT_WEAPON_STRIDE + 0x18u);
    uint8_t *owner, *stats;
    if (!(player[0x80] & 8) || !(owner = guest_object(guest_base, get32(player, 0x260), 0x1380u)))
        return base;
    stats = guest_object(guest_base, get32(owner, 0x137C), 0x74ACu);
    if (stats && (int32_t)get32(stats, 0x74A8) > 0) {
        int32_t scale = (int32_t)get32(guest_base, 0x0038DC64u);
        float add;
        if (!scale)
            return -1;                      /* the game would divide by zero */
        memcpy(&add, guest_base + 0x003815C4u, 4);
        return (int32_t)(((float)(int32_t)get32(stats, 0x74A8) / (float)scale + add) * (float)base);
    }
    return base;
}

/* Top up the held weapons' clips and their reserves to the game's maxima. */
static int refill_ammo(uint8_t *guest_base)
{
    static const uint32_t slots[2] = {CHEAT_WEAPON_SLOT_0, CHEAT_WEAPON_SLOT_1};
    uint8_t *player = guest_object(guest_base, get32(guest_base, CHEAT_PLAYER_PTR_VA),
                                   CHEAT_RESERVE + CHEAT_WEAPON_TYPES * 4u);
    int wrote = 0;
    unsigned i;
    if (!player)
        return 0;
    for (i = 0; i < 2; i++) {
        uint8_t *weapon = guest_object(guest_base, get32(player, slots[i]), CHEAT_WEAPON_CLIP + 4u);
        uint32_t type;
        int32_t limit, now;
        if (!weapon || (i == 1 && get32(player, slots[1]) == get32(player, slots[0])))
            continue;
        type = get32(weapon, CHEAT_WEAPON_TYPE);
        if (type >= CHEAT_WEAPON_TYPES)
            continue;
        limit = clip_max(guest_base, player, type);
        now = (int32_t)get32(weapon, CHEAT_WEAPON_CLIP);
        if (limit > 0 && now < limit) {
            memcpy(weapon + CHEAT_WEAPON_CLIP, &limit, 4);
            wrote = 1;
        }
        limit = reserve_max(guest_base, player, type);
        now = (int32_t)get32(player, CHEAT_RESERVE + type * 4u);
        if (limit > 0 && now < limit) {
            memcpy(player + CHEAT_RESERVE + type * 4u, &limit, 4);
            wrote = 1;
        }
    }
    return wrote;
}

int punisher_cheats_tick(uint8_t *guest_base)
{
    int i, wrote = 0;
    if (!s_env_read) {
        int start[PUNISHER_CHEAT_COUNT];
        s_env_read = 1;
        if (punisher_cheats_parse(getenv("PUNISHER_CHEATS"), start) < 0)
            return -1;
        for (i = 0; i < PUNISHER_CHEAT_COUNT; i++)
            if (start[i]) s_on[i] = 1;
    }
    if (guest_base == NULL)
        return 0;
    for (i = 0; i < PUNISHER_CHEAT_COUNT; i++) {
        int on = s_on[i];
        if (!on && !s_applied[i])
            continue;
        switch (i) {
        case PUNISHER_CHEAT_INVULNERABLE: {
            uint8_t *flags = player_flags(guest_base);
            uint32_t value;
            if (!flags)
                break;
            memcpy(&value, flags, 4);
            if (on && !(value & CHEAT_INVULNERABLE)) {
                value |= CHEAT_INVULNERABLE; memcpy(flags, &value, 4); wrote = 1;
            } else if (!on && (value & CHEAT_INVULNERABLE)) {
                value &= ~CHEAT_INVULNERABLE; memcpy(flags, &value, 4); wrote = 1;
            }
            break;
        }
        case PUNISHER_CHEAT_SLAUGHTER:
        case PUNISHER_CHEAT_ENV_ACTIONS: {
            uint8_t *flag = guest_base + (i == PUNISHER_CHEAT_SLAUGHTER ? CHEAT_SLAUGHTER_VA : CHEAT_ENV_ACTIONS_VA);
            if (*flag != (uint8_t)on) { *flag = (uint8_t)on; wrote = 1; }
            break;
        }
        case PUNISHER_CHEAT_AMMO:
            /* Nothing to clear when turned off: the ammo simply stays. */
            if (on && refill_ammo(guest_base))
                wrote = 1;
            break;
        }
        s_applied[i] = on;
    }
    return wrote;
}
