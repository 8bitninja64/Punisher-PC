/* Cheats: parsing, exact writes of the game's own switches, clear-once on
 * disable, and no dereference of an invalid player pointer. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "patches/cheats/cheats.h"

static int failures;
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "FAIL %d: %s\n", __LINE__, #x); ++failures; } } while (0)

static uint32_t get32(const uint8_t *m, uint32_t va) { uint32_t v; memcpy(&v, m + va, 4); return v; }
static void put32(uint8_t *m, uint32_t va, uint32_t v) { memcpy(m + va, &v, 4); }

int main(void)
{
    int on[PUNISHER_CHEAT_COUNT];
    uint8_t *m = calloc(1, 0x00E00000u);
    if (!m) return 2;
    CHECK(punisher_cheats_parse(NULL, on) == 0 && !on[0] && !on[1] && !on[2]);
    CHECK(punisher_cheats_parse("all", on) == 0 && on[0] && on[1] && on[2] && on[3]);
    CHECK(punisher_cheats_parse("slaughter,env_actions", on) == 0 && !on[0] && on[1] && on[2]);
    CHECK(punisher_cheats_parse("godmode", on) < 0);

    /* Startup with nothing set: no writes at all. */
    put32(m, 0x0040506Cu, 0x00200000u);
    put32(m, 0x00200000u + 0x80u, 0x00000011u);
    CHECK(punisher_cheats_tick(m) == 0);
    CHECK(get32(m, 0x00200080u) == 0x11u && m[0x00BA7A14u] == 0 && m[0x00BA7A44u] == 0);

    punisher_cheat_set(PUNISHER_CHEAT_INVULNERABLE, 1);
    punisher_cheat_set(PUNISHER_CHEAT_SLAUGHTER, 1);
    CHECK(punisher_cheats_tick(m) == 1);
    CHECK(get32(m, 0x00200080u) == 0x15u);               /* only bit 0x4 added */
    CHECK(m[0x00BA7A14u] == 1 && m[0x00BA7A44u] == 0);
    /* The game clears its own state (new level): re-applied. */
    put32(m, 0x00200080u, 0x00000001u); m[0x00BA7A14u] = 0;
    CHECK(punisher_cheats_tick(m) == 1);
    CHECK(get32(m, 0x00200080u) == 0x5u && m[0x00BA7A14u] == 1);
    /* A new player object is followed. */
    put32(m, 0x0040506Cu, 0x00300000u); put32(m, 0x00300080u, 0);
    CHECK(punisher_cheats_tick(m) == 1 && get32(m, 0x00300080u) == 0x4u);
    /* No player (menus) or an invalid pointer: nothing dereferenced. */
    put32(m, 0x0040506Cu, 0);
    CHECK(punisher_cheats_tick(m) == 0);
    put32(m, 0x0040506Cu, 0x7FFF0000u);
    CHECK(punisher_cheats_tick(m) == 0);
    /* Off: cleared once, then left alone. */
    put32(m, 0x0040506Cu, 0x00300000u);
    punisher_cheat_set(PUNISHER_CHEAT_INVULNERABLE, 0);
    punisher_cheat_set(PUNISHER_CHEAT_SLAUGHTER, 0);
    CHECK(punisher_cheats_tick(m) == 1);
    CHECK(get32(m, 0x00300080u) == 0 && m[0x00BA7A14u] == 0);
    m[0x00BA7A14u] = 1;               /* the game's own console could set it */
    CHECK(punisher_cheats_tick(m) == 0 && m[0x00BA7A14u] == 1);

    /* Unlimited ammo: clip and reserve topped up to the weapon table's maxima. */
    CHECK(punisher_cheats_parse("ammo", on) == 0 && on[PUNISHER_CHEAT_AMMO] && !on[0]);
    memset(m, 0, 0x00E00000u);
    put32(m, 0x0040506Cu, 0x00200000u);
    put32(m, 0x00200000u + 0x4D0u, 0x00210000u);         /* right-hand weapon */
    put32(m, 0x00210000u + 0x8u, 3);                     /* type 3 */
    put32(m, 0x00210000u + 0x30u, 2);                    /* 2 rounds in the clip */
    put32(m, 0x00200000u + 0x508u + 3 * 4, 10);          /* 10 in reserve */
    put32(m, 0x00C91640u + 3 * 0x1D0u + 0xCu, 15);       /* clip size */
    put32(m, 0x00C91640u + 3 * 0x1D0u + 0x10u, 30);      /* upgraded clip size */
    put32(m, 0x00C91640u + 3 * 0x1D0u + 0x18u, 120);     /* reserve limit */
    CHECK(punisher_cheats_tick(m) == 0);                 /* off: untouched */
    CHECK(get32(m, 0x00210030u) == 2);
    punisher_cheat_set(PUNISHER_CHEAT_AMMO, 1);
    CHECK(punisher_cheats_tick(m) == 1);
    CHECK(get32(m, 0x00210030u) == 15 && get32(m, 0x00200514u) == 120);
    CHECK(punisher_cheats_tick(m) == 0);                 /* already full: no write */
    /* Firing uses ammo; the next tick refills it. */
    put32(m, 0x00210030u, 0); put32(m, 0x00200514u, 7);
    CHECK(punisher_cheats_tick(m) == 1 && get32(m, 0x00210030u) == 15 && get32(m, 0x00200514u) == 120);
    /* sub_0015DF80's upgrade test selects the larger clip. */
    m[0x00200080u] = 8; put32(m, 0x00200260u, 0x00220000u);
    put32(m, 0x0038E3CCu, 0x00230000u); put32(m, 0x00230000u + 0x74BCu, 1);
    put32(m, 0x0047B4ACu, 1u << 3);
    CHECK(punisher_cheats_tick(m) == 1 && get32(m, 0x00210030u) == 30);
    /* sub_0015E000's reserve scale: (stat / scale + add) * limit, truncated. */
    {
        float add = 1.0f;
        put32(m, 0x00220000u + 0x137Cu, 0x00240000u); put32(m, 0x00240000u + 0x74A8u, 1);
        put32(m, 0x0038DC64u, 2); memcpy(m + 0x003815C4u, &add, 4);
        CHECK(punisher_cheats_tick(m) == 1 && get32(m, 0x00200514u) == 180);
    }
    /* A left-hand weapon is refilled too; no weapon, no player: no writes. */
    put32(m, 0x00200000u + 0x4D4u, 0x00250000u); put32(m, 0x00250008u, 3); put32(m, 0x00250030u, 1);
    CHECK(punisher_cheats_tick(m) == 1 && get32(m, 0x00250030u) == 30);
    put32(m, 0x00200000u + 0x4D0u, 0x7FFF0000u); put32(m, 0x00200000u + 0x4D4u, 0);
    CHECK(punisher_cheats_tick(m) == 0);
    put32(m, 0x0040506Cu, 0);
    CHECK(punisher_cheats_tick(m) == 0);
    /* Off: the ammo is left as it is. */
    put32(m, 0x0040506Cu, 0x00200000u); put32(m, 0x00200000u + 0x4D0u, 0x00210000u); put32(m, 0x00210030u, 4);
    punisher_cheat_set(PUNISHER_CHEAT_AMMO, 0);
    CHECK(punisher_cheats_tick(m) == 0 && get32(m, 0x00210030u) == 4);
    free(m);
    printf("cheats: %d failures\n", failures);
    return failures != 0;
}
