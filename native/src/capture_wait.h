#ifndef GP_CAPTURE_WAIT_H
#define GP_CAPTURE_WAIT_H
#include "gamepad/multiplayer.h"
#include <poll.h>
/* Wait on the control socket and at most four owned readers. No dispatch
 * here: caller checks its deadline before servicing the returned mask.
 * Errors/hangups are serviced too; the reader determines disconnection.
 * control_fd=-1 is allowed for a capture-only wait. */
int gp_capture_wait(const gp_multiplayer *,int control_fd,short control_events,int timeout,
    short *control_revents,unsigned *mask);
#endif
