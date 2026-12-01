#ifndef GAMEPAD_LINUX_AUXILIARY_H
#define GAMEPAD_LINUX_AUXILIARY_H
#include "gamepad/auxiliary_stream.h"

/* Explicit read-only native SDK snapshots. Select the primary controller
 * from trusted inventory; the adapter resolves a separate, uniquely owned
 * modern PlayStation motion or touch input. It never accepts a sibling path
 * from a caller, grabs input, writes to hardware or opens the legacy
 * integrated touchpad. No IPC exposure. Values are driver units.
 * Motion axes are sequential ioctl observations; touch requires two
 * identical consecutive bounded observations, not an atomic kernel frame.
 * On failure, output is cleared. Unsupported on non-Linux platforms. */
gp_snapshot_result gp_linux_motion_snapshot(const gp_device *,gp_motion_state *);
gp_snapshot_result gp_linux_touch_snapshot(const gp_device *,gp_touch_state *);
#endif
