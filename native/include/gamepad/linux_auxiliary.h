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
typedef enum { GP_AUX_MOTION=1, GP_AUX_TOUCH=2 } gp_auxiliary_kind;
typedef struct {
    gp_auxiliary_kind kind;
    union { gp_motion_state motion; gp_touch_state touch; } state;
} gp_auxiliary_sample;
typedef struct gp_linux_auxiliary_reader gp_linux_auxiliary_reader;
/* Single owner, non-reentrant callback. FRAME and RESYNC_REQUIRED carry a
 * borrowed committed sample; LOST carries NULL. A resync is a new baseline,
 * not a frame. Call pump when readable and periodically even when idle.
 * After any error discard the handle; no automatic reconnect. */
typedef void (*gp_auxiliary_frame_fn)(void *,gp_event_result,const gp_auxiliary_sample *);
gp_snapshot_result gp_linux_auxiliary_open(const gp_device *,gp_auxiliary_kind,gp_linux_auxiliary_reader **);
int gp_linux_auxiliary_fd(const gp_linux_auxiliary_reader *);
gp_snapshot_result gp_linux_auxiliary_pump(gp_linux_auxiliary_reader *,gp_auxiliary_frame_fn,void *);
bool gp_linux_auxiliary_snapshot(const gp_linux_auxiliary_reader *,gp_auxiliary_sample *);
void gp_linux_auxiliary_close(gp_linux_auxiliary_reader *);
#endif
