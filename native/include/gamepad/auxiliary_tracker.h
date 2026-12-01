#ifndef GAMEPAD_AUXILIARY_TRACKER_H
#define GAMEPAD_AUXILIARY_TRACKER_H
#include "gamepad/auxiliary_mapping.h"

/* Portable game-tick consumers. Initialize each owner to {0}; feed every
 * committed sample, NULL on loss/removal and a fresh baseline on resync.
 * No allocation, timing or physical-unit conversion. Never reuse a
 * tracker for another controller without resetting it. */
typedef struct {
    gp_normalized_touch state;
    uint32_t begins[GP_TOUCH_SLOTS],ends[GP_TOUCH_SLOTS];
    uint32_t click_presses,click_releases;
    bool ready,discontinuity,saturated;
} gp_touch_frame;
typedef struct {
    gp_touch_frame pending;
    int32_t tracking[GP_TOUCH_SLOTS],xmin,xmax,ymin,ymax;
} gp_touch_tracker;
/* Edges are per slot; a tracking ID replacement counts one end and one
 * begin even when coordinates did not change. No gesture inference. */
bool gp_touch_tracker_feed(gp_touch_tracker *,const gp_touch_state *);
/* Consume edges and flags, keep current state and baseline. No concurrent
 * feed/take. The returned frame contains no tracking IDs. */
bool gp_touch_tracker_take(gp_touch_tracker *,gp_touch_frame *);

typedef struct {
    gp_normalized_motion state;
    int16_t minimum[GP_MOTION_AXES],maximum[GP_MOTION_AXES];
    uint32_t samples; /* delivered frames since take, excluding baselines */
    bool ready,discontinuity,saturated;
} gp_motion_frame;
typedef struct {
    gp_motion_frame pending;
    gp_motion_axis schema[GP_MOTION_AXES];
} gp_motion_tracker;
/* Extrema are normalized range values from delivered samples, not a
 * time-weighted measurement. No samples means both extrema arrays zero.
 * Range, resolution or axis-availability changes establish a new baseline. */
bool gp_motion_tracker_feed(gp_motion_tracker *,const gp_motion_state *);
bool gp_motion_tracker_take(gp_motion_tracker *,gp_motion_frame *);
#endif
