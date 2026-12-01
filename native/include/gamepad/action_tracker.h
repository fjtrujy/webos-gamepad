#ifndef GAMEPAD_ACTION_TRACKER_H
#define GAMEPAD_ACTION_TRACKER_H
#include "gamepad/mapping.h"

/* A single owner's per-player accumulator. Initialize to {0}. Feed
 * every mapped frame, not just the final snapshot of a game tick.
 * A NULL or invalid state clears pending edges and the baseline.
 * A valid state after loss establishes a fresh baseline without edges.
 * Do not change the selected mapping without resetting the tracker. */
typedef struct {
    gp_mapped_state state;
    uint32_t presses[GP_ACTION_COUNT], releases[GP_ACTION_COUNT];
    bool ready, discontinuity, saturated;
} gp_action_frame;
typedef struct { gp_action_frame pending; } gp_action_tracker;

/* Returns true for a valid state, false for invalidation. An availability
 * change establishes a new baseline and flags a discontinuity. */
bool gp_action_tracker_feed(gp_action_tracker *tracker,const gp_mapped_state *state);
/* Read current state and consume accumulated edges and flags.
 * No input may be fed concurrently. */
bool gp_action_tracker_take(gp_action_tracker *tracker,gp_action_frame *out);
#endif
