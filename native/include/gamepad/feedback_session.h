#ifndef GAMEPAD_FEEDBACK_SESSION_H
#define GAMEPAD_FEEDBACK_SESSION_H
#include "gamepad/feedback.h"

#define GP_FEEDBACK_MIN_MS 100u
#define GP_FEEDBACK_MAX_MS 2000u

typedef enum {
    GP_FEEDBACK_OK, GP_FEEDBACK_INVALID, GP_FEEDBACK_UNSUPPORTED,
    GP_FEEDBACK_CONFIRMATION_REQUIRED, GP_FEEDBACK_BUSY,
    GP_FEEDBACK_CHANGED, GP_FEEDBACK_UNCERTAIN
} gp_feedback_result;

/* Injected, instance-owned adapter. No production write adapter exists.
 * check must verify the same owned handle (never reopen by event number).
 * start must enforce the finite duration in hardware/kernel, and stop
 * may affect only an effect allocated by this adapter. set_leds changes
 * only the four independently verified player LEDs. A false write result
 * is uncertain, not proof that nothing changed. */
typedef struct {
    void *context;
    bool (*check)(void *);
    bool (*start)(void *,uint16_t strong,uint16_t weak,unsigned duration_ms);
    bool (*stop)(void *);
    bool (*read_leds)(void *,uint8_t *mask);
    bool (*set_leds)(void *,uint8_t mask);
} gp_feedback_session_io;

typedef struct {
    gp_feedback_session_io io;
    bool opened,blocked,identity_lost,rumble_supported,leds_supported,pulse_pending,led_dirty;
    uint8_t original_leds,requested_leds;
    uint64_t last_ms,deadline_ms;
} gp_feedback_session;

/* Zero-initialize before open. The caller owns the verified adapter and
 * keeps it alive until finish; never copy a session to a new device.
 * LED availability is a verified mapping mask, NOT a reported LED count. */
gp_feedback_result gp_feedback_session_open(gp_feedback_session *,const gp_feedback_session_io *,
    const gp_feedback *,uint8_t verified_led_mask,uint64_t now_ms);
gp_feedback_result gp_feedback_session_pulse(gp_feedback_session *,unsigned strong_percent,
    unsigned weak_percent,unsigned duration_ms,bool confirmed,uint64_t now_ms);
gp_feedback_result gp_feedback_session_player(gp_feedback_session *,unsigned player,bool confirmed);
gp_feedback_result gp_feedback_session_tick(gp_feedback_session *,uint64_t now_ms);
/* One cleanup attempt: stop owned effect and restore original LED mask only
 * if readback still matches our last request. No reopening/retrying after
 * identity change or ambiguity. Always consumes the session. */
gp_feedback_result gp_feedback_session_finish(gp_feedback_session *);
#endif
