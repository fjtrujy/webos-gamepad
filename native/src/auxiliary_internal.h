#ifndef GP_AUXILIARY_INTERNAL_H
#define GP_AUXILIARY_INTERNAL_H
#include "gamepad/auxiliary.h"
typedef struct {
    gp_device motion,touch;
    bool motion_found,touch_found;
} gp_auxiliary_selection;
/* Host-fixture root only; no caller-provided root through IPC. */
gp_snapshot_result gp_find_auxiliary(const char *,const gp_device *,gp_auxiliary_capabilities *,gp_auxiliary_selection *);
#endif
