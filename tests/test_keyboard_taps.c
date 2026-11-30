/* Deterministic event/poll timing for the Windows keyboard-to-pad bridge. */
#include "keyboard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static uint32_t now_ms;
static int failures, checks;
uint32_t recomp_keyboard_test_now(void) { return now_ms; }
#define CHECK(c) do { ++checks; if (!(c)) { ++failures; \
    printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static XBOX_GAMEPAD poll_at(uint32_t when)
{
    XBOX_INPUT_STATE state;
    now_ms = when;
    xbox_InputKeyboardState(&state);
    return state.Gamepad;
}

static void key_at(int vk, int down, uint32_t when)
{
    now_ms = when;
    xbox_InputKeySet(vk, down);
}

int main(int argc, char **argv)
{
    const int legacy = argc > 1 && strcmp(argv[1], "--legacy") == 0;
    _putenv(legacy ? "RECOMP_KEY_TAP_MS=0" : "RECOMP_KEY_TAP_MS=50");
    xbox_InputKeysClear();

    /* Both messages may be drained before the next guest poll. */
    key_at(0x0D, 1, 1000); key_at(0x0D, 0, 1001);
    CHECK(!xbox_FramebufferKeyDown(0x0D)); /* physical held state stays exact */
    CHECK(poll_at(1001).wButtons == (legacy ? 0 : 0x10));
    CHECK(poll_at(1049).wButtons == (legacy ? 0 : 0x10));
    CHECK(poll_at(1050).wButtons == 0);
    CHECK(poll_at(1100).wButtons == 0);

    /* A long physical hold releases immediately; repeats do not extend it. */
    xbox_InputKeysClear();
    key_at(0x0D, 1, 2000); key_at(0x0D, 1, 2045);
    CHECK(poll_at(2046).wButtons == 0x10);
    key_at(0x0D, 0, 2047);
    CHECK(poll_at(2050).wButtons == 0);
    key_at(0x0D, 1, 3000);
    CHECK(poll_at(3500).wButtons == 0x10);
    key_at(0x0D, 0, 3501);
    CHECK(poll_at(3501).wButtons == 0);

    /* Focus loss discards pending taps too, even while a key was held. */
    key_at(0x0D, 1, 4000); key_at(0x0D, 0, 4001);
    key_at('Z', 1, 4002); xbox_InputKeysClear();
    CHECK(poll_at(4003).wButtons == 0);
    CHECK(poll_at(4003).bAnalogButtons[0] == 0);

    /* Independent buttons retain independent lifetimes and pressure 255. */
    key_at(0x0D, 1, 5000); key_at(0x0D, 0, 5001);
    key_at('Z', 1, 5020); key_at('Z', 0, 5021);
    CHECK(poll_at(5049).wButtons == (legacy ? 0 : 0x10));
    CHECK(poll_at(5050).wButtons == 0);
    CHECK(poll_at(5050).bAnalogButtons[0] == (legacy ? 0 : 255));
    CHECK(poll_at(5070).bAnalogButtons[0] == 0);

    /* Movement/aim remain held-state controls, with no extra displacement. */
    xbox_InputKeysClear();
    key_at('W', 1, 6000); CHECK(poll_at(6000).sThumbLY == 32767);
    key_at('W', 0, 6001); CHECK(poll_at(6001).sThumbLY == 0);
    key_at('L', 1, 6002); key_at('L', 0, 6003);
    CHECK(poll_at(6003).sThumbRX == 0);

    /* Unsigned elapsed time survives the Windows 32-bit millisecond wrap. */
    xbox_InputKeysClear();
    key_at(0x0D, 1, 0xfffffff0u); key_at(0x0D, 0, 0xfffffff1u);
    CHECK(poll_at(0x21).wButtons == (legacy ? 0 : 0x10));
    CHECK(poll_at(0x22).wButtons == 0);
    CHECK(poll_at(0xfffffff1u).wButtons == 0); /* expired pulse cannot resurrect */

    /* Every mapped digital/pressure button; expectations are independent of
     * the production table (including triggers and stick-click modifiers). */
    {
        const int keys[] = {0x26,0x28,0x25,0x27,0x0d,0x08,0x10,0x11,
                            'Z','X','C','V','E','Q','1','3'};
        for (int i = 0; i < 16; ++i) {
            XBOX_GAMEPAD state;
            xbox_InputKeysClear();
            key_at(keys[i], 1, 7000); key_at(keys[i], 0, 7001);
            state = poll_at(7020);
            CHECK(state.wButtons == (!legacy && i < 8 ? (1u << i) : 0));
            for (int j = 0; j < 8; ++j)
                CHECK(state.bAnalogButtons[j] == (!legacy && i == j + 8 ? 255 : 0));
            state = poll_at(7050);
            CHECK(state.wButtons == 0);
            for (int j = 0; j < 8; ++j) CHECK(state.bAnalogButtons[j] == 0);
        }
    }

    printf("keyboard taps: %d checks, %d failures (%s)\n", checks, failures,
           legacy ? "legacy" : "50 ms button minimum");
    return failures ? 1 : 0;
}
