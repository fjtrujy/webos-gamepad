#ifndef GP_LINUX_AUXILIARY_INTERNAL_H
#define GP_LINUX_AUXILIARY_INTERNAL_H
#include "gamepad/linux_auxiliary.h"
#include "linux_snapshot_internal.h"
gp_snapshot_result gp_linux_read_motion(gp_ioctl_fn,void *,const gp_device *,gp_motion_state *);
gp_snapshot_result gp_linux_read_touch(gp_ioctl_fn,void *,const gp_device *,gp_touch_state *);
#endif
