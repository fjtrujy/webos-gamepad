#ifndef GAMEPAD_DS3_INPUT_H
#define GAMEPAD_DS3_INPUT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define GP_DS3_USB_INPUT_LENGTH 49
#define GP_DS3_BUTTON_COUNT 17
#define GP_DS3_STICK_COUNT 4
#define GP_DS3_PRESSURE_COUNT 12
#define GP_DS3_MOTION_BYTES 8

/* Bit positions in report ID 1, not Linux key codes. Pressure indices
 * follow the same order as button bits 4 through 15. */
typedef enum {
    GP_DS3_SELECT, GP_DS3_L3, GP_DS3_R3, GP_DS3_START,
    GP_DS3_UP, GP_DS3_RIGHT, GP_DS3_DOWN, GP_DS3_LEFT,
    GP_DS3_L2, GP_DS3_R2, GP_DS3_L1, GP_DS3_R1,
    GP_DS3_TRIANGLE, GP_DS3_CIRCLE, GP_DS3_CROSS, GP_DS3_SQUARE,
    GP_DS3_PS
} gp_ds3_button;

typedef struct {
    uint32_t buttons;
    uint8_t sticks[GP_DS3_STICK_COUNT]; /* LX, LY, RX, RY */
    uint8_t pressure[GP_DS3_PRESSURE_COUNT];
    uint8_t motion[GP_DS3_MOTION_BYTES]; /* raw, not calibrated sensors */
} gp_ds3_usb_input;

/* Exact ID-inclusive USB layout only. Caller must select the device and
 * transport separately. A decodable report is not proof of authenticity,
 * pressure sensitivity, calibrated motion or physical actuation. No I/O. */
bool gp_ds3_decode_usb_input(const uint8_t *report, size_t length,
                            gp_ds3_usb_input *input);

#endif
