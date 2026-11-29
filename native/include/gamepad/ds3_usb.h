#ifndef GAMEPAD_DS3_USB_H
#define GAMEPAD_DS3_USB_H

#include "gamepad/ds3.h"
#include "gamepad/inventory.h"
#include "gamepad/snapshot.h"

typedef struct {
    gp_bt_address controller;
    gp_bt_address host;
} gp_ds3_usb_info;

/* Derive a HID parent from a kernel input instance, not a caller path.
 * The input must be a USB 054c:0268 HID candidate from fresh inventory.
 * A matching descriptor/driver is not proof of genuine Sony hardware. */
bool gp_ds3_usb_parent(const gp_device *device, char *out, size_t capacity);
bool gp_hidraw_name(const char *name);
gp_snapshot_result gp_linux_ds3_inspect(const gp_device *device, gp_ds3_usb_info *info);
bool gp_ds3_usb_json(FILE *output, const gp_ds3_usb_info *info);

#endif
