#ifndef GAMEPAD_LINUX_SNAPSHOT_INTERNAL_H
#define GAMEPAD_LINUX_SNAPSHOT_INTERNAL_H

#include "gamepad/snapshot.h"
#include "gamepad/feedback.h"

/* Internal injected ioctl adapter, allowing Linux host tests without devices. */
typedef int (*gp_ioctl_fn)(void *context, unsigned long request, void *argument);
gp_snapshot_result gp_linux_read_input_identity(gp_ioctl_fn,void *,const gp_device *);
gp_snapshot_result gp_linux_read_state(gp_ioctl_fn control, void *context,
                                      const gp_device *device, gp_snapshot *state);
gp_snapshot_result gp_linux_read_feedback(gp_ioctl_fn control, void *context, gp_feedback *out);

#endif
