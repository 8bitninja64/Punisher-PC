#ifndef PUNISHER_CONTROLLER_SDL_H
#define PUNISHER_CONTROLLER_SDL_H
#include <windows.h>
#include <xinput.h>
/* Same contract as XInput. SDL handles mapped HID/DirectInput/XInput devices;
 * native XInput remains the fallback if SDL is disabled or unavailable. */
DWORD WINAPI punisher_controller_state(DWORD port, XINPUT_STATE *state);
DWORD WINAPI punisher_controller_rumble(DWORD port, XINPUT_VIBRATION *value);
DWORD WINAPI punisher_controller_caps(DWORD port, DWORD flags, XINPUT_CAPABILITIES *caps);
void punisher_controller_shutdown(void);
/* F1 menu: physical pad state, and whether the menu owns the pads (the game
 * then sees them at rest; see controller_sdl.c). */
DWORD WINAPI punisher_controller_raw_state(DWORD port, XINPUT_STATE *state);
void punisher_controller_set_menu_owned(int owned);
#endif
