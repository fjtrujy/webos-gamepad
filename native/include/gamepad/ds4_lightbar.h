#ifndef GAMEPAD_DS4_LIGHTBAR_H
#define GAMEPAD_DS4_LIGHTBAR_H
#include "gamepad/snapshot.h"
typedef struct {
    uint8_t red,green,blue;
    bool enabled,mapped;
} gp_ds4_lightbar;
/* Exact legacy hid-sony RGB and global-brightness channel metadata.
 * Driver readback only: not physical color or blink verification. */
gp_snapshot_result gp_read_ds4_lightbar(const char *sysfs_root,const gp_device *,gp_ds4_lightbar *);
#endif
