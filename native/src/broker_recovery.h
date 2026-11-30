#ifndef GP_BROKER_RECOVERY_H
#define GP_BROKER_RECOVERY_H
#include "broker_consent.h"

typedef struct {
    void *context;
    gp_snapshot_result (*inspect)(void *,const gp_device *,gp_xinput_session_info *);
    gp_snapshot_result (*observe)(void *,const gp_device *,gp_observation *);
    gp_snapshot_result (*activate)(void *,const gp_device *,const char *,gp_xinput_init_result *);
    int64_t (*clock)(void *);
} gp_broker_recovery_io;

/* Typed native results only. Never accept observation data from the caller.
 * A denied request consumes pending consent, not a native USB attempt. */
gp_snapshot_result gp_broker_recovery_inspect(gp_broker_consent *state,
    const gp_broker_recovery_io *io,const gp_device *device,gp_xinput_session_info *info);
gp_snapshot_result gp_broker_recovery_observe(gp_broker_consent *state,
    const gp_broker_recovery_io *io,const gp_device *device,gp_observation *observation);
gp_snapshot_result gp_broker_recovery_activate(gp_broker_consent *state,
    const gp_broker_recovery_io *io,const gp_device *device,const char *instance,
    bool confirmed,bool actuated,gp_xinput_init_result *result);
#endif
