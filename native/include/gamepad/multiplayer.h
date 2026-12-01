#ifndef GAMEPAD_MULTIPLAYER_H
#define GAMEPAD_MULTIPLAYER_H
#include "gamepad/event_reader.h"
#include "gamepad/linux_auxiliary.h"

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
 * Loss/disconnect notifications have a NULL snapshot. The opening
 * capability schema is pinned until reassignment; malformed callbacks
 * or incompatible schemas disconnect only that player. Discard frames
 * from the current consumer batch after a disconnect notification. */
void gp_multiplayer_pump(gp_multiplayer *manager, gp_player_frame_fn callback, void *context);
/* Low four bits select ready readers; preserve round-robin fairness. */
void gp_multiplayer_pump_ready(gp_multiplayer *,unsigned mask,gp_player_frame_fn,void *);
gp_player_status gp_multiplayer_status(const gp_multiplayer *manager, unsigned player);
bool gp_multiplayer_snapshot(const gp_multiplayer *manager, unsigned player, gp_snapshot *out);
int gp_multiplayer_fd(const gp_multiplayer *manager, unsigned player);

/* Optional read-only auxiliary channels owned by the selected primary
 * player. Use the explicit auxiliary constructor; the ordinary constructor
 * does not link the platform sensor adapter. No channel opens automatically.
 * Primary removal, replacement,
 * release and suspend close its channels; a sensor-only failure does not
 * disconnect the primary or another channel. Primary event loss alone
 * is not a physical removal. Check status after primary operations, and
 * discard cached samples on any non-READY status. No auto-reopen. */
enum { GP_PLAYER_AUX_COUNT = 2 * GP_PLAYER_COUNT };
gp_multiplayer *gp_multiplayer_create_with_auxiliary(void);
typedef void (*gp_player_aux_frame_fn)(void *,unsigned player,gp_auxiliary_kind,
    gp_player_status,const gp_auxiliary_sample *);
gp_snapshot_result gp_multiplayer_aux_enable(gp_multiplayer *,unsigned,gp_auxiliary_kind);
void gp_multiplayer_aux_disable(gp_multiplayer *,unsigned,gp_auxiliary_kind);
gp_player_status gp_multiplayer_aux_status(const gp_multiplayer *,unsigned,gp_auxiliary_kind);
int gp_multiplayer_aux_fd(const gp_multiplayer *,unsigned,gp_auxiliary_kind);
bool gp_multiplayer_aux_snapshot(const gp_multiplayer *,unsigned,gp_auxiliary_kind,gp_auxiliary_sample *);
/* Bit 2*player + kind-1 selects a channel. Pump ready channels and all
 * enabled channels periodically (at least every 250ms). Callbacks are
 * non-reentrant and carry NULL on loss/disconnect, including a failed
 * pump after earlier callbacks. Invalid samples or changed sensor schemas
 * disconnect just that channel. The caller pumps primary readers first. */
void gp_multiplayer_aux_pump_ready(gp_multiplayer *,unsigned mask,gp_player_aux_frame_fn,void *);
void gp_multiplayer_aux_pump(gp_multiplayer *,gp_player_aux_frame_fn,void *);

/* Combined readiness, including error/hangup descriptors. This only waits;
 * callers check their own deadlines and pump primary before auxiliary.
 * Timeout 0..250 ms, -1 on invalid argument or poll error (incl. EINTR).
 * On failure or timeout both output masks are zero. No implicit I/O. */
enum { GP_PLAYER_WAIT_MAX_MS=250, GP_PLAYER_LOSS_RETRY_MS=10 };
typedef struct { unsigned primary,auxiliary; } gp_multiplayer_ready;
int gp_multiplayer_wait(const gp_multiplayer *,int timeout_ms,gp_multiplayer_ready *);
/* Loss may need a fresh pump even if a bounded batch ended exactly at
 * queue exhaustion. Retry these masks at least every 10 ms until resync
 * or failure, and service all readers at least every 250 ms. */
gp_multiplayer_ready gp_multiplayer_lost(const gp_multiplayer *);
#endif
