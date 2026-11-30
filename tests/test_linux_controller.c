/*
 * Linux: an SDL game controller reaches the game through the framework's real
 * reader (xinput_device.c, xbox_InputGetState) - the path the Steam Deck's
 * built-in pad takes (Steam Input presents it as an SDL game controller).
 *
 * No hardware: SDL's virtual joystick API attaches a game-controller-typed
 * device whose buttons and axes follow SDL's controller order, so every
 * mapping below is exercised exactly as for a real pad. Also the F1 menu's
 * pad reader and the filter that keeps the menu's input from the game. Rumble and
 * hardware-specific mapping (gamecontrollerdb.txt rows) are not covered.
 */
#include <SDL.h>
#include <stdio.h>
#include <string.h>
#include "input/xinput_xbox.h"

#include "../platform/linux/pad_raw_sdl.h"

extern void (*g_xbox_input_filter)(DWORD port, XBOX_INPUT_STATE *state);
static PadMenuFilter *hook_filter;
static void filter_hook(DWORD port, XBOX_INPUT_STATE *state) { punisher_pad_filter_xbox(hook_filter, port, state); }

static int failures, checks;
static void check(int ok, const char *what)
{
    checks++;
    if (!ok) { failures++; printf("FAIL %s\n", what); }
}

int main(void)
{
    if (SDL_Init(SDL_INIT_GAMECONTROLLER) != 0) {
        printf("SDL_Init failed: %s\n", SDL_GetError());
        return 1;
    }
    SDL_VirtualJoystickDesc desc;
    memset(&desc, 0, sizeof desc);
    desc.version = SDL_VIRTUAL_JOYSTICK_DESC_VERSION;
    desc.type = SDL_JOYSTICK_TYPE_GAMECONTROLLER;
    desc.naxes = SDL_CONTROLLER_AXIS_MAX;
    desc.nbuttons = SDL_CONTROLLER_BUTTON_MAX;
    desc.name = "Punisher virtual pad";
    int index = SDL_JoystickAttachVirtualEx(&desc);
    check(index >= 0, "virtual controller attached");
    check(SDL_IsGameController(index), "recognised as a game controller");
    SDL_Joystick *joy = SDL_JoystickOpen(index);
    check(joy != NULL, "virtual joystick opened");

    xbox_InputInit();
    XBOX_INPUT_STATE st;
    memset(&st, 0, sizeof st);
    check(xbox_InputGetState(0, &st) == ERROR_SUCCESS, "port 0 connected");
    check(st.Gamepad.wButtons == 0 && st.Gamepad.bAnalogButtons[XBOX_BUTTON_A] == 0, "idle pad reads idle");

    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_A, 1);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_START, 1);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_DPAD_UP, 1);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 1);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_LEFTX, 20000);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_LEFTY, 20000);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, 32767);
    check(xbox_InputGetState(0, &st) == ERROR_SUCCESS, "port 0 still connected");
    check(st.Gamepad.bAnalogButtons[XBOX_BUTTON_A] == 255, "A -> analog A 255");
    check((st.Gamepad.wButtons & XBOX_GAMEPAD_START) != 0, "Start -> START");
    check((st.Gamepad.wButtons & XBOX_GAMEPAD_DPAD_UP) != 0, "D-pad up");
    check(st.Gamepad.bAnalogButtons[XBOX_BUTTON_BLACK] == 255, "left shoulder -> Black");
    check(st.Gamepad.sThumbLX == 20000, "left stick X");
    check(st.Gamepad.sThumbLY == -20001, "left stick Y inverted (SDL down, Xbox up)");
    check(st.Gamepad.bAnalogButtons[XBOX_BUTTON_RTRIGGER] == 255, "right trigger full");
    check(st.Gamepad.bAnalogButtons[XBOX_BUTTON_B] == 0, "B untouched");

    /* F1 menu (same code as platform/linux/f1_menu_sdl.cpp): the raw reader
     * sees the physical buttons, the filter hides them from the game. */
    uint16_t raw = punisher_pad_raw_sdl_buttons();
    check((raw & 0x1000) && (raw & 0x10) && (raw & 0x1) && (raw & 0x100), "menu reads A, Start, up, LB");
    check((raw & 0x2) && (raw & 0x8), "menu folds the left stick into down/right");
    static PadMenuFilter filter;
    g_xbox_input_filter = filter_hook;
    hook_filter = &filter;
    check(xbox_InputGetState(0, &st) == ERROR_SUCCESS && st.Gamepad.bAnalogButtons[XBOX_BUTTON_A] == 255,
          "menu closed: the game sees A");
    pad_menu_filter_set_owned(&filter, 1);
    check(xbox_InputGetState(0, &st) == ERROR_SUCCESS && st.Gamepad.wButtons == 0 &&
          st.Gamepad.bAnalogButtons[XBOX_BUTTON_A] == 0 && st.Gamepad.sThumbLX == 0, "menu open: the game sees the pad at rest");
    pad_menu_filter_set_owned(&filter, 0);
    check(xbox_InputGetState(0, &st) == ERROR_SUCCESS && st.Gamepad.bAnalogButtons[XBOX_BUTTON_A] == 0,
          "menu closed, buttons still held: still at rest");
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_A, 0);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_START, 0);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_DPAD_UP, 0);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_LEFTSHOULDER, 0);
    /* A virtual trigger axis at 0 reads half pressed (SDL maps -32768..32767). */
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_TRIGGERRIGHT, -32768);
    SDL_JoystickSetVirtualAxis(joy, SDL_CONTROLLER_AXIS_TRIGGERLEFT, -32768);
    check(xbox_InputGetState(0, &st) == ERROR_SUCCESS && st.Gamepad.bAnalogButtons[XBOX_BUTTON_LTRIGGER] == 0 &&
          st.Gamepad.bAnalogButtons[XBOX_BUTTON_RTRIGGER] == 0, "released (triggers at rest)");
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_A, 1);
    check(xbox_InputGetState(0, &st) == ERROR_SUCCESS && st.Gamepad.bAnalogButtons[XBOX_BUTTON_A] == 255,
          "after release: the game sees a new A");
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_BACK, 1);
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_START, 1);
    check(xbox_InputGetState(0, &st) == ERROR_SUCCESS && !(st.Gamepad.wButtons & 0x30),
          "Back+Start (menu combo) never reaches the game");
    SDL_JoystickSetVirtualButton(joy, SDL_CONTROLLER_BUTTON_BACK, 0);
    check(xbox_InputGetState(0, &st) == ERROR_SUCCESS && (st.Gamepad.wButtons & 0x10), "Start alone reaches the game");
    g_xbox_input_filter = NULL;

    SDL_JoystickClose(joy);
    SDL_JoystickDetachVirtual(index);
    check(xbox_InputGetState(0, &st) != ERROR_SUCCESS, "unplugged pad reads disconnected");

    printf("%d/%d checks passed\n", checks - failures, checks);
    return failures != 0;
}
