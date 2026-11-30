/*
 * What the game sees of a controller while the F1 menu uses it. One rule for
 * Windows (src/runtime/controller_sdl.c, on XInput states) and Linux
 * (platform/linux/f1_menu_sdl.cpp through the framework's input filter hook,
 * on Xbox input states), so both builds behave identically:
 *
 *  - while the menu is open, every pad reads as at rest;
 *  - after it closes, each pad stays at rest for the game until all its
 *    buttons and triggers are released, so the press that closed the menu is
 *    not also a game press;
 *  - Back+Start held together (the menu combo) and Guide never reach the game.
 *
 * The menu itself reads the physical pads (unfiltered).
 */
#ifndef PUNISHER_PAD_MENU_FILTER_H
#define PUNISHER_PAD_MENU_FILTER_H

#define PAD_MENU_BACK  0x0020u
#define PAD_MENU_START 0x0010u
#define PAD_MENU_GUIDE 0x0400u

typedef struct PadMenuFilter {
    volatile long owned;
    volatile long hold[4];
} PadMenuFilter;

#ifdef _WIN32
#define PAD_MENU_LOAD(p) InterlockedCompareExchange((p), 0, 0)
#define PAD_MENU_STORE(p, v) InterlockedExchange((p), (v))
#else
#define PAD_MENU_LOAD(p) __atomic_load_n((p), __ATOMIC_ACQUIRE)
#define PAD_MENU_STORE(p, v) __atomic_store_n((p), (v), __ATOMIC_RELEASE)
#endif

/* The menu opened (1) or closed (0). */
static inline void pad_menu_filter_set_owned(PadMenuFilter *f, int owned)
{
    PAD_MENU_STORE(&f->owned, owned ? 1 : 0);
    for (int i = 0; i < 4; i++)
        PAD_MENU_STORE(&f->hold[i], 1);
}

/* For a connected pad's state on its way to the game. at_rest: no button,
 * trigger or analog button pressed. Returns 1 when the caller must report the
 * pad at rest (zero it); otherwise the menu buttons are removed from *buttons. */
static inline int pad_menu_filter_apply(PadMenuFilter *f, unsigned port, int at_rest, unsigned short *buttons)
{
    if (PAD_MENU_LOAD(&f->owned))
        return 1;
    if (port < 4 && PAD_MENU_LOAD(&f->hold[port])) {
        if (!at_rest)
            return 1;
        PAD_MENU_STORE(&f->hold[port], 0);
    }
    if ((*buttons & (PAD_MENU_BACK | PAD_MENU_START)) == (PAD_MENU_BACK | PAD_MENU_START))
        *buttons &= (unsigned short)~(PAD_MENU_BACK | PAD_MENU_START);
    *buttons &= (unsigned short)~PAD_MENU_GUIDE;
    return 0;
}

#endif
