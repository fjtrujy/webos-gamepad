#ifndef GAMEPAD_MULTIPLAYER_H
#define GAMEPAD_MULTIPLAYER_H
#include "gamepad/event_reader.h"

#define GP_PLAYER_COUNT 4
typedef struct gp_multiplayer gp_multiplayer;
typedef enum {
    GP_PLAYER_EMPTY, GP_PLAYER_READY, GP_PLAYER_INPUT_LOST,
    GP_PLAYER_DISCONNECTED
} gp_player_status;
typedef void (*gp_player_frame_fn)(void *context, unsigned player,
    gp_player_status status, const gp_snapshot *state);

/* Single-threaded owner, player indices 0..3. Callbacks may not reenter.
 * The manager never assigns a replacement controller automatically.
 * A disconnected slot retains its selection until explicitly released
 * or successfully assigned again. */
gp_multiplayer *gp_multiplayer_create(void);
void gp_multiplayer_destroy(gp_multiplayer *manager);
gp_snapshot_result gp_multiplayer_assign(gp_multiplayer *manager,
    unsigned player, const gp_device *selected);
void gp_multiplayer_release(gp_multiplayer *manager, unsigned player);
/* Reconcile a complete successful inventory. Never pass an empty list
 * on an inventory error: invalidate explicitly using suspend instead. */
bool gp_multiplayer_reconcile(gp_multiplayer *manager,
    const gp_device *devices, size_t count, gp_player_frame_fn callback, void *context);
/* Closes every reader, invalidates state, retains selections. */
void gp_multiplayer_suspend(gp_multiplayer *manager, gp_player_frame_fn callback, void *context);
/* Pumps each assigned reader once, starting from a rotating player.
 * Loss/disconnect notifications have a NULL snapshot. */
void gp_multiplayer_pump(gp_multiplayer *manager, gp_player_frame_fn callback, void *context);
/* Low four bits select ready readers; preserve round-robin fairness. */
void gp_multiplayer_pump_ready(gp_multiplayer *,unsigned mask,gp_player_frame_fn,void *);
gp_player_status gp_multiplayer_status(const gp_multiplayer *manager, unsigned player);
bool gp_multiplayer_snapshot(const gp_multiplayer *manager, unsigned player, gp_snapshot *out);
int gp_multiplayer_fd(const gp_multiplayer *manager, unsigned player);
#endif
