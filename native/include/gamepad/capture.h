#ifndef GAMEPAD_CAPTURE_H
#define GAMEPAD_CAPTURE_H
#include "gamepad/multiplayer.h"

/* A dedicated multiplayer manager is owned by the caller. Capture borrows
 * it exclusively from begin to end. Counters accumulate across pumps;
 * invalid/disconnected players never expose a stale snapshot. */
typedef struct {
    gp_player_status status;
    gp_snapshot state;
    uint32_t frames, changed_frames, button_transitions, lost;
    /* Pinned opening button schema, retained even on loss/disconnect. */
    size_t button_count;
    uint16_t button_codes[GP_MAX_BUTTONS];
    uint32_t presses[GP_MAX_BUTTONS], releases[GP_MAX_BUTTONS];
    bool saturated;
} gp_capture_player;
typedef struct {
    gp_multiplayer *manager;
    gp_capture_player players[GP_PLAYER_COUNT];
} gp_capture;

gp_snapshot_result gp_capture_begin(gp_capture *capture,gp_multiplayer *manager,
    const gp_device *const selected[GP_PLAYER_COUNT]);
void gp_capture_pump(gp_capture *capture);
void gp_capture_pump_ready(gp_capture *,unsigned mask);
bool gp_capture_reconcile(gp_capture *,const gp_device *,size_t count);
bool gp_linux_capture_reconcile(gp_capture *);
void gp_capture_suspend(gp_capture *capture);
void gp_capture_end(gp_capture *capture);
bool gp_capture_json(FILE *out,const gp_capture *capture);
/* Lossless full snapshots with positional button/axis tuples; no delta state. */
bool gp_capture_json_compact(FILE *,const gp_capture *);

/* Single simultaneous 500ms window, with all selected readers open.
 * Independent windows do not monitor gaps between calls. */
gp_snapshot_result gp_linux_capture_window(
    const gp_device *const selected[GP_PLAYER_COUNT],FILE *out);
#endif
