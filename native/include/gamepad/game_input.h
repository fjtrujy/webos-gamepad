#ifndef GAMEPAD_GAME_INPUT_H
#define GAMEPAD_GAME_INPUT_H
#include "gamepad/multiplayer.h"
#include "gamepad/button_profile.h"
#include "gamepad/action_tracker.h"
#include "gamepad/auxiliary_tracker.h"
#include "gamepad/mapping_template.h"

/* Single-owner game-loop adapter over an empty, caller-owned multiplayer
 * manager. Borrow the manager exclusively until destroy; do not mutate it
 * directly. No automatic selection, reconnection, feedback or I/O on create.
 * Destroy releases all readers; the caller subsequently destroys the manager. */
typedef struct gp_game_input gp_game_input;
typedef struct {
    gp_player_status primary_status,motion_status,touch_status;
    gp_action_frame actions;
    gp_motion_frame motion;
    gp_touch_frame touch;
} gp_game_frame;

gp_game_input *gp_game_input_create(gp_multiplayer *);
void gp_game_input_destroy(gp_game_input *);
/* Assign only an empty slot. An invalid profile or failed open leaves it
 * empty. To replace or change a profile, release explicitly first. The
 * caller selects the index, independent of the profile's suggested player. */
gp_snapshot_result gp_game_input_assign(gp_game_input *,unsigned,const gp_device *,const gp_controller_profile *);
/* Session-only mapping for an explicitly selected interface, including
 * devices without a trustworthy persistent address. The caller supplies
 * every binding; no name/model-based guesses or persistent association. */
gp_snapshot_result gp_game_input_assign_mapping(gp_game_input *,unsigned,const gp_device *,const gp_mapping *);
/* Apply an anonymous profile only after checking the pinned opening schema. */
gp_snapshot_result gp_game_input_assign_session(gp_game_input *,unsigned,const gp_device *,const gp_session_profile *);
/* Explicitly opt into the capability-gated Linux template on the pinned
 * opening snapshot. No suggestion or profile is applied implicitly. */
gp_snapshot_result gp_game_input_assign_suggested(gp_game_input *,unsigned,const gp_device *,gp_mapping_template *);
void gp_game_input_release(gp_game_input *,unsigned);
/* Enable requested sensors explicitly. An already-enabled lost channel
 * remains enabled, but its frame is unavailable until a valid resync. */
gp_snapshot_result gp_game_input_aux_enable(gp_game_input *,unsigned,gp_auxiliary_kind);
void gp_game_input_aux_disable(gp_game_input *,unsigned,gp_auxiliary_kind);
/* Reconcile only a complete inventory. Invalid input suspends all readers;
 * also suspend explicitly when obtaining inventory fails or app hides. */
bool gp_game_input_reconcile(gp_game_input *,const gp_device *,size_t);
void gp_game_input_suspend(gp_game_input *);
/* Caller owns the clock/game tick. Poll, service ready masks, and periodically
 * pump all readers and retry lost readers as described by multiplayer.h. */
int gp_game_input_wait(const gp_game_input *,int,gp_multiplayer_ready *);
gp_multiplayer_ready gp_game_input_lost(const gp_game_input *);
void gp_game_input_pump_ready(gp_game_input *,gp_multiplayer_ready);
void gp_game_input_pump(gp_game_input *);
/* Consume all three edge/sample batches for one slot. Transport READY is
 * distinct from mapped-state readiness (e.g. invalid live HAT value).
 * Check each frame's ready/discontinuity/saturated flags before use.
 * Invalid arguments clear output. No reentrant/concurrent operations. */
bool gp_game_input_take(gp_game_input *,unsigned,gp_game_frame *);
#endif
