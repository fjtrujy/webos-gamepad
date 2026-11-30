#ifndef GAMEPAD_XINPUT_SESSION_H
#define GAMEPAD_XINPUT_SESSION_H
#include "gamepad/xinput_init.h"
#include "gamepad/snapshot.h"

#define GP_XINPUT_INSTANCE_SIZE 128

typedef struct {
    char instance[GP_XINPUT_INSTANCE_SIZE];
    bool attempted;
} gp_xinput_session_info;

/* Passive inspection verifies the exact USB fingerprint and access to
 * the owned event/USB FDs. It never sends a vendor request or creates
 * attempt markers. The token describes a kernel USB instance, not a
 * persistent controller ID or an authorization credential. */
gp_snapshot_result gp_linux_xinput_inspect(const gp_device *device,
    gp_xinput_session_info *info);

/* Explicit one-shot operation for an inspected instance. A volatile
 * per-instance marker is reserved before the transfer, even on failure.
 * No driver claim/detach, permissions changes, retries or pairing writes. */
gp_snapshot_result gp_linux_xinput_activate(const gp_device *device,
    const char *instance, gp_xinput_init_result *result);
#endif
