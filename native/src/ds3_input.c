#include "gamepad/ds3_input.h"
#include <string.h>

bool gp_ds3_decode_usb_input(const uint8_t *report, size_t length,
                            gp_ds3_usb_input *input)
{
    gp_ds3_usb_input result = {0};
    if (!report || !input || length != GP_DS3_USB_INPUT_LENGTH || report[0] != 1)
        return false;
    result.buttons = (uint32_t)report[2] | ((uint32_t)report[3] << 8) |
        ((uint32_t)(report[4] & 1u) << 16);
    memcpy(result.sticks, report + 6, sizeof(result.sticks));
    memcpy(result.pressure, report + 14, sizeof(result.pressure));
    memcpy(result.motion, report + 41, sizeof(result.motion));
    *input = result;
    return true;
}
