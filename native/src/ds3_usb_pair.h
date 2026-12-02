#ifndef GP_DS3_USB_PAIR_H
#define GP_DS3_USB_PAIR_H

#include "gamepad/ds3.h"
#include <stdbool.h>

/* Private to the standalone gamepad-ds3-usb-pair tool (GP_DS3_USB_PAIR).
 * hid_name must be a USB HID instance "0003:054C:0268.NNNN" bound to the
 * Sony driver, with exactly one hidraw node. With write=false only F2/F5
 * are read. With write=true the shared prepare/commit transaction runs:
 * re-read, durable backup in backup_dir, one F5 SET_REPORT, readback.
 * No write is sent when the controller already stores host. */
typedef struct {
    gp_bt_address controller, previous_host;
    bool written;
} gp_ds3_usb_pair_info;

gp_ds3_result gp_linux_ds3_usb_pair(const char *hid_name, const gp_bt_address *host,
                                    int backup_dir, bool write, gp_ds3_usb_pair_info *info);

#endif
