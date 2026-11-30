#ifndef GAMEPAD_FEEDBACK_H
#define GAMEPAD_FEEDBACK_H
#include "gamepad/snapshot.h"

/* UNKNOWN includes inaccessible devices and unreadable capabilities.
 * SUPPORTED means advertised by the selected kernel interface only;
 * it is not proof of working motors or permission to upload effects. */
typedef enum {
    GP_RUMBLE_UNKNOWN = 0, GP_RUMBLE_NOT_REPORTED, GP_RUMBLE_SUPPORTED
} gp_rumble_status;
typedef struct {
    gp_rumble_status rumble;
    int effects; /* -1 unknown; nonnegative advertised effect capacity */
} gp_feedback;

/* Read-only; no EVIOCSFF, EVIOCRMFF, write, grab or device configuration. */
gp_snapshot_result gp_linux_feedback(const gp_device *device, gp_feedback *out);
#endif
