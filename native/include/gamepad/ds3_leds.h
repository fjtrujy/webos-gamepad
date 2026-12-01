#ifndef GAMEPAD_DS3_LEDS_H
#define GAMEPAD_DS3_LEDS_H
#include "gamepad/snapshot.h"
typedef struct {
    uint8_t mask; /* current driver-reported binary brightness, bits 0..3 */
    bool mapped; /* all four exact legacy Sony LED names verified */
} gp_ds3_leds;
/* Read-only discovery. Does not prove physical LEDs, absence of hardware
 * blink, or writable ownership. No LED writes are enabled by discovery. */
gp_snapshot_result gp_read_ds3_leds(const char *sysfs_root,const gp_device *,gp_ds3_leds *);
#endif
