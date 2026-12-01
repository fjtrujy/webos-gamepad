#ifndef GP_LINUX_LEDS_INTERNAL_H
#define GP_LINUX_LEDS_INTERNAL_H
#include "gamepad/feedback_session.h"
typedef struct gp_linux_leds gp_linux_leds;
/* Compiled only with GAMEPAD_EXPERIMENTAL_FEEDBACK; otherwise unsupported.
 * Owns four exact DS3 brightness handles and a verified read-only evdev FD.
 * No LS2 or broker entry point. LED brightness is not hardware blink state. */
gp_snapshot_result gp_linux_leds_open(const gp_device *,gp_linux_leds **,gp_feedback_session_io *);
void gp_linux_leds_close(gp_linux_leds *);
#endif
