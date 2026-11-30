/*
 * Linux: the physical controller buttons for the F1 menu, from SDL game
 * controllers, in XInput bit order (as Windows' punisher_controller_raw_state
 * reports them), with the left stick folded into the D-pad. The menu reads the
 * controllers the framework already opened (xinput_device.c); it never opens or
 * closes one itself. Also the Xbox-state side of the shared menu filter
 * (src/runtime/pad_menu_filter.h). Header-only so tests/test_linux_controller.c
 * checks the same code the menu runs.
 */
#ifndef PUNISHER_PAD_RAW_SDL_H
#define PUNISHER_PAD_RAW_SDL_H
#include <SDL.h>
#include <stdint.h>
#include <string.h>
#include "input/xinput_xbox.h"
#include "pad_menu_filter.h"

static inline uint16_t punisher_pad_raw_sdl_buttons(void)
{
    /* SDL canonical buttons: A B X Y Back Guide Start LS RS LB RB U D L R. */
    static const uint16_t bits[15] = {0x1000, 0x2000, 0x4000, 0x8000, 0x20, 0x400, 0x10,
                                      0x40,   0x80,   0x100,  0x200,  1,    2,     4,    8};
    uint16_t held = 0;
    SDL_LockJoysticks();
    for (int i = 0; i < SDL_NumJoysticks(); i++) {
        if (!SDL_IsGameController(i))
            continue;
        SDL_GameController *pad = SDL_GameControllerFromInstanceID(SDL_JoystickGetDeviceInstanceID(i));
        if (!pad || !SDL_GameControllerGetAttached(pad))
            continue;
        for (int b = 0; b < 15; b++)
            if (SDL_GameControllerGetButton(pad, (SDL_GameControllerButton)b))
                held |= bits[b];
        const int lx = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTX);
        const int ly = SDL_GameControllerGetAxis(pad, SDL_CONTROLLER_AXIS_LEFTY);  /* down positive */
        if (ly < -16000) held |= 0x0001;
        if (ly > 16000) held |= 0x0002;
        if (lx < -16000) held |= 0x0004;
        if (lx > 16000) held |= 0x0008;
    }
    SDL_UnlockJoysticks();
    return held;
}

/* The framework's input filter hook body: a connected pad on its way to the game. */
static inline void punisher_pad_filter_xbox(PadMenuFilter *f, DWORD port, XBOX_INPUT_STATE *state)
{
    int at_rest = state->Gamepad.wButtons == 0;
    for (int i = 0; i < 8; ++i)
        at_rest = at_rest && state->Gamepad.bAnalogButtons[i] < 30;
    unsigned short buttons = state->Gamepad.wButtons;
    if (pad_menu_filter_apply(f, (unsigned)port, at_rest, &buttons))
        memset(&state->Gamepad, 0, sizeof state->Gamepad);
    else
        state->Gamepad.wButtons = buttons;
}
#endif
