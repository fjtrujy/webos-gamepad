#ifndef GAMEPAD_AUXILIARY_H
#define GAMEPAD_AUXILIARY_H
#include "gamepad/snapshot.h"

typedef struct {
    bool accelerometer, gyroscope;
    bool touchpad, integrated_touchpad;
} gp_auxiliary_capabilities;

/* Positive metadata only. Never opens sibling event nodes, reports
 * coordinates, or treats a touchpad as another game controller.
 * The selected primary gamepad must come from trusted inventory. */
gp_snapshot_result gp_read_auxiliary(const char *root,const gp_device *device,
    gp_auxiliary_capabilities *out);
#endif
