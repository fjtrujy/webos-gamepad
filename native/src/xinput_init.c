#include "gamepad/xinput_init.h"
#include <string.h>

/* Exact device + configuration descriptor observed on the TV. Do not
 * expand to all 045e:028e devices; see docs/compatibility.md. */
static const uint8_t fingerprint[GP_XINPUT_DESCRIPTOR_LENGTH] = {
    0x12,0x01,0x00,0x02,0xff,0xff,0xff,0x40,0x5e,0x04,0x8e,0x02,0x10,0x01,0x01,0x02,
    0x00,0x01,0x09,0x02,0x30,0x00,0x01,0x01,0x00,0xa0,0xfa,0x09,0x04,0x00,0x00,0x02,
    0xff,0x5d,0x01,0x00,0x10,0x21,0x10,0x01,0x01,0x24,0x81,0x14,0x03,0x00,0x03,0x13,
    0x01,0x08,0x03,0x00,0x07,0x05,0x81,0x03,0x20,0x00,0x04,0x07,0x05,0x01,0x03,0x20,0x00,0x08
};

bool gp_xinput_clone_fingerprint(const gp_device *device, const char *manufacturer,
    const char *product, const char *driver, const uint8_t *descriptor, size_t size)
{
    return device && device->bus == 3 && device->vendor == 0x045e &&
        device->product == 0x028e && device->version == 0x0110 &&
        manufacturer && !strcmp(manufacturer,"Sony") && product &&
        !strcmp(product,"Controller") && driver && !strcmp(driver,"xpad") &&
        descriptor && size == sizeof(fingerprint) && !memcmp(descriptor,fingerprint,size);
}

gp_xinput_init_result gp_xinput_initialize(const gp_xinput_init_io *io,
    gp_xinput_init_attempt *attempt, bool confirmed)
{
    uint8_t response[GP_XINPUT_INIT_LENGTH] = {0};
    int count;
    if (!io || !attempt || !io->check || !io->query) return GP_XINPUT_INIT_UNSUPPORTED;
    if (attempt->attempted) return GP_XINPUT_INIT_ALREADY_ATTEMPTED;
    if (!confirmed) return GP_XINPUT_INIT_CONFIRMATION_REQUIRED;
    if (!io->check(io->context)) return GP_XINPUT_INIT_CHANGED;
    attempt->attempted = true;
    count = io->query(io->context,response);
    /* Do not repeat even if the device disappears or the response is short. */
    if (!io->check(io->context) || count != GP_XINPUT_INIT_LENGTH)
        return GP_XINPUT_INIT_UNCERTAIN;
    return GP_XINPUT_INIT_OK;
}
