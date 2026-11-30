/* Actual Windows pad/keyboard -> Xbox USB report chain, without host devices.
 * Only the three Windows XInput endpoints are replaced. Keyboard state,
 * merging, report encoding and the disabled raw-mouse path are production code.
 * Expected wire bytes are independent of production packing and key tables. */
#include <windows.h>
#include <xinput.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "input/keyboard.h"
#include "usb/usb_gamepad.h"

static XINPUT_STATE host_state[4];
static DWORD host_result[4];
static unsigned host_polls[4];
static uint32_t now_ms;
static int checks, failures;
static DWORD rumble_port;
static XINPUT_VIBRATION rumble;

uint32_t recomp_keyboard_test_now(void) { return now_ms; }

static DWORD WINAPI fixture_get_state(DWORD port, XINPUT_STATE *state)
{
    if (port >= 4 || !state) return ERROR_BAD_ARGUMENTS;
    ++host_polls[port];
    if (host_result[port] == ERROR_SUCCESS) *state = host_state[port];
    return host_result[port];
}

static DWORD WINAPI fixture_set_state(DWORD port, XINPUT_VIBRATION *value)
{
    rumble_port = port; rumble = *value;
    return host_result[port];
}

static DWORD WINAPI fixture_capabilities(DWORD port, DWORD flags, XINPUT_CAPABILITIES *caps)
{
    (void)port; (void)flags; (void)caps;
    return ERROR_DEVICE_NOT_CONNECTED;
}

#define XInputGetState fixture_get_state
#define XInputSetState fixture_set_state
#define XInputGetCapabilities fixture_capabilities
#include "../external/xboxrecomp/src/input/xinput_device.c"
#undef XInputGetState
#undef XInputSetState
#undef XInputGetCapabilities

#define CHECK(c) do { ++checks; if (!(c)) { ++failures; \
    if (failures <= 20) printf("FAIL line %d: %s\n", __LINE__, #c); } } while (0)

static const uint8_t neutral[20] = {0,20};

static void report_equals(int port, const uint8_t expected[20])
{
    uint8_t report[24];
    memset(report, 0xA5, sizeof report);
    CHECK(usb_gamepad_report(port, report, sizeof report) == 20);
    CHECK(!memcmp(report, expected, 20));
    CHECK(report[20] == 0xA5 && report[21] == 0xA5 &&
          report[22] == 0xA5 && report[23] == 0xA5);
}

static void reset_input(void)
{
    xbox_InputKeysClear();
    memset(host_state, 0, sizeof host_state);
    for (unsigned port = 0; port < 4; ++port)
        host_result[port] = ERROR_DEVICE_NOT_CONNECTED;
    now_ms += 1000;
}

int main(void)
{
    /* The interactive launcher clears inherited diagnostic input too. */
    const char *off[] = {"RECOMP_MKB", "RECOMP_PAD_SCRIPT", "RECOMP_PAD_LIVE",
        "RECOMP_PAD_PRESS", "RECOMP_INPUT_DIAG"};
    for (unsigned i = 0; i < sizeof off / sizeof off[0]; ++i)
        _putenv_s(off[i], "");
    _putenv_s("RECOMP_KEYBOARD", "1");
    _putenv_s("RECOMP_KEY_TAP_MS", "50");
    reset_input(); xbox_InputInit();

    /* Disconnected host ports stay neutral; the virtual Xbox device remains. */
    for (int port = 0; port < 4; ++port) report_equals(port, neutral);

    /* Every Windows physical button reaches its independent wire location. */
    {
        const WORD buttons[] = {0x0001,0x0002,0x0004,0x0008,0x0010,0x0020,
                                0x0040,0x0080,0x1000,0x2000,0x4000,0x8000,0x0100,0x0200};
        for (int port = 0; port < 4; ++port) {
            host_result[port] = ERROR_SUCCESS;
            for (unsigned b = 0; b < sizeof buttons / sizeof buttons[0]; ++b) {
                uint8_t expected[20] = {0,20};
                host_state[port].Gamepad.wButtons = buttons[b];
                if (b < 8) expected[2] = (uint8_t)(1u << b);
                else expected[4 + b - 8] = 255;
                report_equals(port, expected);
                host_state[port].Gamepad.wButtons = 0;
                report_equals(port, neutral);
            }
            host_result[port] = ERROR_DEVICE_NOT_CONNECTED;
        }
    }

    /* Full signed-axis range and non-binary trigger pressure survive encoding. */
    {
        const uint8_t expected[20] = {0,20,0x22,0, 255,0,0,255,0,0,17,231,
                                     0,0x80,0xFF,0x7F,0xFF,0xFF,1,0};
        host_result[2] = ERROR_SUCCESS;
        host_state[2].Gamepad = (XINPUT_GAMEPAD){0x9022,17,231,-32768,32767,-1,1};
        report_equals(2, expected);
        report_equals(0, neutral); report_equals(1, neutral); report_equals(3, neutral);
        host_result[2] = ERROR_DEVICE_NOT_CONNECTED;
        report_equals(2, neutral);
        host_result[2] = ERROR_SUCCESS;
        report_equals(2, expected);
    }

    /* A continuous physical hold must survive every poll, not become a pulse. */
    {
        const uint8_t expected[20] = {0,20,0x22,0, 255,0,0,255,0,0,17,231,
                                     0,0x80,0xFF,0x7F,0xFF,0xFF,1,0};
        for (unsigned i = 0; i < 1000; ++i) report_equals(2, expected);
    }
    reset_input();

    /* Held keyboard movement, camera and trigger; other ports unaffected. */
    {
        const uint8_t expected[20] = {0,20,0,0, 0,0,0,0,0,0,0,255,
                                     1,0x80,0xFF,0x7F,0xFF,0x7F,0,0};
        xbox_InputKeySet('A', 1); xbox_InputKeySet('W', 1);
        xbox_InputKeySet('L', 1); xbox_InputKeySet('3', 1);
        for (unsigned i = 0; i < 1000; ++i) {
            now_ms += 4;
            report_equals(0, expected);
            if (!(i % 100)) report_equals(1, neutral);
        }
        xbox_InputKeySet('A', 0); xbox_InputKeySet('W', 0);
        xbox_InputKeySet('L', 0); xbox_InputKeySet('3', 0);
        report_equals(0, neutral);
    }

    /* Keyboard adds buttons/pressure and overrides only its nonzero axes. */
    {
        const uint8_t expected[20] = {0,20,0x24,0, 255,255,0,0,0,0,255,99,
                                     0xFF,0x7F,0xFF,0x7F,0x2C,1,0x70,0xFE};
        const uint8_t physical[20] = {0,20,0x20,0, 0,255,0,0,0,0,7,99,
                                     0x9C,0xFF,0xC8,0,0x2C,1,0x70,0xFE};
        host_result[0] = ERROR_SUCCESS;
        host_state[0].Gamepad = (XINPUT_GAMEPAD){0x2020,7,99,-100,200,300,-400};
        xbox_InputKeySet(0x25,1); xbox_InputKeySet('Z',1); xbox_InputKeySet('1',1);
        xbox_InputKeySet('D',1); xbox_InputKeySet('W',1);
        report_equals(0, expected);
        /* The actual window invokes this on focus loss: no stale tap/axis. */
        xbox_InputKeysClear();
        report_equals(0, physical);
        host_result[0] = ERROR_DEVICE_NOT_CONNECTED; report_equals(0, neutral);
        host_result[0] = ERROR_SUCCESS; report_equals(0, physical);
    }
    reset_input();

    /* Opposing held directions cancel; release restores the other direction. */
    {
        uint8_t expected[20] = {0,20};
        xbox_InputKeySet('A',1); xbox_InputKeySet('D',1);
        xbox_InputKeySet('W',1); xbox_InputKeySet('S',1);
        report_equals(0, neutral);
        xbox_InputKeySet('D',0); xbox_InputKeySet('S',0);
        expected[12]=1; expected[13]=0x80; expected[14]=0xFF; expected[15]=0x7F;
        report_equals(0, expected);
        xbox_InputKeysClear(); report_equals(0, neutral);
    }

    /* Minimum tap reaches the USB endpoint and clears at its exact deadline. */
    {
        uint8_t expected[20] = {0,20,0x10,0,255};
        xbox_InputKeySet(0x0D,1); xbox_InputKeySet('Z',1);
        ++now_ms; xbox_InputKeySet(0x0D,0); xbox_InputKeySet('Z',0);
        report_equals(0, expected); now_ms += 48; report_equals(0, expected);
        ++now_ms; report_equals(0, neutral);
    }

    /* A short endpoint buffer is untouched and does not consume host input. */
    for (int size = 0; size < 20; ++size) {
        uint8_t report[20], expected[20]; unsigned before = host_polls[0];
        memset(report,0xA5,sizeof report); memcpy(expected,report,sizeof report);
        CHECK(usb_gamepad_report(0,report,size)==0);
        CHECK(!memcmp(report,expected,sizeof report)); CHECK(host_polls[0]==before);
    }
    {
        XBOX_INPUT_STATE state; XBOX_VIBRATION value = {0x1234,0xABCD};
        CHECK(xbox_InputGetState(4,&state)==ERROR_DEVICE_NOT_CONNECTED);
        CHECK(xbox_InputGetState(0,NULL)==ERROR_DEVICE_NOT_CONNECTED);
        host_result[3]=ERROR_SUCCESS;
        CHECK(xbox_InputSetState(3,&value)==ERROR_SUCCESS);
        CHECK(rumble_port==3 && rumble.wLeftMotorSpeed==0x1234 && rumble.wRightMotorSpeed==0xABCD);
        host_result[3]=ERROR_DEVICE_NOT_CONNECTED;
        CHECK(xbox_InputSetState(3,&value)==ERROR_DEVICE_NOT_CONNECTED);
    }
    printf("Windows input-to-USB: %d checks, %d failures; no physical device opened\n",checks,failures);
    return failures ? 1 : 0;
}
