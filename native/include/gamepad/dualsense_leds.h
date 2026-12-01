#ifndef GAMEPAD_DUALSENSE_LEDS_H
#define GAMEPAD_DUALSENSE_LEDS_H
#include "gamepad/snapshot.h"
typedef struct {
    uint8_t red,green,blue,brightness,player_mask;
    bool rgb_mapped,players_mapped;
} gp_dualsense_leds;
/* Modern hid-playstation driver readback. The white LED mask is not
 * a player-number assignment. RGB intensities and global brightness
 * are separate, and neither proves physical output. */
gp_snapshot_result gp_read_dualsense_leds(const char *,const gp_device *,gp_dualsense_leds *);
#endif
