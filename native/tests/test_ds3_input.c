#include "gamepad/ds3_input.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #expr); exit(1); \
} } while (0)

int main(void)
{
    uint8_t report[GP_DS3_USB_INPUT_LENGTH + 1] = {1};
    gp_ds3_usb_input state, saved;
    unsigned i;
    /* Synthetic fixture based on the documented layout, not a capture. */
    report[6] = 0; report[7] = 127; report[8] = 128; report[9] = 255;
    for (i = 0; i < GP_DS3_PRESSURE_COUNT; ++i) report[14 + i] = (uint8_t)(i * 21);
    for (i = 0; i < GP_DS3_MOTION_BYTES; ++i) report[41 + i] = (uint8_t)(i * 29);
    for (i = 0; i < GP_DS3_BUTTON_COUNT; ++i) {
        report[2] = report[3] = 0; report[4] = 0xfe; /* reserved bits ignored */
        report[2 + i / 8] |= (uint8_t)(1u << (i % 8));
        CHECK(gp_ds3_decode_usb_input(report, GP_DS3_USB_INPUT_LENGTH, &state));
        CHECK(state.buttons == (UINT32_C(1) << i));
        CHECK(state.sticks[0] == 0 && state.sticks[1] == 127 && state.sticks[2] == 128 && state.sticks[3] == 255);
        CHECK(!memcmp(state.pressure, report + 14, GP_DS3_PRESSURE_COUNT));
        CHECK(!memcmp(state.motion, report + 41, GP_DS3_MOTION_BYTES));
    }
    CHECK(GP_DS3_PS == 16 && GP_DS3_CROSS == 14 && GP_DS3_L2 == 8);
    report[2] = report[3] = report[4] = 0xff;
    CHECK(gp_ds3_decode_usb_input(report, GP_DS3_USB_INPUT_LENGTH, &state));
    CHECK(state.buttons == UINT32_C(0x1ffff));
    saved = state;
    for (i = 0; i < sizeof(report); ++i) if (i != GP_DS3_USB_INPUT_LENGTH)
        CHECK(!gp_ds3_decode_usb_input(report, i, &state));
    CHECK(!gp_ds3_decode_usb_input(report, sizeof(report), &state));
    CHECK(!gp_ds3_decode_usb_input(NULL, GP_DS3_USB_INPUT_LENGTH, &state));
    CHECK(!gp_ds3_decode_usb_input(report, GP_DS3_USB_INPUT_LENGTH, NULL));
    report[0] = 2;
    CHECK(!gp_ds3_decode_usb_input(report, GP_DS3_USB_INPUT_LENGTH, &state));
    CHECK(state.buttons == saved.buttons && !memcmp(state.sticks, saved.sticks, sizeof(state.sticks)) &&
          !memcmp(state.pressure, saved.pressure, sizeof(state.pressure)) && !memcmp(state.motion, saved.motion, sizeof(state.motion)));
    puts("DS3 USB input layout tests passed");
    return 0;
}
